#!/usr/bin/env python3
import base64
import bisect
import datetime
import hashlib
import hmac
import html
import ipaddress
import json
import os
import random
import re
import secrets
import shutil
import struct
import threading
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

DATA_DIR = os.environ.get("PVZ2_DATA_DIR", "/data/saves")
PORT = int(os.environ.get("PVZ2_PORT", "8765"))
MAX_BODY_BYTES = 16 * 1024 * 1024  # 16 MB max per save bundle
RATE_LIMIT_WINDOW = 60
RATE_LIMIT_MAX_REQ = 30

os.makedirs(DATA_DIR, exist_ok=True)
VALID_ID_RE = re.compile(r"^[0-9]{15,22}$")

# Cache of sha256(discord_access_token) -> (discord_id, verified_at)
TOKEN_CACHE_FILE = os.path.join(DATA_DIR, "_verified_tokens.json")
TOKEN_CACHE = {}
TOKEN_RECHECK_SECS = 24 * 3600          # a cached token is checked with Discord again after a day
TOKEN_OFFLINE_GRACE_SECS = 7 * 24 * 3600  # ...but still counts for a week while Discord is unreachable
RATE_BUCKETS = {}


def _parse_trusted_proxies(raw):
    nets = []
    for part in raw.split(","):
        part = part.strip()
        if part:
            nets.append(ipaddress.ip_network(part, strict=False))
    return nets


# Peers allowed to say who the real client is (CF-Connecting-IP / X-Forwarded-For): the reverse proxy or
# tunnel in front of the server. Unset = loopback and private networks (Docker bridge, LAN, cloudflared).
# A request from any other address is rate-limited by its own address, whatever headers it sends.
TRUSTED_PROXIES = _parse_trusted_proxies(os.environ.get("PVZ2_TRUSTED_PROXIES", ""))


def peer_is_trusted_proxy(addr: str) -> bool:
    try:
        ip = ipaddress.ip_address(addr)
    except ValueError:
        return False
    if getattr(ip, "ipv4_mapped", None):
        ip = ip.ipv4_mapped
    if TRUSTED_PROXIES:
        return any(ip in net for net in TRUSTED_PROXIES)
    return ip.is_loopback or ip.is_private

try:
    if os.path.isfile(TOKEN_CACHE_FILE):
        with open(TOKEN_CACHE_FILE, "r", encoding="utf-8") as f:
            TOKEN_CACHE = json.load(f)
except Exception:
    TOKEN_CACHE = {}


def save_token_cache():
    try:
        tmp = TOKEN_CACHE_FILE + ".tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(TOKEN_CACHE, f)
        os.replace(tmp, TOKEN_CACHE_FILE)
    except Exception:
        pass


SAVE_HISTORY_KEEP = 5


SAVE_GAME_VERSIONS = {"6.6.1": "_v661", "1.6.10": "_v1610"}


def save_file_for(discord_id: str, request_path: str) -> str:
    """Each game version keeps its own cloud save: 4.5.2 (and old clients, which send no version)
    use <id>.json, other versions <id>_v661.json etc. (from ?game=<version>)."""
    query = urllib.parse.parse_qs(request_path.split("?", 1)[1] if "?" in request_path else "")
    suffix = SAVE_GAME_VERSIONS.get(query.get("game", [""])[0], "")
    return os.path.join(DATA_DIR, f"{discord_id}{suffix}.json")


def keep_save_history(discord_id: str, save_path: str) -> None:
    """Before a save is replaced, the current one goes to _history/<id>/<time>.json; the newest
    SAVE_HISTORY_KEEP are kept, so an upload from a fresh install can be undone by hand."""
    if not os.path.isfile(save_path):
        return
    try:
        slot = os.path.splitext(os.path.basename(save_path))[0]
        hist_dir = os.path.join(DATA_DIR, "_history", slot)
        os.makedirs(hist_dir, exist_ok=True)
        stamp = time.strftime("%Y%m%d-%H%M%S", time.gmtime(os.path.getmtime(save_path)))
        shutil.copy2(save_path, os.path.join(hist_dir, stamp + ".json"))
        old = sorted(n for n in os.listdir(hist_dir) if n.endswith(".json"))
        for name in old[:-SAVE_HISTORY_KEEP]:
            os.remove(os.path.join(hist_dir, name))
    except OSError as exc:
        print(f"[saves] could not keep history for {discord_id}: {exc}")


# Discord applications whose tokens count here: the game's, plus the invite page's. A token some other
# application got from the player (any site with "log in with Discord") must not open their saves.
DISCORD_APP_IDS = {x.strip() for x in (os.environ.get("PVZ2_DISCORD_APP_IDS", "1560077802550853694") + "," +
                                       os.environ.get("DISCORD_CLIENT_ID", "")).split(",") if x.strip()}


def verify_discord_token(token: str, expected_id: str) -> bool:
    return discord_user_name(token, expected_id) is not None


def discord_avatar_url(discord_id: str, avatar_hash) -> str:
    """The account's profile picture on Discord's CDN, or Discord's default one."""
    if avatar_hash:
        return "https://cdn.discordapp.com/avatars/%s/%s.png?size=256" % (discord_id, avatar_hash)
    try:
        return "https://cdn.discordapp.com/embed/avatars/%d.png" % ((int(discord_id) >> 22) % 6)
    except ValueError:
        return "https://cdn.discordapp.com/embed/avatars/0.png"


def discord_cached_avatar(discord_id: str) -> str:
    for entry in TOKEN_CACHE.values():
        if entry.get("id") == discord_id and entry.get("avatar"):
            return entry["avatar"]
    return discord_avatar_url(discord_id, None)


def discord_user_name(token: str, expected_id: str, fallback_name: str = ""):
    """The Discord display name of the token's account when it is `expected_id` and the token was issued to one
    of DISCORD_APP_IDS, else None.
    A verified token is trusted from the cache for TOKEN_RECHECK_SECS, then asked about again: Discord saying
    401/403 (revoked or expired) drops it at once; Discord being down (network error, 429, 5xx) keeps a token
    verified within TOKEN_OFFLINE_GRACE_SECS working. `fallback_name` (what the client says) is used only when
    the account is verified from the cache and Discord cannot give the name itself."""
    if not token or len(token) < 10:
        return None
    tok_hash = hashlib.sha256(token.encode("utf-8")).hexdigest()
    cached = TOKEN_CACHE.get(tok_hash)
    if cached and (cached.get("id") != expected_id or cached.get("app") not in DISCORD_APP_IDS):
        cached = None  # (entries from before the application was checked have no "app": asked about again)
    now = int(time.time())
    if cached and cached.get("name") and now - int(cached.get("ts", 0)) < TOKEN_RECHECK_SECS:
        return cached["name"]

    req = urllib.request.Request(
        "https://discord.com/api/v10/oauth2/@me",
        headers={
            "Authorization": f"Bearer {token}",
            "User-Agent": "PvZ2NativeCloud/1.0",
        },
    )
    try:
        with urllib.request.urlopen(req, timeout=8) as resp:
            grant = json.loads(resp.read().decode("utf-8"))
        user = grant.get("user") or {}
        app_id = str((grant.get("application") or {}).get("id", ""))
        real_id = str(user.get("id", ""))
        if not real_id or real_id != expected_id or app_id not in DISCORD_APP_IDS:
            return None
        name = user.get("global_name") or user.get("username") or "Player"
        avatar = discord_avatar_url(real_id, user.get("avatar"))
        TOKEN_CACHE[tok_hash] = {"id": real_id, "app": app_id, "name": name, "avatar": avatar, "ts": now}
        save_token_cache()
        return name
    except urllib.error.HTTPError as exc:
        if exc.code in (401, 403):
            # Discord says the token no longer works: forget it.
            if TOKEN_CACHE.pop(tok_hash, None) is not None:
                save_token_cache()
            return None
        # 429 / 5xx: Discord is having trouble, fall through to the cache.
    except Exception:
        pass  # network error: Discord unreachable
    if cached and now - int(cached.get("ts", 0)) < TOKEN_OFFLINE_GRACE_SECS:
        return cached.get("name") or fallback_name[:64] or "Player"
    return None


# --- Achievement statistics ("Non-Steam Achievements" plugin) ------------------------------------------
#
# The port reports which achievements a Discord account has (POST /achievements/v1/report, same auth as
# Battlez); anyone can read the totals (GET /achievements/v1/<game>.json), which the Millennium plugin turns
# into Steam's "x % of players have this achievement" line. One list per account and game, so repeating a
# report never inflates the numbers; only counts are published, never accounts. Like Steam, an unlock stays:
# a report only ever ADDS ids (a deleted, replaced or older save must not take achievements away).
ACH_FILE = os.path.join(DATA_DIR, "_achievements.json")
ACH_GAMES = {"pvz2native"}
ACH_ID_RE = re.compile(r"^[A-Za-z0-9_.\-]{1,64}$")
ACH_MAX_IDS = 500
ACH_RATE_MAX_REQ = 60
ACH_LOCK = threading.Lock()
ACH_DATA = None
ACH_PUBLIC_CACHE = {}  # game -> (data version, encoded body)
ACH_VERSION = 0


def ach_load():
    global ACH_DATA
    if ACH_DATA is None:
        try:
            with open(ACH_FILE, "r", encoding="utf-8") as f:
                ACH_DATA = json.load(f)
        except (OSError, ValueError):
            ACH_DATA = {}
        ACH_DATA.setdefault("games", {})
    return ACH_DATA


def ach_save():
    tmp = ACH_FILE + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(ACH_DATA, f, separators=(",", ":"))
    os.replace(tmp, ACH_FILE)


def ach_report(discord_id, body):
    """Stores the account's unlocked achievement ids for one game. Returns (HTTP status, answer)."""
    game = str(body.get("game", ""))
    ids = body.get("unlocked")
    if game not in ACH_GAMES:
        return 404, {"error": "unknown_game"}
    if not isinstance(ids, list) or len(ids) > ACH_MAX_IDS or not all(isinstance(i, str) and ACH_ID_RE.match(i) for i in ids):
        return 400, {"error": "bad_list"}
    global ACH_VERSION
    with ACH_LOCK:
        data = ach_load()
        players = data["games"].setdefault(game, {}).setdefault("players", {})
        entry = players.get(discord_id)
        new = sorted(set(ids) | set((entry or {}).get("unlocked", [])))
        if not entry or entry.get("unlocked") != new:
            players[discord_id] = {"unlocked": new, "ts": int(time.time())}
            ACH_VERSION += 1
            ach_save()
        else:
            entry["ts"] = int(time.time())
    return 200, {"ok": True}


def ach_public(game):
    """The public totals of one game: {"format", "game", "players", "updated", "percentages": {id: %}}."""
    with ACH_LOCK:
        cached = ACH_PUBLIC_CACHE.get(game)
        if cached and cached[0] == ACH_VERSION:
            return cached[1]
        players = ach_load()["games"].get(game, {}).get("players", {})
        counts = {}
        for entry in players.values():
            for i in entry.get("unlocked", []):
                counts[i] = counts.get(i, 0) + 1
        total = len(players)
        out = {
            "format": "nonsteam-achievements-stats/1",
            "game": game,
            "players": total,
            "updated": int(time.time()),
            "percentages": {i: round(100.0 * n / total, 1) for i, n in sorted(counts.items())} if total else {},
        }
        body = json.dumps(out, separators=(",", ":")).encode("utf-8")
        ACH_PUBLIC_CACHE[game] = (ACH_VERSION, body)
        return body


# --- Battlez ("Joust" inside the game) ---------------------------------------------------------------
#
# The game's own Battlez client talks to /joust/v1/<route> (the port forwards it here with the player's
# Discord token). Players are Discord accounts; the game's playerId is the same on every copy of the port
# and is ignored. Protocol: CLAUDE.md section 3.E. The tournament calendar is the server's (see "Battlez
# calendar" below): the port asks for joust_schedule here and only builds its own weekly copy offline.
#
# Names and pictures: the game shows a player's name and avatar from NUMBERS, and zeroes any number out of
# its own range while reading a response (name ids up to 9980, icons 0..24, icon k = AVATAR_k+1). So:
#   - every Discord account gets a name id from 9000 up (`nameId`; the AI uses 1..8999), and each response
#     carries {"names": {"<nameId>": "<Discord name>"}}, which the port shows instead of the game's names;
#   - icons 15..24 (AVATAR_16..25) are handed out per response to the Discord players in it, the player
#     first, and {"avatars": {"<icon>": "<picture URL>"}} says whose picture the port paints into each of
#     them; the AI uses icons 0..14.

JOUST_FILE = os.path.join(DATA_DIR, "_joust.json")
JOUST_LOCK = threading.Lock()
JOUST_NAME_BASE = 9000      # Discord players: 9000..9980 (the game's limit is 9981 names)
JOUST_NAME_LAST = 9980
JOUST_ICON_FIRST = 15       # Discord pictures: icons 15..24
JOUST_ICON_LAST = 24
JOUST_MAX_REPLAYS = 500
JOUST_MAX_REPLAY_CHARS = 64 * 1024
JOUST_RATE_MAX_REQ = 600
JOUST_LIVE_WAIT_SECS = 15.0
JOUST_LIVE_MAX_QUEUE = 100
JOUST_LIVE_MAX_ROOMS = 200
JOUST_MAX_SCORE = 25_000_000
JOUST_MAX_SCORE_PER_SEC = 1_500_000
JOUST_MIN_MATCH_SECS = 20.0
JOUST_LIVE_LOCK = threading.Lock()
JOUST_LIVE_QUEUE = []   # list of dicts: {did, name, league, seed, ts, event, room_id, side, opp_did}
JOUST_LIVE_ROOMS = {}   # room_id -> {levelSeed, created, players: {did: {score, score_ts, ready, finished, last_seen, name}}}
# Discord "Ask to Join" / "Invite to play": did -> {"partner": did, "ts": time}, both ways. While one is set the
# player's live search pairs only with that partner (and is live even in replay mode). Set by live/party.
JOUST_LIVE_PARTIES = {}
JOUST_LIVE_PARTY_SECS = 900.0
# Leagues 1..8 = Soil..Jade. The rules of each league table are the tournament's LeaderboardDefinitionKey
# (JOUST_LEADERBOARDS, below).
JOUST_MAX_LEAGUE = 8
# PlacementRewards of joust_tournamentrewards (OBB), "none" entries dropped: [Award, AwardParam, Quantity]
# per place, first place first.
JOUST_PLACEMENT_REWARDS = {"ftue_rewards_1":[[["tickets","",5]]],"soil_rewards_1":[[["gems","",100],["coins","",4000]],[["gems","",80],["coins","",2500]],[["gems","",60],["coins","",1250]],[["gems","",50],["coins","",500]],[["gems","",40],["coins","",500]],[["gems","",25],["coins","",250]],[["gems","",25],["coins","",250]],[["gems","",20]],[["gems","",20]],[["gems","",10]]],"wood_rewards_1":[[["gems","",125],["coins","",5000]],[["gems","",100],["coins","",2500]],[["gems","",75],["coins","",1250]],[["gems","",62],["coins","",500]],[["gems","",50],["coins","",500]],[["gems","",32],["coins","",250]],[["gems","",32],["coins","",250]],[["gems","",25]],[["gems","",25]],[["gems","",12]]],"brick_rewards_1":[[["gems","",150],["coins","",6000]],[["gems","",120],["coins","",2500]],[["gems","",90],["coins","",1250]],[["gems","",75],["coins","",500]],[["gems","",60],["coins","",500]],[["gems","",38],["coins","",250]],[["gems","",38],["coins","",250]],[["gems","",30]],[["gems","",30]],[["gems","",15]]],"iron_rewards_1":[[["gems","",180],["coins","",7000]],[["gems","",144],["coins","",6000]],[["gems","",108],["coins","",4000]],[["gems","",90],["coins","",3200]],[["gems","",72],["coins","",2800]],[["gems","",45],["coins","",2400]],[["gems","",45],["coins","",2000]],[["gems","",36],["coins","",1600]],[["gems","",36],["coins","",1200]],[["gems","",18]]],"silver_rewards_1":[[["gems","",220],["coins","",8000]],[["gems","",176],["coins","",6000]],[["gems","",132],["coins","",4000]],[["gems","",110],["coins","",3200]],[["gems","",88],["coins","",2800]],[["gems","",55],["coins","",2400]],[["gems","",55],["coins","",2000]],[["gems","",44],["coins","",1600]],[["gems","",44],["coins","",1200]],[["gems","",22]]],"gold_rewards_1":[[["gems","",275],["coins","",9000]],[["gems","",220],["coins","",8000]],[["gems","",165],["coins","",7500]],[["gems","",138],["coins","",6000]],[["gems","",110],["coins","",5000]],[["gems","",68],["coins","",4000]],[["gems","",68],["coins","",3000]],[["gems","",55],["coins","",2500]],[["gems","",55],["coins","",2000]],[["gems","",28]]],"jade_rewards_1":[[["gems","",350],["coins","",10000]],[["gems","",280],["coins","",8000]],[["gems","",210],["coins","",7500]],[["gems","",175],["coins","",6000]],[["gems","",140],["coins","",5000]],[["gems","",88],["coins","",4000]],[["gems","",88],["coins","",3000]],[["gems","",70],["coins","",2500]],[["gems","",70],["coins","",2000]],[["gems","",35]]],"crystal_rewards_1":[[["gems","",450],["coins","",15000]],[["gems","",360],["coins","",12000]],[["gems","",270],["coins","",11250]],[["gems","",225],["coins","",9000]],[["gems","",180],["coins","",7500]],[["gems","",112],["coins","",6000]],[["gems","",112],["coins","",4500]],[["gems","",90],["coins","",3750]],[["gems","",90],["coins","",3000]],[["gems","",45]]]}



def joust_load():
    try:
        with open(JOUST_FILE, "r", encoding="utf-8") as f:
            data = json.load(f)
    except Exception:
        data = {}
    data.setdefault("players", {})
    data.setdefault("replays", [])
    data.setdefault("matches", {})
    # Name ids handed out before the game's range was known (1000001...) move into 9000..9980.
    if data.get("nextNameId", 0) > JOUST_NAME_LAST:
        nxt = JOUST_NAME_BASE
        for q in data["players"].values():
            q["nameId"] = nxt
            nxt += 1
        data["nextNameId"] = nxt
    data.setdefault("nextNameId", JOUST_NAME_BASE)
    return data


JOUST = joust_load()


def joust_save():
    tmp = JOUST_FILE + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(JOUST, f)
    os.replace(tmp, JOUST_FILE)


# --- Battlez calendar ----------------------------------------------------------------------------------
#
# The tournament table lives in <data dir>/_joust_schedule.json; with no file it is JOUST_SCHEDULE_DEFAULT,
# one tournament per week from Monday 2026-01-05 00:00 UTC with the level sets the 2017-18 schedule used,
# exactly what the port builds for itself when this server cannot be reached. Format:
#
#   {"tournaments": [{"start": "2026-12-07T00:00:00Z", "end": "2026-12-10T00:00:00Z", "levelSet": 5,
#                     "leaderboard": "Leaderboard_Normal", "crownSet": "CrownSet_High", "note": "..."}, ...],
#    "repeat": {"start": ..., "length": "7d", "count": 520, "levelSets": [1, 2, ...], "levelSetOffset": 0}}
#
# A time is a Unix timestamp or an ISO date ("2026-12-07", "2026-12-07T18:00", UTC unless it says otherwise);
# a length is seconds or "1w2d12h30m". In a tournament `start` defaults to the end of the one before and
# `end` can be given as `length`; leaderboard, crownSet, tournamentRewardKeys (9 keys, one per league
# 0..8) and progressiveRewardKeys (9 keys) default to the normal ones. `repeat` (optional) appends `count`
# tournaments of `length` each after the listed ones (or from its own `start`), cycling `levelSets`, and
# takes the same optional keys.
#
# Tournament n (1-based: the dashboard's tournamentId) is the n-th of the expanded list, and players keep
# n - 1 as their `tournament`, so a replacement table must leave every tournament that has started as it
# was (only the running one's end may move). The game's joust_schedule has StartDates only -- a tournament
# lasts until the next one starts -- so the table may have no gaps or overlaps either.

JOUST_SCHEDULE_FILE = os.path.join(DATA_DIR, "_joust_schedule.json")
JOUST_LEVEL_SETS = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 22, 27]
JOUST_KNOWN_LEVEL_SETS = range(1, 28)  # joust_levels: LevelSet1..LevelSet27
# joust_leaderboards (OBB): PromotionCount, DemotionCount, MinimumLeagueBeforeDemotion,
# MinimumPlayerCountBeforeDemotion.
JOUST_LEADERBOARDS = {"Leaderboard_Normal": (5, 3, 4, 10), "Leaderboard_Fast": (3, 3, 3, 10),
                      "Leaderboard_Playtest": (10, 3, 3, 13)}
JOUST_CROWN_SETS = {"CrownSet_Normal": (5, 1), "CrownSet_High": (10, 0)}  # (CrownsWinBase, CrownsLoss)
JOUST_LEAGUE_NAMES = ["ftue", "soil", "wood", "brick", "iron", "silver", "gold", "jade", "crystal"]
JOUST_DEFAULT_TOURNAMENT_REWARDS = ["%s_rewards_1" % n for n in JOUST_LEAGUE_NAMES]
JOUST_DEFAULT_PROGRESSIVE_REWARDS = ["%s_win_streak_1" % n for n in JOUST_LEAGUE_NAMES]
JOUST_KNOWN_PROGRESSIVE_REWARDS = set(JOUST_DEFAULT_PROGRESSIVE_REWARDS) | {
    "%s_win_streak_%s" % (n, s) for n in JOUST_LEAGUE_NAMES[1:] for s in ("greens", "dandelion")}
JOUST_SCHEDULE_DEFAULT = {"tournaments": [],
                          "repeat": {"start": "2026-01-05T00:00:00Z", "length": "7d", "count": 520,
                                     "levelSets": JOUST_LEVEL_SETS}}
JOUST_SCHEDULE_MAX = 5000
JOUST_ENTRY_KEYS = {"start", "end", "length", "levelSet", "leaderboard", "crownSet", "tournamentRewardKeys",
                    "progressiveRewardKeys", "note", "plant"}
JOUST_REPEAT_KEYS = {"start", "length", "count", "levelSets", "levelSetOffset", "leaderboard", "crownSet",
                     "tournamentRewardKeys", "progressiveRewardKeys", "note", "plant"}
# The plant every player must take in a tournament's level (SeedBankProperties.PresetPlantList), as the
# PlantTypes of the 6.6.1 OBB name them; "" = each level keeps its own. Sent to the port as "forcedPlant".
JOUST_PLANTS = ['sunflower', 'peashooter', 'wallnut', 'tallnut', 'explodeonut', 'bonkchoy', 'cabbagepult', 'melonpult', 'cherry_bomb', 'coconutcannon', 'gravebuster', 'iceburg', 'laser_bean', 'potatomine', 'repeater', 'snapdragon', 'spikeweed', 'threepeater', 'torchwood', 'kernelpult', 'springbean', 'snowpea', 'chilibean', 'splitpea', 'lightningreed', 'peapod', 'magnifyinggrass', 'bloomerang', 'holonut', 'empea', 'blover', 'starfruit', 'imitater', 'jalapeno', 'wintermelon', 'twinsunflower', 'marigold', 'spikerock', 'powerlily', 'squash', 'citron', 'powerplant', 'sunshroom', 'puffshroom', 'fumeshroom', 'sunbean', 'magnetshroom', 'hypnoshroom', 'peanut', 'firepeashooter', 'lilypad', 'bowlingbulb', 'homingthistle', 'banana', 'chomper', 'guacodile', 'tanglekelp', 'ghostpepper', 'sweetpotato', 'sapfling', 'hurrikale', 'xshot', 'chardguard', 'pepperpult', 'kiwibeast', 'hotpotato', 'stunion', 'dandelion', 'sunpod', 'redstinger', 'goldleaf', 'sungun', 'akee', 'lavaguava', 'toadstool', 'endurian', 'stallia', 'strawburst', 'cactus', 'phatbeet', 'thymewarp', 'celerystalker', 'electricblueberry', 'sporeshroom', 'garlic', 'intensivecarrot', 'jackolantern', 'primalpeashooter', 'grapeshot', 'primalwallnut', 'perfumeshroom', 'coldsnapdragon', 'primalsunflower', 'primalpotatomine', 'shrinkingviolet', 'moonflower', 'nightshade', 'shadowshroom', 'bloominghearts', 'escaperoot', 'grimrose', 'dusklobber', 'goldbloom', 'electriccurrant', 'aloe', 'wasabiwhip', 'applemortar', 'bombegranate', 'missiletoe', 'parsnip', 'witchhazel', 'hotdate', 'caulipower', 'solartomato', 'electricpeashooter', 'hollyknight']


def joust_now():
    return int(time.time())


def joust_parse_time(v, what):
    if isinstance(v, bool):
        raise ValueError("%s: not a date" % what)
    if isinstance(v, (int, float)):
        return int(v)
    if isinstance(v, str):
        s = v.strip()
        if re.fullmatch(r"-?[0-9]+", s):
            return int(s)
        s = s.replace(" ", "T")
        if s.endswith("Z") or s.endswith("z"):
            s = s[:-1] + "+00:00"
        try:
            dt = datetime.datetime.fromisoformat(s)
        except ValueError:
            raise ValueError("%s: %r is not a date (use 2026-12-07T18:00:00Z or a Unix timestamp)" % (what, v))
        if dt.tzinfo is None:
            dt = dt.replace(tzinfo=datetime.timezone.utc)
        return int(dt.timestamp())
    raise ValueError("%s: not a date" % what)


def joust_parse_length(v, what):
    if isinstance(v, (int, float)) and not isinstance(v, bool):
        return int(v)
    if isinstance(v, str):
        m = re.fullmatch(r"\s*(?:([0-9]+)\s*w)?\s*(?:([0-9]+)\s*d)?\s*(?:([0-9]+)\s*h)?\s*(?:([0-9]+)\s*m)?\s*",
                         v.lower())
        if m and any(m.groups()):
            w, d, h, mi = (int(x or 0) for x in m.groups())
            return ((w * 7 + d) * 24 + h) * 3600 + mi * 60
    raise ValueError("%s: %r is not a length (use seconds or e.g. \"7d\", \"3d12h\")" % (what, v))


def joust_utc(ts):
    return datetime.datetime.fromtimestamp(ts, datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def joust_entry_options(src, base, what, errors):
    """leaderboard / crownSet / reward keys of one tournament (or repeat block), defaults from `base`."""
    out = {}
    lb = src.get("leaderboard", base.get("leaderboard", "Leaderboard_Normal"))
    if lb not in JOUST_LEADERBOARDS:
        errors.append("%s: unknown leaderboard %r (known: %s)" % (what, lb, ", ".join(JOUST_LEADERBOARDS)))
    cs = src.get("crownSet", base.get("crownSet", "CrownSet_Normal"))
    if cs not in JOUST_CROWN_SETS:
        errors.append("%s: unknown crownSet %r (known: %s)" % (what, cs, ", ".join(JOUST_CROWN_SETS)))
    tr = src.get("tournamentRewardKeys", base.get("tournamentRewardKeys", JOUST_DEFAULT_TOURNAMENT_REWARDS))
    if (not isinstance(tr, list) or len(tr) != len(JOUST_LEAGUE_NAMES)
            or any(k not in JOUST_PLACEMENT_REWARDS for k in tr)):
        errors.append("%s: tournamentRewardKeys must be %d keys (one per league, ftue..crystal) from: %s"
                      % (what, len(JOUST_LEAGUE_NAMES), ", ".join(JOUST_PLACEMENT_REWARDS)))
    pr = src.get("progressiveRewardKeys", base.get("progressiveRewardKeys", JOUST_DEFAULT_PROGRESSIVE_REWARDS))
    if (not isinstance(pr, list) or len(pr) != len(JOUST_LEAGUE_NAMES)
            or any(k not in JOUST_KNOWN_PROGRESSIVE_REWARDS for k in pr)):
        errors.append("%s: progressiveRewardKeys must be %d keys (one per league) from: %s"
                      % (what, len(JOUST_LEAGUE_NAMES), ", ".join(sorted(JOUST_KNOWN_PROGRESSIVE_REWARDS))))
    out.update(leaderboard=lb, crownSet=cs, tournamentRewardKeys=list(tr) if isinstance(tr, list) else tr,
               progressiveRewardKeys=list(pr) if isinstance(pr, list) else pr)
    note = src.get("note", base.get("note", ""))
    out["note"] = str(note)[:200]
    plant = str(src.get("plant", base.get("plant", "")) or "")
    if plant and plant not in JOUST_PLANTS:
        errors.append("%s: unknown plant %r (a PlantTypes name such as goldbloom, or empty)" % (what, plant))
    out["plant"] = plant
    return out


def joust_level_set_ok(v):
    return isinstance(v, int) and not isinstance(v, bool) and v in JOUST_KNOWN_LEVEL_SETS


def joust_schedule_expand(table):
    """(tournaments, errors): the table as a flat list of {start, end, levelSet, leaderboard, crownSet,
    tournamentRewardKeys, progressiveRewardKeys, note}, oldest first."""
    errors, out = [], []
    if not isinstance(table, dict):
        return [], ["the table must be a JSON object with \"tournaments\" and/or \"repeat\""]
    extra = set(table) - {"tournaments", "repeat"}
    if extra:
        errors.append("unknown keys in the table: %s" % ", ".join(sorted(extra)))
    entries = table.get("tournaments", [])
    if not isinstance(entries, list):
        return [], ["\"tournaments\" must be a list"]
    prev_end = None
    for i, e in enumerate(entries):
        what = "tournaments[%d]" % i
        if not isinstance(e, dict):
            errors.append("%s: must be an object" % what)
            continue
        extra = set(e) - JOUST_ENTRY_KEYS
        if extra:
            errors.append("%s: unknown keys %s" % (what, ", ".join(sorted(extra))))
        try:
            if "start" in e:
                start = joust_parse_time(e["start"], what + ".start")
            elif prev_end is not None:
                start = prev_end
            else:
                raise ValueError("%s: the first tournament needs a start" % what)
            if "end" in e and "length" in e:
                raise ValueError("%s: give end or length, not both" % what)
            if "end" in e:
                end = joust_parse_time(e["end"], what + ".end")
            elif "length" in e:
                end = start + joust_parse_length(e["length"], what + ".length")
            else:
                raise ValueError("%s: needs an end (or a length)" % what)
        except ValueError as ex:
            errors.append(str(ex))
            continue
        if not joust_level_set_ok(e.get("levelSet")):
            errors.append("%s: levelSet must be a number 1..27 (joust_levels), got %r" % (what, e.get("levelSet")))
        t = {"start": start, "end": end, "levelSet": e.get("levelSet")}
        t.update(joust_entry_options(e, {}, what, errors))
        out.append(t)
        prev_end = end
    rep = table.get("repeat")
    if rep is not None:
        what = "repeat"
        if not isinstance(rep, dict):
            errors.append("repeat: must be an object")
        else:
            extra = set(rep) - JOUST_REPEAT_KEYS
            if extra:
                errors.append("repeat: unknown keys %s" % ", ".join(sorted(extra)))
            try:
                if "start" in rep:
                    start = joust_parse_time(rep["start"], "repeat.start")
                elif prev_end is not None:
                    start = prev_end
                else:
                    raise ValueError("repeat: needs a start when no tournament is listed before it")
                length = joust_parse_length(rep.get("length", "7d"), "repeat.length")
                count = rep.get("count", 520)
                if not isinstance(count, int) or isinstance(count, bool) or not 1 <= count <= JOUST_SCHEDULE_MAX:
                    raise ValueError("repeat.count must be 1..%d" % JOUST_SCHEDULE_MAX)
                sets = rep.get("levelSets", JOUST_LEVEL_SETS)
                if not isinstance(sets, list) or not sets or not all(joust_level_set_ok(s) for s in sets):
                    raise ValueError("repeat.levelSets must be a non-empty list of numbers 1..27")
                offset = rep.get("levelSetOffset", 0)
                if not isinstance(offset, int) or isinstance(offset, bool):
                    raise ValueError("repeat.levelSetOffset must be a whole number")
                opts = joust_entry_options(rep, {}, what, errors)
                if len(out) + count <= JOUST_SCHEDULE_MAX:
                    for k in range(count):
                        t = {"start": start + k * length, "end": start + (k + 1) * length,
                             "levelSet": sets[(k + offset) % len(sets)]}
                        t.update(opts)
                        t["tournamentRewardKeys"] = list(opts["tournamentRewardKeys"])
                        t["progressiveRewardKeys"] = list(opts["progressiveRewardKeys"])
                        out.append(t)
            except ValueError as ex:
                errors.append(str(ex))
    if not out and not errors:
        errors.append("the table has no tournaments")
    if len(out) > JOUST_SCHEDULE_MAX:
        errors.append("too many tournaments (%d, at most %d)" % (len(out), JOUST_SCHEDULE_MAX))
    for i, t in enumerate(out):
        n = i + 1
        if t["end"] - t["start"] < 3600:
            errors.append("tournament %d (%s): must last at least an hour" % (n, joust_utc(t["start"])))
        if not 0 <= t["start"] < 2 ** 31 or not 0 <= t["end"] < 2 ** 31:
            errors.append("tournament %d: dates must be between 1970 and 2038 (the game keeps them as int32)" % n)
        if i > 0:
            prev = out[i - 1]
            if t["start"] > prev["end"]:
                errors.append("gap between tournaments %d and %d: %s .. %s (the game has no end dates, a "
                              "tournament lasts until the next one starts)" % (n - 1, n, joust_utc(prev["end"]),
                                                                              joust_utc(t["start"])))
            elif t["start"] < prev["end"]:
                errors.append("tournaments %d and %d overlap: %d starts %s, before %d ends %s"
                              % (n - 1, n, n, joust_utc(t["start"]), n - 1, joust_utc(prev["end"])))
    return out, errors


def joust_schedule_frozen_errors(old, new, now):
    """What a replacement table changes in tournaments that have already started."""
    errors, warnings = [], []
    for i, o in enumerate(old):
        if o["start"] > now:
            break
        n = i + 1
        if i >= len(new):
            errors.append("tournament %d (%s) has started and must stay in the table" % (n, joust_utc(o["start"])))
            break
        t = new[i]
        for k in ("start", "levelSet", "leaderboard", "crownSet", "tournamentRewardKeys", "progressiveRewardKeys", "plant"):
            if k == "plant" and o["end"] > now:
                if t.get(k, "") != o.get(k, ""):
                    warnings.append("the running tournament %d now forces %s" % (n, t.get(k) or "each level's own plant"))
                continue  # the running tournament's plant may change (players get it at their next match)
            if t.get(k, "") != o.get(k, ""):
                errors.append("tournament %d has started: its %s cannot change (%r -> %r)" % (n, k, o[k], t[k]))
        if o["end"] <= now:
            if t["end"] != o["end"]:
                errors.append("tournament %d has ended: its end cannot change" % n)
        elif t["end"] != o["end"]:
            if t["end"] <= now:
                warnings.append("the running tournament %d ends NOW (new end %s is past): its results are given "
                                "on the next Battlez request" % (n, joust_utc(t["end"])))
            else:
                warnings.append("the running tournament %d now ends %s (was %s)"
                                % (n, joust_utc(t["end"]), joust_utc(o["end"])))
    return errors, warnings


def rton_encode_value(v, out):
    if isinstance(v, bool):
        out.append(0x01 if v else 0x00)
    elif isinstance(v, int):
        out.append(0x20)  # int32, as the port writes StartDate
        out += struct.pack("<i", v)
    elif isinstance(v, str):
        raw = v.encode("utf-8")
        if len(raw) == len(v):
            out.append(0x81)  # uncached ASCII: no string-cache bookkeeping
        else:
            out.append(0x82)
            rton_varint(len(v), out)
        rton_varint(len(raw), out)
        out += raw
    elif isinstance(v, list):
        out += b"\x86\xfd"
        rton_varint(len(v), out)
        for x in v:
            rton_encode_value(x, out)
        out.append(0xFE)
    elif isinstance(v, dict):
        out.append(0x85)
        rton_encode_fields(v, out)
    else:
        raise TypeError("RTON: cannot encode %r" % (v,))


def rton_varint(n, out):
    while n >= 0x80:
        out.append((n & 0x7F) | 0x80)
        n >>= 7
    out.append(n)


def rton_encode_fields(d, out):
    for k, v in d.items():
        rton_encode_value(str(k), out)
        rton_encode_value(v, out)
    out.append(0xFF)


def rton_encode(root):
    """A whole RTON file (the same bytes the port's writer in joust_local.cpp produces)."""
    out = bytearray(b"RTON\x01\x00\x00\x00")
    rton_encode_fields(root, out)
    out += b"DONE"
    return bytes(out)


def joust_schedule_rton(tournaments):
    defs = [{"CrownRewardKey": t["crownSet"], "LeaderboardDefinitionKey": t["leaderboard"],
             "LevelSetKey": "LevelSet%d" % t["levelSet"], "ProgressiveRewardKeys": t["progressiveRewardKeys"],
             "StartDate": t["start"], "TournamentRewardKeys": t["tournamentRewardKeys"]} for t in tournaments]
    return rton_encode({"objects": [{"aliases": ["JoustSchedule"], "objclass": "JoustSchedule",
                                     "objdata": {"TournamentDefinitions": defs}}], "version": 1})


class JoustSchedule:
    def __init__(self, table, tournaments, is_default):
        self.table, self.tournaments, self.is_default = table, tournaments, is_default
        self.starts = [t["start"] for t in tournaments]
        self.rton = joust_schedule_rton(tournaments)


def joust_schedule_load():
    table, is_default = JOUST_SCHEDULE_DEFAULT, True
    if os.path.isfile(JOUST_SCHEDULE_FILE):
        try:
            with open(JOUST_SCHEDULE_FILE, "r", encoding="utf-8") as f:
                table, is_default = json.load(f), False
        except Exception as ex:
            print("[joust] %s unreadable (%s) -- using the default weekly calendar" % (JOUST_SCHEDULE_FILE, ex))
            table, is_default = JOUST_SCHEDULE_DEFAULT, True
    tournaments, errors = joust_schedule_expand(table)
    if errors and not is_default:
        print("[joust] %s is invalid -- using the default weekly calendar: %s"
              % (JOUST_SCHEDULE_FILE, "; ".join(errors[:5])))
        table, is_default = JOUST_SCHEDULE_DEFAULT, True
        tournaments, errors = joust_schedule_expand(table)
    return JoustSchedule(table, tournaments, is_default)


JOUST_SCHEDULE = joust_schedule_load()
JOUST_CDN_SCHEDULE_RE = re.compile(r"^/cdn/joust_schedule\.json(\.[0-9]+(\.[0-9]+)*)?$", re.I)


# --- CDN files from the server -----------------------------------------------------------------------------
#
# The game's CDN (pvz2-live.ecs.popcap.com: liveconfig, magento_schedule, lod_config, quests...) is served by
# the port from each player's own copy of the OBB's files. A file put in <data dir>/cdn/ under the name the
# game asks for, lowercase and with its version suffix (liveconfig.json.6.6, lootmodifierschedule.json.4.5),
# replaces that copy for every player: the port reads /cdn/index.txt at start-up and downloads what is listed
# (RTON or JSON text, both are read by the game). Removing the file gives the OBB's back. joust_schedule is
# the Battlez calendar above, never a file. Subfolders (e.g. cdn/originales/) are not served.

CDN_DIR = os.path.join(DATA_DIR, "cdn")
CDN_NAME_RE = re.compile(r"^[a-z0-9_][a-z0-9_.-]{0,127}$")
CDN_MAX_BYTES = 32 * 1024 * 1024
CDN_HASHES = {}  # name -> (mtime_ns, size, sha1)


def cdn_index():
    """{name: (size, sha1 hex)} of the files the server serves in place of the OBB's."""
    out = {}
    try:
        names = os.listdir(CDN_DIR)
    except OSError:
        return out
    for name in sorted(names):
        path = os.path.join(CDN_DIR, name)
        if name != name.lower() or not CDN_NAME_RE.match(name) or name.startswith("joust_schedule.json"):
            continue
        try:
            st = os.stat(path)
        except OSError:
            continue
        if not os.path.isfile(path) or st.st_size <= 0 or st.st_size > CDN_MAX_BYTES:
            continue
        cached = CDN_HASHES.get(name)
        if not cached or cached[0] != st.st_mtime_ns or cached[1] != st.st_size:
            try:
                with open(path, "rb") as f:
                    cached = (st.st_mtime_ns, st.st_size, hashlib.sha1(f.read()).hexdigest())
            except OSError:
                continue
            CDN_HASHES[name] = cached
        out[name] = (cached[1], cached[2])
    return out


# --- Seasonal events (Piñata Party / Lawn of Doom) -------------------------------------------------------
#
# The daily event of both versions is lod_config's "Schedules": one entry per day (StartDate, Holiday, level,
# banner, piñata loot, UID). The OBB's end in 2016 (4.5.2) / 2018 (6.6.1). The owner's events live in
# <data dir>/_events.json; for each version that has any, the server writes cdn/lod_config.json.<ver> =
# the original (cdn/originales/lod_config.json.<ver>.txt) + one entry per event day, copied from the most
# recent run of that holiday in the original and re-dated. Every day gets a UID never used before: the game
# remembers finished days by UID, and a reused one shows as already played.
#
# Art: holidays whose banner/piñata images were downloadable content in 2016-18 are missing from the OBB
# (EVENT_ART = images present / referenced, measured on the OBBs). Those days run as the "default" holiday
# (generic banner and piñatas, same levels) unless the owner asks otherwise.

EVENTS_FILE = os.path.join(DATA_DIR, "_events.json")
EVENTS_LOCK = threading.Lock()
EVENT_VERSIONS = ("6.6", "4.5")
EVENT_UID_FIRST = 5100
EVENT_MAX_DAYS = 120
EVENT_ART = {"6.6":{"default":[8,8],"birthday":[9,9],"xmas":[21,21],"easter":[10,10],"stpatrick":[7,7],"halloween":[2,11],"foodfight":[5,5],"valentines":[12,12],"progressive":[3,11],"unvault1":[2,6],"summernights":[14,15],"progressive2":[3,11],"thingsandstuff":[3,17],"timetwist1":[2,6],"beghouledbeyond":[7,7],"classic":[9,14],"bigbrainz":[9,9],"scoretest1":[8,8],"egypt_bg":[1,1],"cowboy_bg":[1,1],"future_bg":[1,1],"dark_bg":[1,1],"beach_bg":[1,1],"iceage_bg":[1,1],"lostcity_bg":[1,1],"eighties_bg":[1,1],"dino_bg":[1,1]},"4.5":{"default":[8,8],"birthday":[0,9],"xmas":[0,19],"easter":[2,10],"futuretea":[2,4],"darktease":[2,4],"extreme":[0,0],"anniv":[0,0],"chicken":[2,3],"imp":[2,3],"beachtea":[2,4],"beachnow":[2,4],"beachte2":[2,4],"beachnw2":[2,4],"icetea1":[2,4],"icenow1":[2,4],"stpatrick":[6,6],"halloween":[2,9],"foodfight":[0,4],"football":[2,3],"valentines":[1,11],"icetea2":[2,5],"icenow2":[2,5],"progressive":[3,11],"losttea1":[2,5],"lostnow1":[2,4],"losttea2":[2,5],"lostnow2":[2,4],"unvault1":[3,6],"summernights":[2,14],"80s_tea1":[2,4],"80s_now1":[2,4],"80s_tea2":[2,4],"80s_now2":[2,4],"progressive2":[3,11],"dinotea1":[2,5],"dinonow1":[2,4],"dinotea2":[2,5],"dinonow2":[2,4],"moderntea1":[5,5],"modernnow1":[3,3],"modernnow2":[3,3],"thingsandstuff":[3,11],"egypt_bg":[1,1],"cowboy_bg":[1,1],"future_bg":[1,1],"dark_bg":[1,1],"beach_bg":[1,1],"iceage_bg":[1,1],"lostcity_bg":[1,1],"eighties_bg":[1,1],"dino_bg":[1,1]}}
EVENT_NAMES = {"xmas": "Navidad (Feastivus)", "halloween": "Halloween", "easter": "Pascua (Springening)",
               "valentines": "San Valentín", "stpatrick": "San Patricio", "birthday": "Cumpleaños",
               "summernights": "Noches de verano", "foodfight": "Food Fight (Acción de Gracias)",
               "default": "Genérico", "none": "Sin fiesta", "bigbrainz": "Big Brainz", "classic": "Clásico",
               "beghouledbeyond": "Beghouled Beyond", "thingsandstuff": "Héroes", "timetwist1": "Time Twister",
               "progressive": "Progresivo", "progressive2": "Progresivo 2", "unvault1": "Unvault"}
_EVENT_ORIGINALS = {}


def event_original(ver):
    """The original lod_config of a version (parsed), or None."""
    path = os.path.join(CDN_DIR, "originales", "lod_config.json.%s.txt" % ver)
    try:
        st = os.stat(path)
    except OSError:
        return None
    cached = _EVENT_ORIGINALS.get(ver)
    if not cached or cached[0] != st.st_mtime_ns:
        with open(path, "r", encoding="utf-8") as f:
            cached = (st.st_mtime_ns, json.load(f))
        _EVENT_ORIGINALS[ver] = cached
    return cached[1]


def event_template(orig, holiday):
    """The schedule days to copy for `holiday`: its most recent run of consecutive days in the original
    (any run of plain days for a holiday that never had one)."""
    s = orig["objects"][0]["objdata"]["Schedules"]
    days = [x for x in s if x.get("Holiday") == holiday] or [x for x in s if x.get("Holiday") == "none"]
    days.sort(key=lambda x: x["StartDate"])
    runs, cur = [], []
    for x in days:
        if cur and x["StartDate"] - cur[-1]["StartDate"] > 86400:
            runs.append(cur)
            cur = []
        cur.append(x)
    if cur:
        runs.append(cur)
    return max(runs[-3:], key=len) if runs else []


# Holidays whose prize animations are in a version's OBB although the rest of their art is not: there a
# generic day still gets the holiday's own prizes (4.5.2 has every Feastivus gift box, LOTD_PRESENTS_*).
# Measured on the OBBs, like EVENT_ART.
EVENT_PRIZES_ONLY = {"4.5": {"xmas"}}
PRIZE_KEYS = ("PinataPopAnims", "BigPinataAnimation", "BigPinataScaleWithCenterOverride", "BigPinataOffset",
              "MegaPinataHitCount", "PinataSounds", "ConfettiEffect")


def holiday_prizes_only(holidays, holiday):
    """A "<holiday>_prizes" holiday: "default" (its banner, no zombie or lawn swaps) with the prize boxes,
    their sounds and hit count of <holiday>. None if either is missing."""
    by = {h.get("Name"): h for h in holidays}
    if "default" not in by or holiday not in by:
        return None
    h = json.loads(json.dumps(by["default"]))
    h["Name"] = holiday + "_prizes"
    for k in PRIZE_KEYS:
        if k in by[holiday]:
            h[k] = by[holiday][k]
    h["UseHolidayAssetSwaps"] = False
    return h


def event_art_ok(ver, holiday):
    have, total = EVENT_ART.get(ver, {}).get(holiday, [0, 1])
    return total == 0 or have == total


def events_load():
    try:
        with open(EVENTS_FILE, "r", encoding="utf-8") as f:
            data = json.load(f)
    except Exception:
        data = {}
    data.setdefault("nextUid", EVENT_UID_FIRST)
    data.setdefault("events", [])
    data.setdefault("generated", [])
    return data


def events_save(data):
    tmp = EVENTS_FILE + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, indent=1)
    os.replace(tmp, EVENTS_FILE)


def event_check(ev, data, errors):
    """Normalises one event posted by the panel (start as a UTC day, days, versions, holiday)."""
    out = {"id": str(ev.get("id") or "ev%d" % int(time.time() * 1000)), "note": str(ev.get("note", ""))[:200]}
    try:
        out["start"] = joust_parse_time(ev.get("start"), "start") // 86400 * 86400
    except ValueError as ex:
        errors.append(str(ex))
        return None
    days = ev.get("days")
    if not isinstance(days, int) or isinstance(days, bool) or not 1 <= days <= EVENT_MAX_DAYS:
        errors.append("days must be 1..%d" % EVENT_MAX_DAYS)
        return None
    out["days"] = days
    versions = [v for v in ev.get("versions") or [] if v in EVENT_VERSIONS]
    if not versions:
        errors.append("choose at least one version (6.6 / 4.5)")
        return None
    out["versions"] = versions
    holiday = str(ev.get("holiday", ""))
    for v in versions:
        orig = event_original(v)
        if orig is None:
            errors.append("no original lod_config for %s in cdn/originales" % v)
            return None
        names = [h["Name"] for h in orig["objects"][0]["objdata"]["HolidayEvents"]] + ["none"]
        if holiday not in names:
            errors.append("holiday %r does not exist in %s" % (holiday, v))
            return None
    out["holiday"] = holiday
    out["forceArt"] = bool(ev.get("forceArt"))
    # The map banner of every day of the event (each holiday's banners show one of its plants); "" = the
    # original rotation.
    banner = str(ev.get("banner") or "")
    if banner:
        for v in versions:
            names = [b.get("Name") for h in event_original(v)["objects"][0]["objdata"]["HolidayEvents"]
                     if h["Name"] == holiday for b in h.get("Banners", [])]
            if banner not in names:
                errors.append("banner %r does not exist for %s in %s" % (banner, holiday, v))
                return None
    out["banner"] = banner
    return out


def events_build(data):
    """Writes cdn/lod_config.json.<ver> for every version with events (and removes the ones it wrote
    before for versions left without any). Returns a list of problems (overlapping days)."""
    problems = []
    os.makedirs(CDN_DIR, exist_ok=True)
    generated = []
    for ver in EVENT_VERSIONS:
        evs = sorted((e for e in data["events"] if ver in e["versions"]), key=lambda e: e["start"])
        name = "lod_config.json.%s" % ver
        if not evs:
            if name in data["generated"] and os.path.isfile(os.path.join(CDN_DIR, name)):
                os.remove(os.path.join(CDN_DIR, name))
            continue
        orig = event_original(ver)
        if orig is None:
            problems.append("%s: no original in cdn/originales" % ver)
            continue
        d = json.loads(json.dumps(orig))
        sched = d["objects"][0]["objdata"]["Schedules"]
        holidays = d["objects"][0]["objdata"]["HolidayEvents"]
        taken = {}
        for e in evs:
            tpl = event_template(orig, e["holiday"])
            if not tpl:
                problems.append("%s: no days to copy for %s" % (ver, e["holiday"]))
                continue
            generic = not e.get("forceArt") and not event_art_ok(ver, e["holiday"])
            base_uid = e["uids"][ver]
            for k in range(e["days"]):
                day = e["start"] + k * 86400
                if day in taken:
                    problems.append("%s: %s overlaps %s on %s" % (ver, e["id"], taken[day], joust_utc(day)[:10]))
                    continue
                taken[day] = e["id"]
                t = json.loads(json.dumps(tpl[k % len(tpl)]))
                t["StartDate"] = day
                t["UID"] = base_uid + k
                t["NumberOfDaysAvailable"] = 1
                t["Holiday"] = e["holiday"]
                if e.get("banner") and not generic:
                    t["HolidayBannerName"] = e["banner"]
                if generic:
                    t["Holiday"] = "default"
                    if e["holiday"] in EVENT_PRIZES_ONLY.get(ver, ()):
                        prizes = holiday_prizes_only(holidays, e["holiday"])
                        if prizes is not None:
                            if not any(h.get("Name") == prizes["Name"] for h in holidays):
                                holidays.append(prizes)
                            t["Holiday"] = prizes["Name"]
                    t.pop("HolidayBannerName", None)
                    t["LootCommonPinata"], t["LootValuablePinata"] = "Common", "Valuable"
                sched.append(t)
        tmp = os.path.join(CDN_DIR, name + ".tmp")
        with open(tmp, "w", encoding="utf-8", newline="\n") as f:
            json.dump(d, f, ensure_ascii=False, indent=1)
        os.replace(tmp, os.path.join(CDN_DIR, name))
        generated.append(name)
    data["generated"] = generated
    return problems


def events_change(body):
    """(status, payload) for the panel: {"action": "add"|"update"|"delete", "event": {...}}."""
    with EVENTS_LOCK:
        data = events_load()
        action = body.get("action")
        errors = []
        if action == "delete":
            eid = str((body.get("event") or {}).get("id", ""))
            before = len(data["events"])
            data["events"] = [e for e in data["events"] if e["id"] != eid]
            if len(data["events"]) == before:
                return 404, {"ok": False, "errors": ["no event %r" % eid]}
        elif action in ("add", "update"):
            ev = event_check(body.get("event") or {}, data, errors)
            if ev is None:
                return 400, {"ok": False, "errors": errors}
            old = next((e for e in data["events"] if e["id"] == ev["id"]), None)
            if action == "update" and old is None:
                return 404, {"ok": False, "errors": ["no event %r" % ev["id"]]}
            if action == "add" and old is not None:
                return 400, {"ok": False, "errors": ["event %r exists" % ev["id"]]}
            # Days keep their UIDs while start and length stay; anything else gets new ones.
            uids = {}
            for v in ev["versions"]:
                if old and v in old.get("uids", {}) and old["start"] == ev["start"] and old["days"] >= ev["days"]:
                    uids[v] = old["uids"][v]
                else:
                    uids[v] = data["nextUid"]
                    data["nextUid"] += ev["days"]
            ev["uids"] = uids
            data["events"] = [e for e in data["events"] if e["id"] != ev["id"]] + [ev]
        else:
            return 400, {"ok": False, "errors": ["unknown action"]}
        # Refuse overlaps before writing anything.
        for ver in EVENT_VERSIONS:
            seen = {}
            for e in data["events"]:
                if ver not in e["versions"]:
                    continue
                for k in range(e["days"]):
                    day = e["start"] + k * 86400
                    if day in seen and seen[day] != e["id"]:
                        return 400, {"ok": False, "errors": ["%s: two events on %s" % (ver, joust_utc(day)[:10])]}
                    seen[day] = e["id"]
        problems = events_build(data)
        events_save(data)
        return 200, {"ok": True, "problems": problems} | events_view(data)


def events_view(data=None):
    data = data or events_load()
    holidays = {}
    for ver in EVENT_VERSIONS:
        orig = event_original(ver)
        if orig is None:
            continue
        rows = []
        for h in orig["objects"][0]["objdata"]["HolidayEvents"]:
            have, total = EVENT_ART.get(ver, {}).get(h["Name"], [0, 0])
            rows.append({"name": h["Name"], "label": EVENT_NAMES.get(h["Name"], h["Name"]), "art": [have, total],
                         "artOk": event_art_ok(ver, h["Name"]), "templateDays": len(event_template(orig, h["Name"])),
                         "banners": [b.get("Name") for b in h.get("Banners", []) if b.get("Name")
                                     and "UNUSED" not in b["Name"] and "NOT_USED" not in b["Name"]]})
        holidays[ver] = rows
    events = []
    now = joust_now()
    for e in sorted(data["events"], key=lambda e: e["start"]):
        end = e["start"] + e["days"] * 86400
        events.append(e | {"startUtc": joust_utc(e["start"])[:10], "endUtc": joust_utc(end - 86400)[:10],
                           "state": "ended" if end <= now else ("running" if e["start"] <= now else "upcoming")})
    return {"events": events, "holidays": holidays, "generated": data["generated"]}


# --- News ("Noticias y actualizaciones", 6.6.1 settings screen) -----------------------------------------
#
# The screen shows the object aliased SettingsNewsData from the CDN file News.json (store "news"):
# NewsData {NewsDataEntries: [NewsEntry {Date (time_t), HeaderIcon (image id), HeaderScale (float),
# DownloadableBanner (string), LocalizedData: {<language>: {Text}}}]} -- class descriptors in libPVZ2.so
# (an object aliased "NewsData" is loaded but never shown). Items = the panel's own ones (`_news.json`) plus,
# when enabled, the release notes of the latest GitHub releases (English and Spanish sections of each body),
# refreshed every hour by a background thread.

NEWS_FILE = "news.json.6.6"
NEWS_CONFIG = os.path.join(DATA_DIR, "_news.json")
NEWS_RELEASES_CACHE = os.path.join(DATA_DIR, "_news_releases.json")
NEWS_REPO = os.environ.get("PVZ2_RELEASES_REPO", "Onyxdum/PvZ2NativeWDRPC")
NEWS_LANG_ES = ("es", "ES", "es-ES", "es_ES")
NEWS_LANG_EN = ("en", "EN", "en-US", "en_US", "fr", "de", "it", "pt", "ru", "zh", "ja", "ko")
NEWS_TEXT_MAX = 1500
NEWS_LOCK = threading.Lock()


def news_config():
    try:
        with open(NEWS_CONFIG, "r", encoding="utf-8") as f:
            cfg = json.load(f)
    except Exception:
        cfg = None
    if cfg is None:
        # First run: the hand-written items of the earlier file become the panel's own.
        cfg = {"manual": [], "releases": {"on": False, "count": 5}}
        try:
            with open(os.path.join(CDN_DIR, NEWS_FILE), "r", encoding="utf-8") as f:
                for e in json.load(f)["objects"][0]["objdata"]["NewsDataEntries"]:
                    loc = e.get("LocalizedData") or {}
                    cfg["manual"].append({"date": int(e.get("Date", 0)), "icon": e.get("HeaderIcon", ""),
                                          "banner": e.get("DownloadableBanner", ""),
                                          "es": (loc.get("es") or {}).get("Text", ""),
                                          "en": (loc.get("en") or {}).get("Text", "")})
        except Exception:
            pass
    cfg.setdefault("manual", [])
    cfg.setdefault("releases", {"on": False, "count": 5})
    return cfg


def news_plain(md):
    """A release section in Markdown as plain text for the game's text box."""
    out = []
    for line in md.replace("\r", "").split("\n"):
        line = re.sub(r"\*\*(.+?)\*\*", r"\1", line)
        line = re.sub(r"[*_`]", "", line)
        line = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", line)
        line = re.sub(r"^\s*#+\s*", "", line)
        line = re.sub(r"^\s*[-+]\s+", "- ", line)
        out.append(line.rstrip())
    text = re.sub(r"\n{3,}", "\n\n", "\n".join(out)).strip()
    return text if len(text) <= NEWS_TEXT_MAX else text[:NEWS_TEXT_MAX - 3].rstrip() + "..."


def news_release_sections(body):
    """(english, spanish) parts of a release body: '### What's New ...' and '### Novedades ...' up to '---'."""
    def part(pattern):
        m = re.search(pattern + r"[^\n]*\n(.*?)(?:\n---|\Z)", body or "", re.S | re.I | re.M)
        return m.group(1).strip() if m else ""
    en, es = part(r"^#+\s*What's New"), part(r"^#+\s*Novedades")
    if not en and not es:
        en = (body or "").split("\n---", 1)[0]
    return en, es


def news_fetch_releases():
    """The repository's releases from GitHub (public API, cached on disk for when GitHub is unreachable)."""
    req = urllib.request.Request("https://api.github.com/repos/%s/releases?per_page=20" % NEWS_REPO,
                                 headers={"Accept": "application/vnd.github+json", "User-Agent": "pvz2-cloud-server"})
    with urllib.request.urlopen(req, timeout=15) as r:
        data = json.loads(r.read().decode("utf-8"))
    rel = [{"tag": x.get("tag_name", ""), "name": x.get("name", ""), "date": x.get("published_at", ""),
            "body": x.get("body") or ""} for x in data if not x.get("draft") and not x.get("prerelease")]
    with open(NEWS_RELEASES_CACHE + ".tmp", "w", encoding="utf-8") as f:
        json.dump({"fetched": joust_now(), "releases": rel}, f, ensure_ascii=False)
    os.replace(NEWS_RELEASES_CACHE + ".tmp", NEWS_RELEASES_CACHE)
    return rel


def news_cached_releases():
    try:
        with open(NEWS_RELEASES_CACHE, "r", encoding="utf-8") as f:
            c = json.load(f)
        return c.get("releases", []), int(c.get("fetched", 0))
    except Exception:
        return [], 0


def news_entry(date, es, en, icon="", banner=""):
    loc = {k: {"Text": es or en} for k in NEWS_LANG_ES} | {k: {"Text": en or es} for k in NEWS_LANG_EN}
    return {"Date": int(date), "HeaderIcon": icon or "IMAGE_UI_MAINMENU_MM_NEWSICON", "HeaderScale": 1.0,
            "DownloadableBanner": banner or "", "LocalizedData": loc}


def news_build(cfg=None):
    """Writes cdn/news.json.6.6 from the panel's items and the latest releases (newest first)."""
    cfg = cfg or news_config()
    items = [news_entry(e["date"], e.get("es", ""), e.get("en", ""), e.get("icon", ""), e.get("banner", ""))
             for e in cfg["manual"]]
    r = cfg["releases"]
    if r.get("on"):
        releases, _ = news_cached_releases()
        for x in releases[:max(1, min(20, int(r.get("count", 5))))]:
            en, es = news_release_sections(x["body"])
            title = x["name"] or x["tag"]
            try:
                date = joust_parse_time(x["date"], "release date")
            except ValueError:
                date = joust_now()
            items.append(news_entry(date, news_plain("%s\n\n%s" % (title, es or en)), news_plain("%s\n\n%s" % (title, en or es))))
    items.sort(key=lambda e: -e["Date"])
    path = os.path.join(CDN_DIR, NEWS_FILE)
    os.makedirs(CDN_DIR, exist_ok=True)
    if not items:
        if os.path.isfile(path):
            os.remove(path)
        return
    d = {"version": 1, "objects": [{"aliases": ["SettingsNewsData"], "objclass": "NewsData",
                                    "objdata": {"NewsDataEntries": items}}]}
    with open(path + ".tmp", "w", encoding="utf-8", newline="\n") as f:
        json.dump(d, f, ensure_ascii=False, indent=1)
    os.replace(path + ".tmp", path)


def news_releases_loop():
    """Background: refreshes the releases every hour and rebuilds the news when they changed."""
    while True:
        try:
            with NEWS_LOCK:
                cfg = news_config()
                if cfg["releases"].get("on"):
                    before, _ = news_cached_releases()
                    if news_fetch_releases() != before:
                        news_build(cfg)
        except Exception as ex:
            print("[news] releases refresh failed: %s" % ex)
        time.sleep(3600)


def news_view():
    cfg = news_config()
    releases, fetched = news_cached_releases()
    return {"news": [{"date": joust_utc(int(e["date"]))[:10], "icon": e.get("icon", ""), "banner": e.get("banner", ""),
                      "es": e.get("es", ""), "en": e.get("en", "")} for e in cfg["manual"]],
            "releases": cfg["releases"] | {"fetched": joust_utc(fetched) if fetched else "",
                                           "latest": [x["name"] or x["tag"] for x in releases[:5]]}}


def news_save(body):
    with NEWS_LOCK:
        cfg = news_config()
        if "news" in body:
            entries = body.get("news")
            if not isinstance(entries, list) or len(entries) > 50:
                return 400, {"ok": False, "errors": ["news must be a list (at most 50)"]}
            manual = []
            for i, e in enumerate(entries):
                try:
                    date = joust_parse_time(e.get("date") or joust_now(), "news[%d].date" % i)
                except ValueError as ex:
                    return 400, {"ok": False, "errors": [str(ex)]}
                es, en = str(e.get("es", ""))[:2000], str(e.get("en", ""))[:2000]
                if not es and not en:
                    return 400, {"ok": False, "errors": ["news[%d] has no text" % i]}
                manual.append({"date": date, "icon": str(e.get("icon") or ""), "banner": str(e.get("banner", "")),
                               "es": es, "en": en})
            cfg["manual"] = manual
        if "releases" in body:
            r = body.get("releases") or {}
            cfg["releases"] = {"on": bool(r.get("on")), "count": max(1, min(20, int(r.get("count", 5) or 5)))}
            if cfg["releases"]["on"] and (r.get("refresh") or not news_cached_releases()[0]):
                try:
                    news_fetch_releases()
                except Exception as ex:
                    return 502, {"ok": False, "errors": ["GitHub could not be read: %s" % ex]}
        with open(NEWS_CONFIG + ".tmp", "w", encoding="utf-8") as f:
            json.dump(cfg, f, ensure_ascii=False, indent=1)
        os.replace(NEWS_CONFIG + ".tmp", NEWS_CONFIG)
        news_build(cfg)
    return 200, {"ok": True} | news_view()


CDN_IMG_DIR = os.path.join(CDN_DIR, "img")
CDN_IMG_TYPES = {bytes.fromhex("89504e47"): ("png", "image/png"), bytes.fromhex("ffd8ff"): ("jpg", "image/jpeg")}
CDN_IMG_MAX = 4 * 1024 * 1024


def cdn_image_type(raw):
    for magic, t in CDN_IMG_TYPES.items():
        if raw.startswith(magic):
            return t
    return None


def cdn_images():
    try:
        names = sorted(n for n in os.listdir(CDN_IMG_DIR) if CDN_NAME_RE.match(n))
    except OSError:
        names = []
    return [{"name": n, "url": PUBLIC_BASE_URL + "/cdn/img/" + n} for n in names]


MENU_BANNER_FILE = os.path.join(DATA_DIR, "_menu_banner.json")
MENU_BANNER_MAX_PICTURES = 10
MENU_BANNER_TEXT_ROOM = {"es": 159, "en": 115}  # title + subtitle, UTF-16 units (smallest of the languages)


def menu_banner_load():
    try:
        with open(MENU_BANNER_FILE, "r", encoding="utf-8") as f:
            cfg = json.load(f)
    except Exception:
        cfg = {}
    cfg.setdefault("images", [])
    cfg.setdefault("interval", 8)
    cfg.setdefault("texts", {"on": False})
    if not cfg["images"] and os.path.isfile(os.path.join(CDN_DIR, "menu_banner.img")) and "_migrated" not in cfg:
        cfg["images"] = ["menu_banner.img"]  # the single banner of the first version of the panel
    cfg["_migrated"] = True
    return cfg


def menu_banner_save(cfg):
    """Stores the config and writes cdn/menu_banner.txt, the description the port reads."""
    cfg["images"] = [n for n in cfg["images"] if os.path.isfile(os.path.join(CDN_DIR, n))]
    cfg["en"] = {k: v for k, v in (cfg.get("en") or {}).items() if k in cfg["images"]}
    with open(MENU_BANNER_FILE + ".tmp", "w", encoding="utf-8") as f:
        json.dump(cfg, f, ensure_ascii=False, indent=1)
    os.replace(MENU_BANNER_FILE + ".tmp", MENU_BANNER_FILE)
    desc = os.path.join(CDN_DIR, "menu_banner.txt")
    if not cfg["images"]:
        if os.path.isfile(desc):
            os.remove(desc)
        return
    lines = ["interval=%d" % int(cfg["interval"])] + ["image=" + n for n in cfg["images"]]
    t = cfg["texts"]
    if t.get("on") and cfg.get("offlineText"):  # retired: the carousel pictures carry their own text
        for k in ("title", "subtitle"):
            for lang in ("es", "en"):
                lines.append("%s.%s=%s" % (k, lang, str(t.get("%s_%s" % (k, lang), "")).replace("\n", " ").replace("\r", " ")))
    os.makedirs(CDN_DIR, exist_ok=True)
    with open(desc + ".tmp", "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    os.replace(desc + ".tmp", desc)


DRAPER_ACTIONS = ("", "deeplink:joust", "deeplink:quests", "deeplink:egypt", "deeplink:pirate", "deeplink:cowboy",
                  "deeplink:future", "deeplink:dark", "deeplink:beach", "deeplink:iceage", "deeplink:lostcity",
                  "deeplink:eighties", "deeplink:dino", "deeplink:modern")


def draper_carousel(request_path, body):
    """EA's Draper "persistent-ads" answer for the main menu carousel (menu_carousel): one ad per banner
    picture of the panel. Fields as libPVZ2.so reads them (MarketingComponent::GetAds): ads[].provider,
    ads[].payload.{id, asset, action, app_store_view_item_id, view_track, click_track}."""
    cfg = menu_banner_load()
    actions = cfg.get("actions") or {}
    english = cfg.get("en") or {}
    parts = request_path.strip("/").split("/")
    lang = parts[-2].lower() if len(parts) >= 2 else "es"  # .../android/<lang>/menu_carousel
    ads = []
    for name in cfg["images"]:
        if not os.path.isfile(os.path.join(CDN_DIR, name)):
            continue
        shown = name
        if not lang.startswith("es") and english.get(name) and os.path.isfile(os.path.join(CDN_DIR, english[name])):
            shown = english[name]  # the picture's text is drawn in it: the English one for every other language
        ads.append({"provider": "draper", "payload": {
            "id": shown, "asset": PUBLIC_BASE_URL + "/cdn/" + shown, "action": actions.get(name, ""),
            "app_store_view_item_id": "", "view_track": "", "click_track": ""}})
    return {"ads": ads}


def menu_banner_view(index=None):
    index = cdn_index() if index is None else index
    cfg = menu_banner_load()
    return {"images": [{"name": n, "url": "/cdn/%s?%s" % (n, index.get(n, (0, ""))[1][:8]),
                        "action": (cfg.get("actions") or {}).get(n, ""),
                        "en": bool((cfg.get("en") or {}).get(n)),
                        "src": os.path.isfile(os.path.join(CDN_DIR, "_src", n)),
                        "srcComposed": os.path.isfile(os.path.join(CDN_DIR, "_src", n + ".composed"))} for n in cfg["images"]],
            "actions": list(DRAPER_ACTIONS),
            "interval": cfg["interval"], "texts": cfg["texts"], "room": MENU_BANNER_TEXT_ROOM}


# The sponsors shown in the game's credits: one name per line in cdn/sponsors.txt, written from the panel. Players
# download it only when its hash in /cdn/index.txt changes.

SPONSORS_FILE = "sponsors.txt"
SPONSORS_MAX = 200
SPONSOR_NAME_MAX = 40


def sponsors_load():
    try:
        with open(os.path.join(CDN_DIR, SPONSORS_FILE), "r", encoding="utf-8") as f:
            return [n for n in (line.strip() for line in f) if n]
    except OSError:
        return []


def sponsors_save(names):
    """Stores the list; returns the problems found (nothing is written if there are any)."""
    if not isinstance(names, list) or len(names) > SPONSORS_MAX:
        return ["La lista puede tener como mucho %d nombres." % SPONSORS_MAX]
    clean, errors = [], []
    for raw in names:
        name = unicodedata.normalize("NFC", " ".join(str(raw).split()))
        if not name or name in clean:
            continue
        if len(name) > SPONSOR_NAME_MAX:
            errors.append("%s: máximo %d caracteres." % (name, SPONSOR_NAME_MAX))
            continue
        # The credits' tags are {THESE} and [THESE], ^ changes the colour, and the game's font is Latin only.
        bad = sorted({c for c in name if c in "{}[]^" or not (" " <= c <= "~" or "\u00a1" <= c <= "\u00ff")})
        if bad:
            errors.append("%s: el juego no puede mostrar %s" % (name, " ".join(bad)))
            continue
        clean.append(name)
    if errors:
        return errors
    path = os.path.join(CDN_DIR, SPONSORS_FILE)
    if not clean:
        if os.path.isfile(path):
            os.remove(path)
        return []
    os.makedirs(CDN_DIR, exist_ok=True)
    with open(path + ".tmp", "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(clean) + "\n")
    os.replace(path + ".tmp", path)
    return []


def cdn_admin_list():
    index = cdn_index()
    try:
        originals = sorted(n[:-4] for n in os.listdir(os.path.join(CDN_DIR, "originales")) if n.endswith(".txt"))
    except OSError:
        originals = []
    gen = set(events_load()["generated"]) | {NEWS_FILE, SPONSORS_FILE}
    return {"files": [{"name": n, "size": s, "sha1": h, "managed": n in gen} for n, (s, h) in index.items()],
            "originals": originals, "images": cdn_images(),
            "menuBanner": menu_banner_view(index)}


def joust_week(now=None):
    """Index (0-based; tournamentId - 1) of the running tournament: the last one started. Before the first
    it is the first, after the last one ends it stays the last."""
    now = joust_now() if now is None else int(now)
    s = JOUST_SCHEDULE
    return min(max(0, bisect.bisect_right(s.starts, now) - 1), len(s.tournaments) - 1)


def joust_tournament(week):
    s = JOUST_SCHEDULE.tournaments
    return s[min(max(0, week), len(s) - 1)]


def joust_level_seed(week):
    return "Joust%d" % joust_tournament(week)["levelSet"]


def joust_schedule_view(s, everything=False, now=None):
    """The table for the admin: as stored, and expanded (around the running tournament unless `everything`)."""
    now = joust_now() if now is None else now
    cur = min(max(0, bisect.bisect_right(s.starts, now) - 1), len(s.tournaments) - 1)
    lo, hi = (0, len(s.tournaments)) if everything else (max(0, cur - 3), min(len(s.tournaments), cur + 21))
    rows = []
    for i in range(lo, hi):
        t = s.tournaments[i]
        state = "ended" if t["end"] <= now else ("running" if t["start"] <= now else "upcoming")
        rows.append({"id": i + 1, "state": state, "start": joust_utc(t["start"]), "end": joust_utc(t["end"]),
                     "days": round((t["end"] - t["start"]) / 86400, 2), "levelSet": t["levelSet"],
                     "leaderboard": t["leaderboard"], "crownSet": t["crownSet"],
                     "tournamentRewardKeys": t["tournamentRewardKeys"],
                     "progressiveRewardKeys": t["progressiveRewardKeys"], "note": t["note"], "plant": t.get("plant", "")})
    last = s.tournaments[-1]
    return {"isDefault": s.is_default, "now": joust_utc(now), "current": cur + 1, "count": len(s.tournaments),
            "plants": JOUST_PLANTS,
            "lastEnds": joust_utc(last["end"]), "table": s.table, "tournaments": rows}


def joust_schedule_replace(table, dry_run=False):
    """(status, payload): validates `table` and, unless `dry_run`, makes it the calendar. Call under JOUST_LOCK."""
    global JOUST_SCHEDULE
    now = joust_now()
    use_default = isinstance(table, dict) and table.get("useDefault") is True and len(table) == 1
    if use_default:
        table = JOUST_SCHEDULE_DEFAULT
    elif isinstance(table, dict) and isinstance(table.get("setPlant"), dict) and len(table) == 1:
        # One tournament's plant (the panel's "Editar" button): the whole calendar as it is, with that one
        # tournament's plant changed. Ended tournaments stay refused by the frozen check below.
        want = table["setPlant"]
        try:
            idx = int(want.get("id")) - 1
        except (TypeError, ValueError):
            return 400, {"ok": False, "errors": ["setPlant needs the tournament id"]}
        if not 0 <= idx < len(JOUST_SCHEDULE.tournaments):
            return 400, {"ok": False, "errors": ["no tournament %s" % want.get("id")]}
        entries = []
        for i, t in enumerate(JOUST_SCHEDULE.tournaments):
            e = {"start": joust_utc(t["start"]), "end": joust_utc(t["end"]), "levelSet": t["levelSet"],
                 "leaderboard": t["leaderboard"], "crownSet": t["crownSet"],
                 "tournamentRewardKeys": list(t["tournamentRewardKeys"]),
                 "progressiveRewardKeys": list(t["progressiveRewardKeys"]), "note": t["note"],
                 "plant": t.get("plant", "")}
            if i == idx:
                e["plant"] = str(want.get("plant") or "")
            entries.append(e)
        table = {"tournaments": entries}
    elif isinstance(table, dict) and table.get("keepStarted") is True:
        # Shorthand: the tournaments that have started (the running one included, its end moved to
        # `currentEnd` if given) stay as they are, and the posted ones follow them.
        started = []
        # Only the running tournament's plant (no new tournaments, no repeat, no new end): the rest of the
        # calendar stays as it is instead of being cut after the running tournament.
        keep_all = not any(k in table for k in ("tournaments", "repeat", "currentEnd"))
        for t in JOUST_SCHEDULE.tournaments:
            if t["start"] > now and not keep_all:
                break
            started.append({"start": joust_utc(t["start"]), "end": joust_utc(t["end"]), "levelSet": t["levelSet"],
                            "leaderboard": t["leaderboard"], "crownSet": t["crownSet"],
                            "tournamentRewardKeys": list(t["tournamentRewardKeys"]),
                            "progressiveRewardKeys": list(t["progressiveRewardKeys"]), "note": t["note"],
                            "plant": t.get("plant", "")})
        rest = {k: v for k, v in table.items() if k not in ("keepStarted", "currentEnd", "currentPlant")}
        if "currentEnd" in table and started:
            started[-1]["end"] = table["currentEnd"]
        if "currentPlant" in table and started:
            running = max((i for i, t in enumerate(JOUST_SCHEDULE.tournaments) if t["start"] <= now), default=0)
            started[min(running, len(started) - 1)]["plant"] = table["currentPlant"] or ""
        new_table = {"tournaments": started + list(rest.get("tournaments") or [])}
        if "repeat" in rest:
            new_table["repeat"] = rest["repeat"]
        for k in rest:
            if k not in ("tournaments", "repeat"):
                new_table[k] = rest[k]  # reported as unknown by the validation
        table = new_table
    tournaments, errors = joust_schedule_expand(table)
    warnings = []
    if not errors:
        frozen, warnings = joust_schedule_frozen_errors(JOUST_SCHEDULE.tournaments, tournaments, now)
        errors += frozen
    if not errors and tournaments[-1]["end"] < now + 30 * 86400:
        warnings.append("the last tournament ends %s: after that Battlez stays on it with 0 time left"
                        % joust_utc(tournaments[-1]["end"]))
    if errors:
        return 400, {"ok": False, "errors": errors[:50], "warnings": warnings}
    new = JoustSchedule(table, tournaments, use_default)
    if dry_run:
        return 200, {"ok": True, "saved": False, "warnings": warnings} | joust_schedule_view(new, now=now)
    # Players of tournaments that end with this change are closed under the calendar they played in.
    joust_close_finished_weeks()
    if os.path.isfile(JOUST_SCHEDULE_FILE):
        shutil.copyfile(JOUST_SCHEDULE_FILE, JOUST_SCHEDULE_FILE + ".bak-%s"
                        % time.strftime("%Y%m%d-%H%M%S", time.gmtime()))
    if use_default:
        if os.path.isfile(JOUST_SCHEDULE_FILE):
            os.remove(JOUST_SCHEDULE_FILE)
    else:
        tmp = JOUST_SCHEDULE_FILE + ".tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(table, f, indent=1)
        os.replace(tmp, JOUST_SCHEDULE_FILE)
    JOUST_SCHEDULE = new
    joust_close_finished_weeks()
    joust_save()
    return 200, {"ok": True, "saved": True, "warnings": warnings} | joust_schedule_view(new, now=now)


def joust_player(discord_id, name):
    """The stored player, created on first sight; crowns start over with each week's tournament."""
    players = JOUST["players"]
    p = players.get(discord_id)
    if p is None:
        if JOUST["nextNameId"] > JOUST_NAME_LAST:
            JOUST["nextNameId"] = JOUST_NAME_BASE  # more players than names: numbers are shared
        p = {"nameId": JOUST["nextNameId"], "league": 1, "crowns": 0, "crownStreak": 0,
             "rewardStreak": 0, "difficultyBand": 0, "totalWins": 0, "tournament": joust_week()}
        JOUST["nextNameId"] += 1
        players[discord_id] = p
    p.pop("icon", None)
    p["name"] = name
    p["avatar"] = discord_cached_avatar(discord_id)
    week = joust_week()
    if p.get("tournament") != week:
        p["tournament"] = week
        p["crowns"] = 0
    return p


class JoustPeople:
    """The Discord players one response shows: their names, and an icon 15..24 each with its picture."""

    def __init__(self):
        self.names, self.avatars, self.icons = {}, {}, {}

    def icon(self, q):
        if "nameId" not in q:
            return 0
        self.names[str(q["nameId"])] = q.get("name", "Player")
        key = q["nameId"]
        if key not in self.icons:
            icon = JOUST_ICON_FIRST + len(self.icons)
            if icon > JOUST_ICON_LAST:
                return 0  # more players than squares: the game's first avatar
            self.icons[key] = icon
            if q.get("avatar"):
                self.avatars[str(icon)] = q["avatar"]
        return self.icons[key]

    def fields(self):
        return {"names": self.names, "avatars": self.avatars}


def joust_state(p, people):
    return {k: p[k] for k in ("league", "crowns", "crownStreak", "rewardStreak", "difficultyBand",
                              "totalWins")} | {"name": p["nameId"], "icon": people.icon(p)}


def joust_table(league=None):
    """Players of this week's tournament (one league, or all of them), most crowns first."""
    week = joust_week()
    rows = [(did, p) for did, p in JOUST["players"].items()
            if p.get("tournament") == week and (league is None or p.get("league") == league)]
    rows.sort(key=lambda r: (-r[1].get("crowns", 0), r[1].get("nameId", 0)))
    return rows


def joust_dashboard(discord_id, p, people):
    week = joust_week()
    state = joust_state(p, people)  # the player takes the first square
    board, position = [], 0
    for i, (did, q) in enumerate(joust_table(p["league"])):
        if did == discord_id:
            position = i  # the game reads it as a 0-based row index
        board.append({"name": q["nameId"], "icon": people.icon(q), "crowns": q.get("crowns", 0)})
    end_left = joust_tournament(week)["end"] - joust_now()  # the game wants SECONDS LEFT
    return {"tournament": {"tournamentId": week + 1, "endTime": max(0, end_left)},
            "position": position, "state": state, "leaderboard": board,
            "forcedPlant": joust_tournament(week).get("plant", "")}


def joust_live_matchmake(discord_id, name, league, seed):
    """Try to pair `discord_id` with another live player searching on `seed` (wait up to JOUST_LIVE_WAIT_SECS).
    Returns (room_id, side, opponent_did) on match, or (None, None, None) on timeout."""
    now = time.time()
    entry = None
    with JOUST_LIVE_LOCK:
        # Cancel any previous waiter for this same account (prevents thread-exhaustion DoS) and prune stale ones.
        kept = []
        for q in JOUST_LIVE_QUEUE:
            if q["did"] == discord_id or (now - q["ts"] >= JOUST_LIVE_WAIT_SECS + 10.0):
                q["event"].set()
            else:
                kept.append(q)
        JOUST_LIVE_QUEUE[:] = kept
        for rid in [k for k, v in JOUST_LIVE_ROOMS.items() if now - v["created"] > 600.0]:
            del JOUST_LIVE_ROOMS[rid]
        if len(JOUST_LIVE_ROOMS) >= JOUST_LIVE_MAX_ROOMS:
            return None, None, None
        for d in [d for d, v in JOUST_LIVE_PARTIES.items() if now - v["ts"] > JOUST_LIVE_PARTY_SECS]:
            del JOUST_LIVE_PARTIES[d]
        party = (JOUST_LIVE_PARTIES.get(discord_id) or {}).get("partner")
        # Prefer same league, otherwise any waiting player on this week's level. A Discord party pairs only
        # its two members.
        partner_idx = None
        for i, q in enumerate(JOUST_LIVE_QUEUE):
            if party is not None or q.get("party") is not None:
                if q["did"] == party and q.get("party") == discord_id:
                    partner_idx = i
                    break
                continue
            if q["seed"] == seed and q["did"] != discord_id:
                if q["league"] == league:
                    partner_idx = i
                    break
                if partner_idx is None:
                    partner_idx = i
        if partner_idx is not None:
            partner = JOUST_LIVE_QUEUE.pop(partner_idx)
            if party is not None:
                JOUST_LIVE_PARTIES.pop(discord_id, None)
                JOUST_LIVE_PARTIES.pop(party, None)
            room_id = "live-%d-%s" % (int(now * 1000), secrets.token_hex(4))
            JOUST_LIVE_ROOMS[room_id] = {
                "levelSeed": seed,
                "created": now,
                "players": {
                    partner["did"]: {"score": 0, "score_ts": now, "ready": False, "finished": False, "last_seen": now, "name": partner["name"]},
                    discord_id: {"score": 0, "score_ts": now, "ready": False, "finished": False, "last_seen": now, "name": name},
                },
            }
            partner["room_id"] = room_id
            partner["side"] = "a"
            partner["opp_did"] = discord_id
            partner["event"].set()
            return room_id, "b", partner["did"]
        if len(JOUST_LIVE_QUEUE) >= JOUST_LIVE_MAX_QUEUE:
            return None, None, None
        entry = {
            "did": discord_id,
            "name": name,
            "league": league,
            "seed": seed,
            "ts": now,
            "event": threading.Event(),
            "room_id": None,
            "side": None,
            "opp_did": None,
            "party": party,
        }
        JOUST_LIVE_QUEUE.append(entry)
    # Wait outside any locks so other players can join and pair immediately.
    matched = entry["event"].wait(timeout=JOUST_LIVE_WAIT_SECS)
    with JOUST_LIVE_LOCK:
        if entry in JOUST_LIVE_QUEUE:
            JOUST_LIVE_QUEUE.remove(entry)
        if matched and entry["room_id"]:
            return entry["room_id"], entry["side"], entry["opp_did"]
    return None, None, None


def joust_live_party(discord_id, body):
    """POST live/party {"host": id, "code": invite code}: this player joined `host` from Discord (the join
    secret is "<host id>.<host's invite code>"). Their next live searches pair them with each other, and they
    become friends."""
    host = str(body.get("host") or "").strip()
    code = str(body.get("code") or "").strip()
    if not VALID_ID_RE.match(host) or host == discord_id or not invite_code_valid(host, code):
        return 403, {"ok": False, "error": "invalid_party"}
    now = time.time()
    with JOUST_LIVE_LOCK:
        JOUST_LIVE_PARTIES[discord_id] = {"partner": host, "ts": now}
        JOUST_LIVE_PARTIES[host] = {"partner": discord_id, "ts": now}
    with FRIENDS_LOCK:
        if host not in FRIEND_LINKS["friends"].get(discord_id, []):
            _friend_add_pair_locked(discord_id, host)
    name, _ = _inviter_profile(host)
    return 200, {"ok": True, "hostName": name}


def joust_live_party_partner(discord_id):
    with JOUST_LIVE_LOCK:
        v = JOUST_LIVE_PARTIES.get(discord_id)
        if v and time.time() - v["ts"] <= JOUST_LIVE_PARTY_SECS:
            return v["partner"]
    return None


def joust_live_sync(discord_id, body):
    """Real-time score & ready-state sync for an active live Battlez room."""
    raw_mid = str(body.get("matchId") or "")
    room_id = raw_mid.split(":", 1)[0]
    now = time.time()
    with JOUST_LIVE_LOCK:
        room = JOUST_LIVE_ROOMS.get(room_id)
        if not room or discord_id not in room["players"]:
            return 404, {"ok": False, "error": "room_not_found"}
        me = room["players"][discord_id]
        if body.get("ready") and not me["ready"]:
            me["ready"] = True
            me["score_ts"] = now
        try:
            sc = int(body.get("score") or 0)
        except Exception:
            sc = 0
        sc = max(0, min(sc, JOUST_MAX_SCORE))
        # Only accept score progress while the match is running (after ready, before finished)
        # and clamp impossible single-tick jumps.
        if me["ready"] and not me["finished"] and sc > me["score"]:
            dt = max(0.25, now - me.get("score_ts", now))
            max_step = max(250_000, int(dt * JOUST_MAX_SCORE_PER_SEC))
            me["score"] = min(sc, me["score"] + max_step)
            me["score_ts"] = now
        if body.get("finished"):
            me["finished"] = True
        me["last_seen"] = now
        rival_did = next((d for d in room["players"] if d != discord_id), None)
        rival = room["players"].get(rival_did) if rival_did else None
        if rival is None:
            return 200, {"ok": True, "rivalScore": 0, "rivalReady": True, "rivalFinished": True,
                         "bothReady": True, "rivalOnline": False, "rivalName": ""}
        rival_online = (now - rival["last_seen"]) <= 12.0
        both_ready = bool(me["ready"] and (rival["ready"] or not rival_online))
        return 200, {
            "ok": True,
            "rivalScore": rival["score"],
            "rivalReady": rival["ready"],
            "rivalFinished": rival["finished"],
            # The rival left the match before its end (see joust_complete): the port ends ours as a win.
            "rivalSurrendered": bool(rival.get("surrendered")),
            "bothReady": both_ready,
            "rivalOnline": rival_online,
            "rivalName": rival["name"],
        }


def joust_match(discord_id, p, people, live_pair=None):
    """An opponent: a live matched player if `live_pair` is set, else a replay on this week's level, else AI."""
    people.icon(p)
    week = joust_week()
    seed = joust_level_seed(week)
    if live_pair and live_pair[0]:
        room_id, side, opp_did = live_pair
        match_id = "%s:%s" % (room_id, side)
        q = JOUST["players"].get(opp_did) or {}
        opp = {"opponentId": opp_did, "name": q.get("nameId", 0), "icon": people.icon(q),
               "league": q.get("league", p["league"]), "levelSeed": seed, "score": 0, "replay": ""}
        JOUST["matches"][match_id] = {"player": discord_id, "opponentId": opp_did, "levelSeed": seed,
                                      "liveRoom": room_id, "tournament": week, "ts": int(time.time())}
        return {"matchId": match_id, "live": True, "rivalName": q.get("name", ""), "opponents": [opp],
                "forcedPlant": joust_tournament(week).get("plant", "")}
    # A match left at once scores 0 and replays nothing: never an opponent.
    pool = [r for r in JOUST["replays"]
            if r["levelSeed"] == seed and r["player"] != discord_id and r.get("score", 0) > 0]
    same_league = [r for r in pool if r.get("league") == p["league"]]
    pool = (same_league or pool)[-50:]
    match_id = "m%d-%s" % (int(time.time() * 1000), secrets.token_hex(4))
    if pool:
        r = random.choice(pool)
        q = JOUST["players"].get(r["player"]) or {}
        opp = {"opponentId": r["player"], "name": q.get("nameId", 0), "icon": people.icon(q),
               "league": r.get("league", 1), "levelSeed": seed, "score": r["score"], "replay": r["replay"]}
    else:
        # The game's own names and avatars, outside the numbers kept for Discord players.
        opp = {"opponentId": "ai-%d" % random.randint(1, 10 ** 6), "name": random.randint(1, JOUST_NAME_BASE - 1),
               "icon": random.randint(0, JOUST_ICON_FIRST - 1), "league": p["league"], "levelSeed": seed,
               "score": 0, "replay": ""}
    JOUST["matches"][match_id] = {"player": discord_id, "opponentId": opp["opponentId"], "levelSeed": seed,
                                  "tournament": week, "ts": int(time.time())}
    # Forget matches nobody finished after a day.
    cutoff = time.time() - 86400
    for mid in [m for m, v in JOUST["matches"].items() if v.get("ts", 0) < cutoff]:
        del JOUST["matches"][mid]
    return {"matchId": match_id, "live": False, "opponents": [opp],
            "forcedPlant": joust_tournament(week).get("plant", "")}


def joust_complete(discord_id, p, body, people):
    r = body.get("r") or {}
    match = JOUST["matches"].get(str(body.get("matchId", "")))
    if match is None or match.get("player") != discord_id or match.get("done"):
        return 400, {"ErrorCode": "INVALID_MATCH_ID"}
    now = time.time()
    elapsed = now - float(match.get("ts") or 0)
    try:
        my_score = max(0, min(int(r.get("score") or 0), JOUST_MAX_SCORE))
    except Exception:
        my_score = 0
    win = float(body.get("winRatio") or 0) > 1.0
    if match.get("liveRoom"):
        with JOUST_LIVE_LOCK:
            room = JOUST_LIVE_ROOMS.get(match["liveRoom"])
            if room and discord_id in room["players"]:
                me = room["players"][discord_id]
                # Prevent claiming a sudden huge jump at completeMatch that wasn't earned during live sync.
                if not me["finished"] and my_score > me["score"]:
                    me["score"] = min(my_score, me["score"] + JOUST_MAX_SCORE_PER_SEC)
                # A result for a match that did not run to its end here is the player giving up: the port says
                # so with liveFinished: false, and a port without it (v1.7.0) never synced `finished`, which its
                # FinishMatch hook sends at a normal end. The rival's game sees rivalSurrendered in its next sync
                # and ends its match as a win.
                ran_to_end = body.get("liveFinished")
                if ran_to_end is None:
                    ran_to_end = me["finished"]
                if not ran_to_end and not me.get("surrendered"):
                    me["surrendered"] = True
                me["finished"] = True
                me["last_seen"] = now
                rival_did = next((d for d in room["players"] if d != discord_id), None)
                rival = room["players"].get(rival_did) if rival_did else None
                rival_gone = bool(rival and not rival["finished"] and now - rival["last_seen"] > 20.0)
                if me.get("surrendered"):
                    win = False
                elif rival and (rival.get("surrendered") or rival_gone):
                    win = True
                elif rival:
                    r_score = rival["score"]
                    if me["score"] != r_score:
                        win = me["score"] > r_score
    # Reject instant scripted crown farming (< JOUST_MIN_MATCH_SECS since match creation).
    if elapsed < JOUST_MIN_MATCH_SECS:
        match["done"] = True
        return 200, {"grantedRewards": {"crowns": 0}, "state": joust_state(p, people)}
    # The crown set of the tournament the match was played in (matches made before the calendar existed
    # have none: the running one).
    crowns_win, crowns_loss = JOUST_CROWN_SETS.get(
        joust_tournament(match.get("tournament", joust_week()))["crownSet"], JOUST_CROWN_SETS["CrownSet_Normal"])
    granted = crowns_win if win else crowns_loss
    p["crowns"] += granted
    if win:
        p["totalWins"] += 1
        p["crownStreak"] += 1
        p["rewardStreak"] += 1
    else:
        p["crownStreak"] = 0
        p["rewardStreak"] = 0
    replay = str(r.get("replay") or "")
    if replay and len(replay) <= JOUST_MAX_REPLAY_CHARS and int(r.get("score") or 0) > 0:
        JOUST["replays"].append({"player": discord_id, "levelSeed": str(r.get("levelSeed") or match["levelSeed"]),
                                 "league": p["league"], "score": int(r.get("score") or 0), "replay": replay,
                                 "ts": int(time.time())})
        del JOUST["replays"][:-JOUST_MAX_REPLAYS]
    match["done"] = True
    return 200, {"grantedRewards": {"crowns": granted}, "state": joust_state(p, people)}


def joust_finalize(discord_id, p, body):
    JOUST["matches"].pop(str(body.get("matchId", "")), None)
    return 200, {"multiplier": 1, "rewards": [],
                 "streaks": {"reward": p["rewardStreak"], "crown": p["crownStreak"],
                             "difficulty": p["difficultyBand"]}}


def joust_close_week(week, apply=True):
    """Freezes the standings of tournament `week`: everyone who played (crowns > 0) gets the reward of their
    place in their league -- the last rewarded place's reward below it, so nobody goes empty-handed -- and,
    with `apply`, moves league (Leaderboard_Normal). The result waits in `pendingResults` until the player's
    next dashboard. `apply=False` is the admin preview: results of the running week, leagues untouched."""
    tour = joust_tournament(week)
    promotion, demotion, min_league_demotion, min_players_demotion = JOUST_LEADERBOARDS.get(
        tour["leaderboard"], JOUST_LEADERBOARDS["Leaderboard_Normal"])
    reward_keys = tour["tournamentRewardKeys"]
    leagues = {}
    for did, q in JOUST["players"].items():
        if q.get("tournament") == week and q.get("crowns", 0) > 0:
            leagues.setdefault(q.get("league", 1), []).append(q)
    for league, rows in leagues.items():
        rows.sort(key=lambda q: (-q.get("crowns", 0), q.get("nameId", 0)))
        n = len(rows)
        table = JOUST_PLACEMENT_REWARDS.get(reward_keys[min(max(league, 0), len(reward_keys) - 1)], [])
        for i, q in enumerate(rows):
            new = league
            if i < promotion and league < JOUST_MAX_LEAGUE:
                new = league + 1
            elif (n >= min_players_demotion and league >= min_league_demotion
                  and i >= n - demotion):
                new = league - 1
            award = table[min(i, len(table) - 1)] if table else []
            q["pendingResults"] = {"newLeague": new, "previousLeague": league, "place": i + 1,
                                   "tournamentId": week + 1, "preview": not apply,
                                   "reward": [{"Award": a, "AwardParam": b, "AwardQuantity": c} for a, b, c in award]}
            if apply:
                q["league"] = new


def joust_close_finished_weeks():
    """Closes every past tournament that still has players in it (once: `closedWeek`)."""
    current = joust_week()
    weeks = {q.get("tournament") for q in JOUST["players"].values()
             if q.get("tournament", current) < current and q.get("closedWeek") != q.get("tournament")}
    for week in sorted(weeks):
        joust_close_week(week)
        for q in JOUST["players"].values():
            if q.get("tournament") == week:
                q["closedWeek"] = week


def joust_handle(route, discord_id, name, body, battlez_mode="live"):
    """(status, payload) for one Battlez request from an authenticated Discord account."""
    if route == "live/sync":
        return joust_live_sync(discord_id, body)
    if route == "live/party":
        return joust_live_party(discord_id, body)
    live_pair = None
    if route == "match" and (battlez_mode != "replay" or joust_live_party_partner(discord_id)):
        with JOUST_LOCK:
            joust_close_finished_weeks()
            p_pre = joust_player(discord_id, name)
            league_pre = p_pre["league"]
            seed_pre = joust_level_seed(joust_week())
            joust_save()
        live_pair = joust_live_matchmake(discord_id, name, league_pre, seed_pre)
    with JOUST_LOCK:
        joust_close_finished_weeks()
        p = joust_player(discord_id, name)
        people = JoustPeople()
        if route in ("dashboard", "registerForTournament", "avatar"):
            # avatar: the game's avatar picker has nothing to choose, the Discord picture is the avatar.
            code, out = 200, joust_dashboard(discord_id, p, people)
            results = p.pop("pendingResults", None)
            if results:
                # Shown once: the game's tournament-end screen, then it grants the reward itself.
                out["results"] = {k: results[k] for k in ("newLeague", "previousLeague", "reward")}
                if results.get("preview"):
                    # The game only shows the results when the tournament id changed since its last
                    # dashboard, as it does at a real week's end: a preview reports a one-off id.
                    out["tournament"]["tournamentId"] = 100000 + joust_week()
        elif route == "match":
            code, out = 200, joust_match(discord_id, p, people, live_pair=live_pair)
        elif route == "completeMatch":
            code, out = joust_complete(discord_id, p, body, people)
        elif route == "finalizeMatch":
            code, out = joust_finalize(discord_id, p, body)
        else:
            code, out = 404, {"error": "unknown_route"}
        if code == 200:
            people.icon(p)
            out |= people.fields()
        joust_save()
    return code, out


def joust_global_table():
    with JOUST_LOCK:
        return [{"position": i + 1, "name": p.get("name", "Player"), "league": p.get("league", 1),
                 "crowns": p.get("crowns", 0), "totalWins": p.get("totalWins", 0)}
                for i, (_, p) in enumerate(joust_table())]


def joust_global_html():
    rows = "".join("<tr><td>%d</td><td>%s</td><td>%d</td><td>%d</td><td>%d</td></tr>" % (
        r["position"], html.escape(r["name"]), r["league"], r["crowns"], r["totalWins"])
        for r in joust_global_table())
    week = joust_week()
    tour = joust_tournament(week)
    return ("<!doctype html><meta charset='utf-8'><meta name='viewport' content='width=device-width'>"
            "<title>Battlez</title><style>body{font-family:sans-serif;max-width:720px;margin:2em auto;"
            "padding:0 16px}table{border-collapse:collapse;width:100%%}td,th{padding:6px 8px;"
            "border-bottom:1px solid #ccc;text-align:left}</style>"
            "<h1>Battlez &ndash; tabla global</h1><p>Torneo %d (nivel %s), termina el %s UTC</p>"
            "<table><tr><th>#</th><th>Jugador</th><th>Liga</th><th>Coronas</th><th>Victorias</th></tr>%s"
            "</table>" % (week + 1, joust_level_seed(week), joust_utc(tour["end"]).replace("T", " ")[:16], rows or "<tr><td colspan=5>Nadie ha jugado todav&iacute;a</td></tr>"))


INVITE_DOWNLOAD_URL = "https://github.com/Onyxdum/PvZ2NativeWDRPC/releases/latest"
DISCORD_CLIENT_ID = os.environ.get("DISCORD_CLIENT_ID", "").strip()
DISCORD_CLIENT_SECRET = os.environ.get("DISCORD_CLIENT_SECRET", "").strip()
PUBLIC_BASE_URL = os.environ.get("PVZ2_PUBLIC_URL", "https://pvz2.onyxdum.eu").rstrip("/")
INVITE_LOCAL_PORT = 47321


def _load_invite_secret():
    path = os.path.join(DATA_DIR, "_invite_secret")
    try:
        with open(path, "r", encoding="utf-8") as f:
            s = f.read().strip()
            if len(s) >= 32:
                return s.encode("utf-8")
    except OSError:
        pass
    s = secrets.token_hex(32)
    try:
        with open(path, "w", encoding="utf-8") as f:
            f.write(s)
    except OSError:
        pass
    return s.encode("utf-8")


INVITE_SECRET = _load_invite_secret()


def _sign_invite_token(payload_dict):
    raw = json.dumps(payload_dict, separators=(",", ":")).encode("utf-8")
    b64 = base64.urlsafe_b64encode(raw).decode("ascii")
    sig = hmac.new(INVITE_SECRET, b64.encode("ascii"), hashlib.sha256).hexdigest()
    return f"{b64}.{sig}"


def _verify_invite_token(token, max_age=900):
    try:
        b64, sig = token.split(".", 1)
        expected = hmac.new(INVITE_SECRET, b64.encode("ascii"), hashlib.sha256).hexdigest()
        if not hmac.compare_digest(sig, expected):
            return None
        data = json.loads(base64.urlsafe_b64decode(b64.encode("ascii")).decode("utf-8"))
        if int(time.time()) - int(data.get("ts", 0)) > max_age:
            return None
        return data
    except Exception:
        return None


def _inviter_profile(from_id, fallback_name=""):
    name, avatar = "", ""
    if VALID_ID_RE.match(from_id):
        with FRIENDS_LOCK:
            fp = FRIENDS.get(from_id) or {}
            name = fp.get("name") or ""
            avatar = fp.get("avatar") or ""
        if not name or not avatar:
            with JOUST_LOCK:
                jp = JOUST["players"].get(from_id) or {}
                if not name:
                    name = jp.get("name") or ""
                if not avatar:
                    avatar = jp.get("avatar") or ""
    if not name:
        name = fallback_name.strip()[:40]
    if not avatar.startswith("https://cdn.discordapp.com/"):
        avatar = ""
    return name, avatar


def _invite_page_shell(pic, title, subtitle, body_html, script_js=""):
    return (
        "<!doctype html><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
        "<title>PvZ2Native</title><style>"
        "body{font-family:system-ui,-apple-system,sans-serif;background:#0d2a2f;color:#f4f0dc;"
        "min-height:100vh;margin:0;display:flex;align-items:center;justify-content:center;padding:16px;box-sizing:border-box}"
        ".card{background:#1d3e42;border:4px solid #c9922e;border-radius:20px;max-width:460px;width:100%;"
        "padding:28px 24px;text-align:center;box-shadow:0 12px 32px rgba(0,0,0,.45)}"
        ".av{width:96px;height:96px;border-radius:50%;border:4px solid #e6b43c;object-fit:cover;margin-bottom:12px}"
        "h1{margin:6px 0 8px;font-size:1.45em;color:#fddc67}"
        "p{margin:6px 0 14px;color:#d6e4e5;line-height:1.45}"
        ".row{display:flex;gap:12px;justify-content:center;flex-wrap:wrap;margin-top:16px}"
        "a.b,button.b{display:inline-block;padding:12px 22px;border-radius:12px;border:2px solid #fff;"
        "font-size:1em;font-weight:700;color:#fff;text-decoration:none;cursor:pointer;"
        "box-shadow:0 3px 0 rgba(0,0,0,.35)}"
        ".green{background:linear-gradient(#4db830,#2a7818)}"
        ".red{background:linear-gradient(#cf3a32,#8a1d17)}"
        ".orange{background:linear-gradient(#d47a22,#8f470c)}"
        ".ghost{background:rgba(255,255,255,.08);border-color:rgba(255,255,255,.35);font-size:.9em;padding:9px 16px}"
        ".msg{margin-top:14px;font-weight:600;color:#fddc67}"
        "</style><div class=card>"
        f"{pic}<h1>{title}</h1><p>{subtitle}</p>{body_html}</div>{script_js}"
    )


def invite_code_for(did):
    """Per-user HMAC invite code so nobody can force-add a player just by guessing their Discord ID."""
    if not VALID_ID_RE.match(did):
        return ""
    return hmac.new(INVITE_SECRET, f"inv:{did}".encode("ascii"), hashlib.sha256).hexdigest()[:16]


def invite_code_valid(did, code):
    expected = invite_code_for(did)
    return bool(expected and isinstance(code, str) and len(code) == 16 and hmac.compare_digest(code, expected))


# Stands for the response's nonce in the pages' own <script> tags until _send_html fills it in. Secret, so a
# script somebody managed to slip into a page cannot carry it.
SCRIPT_NONCE_MARK = secrets.token_hex(16)


def js_string(value):
    """`value` as a JavaScript string that is safe inside a <script> block: json.dumps alone leaves "</script>"
    as it is, which would end the block."""
    return (json.dumps(value).replace("<", "\\u003c").replace(">", "\\u003e").replace("&", "\\u0026")
            .replace("\u2028", "\\u2028").replace("\u2029", "\\u2029"))


def invite_html(query):
    """/invite?from=<Discord id>&n=<name>&c=<hmac>: shows who invited you. Detects a running local PvZ2Native
    instance to offer Accept/Reject immediately; otherwise offers Download plus Discord web check /
    pvz2native:// protocol link."""
    q = urllib.parse.parse_qs(query)
    from_id = q.get("from", [""])[0].strip()
    raw_name = q.get("n", [""])[0].strip()[:40]
    code = q.get("c", [""])[0].strip()
    name, avatar = _inviter_profile(from_id, raw_name)
    who = html.escape(name) if name else "Un amigo"
    pic = f"<img class=av src='{html.escape(avatar)}' alt=''>" if avatar else ""
    valid_inviter = bool(VALID_ID_RE.match(from_id) and invite_code_valid(from_id, code))
    oauth_ready = bool(DISCORD_CLIENT_ID and DISCORD_CLIENT_SECRET and valid_inviter)

    proto_url = f"pvz2native://invite?from={urllib.parse.quote(from_id)}&n={urllib.parse.quote(name)}&c={urllib.parse.quote(code)}"
    oauth_url = f"/invite/oauth?from={urllib.parse.quote(from_id)}&n={urllib.parse.quote(name)}&c={urllib.parse.quote(code)}"

    body = (
        "<div id=actions>"
        f"<div id=dl class=row><a class='b green' href='{INVITE_DOWNLOAD_URL}'>Descargar / Download</a></div>"
        + (f"<div id=extra class=row>"
           + (f"<a class='b orange' href='{html.escape(oauth_url)}'>Ya tengo PvZ2Native (Discord)</a>" if oauth_ready else "")
           + f"<a class='b ghost' href='{html.escape(proto_url)}'>Abrir en PvZ2Native</a>"
           + "</div>" if valid_inviter else "")
        + "<div id=live class=row style='display:none'>"
        "<button class='b green' id=yes>Aceptar / Accept</button>"
        "<button class='b red' id=no>Rechazar / Reject</button>"
        "</div>"
        "<div id=status class=msg></div>"
        "</div>"
    )
    script = ""
    if valid_inviter:
        js_from = js_string(from_id)
        js_name = js_string(name or "Un amigo")
        js_code = js_string(code)
        script = (
            f"<script nonce={SCRIPT_NONCE_MARK}>"
            f"const FROM={js_from},NAME={js_name},CODE={js_code},BASE='http://127.0.0.1:{INVITE_LOCAL_PORT}';"
            "async function checkLocal(){"
            "try{const c=new AbortController();setTimeout(()=>c.abort(),650);"
            "const r=await fetch(BASE+'/ping',{signal:c.signal});"
            "if(r.ok){const d=await r.json();if(d&&d.ok){"
            "document.getElementById('dl').style.display='none';"
            "var ex=document.getElementById('extra');if(ex)ex.style.display='none';"
            "document.getElementById('live').style.display='flex';"
            "}}}catch(e){}}"
            "async function respond(act){"
            "const st=document.getElementById('status');"
            "st.textContent='Enviando...';"
            "try{const r=await fetch(BASE+'/invite',{method:'POST',"
            "headers:{'Content-Type':'application/json'},"
            "body:JSON.stringify({from:FROM,name:NAME,code:CODE,action:act})});"
            "if(r.ok){document.getElementById('live').style.display='none';"
            "st.textContent=act==='accept'?'¡Invitación aceptada! Ya aparece en tu lista de Amigos.':'Invitación rechazada.';}"
            "else{st.textContent='Vincula Discord dentro de PvZ2Native para aceptar amigos.';}}"
            "catch(e){st.textContent='No se pudo conectar con PvZ2Native.';}}"
            "document.getElementById('yes').onclick=()=>respond('accept');"
            "document.getElementById('no').onclick=()=>respond('reject');"
            "checkLocal();"
            "</script>"
        )
    return _invite_page_shell(
        pic,
        f"{who} te invita a PvZ2Native",
        "Plants vs. Zombies 2 en PC, con amigos, guardado en la nube y Discord.",
        body,
        script,
    )


def invite_oauth_url(query):
    q = urllib.parse.parse_qs(query)
    from_id = q.get("from", [""])[0].strip()
    raw_name = q.get("n", [""])[0].strip()[:40]
    code = q.get("c", [""])[0].strip()
    if not (DISCORD_CLIENT_ID and DISCORD_CLIENT_SECRET and VALID_ID_RE.match(from_id) and invite_code_valid(from_id, code)):
        return None
    state = _sign_invite_token({"from": from_id, "n": raw_name, "c": code, "ts": int(time.time())})
    redir = f"{PUBLIC_BASE_URL}/invite/callback"
    return (
        "https://discord.com/oauth2/authorize"
        f"?client_id={urllib.parse.quote(DISCORD_CLIENT_ID)}"
        "&response_type=code&scope=identify"
        f"&redirect_uri={urllib.parse.quote(redir, safe='')}"
        f"&state={urllib.parse.quote(state, safe='')}"
    )


def invite_oauth_callback_html(query):
    q = urllib.parse.parse_qs(query)
    code = q.get("code", [""])[0].strip()
    state = q.get("state", [""])[0].strip()
    st = _verify_invite_token(state)
    if not code or not st or not (DISCORD_CLIENT_ID and DISCORD_CLIENT_SECRET):
        return _invite_page_shell("", "Enlace caducado", "Vuelve a abrir el enlace de invitación.",
                                  f"<div class=row><a class='b green' href='{INVITE_DOWNLOAD_URL}'>Descargar / Download</a></div>")
    from_id = st.get("from", "")
    raw_name = st.get("n", "")
    name, avatar = _inviter_profile(from_id, raw_name)
    who = html.escape(name) if name else "Un amigo"
    pic = f"<img class=av src='{html.escape(avatar)}' alt=''>" if avatar else ""
    try:
        redir = f"{PUBLIC_BASE_URL}/invite/callback"
        form = urllib.parse.urlencode({
            "client_id": DISCORD_CLIENT_ID,
            "client_secret": DISCORD_CLIENT_SECRET,
            "grant_type": "authorization_code",
            "code": code,
            "redirect_uri": redir,
        }).encode("utf-8")
        req = urllib.request.Request(
            "https://discord.com/api/v10/oauth2/token",
            data=form,
            headers={"Content-Type": "application/x-www-form-urlencoded", "User-Agent": "PvZ2NativeCloud/1.0"},
        )
        with urllib.request.urlopen(req, timeout=8) as resp:
            tok = json.loads(resp.read().decode("utf-8"))
        access = tok.get("access_token", "")
        ureq = urllib.request.Request(
            "https://discord.com/api/v10/users/@me",
            headers={"Authorization": f"Bearer {access}", "User-Agent": "PvZ2NativeCloud/1.0"},
        )
        with urllib.request.urlopen(ureq, timeout=8) as resp:
            user = json.loads(resp.read().decode("utf-8"))
        me_id = str(user.get("id", ""))
    except Exception:
        return _invite_page_shell(pic, "No se pudo verificar Discord", "Inténtalo de nuevo más tarde.",
                                  f"<div class=row><a class='b green' href='{INVITE_DOWNLOAD_URL}'>Descargar / Download</a></div>")

    if not VALID_ID_RE.match(me_id) or not player_has_pvz2(me_id):
        return _invite_page_shell(
            pic,
            f"{who} te invita a PvZ2Native",
            "Todavía no hemos visto tu cuenta en PvZ2Native. ¡Descárgalo e inicia sesión con Discord para jugar juntos!",
            f"<div class=row><a class='b green' href='{INVITE_DOWNLOAD_URL}'>Descargar / Download</a></div>",
        )
    if me_id == from_id:
        return _invite_page_shell(pic, "¡Es tu propio enlace!", "Compártelo en Discord con un amigo.", "")
    if friend_are_friends(me_id, from_id):
        return _invite_page_shell(pic, f"Ya eres amigo de {who}", "Puedes verlo en el menú de Amigos dentro del juego.", "")

    act_tok = _sign_invite_token({"me": me_id, "from": from_id, "n": name, "c": st.get("c", ""), "ts": int(time.time())})
    body = (
        "<form method=POST action='/invite/respond' class=row>"
        f"<input type=hidden name=token value='{html.escape(act_tok)}'>"
        "<button class='b green' name=action value=accept>Aceptar / Accept</button>"
        "<button class='b red' name=action value=reject>Rechazar / Reject</button>"
        "</form>"
    )
    return _invite_page_shell(pic, f"{who} te invita a ser amigos", "¿Quieres aceptar la solicitud en PvZ2Native?", body)


def invite_web_respond_html(raw_body):
    form = urllib.parse.parse_qs(raw_body)
    tok = form.get("token", [""])[0]
    action = form.get("action", [""])[0]
    data = _verify_invite_token(tok)
    if not data:
        return _invite_page_shell("", "Solicitud caducada", "Vuelve a abrir el enlace de invitación.", "")
    me_id = data.get("me", "")
    from_id = data.get("from", "")
    name, avatar = _inviter_profile(from_id, data.get("n", ""))
    who = html.escape(name) if name else "tu amigo"
    pic = f"<img class=av src='{html.escape(avatar)}' alt=''>" if avatar else ""
    accept = (action == "accept")
    code, _ = friend_respond(me_id, from_id, accept, data.get("c", ""))
    if code != 200:
        return _invite_page_shell(pic, "Enlace de invitación no válido", "Pide un enlace nuevo a tu amigo.", "")
    if accept:
        return _invite_page_shell(pic, f"¡Ahora eres amigo de {who}!",
                                  "Abre el sobre de Amigos en PvZ2Native para ver su progreso y enviarle regalos.", "")
    return _invite_page_shell(pic, "Invitación rechazada", "No se ha añadido a tu lista de amigos.", "")


FRIENDS_FILE = os.path.join(DATA_DIR, "_friends.json")
FRIEND_LINKS_FILE = os.path.join(DATA_DIR, "_friend_links.json")
FRIENDS_LOCK = threading.Lock()
FRIENDS_ONLINE_SECS = 180  # a status this recent (sent every minute while playing) = playing now


def friend_links_load():
    try:
        with open(FRIEND_LINKS_FILE, "r", encoding="utf-8") as f:
            d = json.load(f)
        if isinstance(d, dict):
            return {"friends": d.get("friends") if isinstance(d.get("friends"), dict) else {},
                    "pending": d.get("pending") if isinstance(d.get("pending"), list) else []}
    except (OSError, ValueError):
        pass
    return {"friends": {}, "pending": []}


FRIEND_LINKS = friend_links_load()


def friend_links_save():
    tmp = FRIEND_LINKS_FILE + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(FRIEND_LINKS, f)
    os.replace(tmp, FRIEND_LINKS_FILE)


def player_has_pvz2(did):
    if not VALID_ID_RE.match(did):
        return False
    with FRIENDS_LOCK:
        if did in FRIENDS:
            return True
    with JOUST_LOCK:
        if did in JOUST["players"]:
            return True
    return os.path.isfile(os.path.join(DATA_DIR, f"{did}.json"))


def friend_are_friends(a, b):
    with FRIENDS_LOCK:
        return b in FRIEND_LINKS["friends"].get(a, [])


def _friend_add_pair_locked(a, b):
    fa = FRIEND_LINKS["friends"].setdefault(a, [])
    if b not in fa:
        fa.append(b)
    fb = FRIEND_LINKS["friends"].setdefault(b, [])
    if a not in fb:
        fb.append(a)
    FRIEND_LINKS["pending"] = [
        r for r in FRIEND_LINKS["pending"]
        if not ((r.get("from") == a and r.get("to") == b) or (r.get("from") == b and r.get("to") == a))
    ]
    friend_links_save()


def friend_request(from_id, to_id):
    if not VALID_ID_RE.match(from_id) or not VALID_ID_RE.match(to_id) or from_id == to_id:
        return 400, "invalid_id"
    with FRIENDS_LOCK:
        if to_id in FRIEND_LINKS["friends"].get(from_id, []):
            return 200, "already_friends"
        for r in FRIEND_LINKS["pending"]:
            if r.get("from") == to_id and r.get("to") == from_id:
                _friend_add_pair_locked(from_id, to_id)
                return 200, "accepted"
            if r.get("from") == from_id and r.get("to") == to_id:
                return 200, "pending"
        FRIEND_LINKS["pending"].append({"from": from_id, "to": to_id, "at": int(time.time())})
        friend_links_save()
    return 200, "pending"


def friend_respond(me, from_id, accept, invite_code=""):
    if not VALID_ID_RE.match(me) or not VALID_ID_RE.match(from_id) or me == from_id:
        return 400, "invalid_id"
    with FRIENDS_LOCK:
        has_pending = any(r.get("from") == from_id and r.get("to") == me for r in FRIEND_LINKS["pending"])
        if accept:
            if not has_pending and not invite_code_valid(from_id, invite_code):
                return 403, "invalid_invite_code"
            _friend_add_pair_locked(me, from_id)
            return 200, "accepted"
        FRIEND_LINKS["pending"] = [
            r for r in FRIEND_LINKS["pending"]
            if not (r.get("from") == from_id and r.get("to") == me)
        ]
        friend_links_save()
    return 200, "rejected"


def friend_remove(me, other_id):
    """Remove mutual friendship; intentionally leaves GIFTS['sent'] untouched so daily gift limits hold."""
    if not VALID_ID_RE.match(me) or not VALID_ID_RE.match(other_id) or me == other_id:
        return 400, "invalid_id"
    with FRIENDS_LOCK:
        fa = FRIEND_LINKS["friends"].get(me)
        if fa and other_id in fa:
            fa.remove(other_id)
        fb = FRIEND_LINKS["friends"].get(other_id)
        if fb and me in fb:
            fb.remove(me)
        FRIEND_LINKS["pending"] = [
            r for r in FRIEND_LINKS["pending"]
            if not ((r.get("from") == me and r.get("to") == other_id) or
                    (r.get("from") == other_id and r.get("to") == me))
        ]
        friend_links_save()
    return 200, "removed"


def friends_load():
    try:
        with open(FRIENDS_FILE, "r", encoding="utf-8") as f:
            data = json.load(f)
        return data if isinstance(data, dict) else {}
    except (OSError, ValueError):
        return {}


FRIENDS = friends_load()


def friends_save():
    tmp = FRIENDS_FILE + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(FRIENDS, f)
    os.replace(tmp, FRIENDS_FILE)


def friends_status(discord_id, name, body):
    """POST /friends/v1/status: what the player's game reports about itself, about once a minute."""
    def num(k):
        try:
            return max(0, min(int(body.get(k, 0)), 10 ** 9))
        except (TypeError, ValueError):
            return 0

    def text(k, n=32):
        return re.sub(r"[^0-9A-Za-z._ -]", "", str(body.get(k, "")))[:n]

    # Newer games send the completed map events ("map"); the counts are worked out here, as for cloud saves.
    worlds, levels = num("worlds"), num("levels")
    if body.get("map"):
        worlds, levels = progress_from_map(parse_map_string(body.get("map")))
    with FRIENDS_LOCK:
        FRIENDS[discord_id] = {
            "name": name, "avatar": discord_cached_avatar(discord_id), "lastSeen": int(time.time()),
            "playing": bool(body.get("playing", True)), "version": text("version", 12),
            "level": text("level"), "plants": num("plants"), "worlds": worlds, "levels": levels,
            "where": text("where", 8), "world": text("world"),
        }
        friends_save()


GIFTS_FILE = os.path.join(DATA_DIR, "_gifts.json")
GIFT_COINS = 1000  # what one gift carries
GIFT_GEMS = 5


def gifts_load():
    try:
        with open(GIFTS_FILE, "r", encoding="utf-8") as f:
            data = json.load(f)
        if isinstance(data, dict):
            data.setdefault("pending", {})
            data.setdefault("sent", {})
            return data
    except (OSError, ValueError):
        pass
    return {"pending": {}, "sent": {}}


GIFTS = gifts_load()


def gifts_save():
    tmp = GIFTS_FILE + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(GIFTS, f)
    os.replace(tmp, GIFTS_FILE)


def gift_day(now=None):
    return int((now if now is not None else time.time()) // 86400)


def gift_can_send(sender, recipient):
    """Caller holds FRIENDS_LOCK."""
    return GIFTS["sent"].get(sender + ":" + recipient) != gift_day()


def gift_send(sender, sender_name, recipient):
    """POST /friends/v1/gift {"to": id}: one gift per friend per (UTC) day, kept until the recipient's game
    takes it (it is written into their save the next time the game starts)."""
    with FRIENDS_LOCK:
        if recipient == sender or recipient not in FRIENDS:
            return 404, "unknown_player"
        if recipient not in FRIEND_LINKS["friends"].get(sender, []):
            return 403, "not_friends"
        if not gift_can_send(sender, recipient):
            return 429, "already_sent_today"
        GIFTS["sent"][sender + ":" + recipient] = gift_day()
        GIFTS["pending"].setdefault(recipient, []).append({
            "id": secrets.token_hex(8), "from": sender, "fromName": sender_name,
            "coins": GIFT_COINS, "gems": GIFT_GEMS, "ts": int(time.time())})
        # Old send marks are only needed for today.
        today = gift_day()
        GIFTS["sent"] = {k: d for k, d in GIFTS["sent"].items() if d == today}
        gifts_save()
    return 200, "ok"


def gifts_tsv(me):
    """GET /friends/v1/gifts: gifts waiting for this player, one per line: id, sender name, coins, gems."""
    with FRIENDS_LOCK:
        items = list(GIFTS["pending"].get(me, []))
    return "".join("%s\t%s\t%d\t%d\n" % (g["id"], re.sub(r"[\t\r\n]", " ", g.get("fromName", ""))[:80],
                                           g.get("coins", 0), g.get("gems", 0)) for g in items)


def gifts_ack(me, ids):
    """POST /friends/v1/ack {"ids": [...]}: the game has written these gifts into its save."""
    ids = {str(i) for i in ids} if isinstance(ids, list) else set()
    with FRIENDS_LOCK:
        left = [g for g in GIFTS["pending"].get(me, []) if g["id"] not in ids]
        if left:
            GIFTS["pending"][me] = left
        else:
            GIFTS["pending"].pop(me, None)
        gifts_save()


class _Rton:
    """Just enough of an RTON v1 reader to walk a PvZ2 save (pp.dat): values it does not need (floats,
    RTIDs) are read past, not kept."""
    _FIXED = {0x08: "<b", 0x0a: "<B", 0x10: "<h", 0x12: "<H", 0x20: "<i", 0x26: "<I", 0x22: "<f",
              0x42: "<d", 0x40: "<q", 0x46: "<Q"}

    def __init__(self, data):
        if data[:4] != b"RTON":
            raise ValueError("not RTON")
        self.d, self.p, self.c1, self.c2 = data, 8, [], []

    def byte(self):
        v = self.d[self.p]
        self.p += 1
        return v

    def varint(self):
        r = sh = 0
        while True:
            x = self.byte()
            r |= (x & 0x7f) << sh
            sh += 7
            if not x & 0x80:
                return r

    def raw(self, n):
        v = self.d[self.p:self.p + n]
        self.p += n
        return v

    def s8(self):
        return self.raw(self.varint()).decode("latin1")

    def s16(self):
        self.varint()
        return self.raw(self.varint()).decode("utf-8", "replace")

    def value(self, t):
        if t in (0, 1):
            return bool(t)
        if t in (0x09, 0x0b, 0x11, 0x13, 0x21, 0x27, 0x41, 0x47):
            return 0
        if t in (0x23, 0x43):
            return 0.0
        if t in self._FIXED:
            fmt = self._FIXED[t]
            return struct.unpack(fmt, self.raw(struct.calcsize(fmt)))[0]
        if t in (0x24, 0x28, 0x44, 0x48):
            return self.varint()
        if t in (0x25, 0x29, 0x45, 0x49):
            v = self.varint()
            return (v >> 1) ^ -(v & 1)
        if t == 0x81:
            return self.s8()
        if t == 0x82:
            return self.s16()
        if t == 0x90:
            v = self.s8()
            self.c1.append(v)
            return v
        if t == 0x91:
            return self.c1[self.varint()]
        if t == 0x92:
            v = self.s16()
            self.c2.append(v)
            return v
        if t == 0x93:
            return self.c2[self.varint()]
        if t == 0x84:
            return None
        if t == 0x83:
            sub = self.byte()
            if sub == 3:
                self.s16()
                self.s16()
            elif sub == 2:
                self.s16()
                self.varint()
                self.varint()
            elif sub != 0:
                raise ValueError("rtid %x" % sub)
            return None
        if t == 0x85:
            return self.obj()
        if t == 0x86:
            if self.byte() != 0xfd:
                raise ValueError("array")
            a = [self.value(self.byte()) for _ in range(self.varint())]
            if self.byte() != 0xfe:
                raise ValueError("array end")
            return a
        raise ValueError("tag %x" % t)

    def obj(self):
        o = {}
        while True:
            t = self.byte()
            if t == 0xff:
                return o
            k = self.value(t)
            o[k] = self.value(self.byte())


LEVEL_EVENTS = {  # world id -> map event ids of type "level" (WORLDMAP.RTON of the 6.6.1 OBB; 4.5.2 is a subset)
    1: "1-4,6",  # tutorial
    2: "1-10,19-20,22,24-26,29-31,34-37,40,42,84-86,88-90,92-95,97",  # egypt
    3: "1-10,48-65,67-69,71-74,76",  # pirate
    4: "1-10,27,84-97,110,112,114-117,119-122,124",  # cowboy
    5: "1,17,41-44,46-56,60-70,72-74,76-79,81",  # future
    6: "1,17,41-44,46-56,60-62,68",  # dark
    7: "1,17,41-44,46-56,60-62,68-80",  # beach
    8: "1,17,41-44,46-53,55-56,60-61,68,70-80,85",  # iceage
    9: "1,13-15,17-19,21-22,24-25,27,29-30,32-34,36-37,39-43,45-47,49-50,52-53,55-56",  # lostcity
    10: "1,13-15,17-19,21-22,24-25,27,29-30,32-49,53",  # eighties
    11: "1,13-15,17-19,21-22,24-25,27,29-30,32-34,36-41,43-52,55,57-60,62-65,67",  # dino
    12: "1,13-15,17-19,21-22,24-25,27,29-30,32-33,35-52,57-59,61-63,65-68,70",  # modern
}
TUTORIAL_WORLD = 1


def _ranges(spec):
    ids = set()
    for part in spec.split(","):
        a, _, b = part.partition("-")
        ids.update(range(int(a), int(b or a) + 1))
    return ids


LEVEL_EVENT_SETS = {w: _ranges(s) for w, s in LEVEL_EVENTS.items()}


def progress_from_map(completed):
    """{world id: [completed map event ids]} (the save's PlayerInfo `wmed`) -> (open worlds, completed levels).
    The save lists every completed map event -- plant rewards, gates and upgrades too -- so only the events
    that are levels on that world's map count. A world is open once it has an entry; the tutorial is not
    counted as a world."""
    worlds = levels = 0
    for wid, ids in completed.items():
        if wid not in LEVEL_EVENT_SETS:
            continue
        if wid != TUTORIAL_WORLD:
            worlds += 1
        levels += len(LEVEL_EVENT_SETS[wid] & set(ids))
    return worlds, levels


def parse_map_string(text):
    """What the game reports instead of a cloud save: "2:1,2,3;5:1,11" -> {2: [1, 2, 3], 5: [1, 11]}."""
    out = {}
    for chunk in str(text or "")[:20000].split(";"):
        wid, _, ids = chunk.partition(":")
        try:
            out[int(wid)] = [int(i) for i in ids.split(",") if i.strip()]
        except ValueError:
            continue
    return out


SAVE_PROGRESS_CACHE = {}  # Discord id -> (save file mtime, progress dict or None)


def save_progress(discord_id):
    """Plants, worlds and map levels of the player's CLOUD save (userdata/pp.dat in /data/saves/<id>.json),
    so the friends list shows each account's own game even when two accounts share one PC. None when the
    account has no cloud save or it cannot be read."""
    path = os.path.join(DATA_DIR, f"{discord_id}.json")
    try:
        mtime = os.path.getmtime(path)
    except OSError:
        return None
    cached = SAVE_PROGRESS_CACHE.get(discord_id)
    if cached and cached[0] == mtime:
        return cached[1]
    progress = None
    try:
        with open(path, "r", encoding="utf-8") as f:
            bundle = json.load(f)
        blob = (bundle.get("files") or {}).get("userdata/pp.dat")
        if blob:
            info = _Rton(base64.b64decode(blob)).obj()["objects"][0]["objdata"]
            completed = {}
            for w in info.get("wmed") or []:
                if isinstance(w, dict) and isinstance(w.get("w"), int):
                    completed[w["w"]] = [e.get("i") for e in (w.get("e") or []) if isinstance(e, dict)]
            worlds, levels = progress_from_map(completed)
            progress = {"plants": len(info.get("p") or []), "worlds": worlds, "levels": levels}
    except Exception:
        progress = None
    SAVE_PROGRESS_CACHE[discord_id] = (mtime, progress)
    return progress


def friends_tsv(me):
    """GET /friends/v1/list: incoming friend requests first (column 13 = 'request'), then accepted friends
    (column 13 = 'friend'), tab-separated: id, name, avatar URL, playing now (1/0), seconds since last seen,
    version, last level, plants, worlds, levels, can be sent a gift today (1/0), where, world, kind."""
    now = int(time.time())
    req_rows = []
    friend_rows = []
    with FRIENDS_LOCK:
        accepted = set(FRIEND_LINKS["friends"].get(me, []))
        pending_from = [r.get("from", "") for r in FRIEND_LINKS["pending"] if r.get("to") == me]
        for did in pending_from:
            if not did or did == me or did in accepted:
                continue
            p = FRIENDS.get(did) or {}
            ago = max(0, now - int(p.get("lastSeen", 0))) if p.get("lastSeen") else 0
            online = ago < FRIENDS_ONLINE_SECS and p.get("playing", False)
            req_rows.append((did, p, online, ago))
        for did in accepted:
            if not did or did == me:
                continue
            p = FRIENDS.get(did) or {}
            ago = max(0, now - int(p.get("lastSeen", 0))) if p.get("lastSeen") else 999999
            online = ago < FRIENDS_ONLINE_SECS and p.get("playing", False)
            friend_rows.append((not online, ago, did, p, online, gift_can_send(me, did)))
    friend_rows.sort(key=lambda r: (r[0], r[1]))

    def clean(v):
        return re.sub(r"[\t\r\n]", " ", str(v))[:80]

    def url(v):  # a Discord avatar URL is ~100 characters: cut at 80 it broke every picture
        return re.sub(r"[\t\r\n]", " ", str(v))[:300]

    lines = []
    for did, p, online, ago in req_rows:
        name, avatar = _inviter_profile(did, p.get("name", ""))
        prog = save_progress(did) or p
        lines.append("\t".join(clean(v) for v in (did, name or "Jugador")) + "\t" + url(avatar) +
                     "\t" + "\t".join(clean(v) for v in (
                         1 if online else 0, ago, p.get("version", ""), p.get("level", ""), prog.get("plants", 0),
                         prog.get("worlds", 0), prog.get("levels", 0), 0, p.get("where", ""),
                         p.get("world", ""), "request")) + "\n")
    for _, ago, did, p, online, can_gift in friend_rows:
        name, avatar = _inviter_profile(did, p.get("name", ""))
        prog = save_progress(did) or p
        lines.append("\t".join(clean(v) for v in (did, name or "Jugador")) + "\t" + url(avatar) +
                     "\t" + "\t".join(clean(v) for v in (
                         1 if online else 0, ago, p.get("version", ""), p.get("level", ""), prog.get("plants", 0),
                         prog.get("worlds", 0), prog.get("levels", 0), 1 if can_gift else 0, p.get("where", ""),
                         p.get("world", ""), "friend")) + "\n")
    return "".join(lines)


ADMIN_PANEL_HTML = r"""<!doctype html>
<html lang="es"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Panel PvZ2Native</title>
<link rel="preconnect" href="https://fonts.googleapis.com"><link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link href="https://fonts.googleapis.com/css2?family=Lilita+One&display=swap" rel="stylesheet">
<style>
:root{--bg:#f4f6f3;--card:#fff;--fg:#1d2a1f;--mut:#5d6b60;--line:#d9e0da;--acc:#2f7d32;--acc2:#e8f3e8;--bad:#b3261e;--warn:#8a5a00}
@media (prefers-color-scheme:dark){:root{--bg:#121813;--card:#1b241c;--fg:#e3ebe4;--mut:#9aa89c;--line:#2e3b30;--acc:#7cc47f;--acc2:#213323;--bad:#f2b8b5;--warn:#f0c674}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:15px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}
header{padding:14px 16px;border-bottom:1px solid var(--line);display:flex;gap:12px;align-items:center;flex-wrap:wrap;background:var(--card)}
header h1{font-size:18px;margin:0;flex:1}
nav{display:flex;gap:4px;flex-wrap:wrap;padding:8px 16px;border-bottom:1px solid var(--line);background:var(--card)}
nav button{background:none;border:0;padding:8px 12px;border-radius:8px;color:var(--mut);font:inherit;cursor:pointer}
nav button.on{background:var(--acc2);color:var(--fg);font-weight:600}
main{max-width:1100px;margin:0 auto;padding:16px}
section{display:none}section.on{display:block}
.card{background:var(--card);border:1px solid var(--line);border-radius:12px;padding:14px 16px;margin-bottom:16px}
.card h2{font-size:16px;margin:0 0 10px}
table{border-collapse:collapse;width:100%}th,td{text-align:left;padding:6px 8px;border-bottom:1px solid var(--line);vertical-align:top}
th{font-size:12px;color:var(--mut);font-weight:600}
.scroll{overflow-x:auto}
input,select,textarea{font:inherit;color:var(--fg);background:var(--bg);border:1px solid var(--line);border-radius:8px;padding:6px 8px;max-width:100%}
textarea{width:100%;min-height:90px}textarea.code{font-family:ui-monospace,Consolas,monospace;font-size:12.5px;min-height:420px}
button.b{background:var(--acc);color:#fff;border:0;border-radius:8px;padding:8px 14px;font:inherit;font-weight:600;cursor:pointer}
@media (prefers-color-scheme:dark){button.b{color:#102012}}
button.s{background:none;border:1px solid var(--line);color:var(--fg);border-radius:8px;padding:6px 10px;font:inherit;cursor:pointer}
button.x{background:none;border:0;color:var(--bad);cursor:pointer;font:inherit}
.row{display:flex;gap:10px;flex-wrap:wrap;align-items:end;margin-bottom:10px}.row label{display:flex;flex-direction:column;gap:3px;font-size:13px;color:var(--mut)}
.pill{display:inline-block;font-size:12px;padding:1px 8px;border-radius:99px;background:var(--acc2)}
.pill.warn{color:var(--warn)}.pill.run{background:var(--acc);color:#fff}
.msg{white-space:pre-wrap;font-size:13px;margin-top:8px}.msg.err{color:var(--bad)}.msg.ok{color:var(--acc)}
.mut{color:var(--mut);font-size:13px}
</style></head><body>
<header><h1>Panel PvZ2Native</h1><span class="mut" id="who"></span>
<input id="key" type="password" placeholder="Clave de admin" autocomplete="current-password"><label class="mut" id="rememberL"><input type="checkbox" id="remember" checked> Recordar en este navegador</label><button class="s" id="login">Entrar</button><button class="s" id="logout" style="display:none">Salir</button></header>
<nav id="tabs"><button data-t="ev" class="on">Eventos de temporada</button><button data-t="bz">Batallaz</button><button data-t="nw">Noticias del menú</button><button data-t="sp">Patrocinadores</button><button data-t="cdn">Archivos CDN</button></nav>
<main>
<div id="gate" class="card">Escribe la clave de admin (el archivo <code>_admin_key</code> del servidor) y pulsa Entrar.</div>

<section id="ev">
 <div class="card"><h2>Eventos programados</h2><div class="scroll"><table id="evtab"></table></div><div class="mut">Cada día de un evento es el "evento del día" (Fiesta de piñatas). Los cambios llegan a los jugadores la próxima vez que abran el juego.</div></div>
 <div class="card"><h2 id="evformtitle">Nuevo evento</h2>
  <div class="row"><label>Versiones<span><label style="flex-direction:row;display:inline-flex;gap:4px"><input type="checkbox" id="v66" checked>6.6.1</label> <label style="flex-direction:row;display:inline-flex;gap:4px"><input type="checkbox" id="v45">4.5.2</label></span></label>
  <label>Fiesta<select id="evhol"></select></label>
  <label>Primer día (UTC)<input type="date" id="evstart"></label>
  <label>Días<input type="number" id="evdays" min="1" max="120" value="14" style="width:80px"></label>
  <label>Nota<input id="evnote" placeholder="opcional"></label>
  <label>Planta del cartel del mapa<select id="evbanner"></select></label></div>
  <div class="row"><label style="flex-direction:row;gap:6px;align-items:center"><input type="checkbox" id="evforce">Usar el arte de la fiesta aunque esté incompleto</label></div>
  <div id="evart" class="mut"></div>
  <div class="row" style="margin-top:10px"><button class="b" id="evsave">Guardar evento</button><button class="s" id="evcancel" style="display:none">Cancelar edición</button></div>
  <div id="evmsg" class="msg"></div></div>
</section>

<section id="bz">
 <div class="card"><h2>Calendario de torneos</h2><div class="scroll"><table id="bztab"></table></div><div class="mut" id="bzinfo"></div></div>
 <div class="card"><h2>Cambiar los próximos torneos</h2>
  <div class="mut">Los torneos ya empezados no se tocan. Opcionalmente termina antes (o más tarde) el torneo actual y añade torneos detrás; después, si quieres, sigue semanal.</div>
  <div class="row" style="margin-top:10px"><label>El torneo actual termina (UTC, vacío = igual)<input type="datetime-local" id="bzend"></label>
  <label>Planta obligatoria del torneo actual<select id="bzcurplant"></select></label></div>
  <div id="bzrows"></div><button class="s" id="bzadd">+ Añadir torneo</button>
  <div class="row" style="margin-top:10px"><label style="flex-direction:row;gap:6px;align-items:center"><input type="checkbox" id="bzweekly" checked>Después, torneos semanales (520)</label></div>
  <div class="row"><button class="s" id="bztest">Comprobar</button><button class="b" id="bzsave">Guardar calendario</button></div>
  <div id="bzmsg" class="msg"></div></div>
</section>

<section id="nw">
 <div class="card"><h2>Cartel del menú principal (6.6.1 y 4.5.2)</h2>
  <div class="mut">La imagen grande del menú principal. Puedes poner varias: se van turnando. El marco mide 1554×538 (casi 3 veces más ancho que alto).</div>
  <div id="mbprev" style="display:flex;flex-wrap:wrap;gap:12px;margin:10px 0"></div>
  <div class="row"><label>Encaje<select id="mbfit"><option value="stretch">Estirar (entera, sin fondo)</option><option value="contain">Imagen entera (con fondo)</option><option value="cover">Llenar el marco (recorta)</option></select></label>
  <label>Fondo<select id="mbbg"><option value="blur">La propia imagen difuminada</option><option value="color">Color liso</option></select></label>
  <label>Color<input type="color" id="mbcolor" value="#1d2a1f"></label>
  <label style="flex-direction:row;gap:6px;align-items:center"><input type="checkbox" id="mbframe" checked>Marco blanco redondeado</label></div>
  <div class="row"><label>Añadir imagen (PNG/JPG) — se le pone el texto de abajo<input type="file" id="mbfile" accept="image/png,image/jpeg"></label></div>
  <h2 style="margin-top:16px">Texto dentro de la imagen</h2>
  <div class="mut">El carrusel del juego no pone texto: va dibujado en la imagen. Escríbelo aquí y luego añade una imagen, o pulsa "Poner el texto de abajo" en una que ya esté. Se hace una versión en español y otra en inglés (para el resto de idiomas). Vacío = sin texto.</div>
  <div class="row" style="margin-top:8px"><label style="flex:1">Título (español)<input id="mbt_es" style="width:100%"></label><label style="flex:1">Subtítulo (español)<input id="mbs_es" style="width:100%"></label></div>
  <div class="row"><label style="flex:1">Título (inglés y resto)<input id="mbt_en" style="width:100%"></label><label style="flex:1">Subtítulo (inglés y resto)<input id="mbs_en" style="width:100%"></label></div>
  <div class="row"><label>Color del título<input type="color" id="mbtcol" value="#ff4f6a"></label><label>Color del subtítulo<input type="color" id="mbscol" value="#ffffff"></label>
  <label>Posición<select id="mbpos"><option value="tl">Arriba a la izquierda</option><option value="tc">Arriba al centro</option><option value="bl">Abajo a la izquierda</option><option value="bc">Abajo al centro</option></select></label></div>
  <div class="row"><button class="b" id="mbtextall">Poner el texto en todas las imágenes</button></div>
  <div class="row"><label>Cambiar cada (segundos)<input type="number" id="mbint" min="2" max="600" style="width:90px"></label><button class="s" id="mbsave">Guardar tiempo</button></div>
  <div id="mbmsg" class="msg"></div></div>

 <div class="card"><h2>Noticias y actualizaciones (6.6.1, en Ajustes)</h2>
 <div class="row"><label style="flex-direction:row;gap:6px;align-items:center"><input type="checkbox" id="nwrel">Poner las notas de las versiones publicadas en GitHub (español e inglés)</label>
 <label>Cuántas<input type="number" id="nwrelcount" min="1" max="20" style="width:70px"></label><button class="s" id="nwrelsave">Guardar y actualizar ahora</button></div>
 <div class="mut" id="nwrelinfo"></div>
 <h2 style="margin-top:16px">Noticias propias</h2><div id="nwrows"></div>
 <div class="row"><button class="s" id="nwadd">+ Añadir noticia</button><button class="b" id="nwsave">Guardar noticias</button></div><div id="nwmsg" class="msg"></div></div>
</section>

<section id="sp">
 <div class="card"><h2>Patrocinadores en los créditos del juego</h2>
 <div class="mut">Un nombre por línea, en el orden en que deben salir. Aparecen al principio de los créditos (4.5.2 y 6.6.1). Pon solo a quien haya dicho que quiere salir, con el nombre que elija. Lista vacía = la sección no aparece.</div>
 <textarea id="spnames" spellcheck="false" style="margin-top:10px;min-height:220px"></textarea>
 <div class="row" style="margin-top:8px"><button class="b" id="spsave">Guardar patrocinadores</button><span class="mut" id="spcount"></span></div><div id="spmsg" class="msg"></div></div>
</section>

<section id="cdn">
 <div class="card"><h2>Archivos que el servidor sirve en lugar del OBB</h2><div class="scroll"><table id="cdntab"></table></div>
 <div class="mut">"Automático" = lo escribe el panel (eventos, noticias); si lo editas aquí, el panel lo sobrescribirá en el próximo cambio.</div></div>
 <div class="card"><h2>Editor</h2>
  <div class="row"><label>Empezar desde el original<select id="cdnorig"><option value="">—</option></select></label><button class="s" id="cdnload">Cargar original</button>
  <label>Guardar como<input id="cdnname" placeholder="liveconfig.json.6.6"></label></div>
  <textarea class="code" id="cdntext" spellcheck="false"></textarea>
  <div class="row" style="margin-top:8px"><button class="b" id="cdnsave">Guardar archivo</button></div><div id="cdnmsg" class="msg"></div></div>
</section>
</main>
<script>
const $=s=>document.querySelector(s);let KEY="",S=null,editing=null;
/* The key stays in this browser (localStorage) when "Recordar" is ticked, else only for the tab. */
try{KEY=localStorage.getItem("pvz2key")||sessionStorage.getItem("pvz2key")||""}catch(e){}
function forgetKey(){try{localStorage.removeItem("pvz2key");sessionStorage.removeItem("pvz2key")}catch(e){}}
const esc=s=>String(s==null?"":s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]));
async function api(path,opt){opt=opt||{};opt.headers=Object.assign({"X-Admin-Key":KEY},opt.headers||{});
 const r=await fetch(path,opt);let j={};try{j=await r.json()}catch(e){j={ok:false,errors:["respuesta no válida ("+r.status+")"]}}
 if(r.status==403){j.errors=["Clave incorrecta"];forgetKey()}return [r.status,j]}
function msg(el,j,okText){const e=$(el);if(j.ok){e.className="msg ok";e.textContent=okText+((j.warnings&&j.warnings.length)?"\n"+j.warnings.join("\n"):"")+((j.problems&&j.problems.length)?"\n"+j.problems.join("\n"):"")}else{e.className="msg err";e.textContent=(j.errors||["Error"]).join("\n")}}
document.querySelectorAll("#tabs button").forEach(b=>b.onclick=()=>{document.querySelectorAll("#tabs button").forEach(x=>x.classList.toggle("on",x==b));document.querySelectorAll("section").forEach(s=>s.classList.toggle("on",S&&s.id==b.dataset.t))});
$("#login").onclick=()=>{KEY=$("#key").value.trim();forgetKey();try{($("#remember").checked?localStorage:sessionStorage).setItem("pvz2key",KEY)}catch(e){}load()};
$("#key").onkeydown=e=>{if(e.key=="Enter")$("#login").click()};
$("#logout").onclick=()=>{forgetKey();location.reload()};
async function load(){const [c,j]=await api("/admin/api/state");if(!j.ok){$("#gate").textContent=(j.errors||["Error"]).join(" ");$("#gate").style.display="";return}
 S=j;$("#gate").style.display="none";$("#key").style.display="none";$("#login").style.display="none";$("#rememberL").style.display="none";$("#logout").style.display="";$("#who").textContent="Conectado";
 const t=document.querySelector("#tabs button.on").dataset.t;document.querySelectorAll("section").forEach(s=>s.classList.toggle("on",s.id==t));
 renderEvents();renderBz();renderNews();renderSp();renderCdn()}
// ---- events
const verLabel=v=>v=="6.6"?"6.6.1":"4.5.2";
function holidayOptions(){const vs=[];if($("#v66").checked)vs.push("6.6");if($("#v45").checked)vs.push("4.5");const H=S.events.holidays;
 let names=null;vs.forEach(v=>{const n=(H[v]||[]).map(h=>h.name);names=names?names.filter(x=>n.includes(x)):n});names=names||[];
 const cur=$("#evhol").value;$("#evhol").innerHTML=names.filter(n=>!n.endsWith("_bg")).map(n=>{const h=(H[vs[0]]||[]).find(x=>x.name==n);return '<option value="'+esc(n)+'">'+esc(h?h.label:n)+'</option>'}).join("");if(names.includes(cur))$("#evhol").value=cur;artInfo()}
const BANNER_PLANTS={Ghost:"Chile fantasma",Jack:"Jack O'Lantern",WitchHazel:"Witch Hazel",FeastivusMissiletoe:"Missile Toe",FeastivusHolly:"Holly Barrier",FeastivusSapfling:"Sap-fling",FeastivusGargantuar:"Gargantuar navideño",FeastivusPiano:"Zombi pianista",FeastivusNewyear:"Año nuevo",EasterDandelion:"Diente de león",EasterEggbreaker:"Rompehuevos",ValentinesBloomingHeart:"Blooming Heart",ValentinesHotDate:"Hot Date",SummerNightsStrawburst:"Strawburst",SummerNightsExplodeONut:"Explode-o-nut",SummerNightsVasebreaker:"Rompejarrones",StpatrickCaulipower:"Caulipower",Parsnip:"Parsnip"};
function bannerOptions(){const n=$("#evhol").value,v=$("#v66").checked?"6.6":"4.5",h=(S.events.holidays[v]||[]).find(x=>x.name==n),cur=$("#evbanner").value;
 $("#evbanner").innerHTML='<option value="">Variada (la de cada día)</option>'+((h&&h.banners)||[]).map(b=>'<option value="'+esc(b)+'">'+esc(BANNER_PLANTS[b]||b.replace(/^(Feastivus|Easter|Valentines|SummerNights|Stpatrick|Birthday)/,"")||b)+'</option>').join("");
 if([...$("#evbanner").options].some(o=>o.value==cur))$("#evbanner").value=cur}
function artInfo(){bannerOptions();const n=$("#evhol").value,H=S.events.holidays,out=[];["6.6","4.5"].forEach(v=>{if(!$(v=="6.6"?"#v66":"#v45").checked)return;const h=(H[v]||[]).find(x=>x.name==n);if(!h)return;
 out.push(verLabel(v)+": "+(h.artOk?"arte completo":"arte incompleto ("+h.art[0]+"/"+h.art[1]+" imágenes) → se verá con el banner y las piñatas genéricas")+" · "+h.templateDays+" días de niveles originales")});$("#evart").textContent=out.join("  |  ")}
["#v66","#v45"].forEach(s=>$(s).onchange=holidayOptions);$("#evhol").onchange=artInfo;
function renderEvents(){const E=S.events.events;const st={running:'<span class="pill run">en curso</span>',upcoming:'<span class="pill">próximo</span>',ended:'<span class="pill">terminado</span>'};
 $("#evtab").innerHTML="<tr><th>Fiesta</th><th>Versiones</th><th>Desde</th><th>Hasta</th><th>Días</th><th>Estado</th><th>Nota</th><th></th></tr>"+(E.length?E.map(e=>{const h=(S.events.holidays[e.versions[0]]||[]).find(x=>x.name==e.holiday);
 return "<tr><td>"+esc(h?h.label:e.holiday)+"</td><td>"+e.versions.map(verLabel).join(", ")+"</td><td>"+e.startUtc+"</td><td>"+e.endUtc+"</td><td>"+e.days+"</td><td>"+st[e.state]+"</td><td>"+esc(e.note)+'</td><td><button class="s" data-ed="'+esc(e.id)+'">Editar</button> <button class="x" data-del="'+esc(e.id)+'">Borrar</button></td></tr>'}).join(""):'<tr><td colspan="8" class="mut">No hay eventos: el juego no muestra ninguno.</td></tr>');
 document.querySelectorAll("[data-del]").forEach(b=>b.onclick=async()=>{if(!confirm("¿Borrar este evento?"))return;const [c,j]=await api("/admin/api/events",{method:"POST",body:JSON.stringify({action:"delete",event:{id:b.dataset.del}})});msg("#evmsg",j,"Evento borrado.");if(j.ok){S.events=j;renderEvents();renderCdnSoon()}});
 document.querySelectorAll("[data-ed]").forEach(b=>b.onclick=()=>{const e=S.events.events.find(x=>x.id==b.dataset.ed);editing=e.id;$("#v66").checked=e.versions.includes("6.6");$("#v45").checked=e.versions.includes("4.5");holidayOptions();$("#evhol").value=e.holiday;$("#evstart").value=e.startUtc;$("#evdays").value=e.days;$("#evnote").value=e.note;$("#evforce").checked=!!e.forceArt;artInfo();$("#evbanner").value=e.banner||"";$("#evformtitle").textContent="Editar evento";$("#evcancel").style.display=""});
 if(!$("#evstart").value)$("#evstart").value=new Date().toISOString().slice(0,10);holidayOptions()}
$("#evcancel").onclick=()=>{editing=null;$("#evformtitle").textContent="Nuevo evento";$("#evcancel").style.display="none"};
$("#evsave").onclick=async()=>{const versions=[];if($("#v66").checked)versions.push("6.6");if($("#v45").checked)versions.push("4.5");
 const ev={id:editing||undefined,versions,holiday:$("#evhol").value,start:$("#evstart").value,days:parseInt($("#evdays").value,10),note:$("#evnote").value,forceArt:$("#evforce").checked,banner:$("#evbanner").value};
 const [c,j]=await api("/admin/api/events",{method:"POST",body:JSON.stringify({action:editing?"update":"add",event:ev})});msg("#evmsg",j,"Guardado. Los jugadores lo verán al abrir el juego.");if(j.ok){S.events=j;$("#evcancel").onclick();renderEvents();renderCdnSoon()}};
// ---- battlez
function lsOptions(sel){let o="";for(let i=1;i<=27;i++)o+='<option'+(i==sel?" selected":"")+'>'+i+'</option>';return o}
function bzPlantEdit(id){const t=S.battlez.tournaments.find(x=>x.id==id),td=document.querySelector('[data-bzplant="'+id+'"]');
 td.innerHTML='<select class="bzsel"><option value="">La del nivel</option>'+(S.battlez.plants||[]).map(p=>'<option'+(p==t.plant?" selected":"")+'>'+esc(p)+'</option>').join("")+'</select> <button class="b" style="padding:4px 10px">Guardar</button> <button class="x">Cancelar</button>';
 const [sel,ok,no]=[td.querySelector("select"),td.querySelector(".b"),td.querySelector(".x")];no.onclick=()=>renderBz();
 ok.onclick=async()=>{ok.disabled=true;const [c,j]=await api("/joust/admin/schedule",{method:"POST",body:JSON.stringify({setPlant:{id:id,plant:sel.value}})});
  msg("#bzmsg",j,"Planta del torneo "+id+" guardada"+(t.state=="running"?": los jugadores la tendrán en su siguiente partida.":"."));if(j.ok){S.battlez=j}renderBz()}}
function renderBz(){const B=S.battlez;const cur=(B.tournaments||[]).find(t=>t.state=="running");
 $("#bzcurplant").innerHTML='<option value="=">Sin cambios ('+esc((cur&&cur.plant)||"la del nivel")+')</option><option value="">La del nivel</option>'+(B.plants||[]).map(p=>'<option>'+esc(p)+'</option>').join("");$("#bzinfo").textContent="Torneo actual: "+B.current+" · el calendario llega hasta "+B.lastEnds.slice(0,10)+(B.isDefault?" · calendario semanal por defecto":"");
 $("#bztab").innerHTML="<tr><th>#</th><th>Estado</th><th>Inicio (UTC)</th><th>Fin (UTC)</th><th>Días</th><th>Nivel</th><th>Planta obligatoria</th><th>Liga</th><th>Coronas</th><th>Nota</th></tr>"+B.tournaments.map(t=>"<tr><td>"+t.id+"</td><td>"+({ended:"terminado",running:'<span class="pill run">en curso</span>',upcoming:"próximo"})[t.state]+"</td><td>"+t.start.replace("T"," ").slice(0,16)+"</td><td>"+t.end.replace("T"," ").slice(0,16)+"</td><td>"+t.days+"</td><td>"+t.levelSet+"</td><td data-bzplant=\""+t.id+"\">"+esc(t.plant||"la del nivel")+(t.state!="ended"?' <button class="s" style="padding:2px 8px;margin-left:6px" data-bzedit="'+t.id+'">Editar</button>':"")+"</td><td>"+t.leaderboard.replace("Leaderboard_","")+"</td><td>"+t.crownSet.replace("CrownSet_","")+"</td><td>"+esc(t.note)+"</td></tr>").join("");
 document.querySelectorAll("[data-bzedit]").forEach(b=>b.onclick=()=>bzPlantEdit(+b.dataset.bzedit))}
$("#bzadd").onclick=()=>{const d=document.createElement("div");d.className="row";d.innerHTML='<label>Días<input type="number" min="0.1" step="0.5" value="3" style="width:80px" class="bd"></label><label>Nivel (LevelSet)<select class="bl">'+lsOptions(1)+'</select></label><label>Planta obligatoria<select class="bp"><option value="">La del nivel</option>'+(S.battlez.plants||[]).map(p=>'<option>'+esc(p)+'</option>').join("")+'</select></label><label>Liga<select class="bb"><option>Leaderboard_Normal</option><option>Leaderboard_Fast</option><option>Leaderboard_Playtest</option></select></label><label>Coronas<select class="bc"><option>CrownSet_Normal</option><option>CrownSet_High</option></select></label><label>Nota<input class="bn"></label><button class="x">Quitar</button>';d.querySelector("button").onclick=()=>d.remove();$("#bzrows").appendChild(d)};
function bzBody(){const b={keepStarted:true,tournaments:[]};const e=$("#bzend").value;if(e)b.currentEnd=e+":00Z";if($("#bzcurplant").value!="=")b.currentPlant=$("#bzcurplant").value;
 document.querySelectorAll("#bzrows .row").forEach(r=>b.tournaments.push({length:Math.round(parseFloat(r.querySelector(".bd").value)*86400),levelSet:parseInt(r.querySelector(".bl").value,10),leaderboard:r.querySelector(".bb").value,crownSet:r.querySelector(".bc").value,note:r.querySelector(".bn").value,plant:r.querySelector(".bp").value}));
 if($("#bzweekly").checked)b.repeat={length:"7d",count:520};return b}
async function bzSend(dry){const [c,j]=await api("/joust/admin/schedule"+(dry?"?dryRun=1":""),{method:"POST",body:JSON.stringify(bzBody())});msg("#bzmsg",j,dry?"Correcto (no guardado).":"Calendario guardado. Los jugadores lo verán al reiniciar el juego.");if(j.ok&&!dry){S.battlez=j;renderBz();$("#bzrows").innerHTML="";$("#bzend").value=""}}
$("#bztest").onclick=()=>bzSend(true);$("#bzsave").onclick=()=>bzSend(false);
// ---- news
function newsRow(n){const d=document.createElement("div");d.className="card";d.style.background="var(--bg)";n=n||{date:new Date().toISOString().slice(0,10),es:"",en:"",icon:"IMAGE_UI_MAINMENU_MM_NEWSICON"};
 d.innerHTML='<div class="row"><label>Fecha<input type="date" class="nd" value="'+esc(n.date)+'"></label><label>Icono (id de imagen del juego)<input class="ni" value="'+esc(n.icon)+'" style="min-width:280px"></label><button class="x">Quitar</button></div><div class="row"><label style="flex:1">Imagen propia (dirección)<input class="nb" value="'+esc(n.banner||"")+'" placeholder="sube una imagen o pega su dirección" style="width:100%"></label><label>Subir PNG/JPG<input type="file" class="nf" accept="image/png,image/jpeg"></label></div><div class="nprev"></div><label class="mut">Texto en español<textarea class="ne">'+esc(n.es)+'</textarea></label><label class="mut">Texto en inglés (resto de idiomas)<textarea class="nn">'+esc(n.en)+'</textarea></label>';
 d.querySelector("button").onclick=()=>d.remove();
 const prev=()=>{const u=d.querySelector(".nb").value;d.querySelector(".nprev").innerHTML=u?'<img src="'+esc(u)+'" style="max-width:100%;max-height:160px;border-radius:8px;margin:4px 0 8px">':""};
 d.querySelector(".nb").oninput=prev;prev();
 d.querySelector(".nf").onchange=async ev=>{const f=ev.target.files[0];if(!f)return;const [c,j]=await api("/admin/api/image/"+encodeURIComponent(f.name),{method:"POST",body:f,headers:{"Content-Type":f.type}});
  if(j.ok){d.querySelector(".nb").value=j.image.url;prev();S.cdn=j}else msg("#nwmsg",j,"")};
 $("#nwrows").appendChild(d)}
function renderBanner(){const M=S.cdn.menuBanner;
 $("#mbprev").innerHTML=M.images.length?M.images.map((im,i)=>'<div style="width:300px"><div style="width:100%;aspect-ratio:1554/538;border-radius:8px;background:#000 url('+esc(im.url)+') center/100% 100%"></div>'+(im.en?'<span class="pill">+ versión en inglés</span>':'')+'<div class="row" style="margin:4px 0 0"><label>Al pulsarlo<select data-mbact="'+i+'">'+M.actions.map(a=>'<option value="'+esc(a)+'"'+(a==im.action?" selected":"")+'>'+esc(({"":"Nada","deeplink:joust":"Ir a Batallaz","deeplink:quests":"Ir a las misiones"})[a]||a.replace("deeplink:","Ir al mundo "))+'</option>').join("")+'</select></label>'+(i?'<button class="s" data-mbup="'+i+'">◀ Antes</button>':'')+'<button class="s" data-mbtext="'+i+'">Poner el texto de abajo</button><button class="x" data-mbdel="'+i+'">Quitar</button></div></div>').join(""):'<span class="mut">Ahora se ve el cartel del juego.</span>';
 $("#mbint").value=M.interval;
 document.querySelectorAll("[data-mbdel]").forEach(b=>b.onclick=async()=>{if(!confirm("¿Quitar esta imagen del cartel?"))return;const [c,j]=await api("/admin/api/menu-banner-delete/"+b.dataset.mbdel,{method:"POST"});msg("#mbmsg",j,"Imagen quitada.");if(j.ok){S.cdn=j;renderBanner();renderCdn()}});
 document.querySelectorAll("[data-mbact]").forEach(s=>s.onchange=async()=>{const [c,j]=await api("/admin/api/menu-banner-action/"+s.dataset.mbact,{method:"POST",body:JSON.stringify({action:s.value})});msg("#mbmsg",j,"Acción guardada.");if(j.ok){S.cdn=j}});
 document.querySelectorAll("[data-mbtext]").forEach(b=>b.onclick=async()=>{const i=+b.dataset.mbtext;b.disabled=true;
  try{const r=await fetch("/admin/api/menu-banner-src/"+i,{headers:{"X-Admin-Key":KEY}});if(!r.ok)throw 0;const src=await r.blob();
   const im=S.cdn.menuBanner.images[i];const j=await uploadComposed(src,i,!im.src||im.srcComposed);msg("#mbmsg",j,"Texto puesto en la imagen "+(i+1)+".");if(j.ok){S.cdn=j;renderBanner();renderCdn()}}
  catch(e){msg("#mbmsg",{ok:false,errors:["No se pudo rehacer la imagen"]},"")}b.disabled=false});
 document.querySelectorAll("[data-mbup]").forEach(b=>b.onclick=async()=>{const [c,j]=await api("/admin/api/menu-banner-up/"+b.dataset.mbup,{method:"POST"});if(j.ok){S.cdn=j;renderBanner()}})}
$("#mbsave").onclick=async()=>{const [c,j]=await api("/admin/api/menu-banner-config",{method:"POST",body:JSON.stringify({interval:parseInt($("#mbint").value,10)||8,texts:{on:false}})});msg("#mbmsg",j,"Guardado.");if(j.ok){S.cdn=j;renderBanner()}};
// Title and subtitle drawn into the picture, in a chunky font with a dark outline like the game's banners.
function fitFont(g,text,size,maxW,family){let s=size;do{g.font=s+"px "+family;if(g.measureText(text).width<=maxW)break;s-=2}while(s>18);return s}
let GAME_FONT=null;
async function gameFont(){if(GAME_FONT!==null)return GAME_FONT;GAME_FONT=false;
 try{const r=await fetch("/admin/api/font/menu",{headers:{"X-Admin-Key":KEY}});if(r.ok){const f=new FontFace("PvZ2Menu",await r.arrayBuffer());await f.load();document.fonts.add(f);GAME_FONT=true}}catch(e){}
 return GAME_FONT}
function drawTexts(g,W,H,title,sub){const fam=(GAME_FONT?'"PvZ2Menu", ':'')+'"Lilita One", "Arial Black", sans-serif',pad=44,pos=$("#mbpos").value,center=pos[1]=="c",maxW=W-pad*2;
 g.textAlign=center?"center":"left";g.textBaseline="alphabetic";g.lineJoin="round";const x=center?W/2:pad;
 const ts=title?fitFont(g,title,96,maxW,fam):0,ss=sub?fitFont(g,sub,54,maxW,fam):0;
 let y=pos[0]=="t"?pad+ts*0.85:H-pad-(sub?ss*1.15:0);
 const line=(t,size,col,yy)=>{g.font=size+"px "+fam;g.lineWidth=Math.max(6,size*0.16);g.strokeStyle="#2a0f14";g.strokeText(t,x,yy);g.fillStyle=col;g.fillText(t,x,yy)};
 if(title)line(title,ts,$("#mbtcol").value,y);if(sub)line(sub,ss,$("#mbscol").value,title?y+ss*1.25:(pos[0]=="t"?pad+ss*0.85:H-pad))}
// Each picture is composed here at the game's own 1554x538 (PNG, so the frame's rounded corners stay clear).
function rrect(g,x,y,w,h,r){g.beginPath();g.moveTo(x+r,y);g.arcTo(x+w,y,x+w,y+h,r);g.arcTo(x+w,y+h,x,y+h,r);g.arcTo(x,y+h,x,y,r);g.arcTo(x,y,x+w,y,r);g.closePath()}
async function composeBanner(f,title,sub){await gameFont();try{await document.fonts.load('96px "Lilita One"')}catch(e){}const img=await new Promise((ok,ko)=>{const i=new Image();i.onload=()=>ok(i);i.onerror=ko;i.src=URL.createObjectURL(f)});
 const W=1554,H=538,cv=document.createElement("canvas");cv.width=W;cv.height=H;const g=cv.getContext("2d");const iw=img.naturalWidth,ih=img.naturalHeight;
 const cover=Math.max(W/iw,H/ih),fit=Math.min(W/iw,H/ih),frame=$("#mbframe").checked,R=26,B=9;
 if(frame){rrect(g,0,0,W,H,R);g.save();g.clip()}
 if($("#mbfit").value=="stretch"){g.drawImage(img,0,0,W,H)}
 else if($("#mbfit").value=="cover"){g.drawImage(img,(W-iw*cover)/2,(H-ih*cover)/2,iw*cover,ih*cover)}
 else{if($("#mbbg").value=="blur"){g.filter="blur(40px) brightness(0.75)";g.drawImage(img,(W-iw*cover*1.1)/2,(H-ih*cover*1.1)/2,iw*cover*1.1,ih*cover*1.1);g.filter="none"}else{g.fillStyle=$("#mbcolor").value;g.fillRect(0,0,W,H)}
  g.drawImage(img,(W-iw*fit)/2,(H-ih*fit)/2,iw*fit,ih*fit)}
 if(title||sub)drawTexts(g,W,H,title||"",sub||"");
 if(frame){g.restore();rrect(g,B/2,B/2,W-B,H-B,R-B/2);g.lineWidth=B;g.strokeStyle="#fff";g.stroke()}
 return await new Promise(ok=>cv.toBlob(ok,"image/png"))}
// Composes the Spanish (and, with English text, the English) picture from `src` and stores it in slot `slot`
// (null = a new picture). `asIs`: the source is an already composed picture (no original kept) -- stretch it
// back over the frame and draw no second frame.
async function uploadComposed(src,slot,asIs){const te=$("#mbt_es").value.trim(),se=$("#mbs_es").value.trim(),tn=$("#mbt_en").value.trim(),sn=$("#mbs_en").value.trim();
 const fit=$("#mbfit").value,frame=$("#mbframe").checked;if(asIs){$("#mbfit").value="stretch";$("#mbframe").checked=false}
 let es,en=null;try{es=await composeBanner(src,te,se);if((tn||sn)&&(tn!=te||sn!=se))en=await composeBanner(src,tn,sn)}finally{$("#mbfit").value=fit;$("#mbframe").checked=frame}
 let c,j;if(slot==null){[c,j]=await api("/admin/api/menu-banner",{method:"POST",body:es,headers:{"Content-Type":"image/png"}});if(!j.ok)return j;slot=j.menuBanner.images.length-1;
  if(!asIs)[c,j]=await api("/admin/api/menu-banner-src/"+slot,{method:"POST",body:src,headers:{"Content-Type":src.type||"image/png"}})}
 else{if(asIs&&!S.cdn.menuBanner.images[slot].src){[c,j]=await api("/admin/api/menu-banner-src/"+slot+"?composed=1",{method:"POST",body:src,headers:{"Content-Type":src.type||"image/png"}});if(!j.ok)return j}
  [c,j]=await api("/admin/api/menu-banner-replace/"+slot,{method:"POST",body:es,headers:{"Content-Type":"image/png"}});if(!j.ok)return j}
 if(en)[c,j]=await api("/admin/api/menu-banner-en/"+slot,{method:"POST",body:en,headers:{"Content-Type":"image/png"}});return j}
$("#mbtextall").onclick=async()=>{const b=$("#mbtextall"),n=S.cdn.menuBanner.images.length;if(!n){msg("#mbmsg",{ok:false,errors:["Primero añade una imagen"]},"");return}b.disabled=true;let j={ok:true};
 for(let i=0;i<n&&j.ok;i++){$("#mbmsg").className="msg";$("#mbmsg").textContent="Imagen "+(i+1)+" de "+n+"...";
  try{const r=await fetch("/admin/api/menu-banner-src/"+i,{headers:{"X-Admin-Key":KEY}});if(!r.ok)throw 0;const im=S.cdn.menuBanner.images[i];j=await uploadComposed(await r.blob(),i,!im.src||im.srcComposed);if(j.ok)S.cdn=j}catch(e){j={ok:false,errors:["No se pudo rehacer la imagen "+(i+1)]}}}
 msg("#mbmsg",j,"Texto puesto en "+n+(n==1?" imagen.":" imágenes."));renderBanner();renderCdn();b.disabled=false};
$("#mbfile").onchange=async ev=>{const src=ev.target.files[0];if(!src)return;let j;
 try{j=await uploadComposed(src,null,false)}catch(e){msg("#mbmsg",{ok:false,errors:["No se pudo leer la imagen"]},"");return}
 msg("#mbmsg",j,"Imagen añadida.");if(j.ok){S.cdn=j;renderBanner();renderCdn()}ev.target.value=""};
function renderNews(){renderBanner();const R=S.newsReleases||{};$("#nwrel").checked=!!R.on;$("#nwrelcount").value=R.count||5;
 $("#nwrelinfo").textContent=R.fetched?("Leído de GitHub: "+R.fetched.replace("T"," ").slice(0,16)+" UTC · "+(R.latest||[]).join(" · ")):"Se comprueba GitHub cada hora.";$("#nwrows").innerHTML="";(S.news||[]).forEach(newsRow);if(!S.news.length)$("#nwrows").innerHTML='<div class="mut" id="nwnone">No hay noticias.</div>'}
$("#nwadd").onclick=()=>{const n=$("#nwnone");if(n)n.remove();newsRow()};
$("#nwrelsave").onclick=async()=>{const [c,j]=await api("/admin/api/news",{method:"POST",body:JSON.stringify({releases:{on:$("#nwrel").checked,count:parseInt($("#nwrelcount").value,10)||5,refresh:true}})});
 msg("#nwmsg",j,"Noticias de las versiones actualizadas.");if(j.ok){S.news=j.news;S.newsReleases=j.releases;renderNews();renderCdnSoon()}};
$("#nwsave").onclick=async()=>{const news=[...document.querySelectorAll("#nwrows .card")].map(d=>({date:d.querySelector(".nd").value,icon:d.querySelector(".ni").value,es:d.querySelector(".ne").value,en:d.querySelector(".nn").value,banner:d.querySelector(".nb").value}));
 const [c,j]=await api("/admin/api/news",{method:"POST",body:JSON.stringify({news})});msg("#nwmsg",j,"Noticias guardadas.");if(j.ok){S.news=j.news;S.newsReleases=j.releases;renderNews();renderCdnSoon()}};
// ---- sponsors
const spNames=()=>$("#spnames").value.split("\n").map(x=>x.trim()).filter(Boolean);
function spCount(){const n=spNames().length;$("#spcount").textContent=n==1?"1 nombre":n+" nombres"}
function renderSp(){$("#spnames").value=(S.sponsors||[]).join("\n");spCount()}
$("#spnames").oninput=spCount;
$("#spsave").onclick=async()=>{const [c,j]=await api("/admin/api/sponsors",{method:"POST",body:JSON.stringify({names:spNames()})});msg("#spmsg",j,"Guardado: los jugadores lo verán la próxima vez que abran el juego.");if(j.ok){S.sponsors=j.sponsors;renderSp();renderCdnSoon()}};
// ---- cdn
async function renderCdnSoon(){const [c,j]=await api("/admin/api/state");if(j.ok){S.cdn=j.cdn;renderCdn()}}
function renderCdn(){const C=S.cdn;$("#cdntab").innerHTML="<tr><th>Archivo</th><th>Tamaño</th><th></th><th></th></tr>"+(C.files.length?C.files.map(f=>"<tr><td>"+esc(f.name)+"</td><td>"+(f.size/1024).toFixed(1)+" KB</td><td>"+(f.managed?'<span class="pill">automático</span>':"")+'</td><td><button class="s" data-open="'+esc(f.name)+'">Abrir</button> <button class="x" data-rm="'+esc(f.name)+'">Borrar</button></td></tr>').join(""):'<tr><td colspan="4" class="mut">Ninguno: el juego usa los del OBB.</td></tr>');
 $("#cdnorig").innerHTML='<option value="">—</option>'+C.originals.map(n=>'<option>'+esc(n)+'</option>').join("");
 document.querySelectorAll("[data-open]").forEach(b=>b.onclick=()=>openFile("/admin/api/cdn/"+b.dataset.open,b.dataset.open));
 document.querySelectorAll("[data-rm]").forEach(b=>b.onclick=async()=>{if(!confirm("¿Borrar "+b.dataset.rm+"? El juego volverá a usar el del OBB."))return;const [c,j]=await api("/admin/api/cdn-delete/"+b.dataset.rm,{method:"POST"});msg("#cdnmsg",j,"Borrado.");if(j.ok){S.cdn=j;renderCdn()}})}
async function openFile(url,name){const [c,j]=await api(url);if(!j.ok){msg("#cdnmsg",j,"");return}$("#cdnname").value=name;
 if(j.binary){$("#cdntext").value="";msg("#cdnmsg",{ok:false,errors:["Este archivo está en RTON (binario, "+j.size+" bytes): carga su original para editarlo como texto."]},"")}else{$("#cdntext").value=j.text;$("#cdnmsg").textContent=""}}
$("#cdnload").onclick=()=>{const n=$("#cdnorig").value;if(n)openFile("/admin/api/original/"+n,n)};
$("#cdnsave").onclick=async()=>{const n=$("#cdnname").value.trim().toLowerCase();if(!n)return;const [c,j]=await api("/admin/api/cdn/"+n,{method:"POST",body:$("#cdntext").value,headers:{"Content-Type":"application/json"}});msg("#cdnmsg",j,"Guardado: los jugadores lo recibirán al abrir el juego.");if(j.ok){S.cdn=j;renderCdn()}};
if(KEY)load();
</script></body></html>
""".replace("<script>", "<script nonce=%s>" % SCRIPT_NONCE_MARK, 1)


class SaveHandler(BaseHTTPRequestHandler):
    def _client_ip(self):
        """The client's address for rate limits. CF-Connecting-IP / X-Forwarded-For are only believed from a
        trusted proxy (see TRUSTED_PROXIES): anyone else could put a new fake address in every request."""
        peer = self.client_address[0]
        if not peer_is_trusted_proxy(peer):
            return peer
        cf_ip = self.headers.get("CF-Connecting-IP")
        if cf_ip:
            return cf_ip.strip()
        xff = self.headers.get("X-Forwarded-For")
        if xff:
            return xff.split(",")[0].strip()
        return peer

    def _check_rate_limit(self, kind="saves", max_req=RATE_LIMIT_MAX_REQ) -> bool:
        key = (kind, self._client_ip())
        now = time.time()
        with JOUST_LOCK:
            bucket = [t for t in RATE_BUCKETS.get(key, []) if now - t < RATE_LIMIT_WINDOW]
            if len(bucket) >= max_req:
                RATE_BUCKETS[key] = bucket
                return False
            bucket.append(now)
            RATE_BUCKETS[key] = bucket
        return True

    def _joust(self, method):
        """/joust/v1/<route>: Battlez for the Discord account in X-Discord-Id + Authorization."""
        if not self._check_rate_limit("joust", JOUST_RATE_MAX_REQ):
            self._send_json(429, {"error": "rate_limit_exceeded"})
            return
        route = self.path.split("?", 1)[0][len("/joust/v1/"):].strip("/")
        discord_id = self.headers.get("X-Discord-Id", "").strip()
        auth = self.headers.get("Authorization", "").strip()
        name = None
        if VALID_ID_RE.match(discord_id) and auth.lower().startswith("bearer "):
            claimed = urllib.parse.unquote(self.headers.get("X-Discord-Name", "")).strip()
            name = discord_user_name(auth[7:].strip(), discord_id, claimed)
            claimed_avatar = self.headers.get("X-Discord-Avatar", "").strip()
            if name is not None and re.fullmatch(r"(a_)?[0-9a-f]{32}", claimed_avatar):
                # Same rule as the name: only for an account verified by its token, and only when the
                # avatar could not be read from Discord itself.
                with JOUST_LOCK:
                    for entry in TOKEN_CACHE.values():
                        if entry.get("id") == discord_id and not entry.get("avatar"):
                            entry["avatar"] = discord_avatar_url(discord_id, claimed_avatar)
        if name is None:
            self._send_json(401, {"ErrorCode": "INVALID_PLAYER_ID"})
            return
        body = {}
        if method == "POST":
            length = int(self.headers.get("Content-Length", "0") or 0)
            if length < 0 or length > 1024 * 1024:
                self._send_json(413, {"error": "invalid_payload_size"})
                return
            try:
                # The game's request body can carry a stray byte or a NUL after the JSON value
                # (older ports sent them): read the first value and ignore what follows it.
                raw = self.rfile.read(length).decode("utf-8", "replace").strip("\x00 \r\n\t")
                # winRatio is score / rival score: against a rival who gave up at 0 the game writes inf or
                # nan, which is not JSON. Read those as 0 (the live result is decided by the server anyway).
                raw = re.sub(r'(?<=[:,\[])\s*-?(?:inf(?:inity)?|nan)\b', '0', raw, flags=re.IGNORECASE)
                body = json.JSONDecoder().raw_decode(raw)[0] if raw else {}
                if not isinstance(body, dict):
                    body = {}
            except Exception:
                self._send_json(400, {"error": "invalid_json"})
                return
        battlez_mode = self.headers.get("X-Battlez-Mode", "live").strip().lower()
        code, out = joust_handle(route, discord_id, name, body, battlez_mode=battlez_mode)
        self._send_json(code, out)

    def _friends(self, method):
        """/friends/v1/status (POST) and /friends/v1/list (GET), for the Discord account in X-Discord-Id +
        Authorization (same check as Battlez). Both answer with the list."""
        if not self._check_rate_limit("joust", JOUST_RATE_MAX_REQ):
            self._send_json(429, {"error": "rate_limit_exceeded"})
            return
        route = self.path.split("?", 1)[0][len("/friends/v1/"):].strip("/")
        discord_id = self.headers.get("X-Discord-Id", "").strip()
        auth = self.headers.get("Authorization", "").strip()
        name = None
        if VALID_ID_RE.match(discord_id) and auth.lower().startswith("bearer "):
            claimed = urllib.parse.unquote(self.headers.get("X-Discord-Name", "")).strip()
            name = discord_user_name(auth[7:].strip(), discord_id, claimed)
        if name is None:
            self._send_json(401, {"error": "unauthorized_discord_token"})
            return
        body = {}
        if method == "POST":
            length = int(self.headers.get("Content-Length", "0") or 0)
            if length < 0 or length > 64 * 1024:
                self._send_json(413, {"error": "invalid_payload_size"})
                return
            try:
                raw = self.rfile.read(length).decode("utf-8", "replace").strip("\x00 \r\n\t")
                body = json.JSONDecoder().raw_decode(raw)[0] if raw else {}
            except Exception:
                body = {}
            if not isinstance(body, dict):
                body = {}
        code, text = 200, None
        if method == "POST" and route == "status":
            friends_status(discord_id, name, body)
        elif method == "POST" and route == "gift":
            code, text = gift_send(discord_id, name, str(body.get("to", "")))
        elif method == "POST" and route == "accept":
            code, _ = friend_respond(discord_id, str(body.get("from", "")), True, str(body.get("code", "")))
        elif method == "POST" and route == "reject":
            code, _ = friend_respond(discord_id, str(body.get("from", "")), False)
        elif method == "POST" and route == "remove":
            code, _ = friend_remove(discord_id, str(body.get("id", "")))
        elif method == "POST" and route == "request":
            code, text = friend_request(discord_id, str(body.get("to", "")))
        elif method == "GET" and route == "invite-code":
            text = invite_code_for(discord_id)
        elif method == "GET" and route == "gifts":
            text = gifts_tsv(discord_id)
        elif method == "POST" and route == "ack":
            gifts_ack(discord_id, body.get("ids"))
            text = "ok"
        elif not (method == "GET" and route == "list"):
            self._send_json(404, {"error": "not_found"})
            return
        out = (friends_tsv(discord_id) if text is None else text).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Content-Length", str(len(out)))
        self.end_headers()
        self.wfile.write(out)

    def end_headers(self):
        self.send_header("X-Content-Type-Options", "nosniff")
        super().end_headers()

    def _send_html(self, text):
        """Our own pages. The policy lets only the <script> blocks this server wrote run (by nonce), so text that
        slipped into a page could not, and no other site may show them in a frame."""
        nonce = secrets.token_urlsafe(16)
        body = text.replace(SCRIPT_NONCE_MARK, nonce).encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Security-Policy",
                         "default-src 'none'; script-src 'nonce-%s'; "
                         "style-src 'unsafe-inline' https://fonts.googleapis.com; font-src https://fonts.gstatic.com; "
                         "img-src 'self' https: blob: data:; "
                         "connect-src 'self' http://127.0.0.1:%d; "
                         "form-action 'self'; base-uri 'none'; frame-ancestors 'none'" % (nonce, INVITE_LOCAL_PORT))
        self.send_header("X-Frame-Options", "DENY")
        self.send_header("Referrer-Policy", "no-referrer")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _query(self):
        return urllib.parse.parse_qs(self.path.split("?", 1)[1] if "?" in self.path else "")

    def _admin_ok(self):
        """The admin routes need the key in <data dir>/_admin_key, sent in the X-Admin-Key header (never in the
        URL, where it would end up in proxy logs and browser history; no file = disabled). Answers the request
        itself when the key is wrong."""
        if not self._check_rate_limit("joust", JOUST_RATE_MAX_REQ):
            self._send_json(429, {"error": "rate_limit_exceeded"})
            return False
        key = self.headers.get("X-Admin-Key", "").strip()
        try:
            with open(os.path.join(DATA_DIR, "_admin_key"), "r", encoding="utf-8") as f:
                expected = f.read().strip()
        except OSError:
            expected = ""
        if len(expected) < 16 or not secrets.compare_digest(key, expected):
            self._send_json(403, {"error": "forbidden"})
            return False
        return True

    def _draper(self, path, body):
        """Stand-in for draper.popcap.com (the port forwards it here): the main menu carousel; anything else
        is "not found", which the game treats as Draper being unreachable, as before."""
        if not self._check_rate_limit("joust", JOUST_RATE_MAX_REQ):
            self._send_json(429, {"error": "rate_limit_exceeded"})
            return
        if path.endswith("/menu_carousel"):
            self._send_json(200, draper_carousel(path, body))
            return
        self._send_json(404, {"error": "not_found"})

    def _achievements_report(self):
        """POST /achievements/v1/report {"game", "unlocked": [ids]} as the Discord account in X-Discord-Id +
        Authorization (the token is checked like Battlez's)."""
        if not self._check_rate_limit("achievements", ACH_RATE_MAX_REQ):
            self._send_json(429, {"error": "rate_limit_exceeded"})
            return
        discord_id = self.headers.get("X-Discord-Id", "").strip()
        auth = self.headers.get("Authorization", "").strip()
        length = int(self.headers.get("Content-Length", "0") or 0)
        if length <= 0 or length > 65536:
            self._send_json(413 if length > 0 else 400, {"error": "bad_body"})
            return
        raw = self.rfile.read(length)
        if not VALID_ID_RE.match(discord_id) or not auth.lower().startswith("bearer ") or \
                discord_user_name(auth[7:].strip(), discord_id) is None:
            self._send_json(401, {"error": "not_signed_in"})
            return
        try:
            body, _ = json.JSONDecoder().raw_decode(raw.decode("utf-8", "replace").strip())
        except ValueError:
            body = None
        if not isinstance(body, dict):
            self._send_json(400, {"error": "bad_json"})
            return
        code, answer = ach_report(discord_id, body)
        self._send_json(code, answer)

    def do_POST(self):
        if self.path.split("?", 1)[0] == "/achievements/v1/report":
            self._achievements_report()
            return
        if self.path.startswith("/joust/v1/"):
            self._joust("POST")
            return
        if self.path.split("?", 1)[0].startswith("/draper/"):
            length = int(self.headers.get("Content-Length", "0") or 0)
            body = self.rfile.read(min(max(length, 0), 65536)) if length > 0 else b""
            self._draper(self.path.split("?", 1)[0].rstrip("/"), body)
            return
        if self.path.split("?", 1)[0].startswith("/admin/api/"):
            # The panel's changes: events, news, CDN files (save / delete).
            if not self._admin_ok():
                return
            what = self.path.split("?", 1)[0][len("/admin/api/"):]
            length = int(self.headers.get("Content-Length", "0") or 0)
            if length < 0 or length > CDN_MAX_BYTES:
                self._send_json(413, {"ok": False, "errors": ["too big"]})
                return
            raw = self.rfile.read(length) if length else b""
            if what == "sponsors":
                try:
                    names = json.loads(raw.decode("utf-8") or "{}").get("names")
                except (ValueError, AttributeError):
                    names = None
                with EVENTS_LOCK:
                    errors = sponsors_save(names)
                    out = {"ok": not errors, "errors": errors, "sponsors": sponsors_load()}
                self._send_json(400 if errors else 200, out)
                return
            if what == "menu-banner" or what.startswith("menu-banner-"):
                # The main menu banner (both versions): pictures shown in turn plus the two lines of text; the
                # port reads cdn/menu_banner.txt and the pictures it lists.
                with EVENTS_LOCK:
                    cfg = menu_banner_load()
                    if what == "menu-banner":
                        if not cdn_image_type(raw) or len(raw) > CDN_IMG_MAX:
                            self._send_json(400, {"ok": False, "errors": ["only PNG or JPG images up to 4 MB"]})
                            return
                        if len(cfg["images"]) >= MENU_BANNER_MAX_PICTURES:
                            self._send_json(400, {"ok": False, "errors": ["at most %d pictures" % MENU_BANNER_MAX_PICTURES]})
                            return
                        name = "menu_banner_%d.img" % int(time.time() * 1000)
                        os.makedirs(CDN_DIR, exist_ok=True)
                        with open(os.path.join(CDN_DIR, name) + ".tmp", "wb") as f:
                            f.write(raw)
                        os.replace(os.path.join(CDN_DIR, name) + ".tmp", os.path.join(CDN_DIR, name))
                        cfg["images"].append(name)
                    elif what.startswith("menu-banner-src/") or what.startswith("menu-banner-replace/"):
                        # src: the picture as uploaded (no text), kept unserved in cdn/_src/ so the text can be
                        # redrawn later; replace: a new composed picture for slot i (new name: no stale caches).
                        try:
                            i = int(what.rsplit("/", 1)[1])
                            name = cfg["images"][i]
                        except (ValueError, IndexError):
                            self._send_json(400, {"ok": False, "errors": ["no such picture"]})
                            return
                        if not cdn_image_type(raw) or len(raw) > CDN_IMG_MAX:
                            self._send_json(400, {"ok": False, "errors": ["only PNG or JPG images up to 4 MB"]})
                            return
                        src_dir = os.path.join(CDN_DIR, "_src")
                        os.makedirs(src_dir, exist_ok=True)
                        if what.startswith("menu-banner-src/"):
                            with open(os.path.join(src_dir, name), "wb") as f:
                                f.write(raw)
                            marker = os.path.join(src_dir, name + ".composed")
                            if self._query().get("composed", [""])[0] == "1":
                                open(marker, "w").close()
                            elif os.path.isfile(marker):
                                os.remove(marker)
                        else:
                            new = "menu_banner_%d.img" % int(time.time() * 1000)
                            with open(os.path.join(CDN_DIR, new) + ".tmp", "wb") as f:
                                f.write(raw)
                            os.replace(os.path.join(CDN_DIR, new) + ".tmp", os.path.join(CDN_DIR, new))
                            cfg["images"][i] = new
                            for key in ("actions", "en"):
                                if name in (cfg.get(key) or {}):
                                    cfg[key][new] = cfg[key].pop(name)
                            for ext in ("", ".composed"):
                                if os.path.isfile(os.path.join(src_dir, name + ext)):
                                    os.replace(os.path.join(src_dir, name + ext), os.path.join(src_dir, new + ext))
                            if os.path.isfile(os.path.join(CDN_DIR, name)):
                                os.remove(os.path.join(CDN_DIR, name))
                    elif what.startswith("menu-banner-en/"):
                        try:
                            i = int(what.rsplit("/", 1)[1])
                            name = cfg["images"][i]
                        except (ValueError, IndexError):
                            self._send_json(400, {"ok": False, "errors": ["no such picture"]})
                            return
                        if not cdn_image_type(raw) or len(raw) > CDN_IMG_MAX:
                            self._send_json(400, {"ok": False, "errors": ["only PNG or JPG images up to 4 MB"]})
                            return
                        old = (cfg.get("en") or {}).get(name)
                        en_name = "menu_banner_%d_en.img" % int(time.time() * 1000)
                        with open(os.path.join(CDN_DIR, en_name) + ".tmp", "wb") as f:
                            f.write(raw)
                        os.replace(os.path.join(CDN_DIR, en_name) + ".tmp", os.path.join(CDN_DIR, en_name))
                        cfg.setdefault("en", {})[name] = en_name
                        if old and os.path.isfile(os.path.join(CDN_DIR, old)):
                            os.remove(os.path.join(CDN_DIR, old))
                    elif what.startswith("menu-banner-delete/") or what.startswith("menu-banner-up/"):
                        try:
                            i = int(what.rsplit("/", 1)[1])
                            name = cfg["images"][i]
                        except (ValueError, IndexError):
                            self._send_json(400, {"ok": False, "errors": ["no such picture"]})
                            return
                        if what.startswith("menu-banner-delete/"):
                            cfg["images"].pop(i)
                            for n in (name, (cfg.get("en") or {}).pop(name, None), os.path.join("_src", name),
                                      os.path.join("_src", name + ".composed")):
                                if n and os.path.isfile(os.path.join(CDN_DIR, n)):
                                    os.remove(os.path.join(CDN_DIR, n))
                        elif i > 0:
                            cfg["images"][i - 1], cfg["images"][i] = cfg["images"][i], cfg["images"][i - 1]
                    elif what.startswith("menu-banner-action/"):
                        try:
                            i = int(what.rsplit("/", 1)[1])
                            name = cfg["images"][i]
                            act = json.loads(raw.decode("utf-8") or "{}").get("action", "")
                        except Exception:
                            self._send_json(400, {"ok": False, "errors": ["no such picture"]})
                            return
                        if act not in DRAPER_ACTIONS:
                            self._send_json(400, {"ok": False, "errors": ["unknown action"]})
                            return
                        cfg.setdefault("actions", {})[name] = act
                    elif what == "menu-banner-config":
                        try:
                            body = json.loads(raw.decode("utf-8") or "{}")
                            cfg["interval"] = max(2, min(600, int(body.get("interval", cfg["interval"]))))
                        except Exception:
                            self._send_json(400, {"ok": False, "errors": ["invalid settings"]})
                            return
                        t = body.get("texts") or {}
                        texts = {"on": bool(t.get("on"))}
                        errors = []
                        for lang, room in MENU_BANNER_TEXT_ROOM.items():
                            a, b = str(t.get("title_" + lang, ""))[:300], str(t.get("subtitle_" + lang, ""))[:300]
                            texts["title_" + lang], texts["subtitle_" + lang] = a, b
                            if texts["on"] and len((a + b).encode("utf-16-le")) // 2 > room:
                                errors.append("%s: the two lines may have %d characters together (now %d)"
                                              % (lang, room, len((a + b).encode("utf-16-le")) // 2))
                        if errors:
                            self._send_json(400, {"ok": False, "errors": errors})
                            return
                        cfg["texts"] = texts
                    else:
                        self._send_json(404, {"ok": False, "errors": ["unknown"]})
                        return
                    menu_banner_save(cfg)
                self._send_json(200, {"ok": True} | cdn_admin_list())
                return
            if what.startswith("image/") or what.startswith("image-delete/"):
                kind, name = what.split("/", 1)
                name = re.sub(r"[^a-z0-9_.-]+", "_", urllib.parse.unquote(name).lower()).strip("_.")[:80]
                base = name.rsplit(".", 1)[0] or "imagen"
                if kind == "image-delete":
                    if CDN_NAME_RE.match(name) and os.path.isfile(os.path.join(CDN_IMG_DIR, name)):
                        os.remove(os.path.join(CDN_IMG_DIR, name))
                    self._send_json(200, {"ok": True} | cdn_admin_list())
                    return
                t = cdn_image_type(raw)
                if not t or len(raw) > CDN_IMG_MAX:
                    self._send_json(400, {"ok": False, "errors": ["only PNG or JPG images up to 4 MB"]})
                    return
                name = "%s.%s" % (base, t[0])
                if not CDN_NAME_RE.match(name):
                    name = "imagen_%d.%s" % (int(time.time()), t[0])
                os.makedirs(CDN_IMG_DIR, exist_ok=True)
                with open(os.path.join(CDN_IMG_DIR, name) + ".tmp", "wb") as f:
                    f.write(raw)
                os.replace(os.path.join(CDN_IMG_DIR, name) + ".tmp", os.path.join(CDN_IMG_DIR, name))
                self._send_json(200, {"ok": True, "image": {"name": name, "url": PUBLIC_BASE_URL + "/cdn/img/" + name}}
                                | cdn_admin_list())
                return
            if what.startswith("cdn/") or what.startswith("cdn-delete/"):
                kind, name = what.split("/", 1)
                name = name.lower()
                if not CDN_NAME_RE.match(name) or name.startswith("joust_schedule.json"):
                    self._send_json(400, {"ok": False, "errors": ["bad name"]})
                    return
                fpath = os.path.join(CDN_DIR, name)
                if kind == "cdn-delete":
                    if os.path.isfile(fpath):
                        os.remove(fpath)
                    self._send_json(200, {"ok": True} | cdn_admin_list())
                    return
                if raw[:4] != b"RTON":
                    try:
                        json.loads(raw.decode("utf-8"))
                    except Exception as ex:
                        self._send_json(400, {"ok": False, "errors": ["not valid JSON: %s" % ex]})
                        return
                os.makedirs(CDN_DIR, exist_ok=True)
                if os.path.isfile(fpath):
                    os.makedirs(os.path.join(CDN_DIR, "_backup"), exist_ok=True)
                    shutil.copyfile(fpath, os.path.join(CDN_DIR, "_backup", "%s.%s" % (
                        name, time.strftime("%Y%m%d-%H%M%S", time.gmtime()))))
                with open(fpath + ".tmp", "wb") as f:
                    f.write(raw)
                os.replace(fpath + ".tmp", fpath)
                self._send_json(200, {"ok": True} | cdn_admin_list())
                return
            try:
                body = json.loads(raw.decode("utf-8") or "{}")
            except Exception as ex:
                self._send_json(400, {"ok": False, "errors": ["invalid JSON: %s" % ex]})
                return
            if what == "events":
                code, out = events_change(body)
            elif what == "news":
                code, out = news_save(body)
            else:
                code, out = 404, {"ok": False, "errors": ["unknown"]}
            self._send_json(code, out)
            return
        if self.path.split("?", 1)[0].rstrip("/") == "/joust/admin/schedule":
            # Admin: replaces the Battlez calendar (body = the table; {"useDefault": true} = back to the
            # weekly default; "keepStarted": true = keep what has started and append the posted tournaments).
            # ?dryRun=1 only validates. Answers 400 with "errors" for a table it refuses.
            if not self._admin_ok():
                return
            length = int(self.headers.get("Content-Length", "0") or 0)
            if length <= 0 or length > 2 * 1024 * 1024:
                self._send_json(413, {"error": "invalid_payload_size"})
                return
            try:
                table = json.loads(self.rfile.read(length).decode("utf-8"))
            except Exception as ex:
                self._send_json(400, {"ok": False, "errors": ["invalid JSON: %s" % ex]})
                return
            with JOUST_LOCK:
                code, out = joust_schedule_replace(table, dry_run=self._query().get("dryRun", [""])[0] == "1")
            self._send_json(code, out)
            return
        if self.path.startswith("/friends/v1/"):
            self._friends("POST")
            return
        if self.path.split("?", 1)[0].rstrip("/") == "/invite/respond":
            if not self._check_rate_limit("joust", JOUST_RATE_MAX_REQ):
                self._send_json(429, {"error": "rate_limit_exceeded"})
                return
            length = int(self.headers.get("Content-Length", "0") or 0)
            raw = self.rfile.read(min(max(length, 0), 16384)).decode("utf-8", "replace") if length > 0 else ""
            self._send_html(invite_web_respond_html(raw))
            return
        self._send_json(404, {"error": "not_found"})

    def _send_json(self, code, payload):
        body = json.dumps(payload).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _extract_discord_id(self):
        path = self.path.split("?", 1)[0].strip("/")
        parts = path.split("/")
        if len(parts) == 2 and parts[0] == "saves" and VALID_ID_RE.match(parts[1]):
            return parts[1]
        return None

    def _authenticate(self, discord_id: str) -> bool:
        auth = self.headers.get("Authorization", "").strip()
        if not auth.lower().startswith("bearer "):
            return False
        token = auth[7:].strip()
        return verify_discord_token(token, discord_id)

    def do_HEAD(self):
        if self.path == "/health":
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.end_headers()
            return
        self.send_response(404)
        self.end_headers()

    def do_GET(self):
        if self.path == "/health":
            self._send_json(200, {"ok": True, "service": "pvz2-cloud"})
            return

        if self.path.startswith("/joust/v1/"):
            self._joust("GET")
            return
        if self.path.split("?", 1)[0].startswith("/achievements/v1/") and self.path.split("?", 1)[0].endswith(".json"):
            game = self.path.split("?", 1)[0][len("/achievements/v1/"):-len(".json")]
            if game not in ACH_GAMES:
                self._send_json(404, {"error": "unknown_game"})
            elif not self._check_rate_limit("achievements", ACH_RATE_MAX_REQ):
                self._send_json(429, {"error": "rate_limit_exceeded"})
            else:
                body = ach_public(game)
                self.send_response(200)
                self.send_header("Content-Type", "application/json; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.send_header("Cache-Control", "public, max-age=300")
                self.send_header("Access-Control-Allow-Origin", "*")
                self.end_headers()
                self.wfile.write(body)
            return
        if self.path.startswith("/friends/v1/"):
            self._friends("GET")
            return
        path = self.path.split("?", 1)[0].rstrip("/")
        if path == "/joust/admin/preview-results":
            # Admin: everyone in this week's tournament gets the results screen of the current standings on
            # their next dashboard, leagues untouched -- to see the tournament end without waiting a week.
            # Needs the key in <data dir>/_admin_key (no file = disabled).
            if not self._admin_ok():
                return
            with JOUST_LOCK:
                joust_close_week(joust_week(), apply=False)
                pending = {q.get("name", "Player"): q["pendingResults"] for q in JOUST["players"].values()
                           if q.get("pendingResults")}
                joust_save()
            self._send_json(200, {"ok": True, "pending": pending})
            return
        if path == "/joust/admin/schedule":
            # Admin: the Battlez calendar, as stored and expanded (?all=1: every tournament, else the running
            # one with 3 before and 20 after). Replaced with a POST to the same route.
            if not self._admin_ok():
                return
            with JOUST_LOCK:
                view = joust_schedule_view(JOUST_SCHEDULE, everything=self._query().get("all", [""])[0] == "1")
            self._send_json(200, {"ok": True} | view)
            return
        if JOUST_CDN_SCHEDULE_RE.match(path):
            # The CDN file joust_schedule (RTON) built from the calendar; public, like the CDN it stands for.
            if not self._check_rate_limit("joust", JOUST_RATE_MAX_REQ):
                self._send_json(429, {"error": "rate_limit_exceeded"})
                return
            body = JOUST_SCHEDULE.rton
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-cache")
            self.end_headers()
            self.wfile.write(body)
            return
        if path.startswith("/draper/"):
            self._draper(path, b"")
            return
        if path in ("/admin", "/panel"):
            # The owner's panel (the page itself asks for the admin key; every call it makes needs it).
            self._send_html(ADMIN_PANEL_HTML)
            return
        if path.startswith("/admin/api/"):
            if not self._admin_ok():
                return
            what = path[len("/admin/api/"):]
            if what == "state":
                with EVENTS_LOCK:
                    nv = news_view()
                    out = {"ok": True, "events": events_view(), "news": nv["news"], "newsReleases": nv["releases"],
                           "cdn": cdn_admin_list(), "sponsors": sponsors_load()}
                with JOUST_LOCK:
                    out["battlez"] = joust_schedule_view(JOUST_SCHEDULE)
                self._send_json(200, out)
                return
            if what == "font/menu":
                # The game's own banner font (taken from the owner's OBB): only for the panel, behind the key,
                # never served in public. <data dir>/_fonts/menu.ttf; absent = the panel falls back to Lilita One.
                try:
                    with open(os.path.join(DATA_DIR, "_fonts", "menu.ttf"), "rb") as f:
                        raw = f.read()
                except OSError:
                    self._send_json(404, {"ok": False, "errors": ["no font"]})
                    return
                self.send_response(200)
                self.send_header("Content-Type", "font/ttf")
                self.send_header("Content-Length", str(len(raw)))
                self.send_header("Cache-Control", "private, max-age=3600")
                self.end_headers()
                self.wfile.write(raw)
                return
            if what.startswith("menu-banner-src/"):
                cfg = menu_banner_load()
                try:
                    name = cfg["images"][int(what.rsplit("/", 1)[1])]
                except (ValueError, IndexError):
                    self._send_json(404, {"ok": False, "errors": ["no such picture"]})
                    return
                path_src = os.path.join(CDN_DIR, "_src", name)
                try:
                    with open(path_src if os.path.isfile(path_src) else os.path.join(CDN_DIR, name), "rb") as f:
                        raw = f.read()
                except OSError:
                    self._send_json(404, {"ok": False, "errors": ["not found"]})
                    return
                self.send_response(200)
                self.send_header("Content-Type", (cdn_image_type(raw) or (None, "application/octet-stream"))[1])
                self.send_header("Content-Length", str(len(raw)))
                self.end_headers()
                self.wfile.write(raw)
                return
            if what.startswith("cdn/") or what.startswith("original/"):
                kind, name = what.split("/", 1)
                name = name.lower()
                if not CDN_NAME_RE.match(name):
                    self._send_json(400, {"ok": False, "errors": ["bad name"]})
                    return
                fpath = os.path.join(CDN_DIR, name) if kind == "cdn" else os.path.join(CDN_DIR, "originales", name + ".txt")
                try:
                    with open(fpath, "rb") as f:
                        raw = f.read()
                except OSError:
                    self._send_json(404, {"ok": False, "errors": ["not found"]})
                    return
                if raw[:4] == b"RTON":
                    self._send_json(200, {"ok": True, "name": name, "binary": True, "size": len(raw)})
                else:
                    self._send_json(200, {"ok": True, "name": name, "text": raw.decode("utf-8", "replace")})
                return
            self._send_json(404, {"ok": False, "errors": ["unknown"]})
            return
        if path.startswith("/cdn/"):
            # CDN files the owner put on the server: index.txt = "<name>\t<sha1>\t<size>" per line, then the files.
            if not self._check_rate_limit("joust", JOUST_RATE_MAX_REQ):
                self._send_json(429, {"error": "rate_limit_exceeded"})
                return
            name = path[len("/cdn/"):].lower()
            if name.startswith("img/"):
                img = name[4:]
                try:
                    with open(os.path.join(CDN_IMG_DIR, img), "rb") as f:
                        body = f.read() if CDN_NAME_RE.match(img) else b""
                except OSError:
                    body = b""
                t = cdn_image_type(body)
                if not t:
                    self._send_json(404, {"error": "not_found"})
                    return
                self.send_response(200)
                self.send_header("Content-Type", t[1])
                self.send_header("Content-Length", str(len(body)))
                self.send_header("Cache-Control", "max-age=300")
                self.end_headers()
                self.wfile.write(body)
                return
            index = cdn_index()
            if name == "index.txt":
                body = "".join("%s\t%s\t%d\n" % (n, h, s) for n, (s, h) in index.items()).encode("ascii")
                ctype = "text/plain; charset=utf-8"
            elif name in index:
                try:
                    with open(os.path.join(CDN_DIR, name), "rb") as f:
                        body = f.read()
                except OSError:
                    self._send_json(404, {"error": "not_found"})
                    return
                ctype = (cdn_image_type(body) or (None, "application/octet-stream"))[1]
            else:
                self._send_json(404, {"error": "not_found"})
                return
            self.send_response(200)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-cache")
            self.end_headers()
            self.wfile.write(body)
            return
        if path in ("/battlez", "/battlez.json"):
            if not self._check_rate_limit("joust", JOUST_RATE_MAX_REQ):
                self._send_json(429, {"error": "rate_limit_exceeded"})
            elif path.endswith(".json"):
                week = joust_week()
                self._send_json(200, {"tournament": week + 1, "endsAt": joust_utc(joust_tournament(week)["end"]),
                                      "table": joust_global_table()})
            else:
                self._send_html(joust_global_html())
            return
        if path == "/invite":
            if not self._check_rate_limit("joust", JOUST_RATE_MAX_REQ):
                self._send_json(429, {"error": "rate_limit_exceeded"})
            else:
                self._send_html(invite_html(self.path.split("?", 1)[1] if "?" in self.path else ""))
            return
        if path == "/invite/oauth":
            if not self._check_rate_limit("joust", JOUST_RATE_MAX_REQ):
                self._send_json(429, {"error": "rate_limit_exceeded"})
                return
            url = invite_oauth_url(self.path.split("?", 1)[1] if "?" in self.path else "")
            if not url:
                self._send_html(invite_html(self.path.split("?", 1)[1] if "?" in self.path else ""))
                return
            self.send_response(302)
            self.send_header("Location", url)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if path == "/invite/callback":
            if not self._check_rate_limit("joust", JOUST_RATE_MAX_REQ):
                self._send_json(429, {"error": "rate_limit_exceeded"})
            else:
                self._send_html(invite_oauth_callback_html(self.path.split("?", 1)[1] if "?" in self.path else ""))
            return

        if not self._check_rate_limit():
            self._send_json(429, {"error": "rate_limit_exceeded"})
            return

        discord_id = self._extract_discord_id()
        if not discord_id:
            self._send_json(400, {"error": "invalid_discord_id"})
            return

        if not self._authenticate(discord_id):
            self._send_json(401, {"error": "unauthorized_discord_token"})
            return

        save_path = save_file_for(discord_id, self.path)
        if not os.path.isfile(save_path):
            self._send_json(404, {"error": "not_found"})
            return

        with open(save_path, "rb") as f:
            data = f.read()

        self.send_response(200)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_PUT(self):
        if not self._check_rate_limit():
            self._send_json(429, {"error": "rate_limit_exceeded"})
            return

        discord_id = self._extract_discord_id()
        if not discord_id:
            self._send_json(400, {"error": "invalid_discord_id"})
            return

        header_id = self.headers.get("X-Discord-Id", "").strip()
        if header_id and header_id != discord_id:
            self._send_json(403, {"error": "discord_id_mismatch"})
            return

        if not self._authenticate(discord_id):
            self._send_json(401, {"error": "unauthorized_discord_token"})
            return

        length = int(self.headers.get("Content-Length", "0"))
        if length <= 0 or length > MAX_BODY_BYTES:
            self._send_json(413, {"error": "invalid_payload_size"})
            return

        raw = self.rfile.read(length)
        try:
            parsed = json.loads(raw.decode("utf-8"))
            if parsed.get("format") not in ("pvz2_cloud_v1", "pvz2native-cloud-v1") or "files" not in parsed:
                self._send_json(400, {"error": "invalid_save_format"})
                return
        except Exception:
            self._send_json(400, {"error": "invalid_json"})
            return

        save_path = save_file_for(discord_id, self.path)
        keep_save_history(discord_id, save_path)
        tmp_path = save_path + ".tmp"
        with open(tmp_path, "wb") as f:
            f.write(raw)
        os.replace(tmp_path, save_path)

        self._send_json(200, {"ok": True, "discord_id": discord_id, "bytes": len(raw)})


if __name__ == "__main__":
    try:
        with NEWS_LOCK:
            news_build()  # an older news file (alias NewsData) is rewritten as the screen expects it
    except Exception as ex:
        print("[news] could not rebuild the news: %s" % ex)
    try:
        with EVENTS_LOCK:  # the events' lod_config files follow this server's rules (e.g. 4.5.2 Feastivus prizes)
            _ev = events_load()
            if _ev["events"]:
                for _p in events_build(_ev):
                    print("[events] %s" % _p)
                events_save(_ev)
    except Exception as ex:
        print("[events] could not rebuild the events: %s" % ex)
    threading.Thread(target=news_releases_loop, daemon=True).start()
    print(f"[PvZ2 Cloud Server] Listening on 0.0.0.0:{PORT} (saves -> {DATA_DIR})")
    ThreadingHTTPServer(("0.0.0.0", PORT), SaveHandler).serve_forever()
