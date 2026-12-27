/* Guest-code patches -- see include/pvz2native/game/patches.h for why. */

#include <pvz2native/game/patches.h>
#include <pvz2native/game/level_mods.h>
#include <pvz2native/game/sandbox.h>
#include <pvz2native/game/sandbox_art.h>

#include <pvz2native/config.h>
#include <pvz2native/dependencies/dependency.h>
#include <pvz2native/dex/dex.h>
#include <pvz2native/game/symbols.h>
#include <pvz2native/diagnostics/diagnostics.h>
#include <pvz2native/host_time.h>
#include <pvz2native/diagnostics/verbose.h>
#include <pvz2native/log.h>
#include <pvz2native/presence.h>
#include <pvz2native/runtime/guest_runtime.h>
#include <pvz2native/input/gamepad.h>
#include <pvz2native/input/input_queue.h>
#include <pvz2native/credits_screen.h>
#include <pvz2native/game/sponsors.h>
#include <pvz2native/social_invite.h>
#include <pvz2native/discord_welcome.h>
#include <pvz2native/friends_screen.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <cstring>
#include <initializer_list>
#include <random>
#include <string>
#include <vector>

namespace pvz2native {
namespace {

/* Which game sounds shake the controller, and how hard (low motor, high motor, ms). Matched as a
 * case-insensitive substring of the event name. Only while a level is being played, except the win and
 * lose jingles, which play as it ends. */
struct SoundRumble {
    const char *part;
    float low, high;
    unsigned ms;         /* 0 = the sound matches but must not rumble (keeps a later, wider entry off it) */
    bool any_time;
    unsigned cooldown_ms = 0; /* plants that fire often: at most one rumble per this long */
};
/* Matched in order against the Wwise event name (first hit wins), so the specific names come before the
 * wide ones ("Explo"). The names are the ones the game plays: libPVZ2.so and the OBB's property sheets of
 * both versions (4.5.2 has fewer plants; their entries just never match there). Strong for explosions and
 * instant kills, medium for heavy hits and plant food, light and rate-limited for ordinary attacks. */
constexpr SoundRumble kSoundRumbles[] = {
    /* Names that only look like a wider entry below ("_Win", "Explo"): Winter Melon is a plant, wings, winks
     * and windups are not wins, the Explorer zombie's torch is no explosion. */
    {"WinterMelon_Nitro", 0.75f, 0.60f, 450, false},
    {"WinterMelon_Impact", 0.35f, 0.25f, 120, false, 350},
    {"WinterMelon", 0.0f, 0.0f, 0, false},
    {"_Wing", 0.0f, 0.0f, 0, false},
    {"_Wink", 0.0f, 0.0f, 0, false},
    {"_Wind", 0.0f, 0.0f, 0, false},
    {"Explorer", 0.0f, 0.0f, 0, false},
    {"ExplodeONut_Blink", 0.0f, 0.0f, 0, false},

    {"LoseMusic", 1.00f, 1.00f, 1000, true},  /* zombies reached the house */
    {"WinMusic", 0.45f, 0.60f, 600, true},    /* level complete */
    {"_Win", 0.45f, 0.60f, 600, true},        /* Pinata party wins */
    {"Siren", 0.70f, 0.90f, 700, false},      /* "A huge wave of zombies is approaching" */

    /* Explosions and instant kills. */
    {"CherryBomb", 1.00f, 0.80f, 400, false},
    {"Potato_Mine", 0.90f, 0.70f, 350, false},
    {"PrimalPotatoMine_Attack_Explode", 0.90f, 0.70f, 350, false},
    {"PrimalPotatoMine_Plantfood_Explode", 0.90f, 0.70f, 350, false, 150},
    {"Jalepeno_Attack", 0.90f, 0.70f, 400, false},
    {"ExplodeONut_Explode", 0.85f, 0.65f, 350, false},
    {"Bombegranate_Attack", 0.85f, 0.65f, 350, false},
    {"Banana_Explosion", 0.90f, 0.70f, 400, false},
    {"MissileToe_Explosion", 0.85f, 0.70f, 400, false},
    {"HotDate_Explosion", 0.70f, 0.55f, 300, false},
    {"BowlingBulb_PlantFood_Explosion", 0.80f, 0.60f, 350, false},
    {"ElectricBlueberry_Attack_LightningStrike", 0.85f, 0.75f, 300, false},
    {"ElectricBlueberry_PlantFood_Thunder", 0.80f, 0.80f, 450, false, 300},
    {"GrapeShot_Riccochet", 0.25f, 0.20f, 80, false, 250}, /* the fragments, case-insensitive match */
    {"GrapeShot_Impact", 0.25f, 0.20f, 80, false, 250},
    {"Grapeshot", 0.85f, 0.65f, 350, false, 300},
    /* Lava Guava plays Start, Pop and Melt for one blast; the blast is seen with Start (Pop comes late), so only
     * Start (and the plant food impact) rumbles. */
    {"LavaGuava_Attack_Start", 0.90f, 0.70f, 400, false, 300},
    {"LavaGuava_PlantFood_Impact", 0.90f, 0.70f, 400, false, 300},
    {"LavaGuava", 0.0f, 0.0f, 0, false},
    {"Squash_Impact_Nitro", 0.80f, 0.55f, 260, false, 150},
    {"Squash_Impact", 0.70f, 0.40f, 220, false},
    {"TangleKelp_Attack_Submerge", 0.55f, 0.35f, 250, false},
    {"Coconut_Cannon_Fire", 0.80f, 0.60f, 300, false},
    {"CoconutCannon_PF_Fire", 0.55f, 0.45f, 150, false, 180},
    {"CoconutCannon_PF_Impact", 0.50f, 0.40f, 150, false, 180},

    /* Rapid or repeated attacks that blow up: light, rate-limited (before the wide "Explo" below). */
    {"Strawburst_Plantfood_Explode_Start", 0.0f, 0.0f, 0, false},
    {"Strawburst_Plantfood_Explode", 0.75f, 0.60f, 300, false, 200},
    {"Strawburst_Attack_Explode", 0.40f, 0.30f, 120, false, 300},
    {"DuskLobber_Impact_Explosion", 0.35f, 0.25f, 110, false, 300},
    {"ShrinkingViolet_PlantFood_EnergyExplode", 0.65f, 0.55f, 300, false},
    {"ShrinkingViolet_Attack_EnergyExplode", 0.50f, 0.40f, 220, false},
    {"Holly_impact_explosion", 0.50f, 0.40f, 200, false, 200},
    {"ExplodeONut_PlantFood", 0.50f, 0.40f, 300, false},
    {"Explo", 0.90f, 0.70f, 350, false},      /* General_Explo, Bird_Explo, SunBomb ..._Explo */

    /* Plant food: the moment it is given, then the big moves. */
    {"FoodApply", 0.40f, 0.45f, 220, false},
    {"MelonPult_Nitro", 0.75f, 0.60f, 450, false},
    {"KernelPult_Nitro", 0.60f, 0.50f, 400, false},
    {"CabbagePult_Nitro", 0.55f, 0.45f, 350, false},
    {"CabbagePult_Impact_Nitro", 0.45f, 0.35f, 150, false, 150},
    {"PepperPult_PlantFood_Attack", 0.75f, 0.60f, 400, false},
    {"AppleMortar_Plantfood_Fire", 0.75f, 0.60f, 300, false, 150},
    {"Akee_Plantfood_Fire", 0.50f, 0.40f, 200, false, 150},
    {"SnapDragon_Nitro_Fire", 0.65f, 0.55f, 350, false, 200},
    {"SnapDragon_PF", 0.65f, 0.55f, 350, false, 200},
    {"ColdSnapDragon_Plantfood_Blast", 0.65f, 0.55f, 350, false, 200},
    {"Torchwood_FireBall_Nitro", 0.60f, 0.50f, 300, false, 200},
    {"Torchwood_PF", 0.60f, 0.50f, 300, false, 200},
    {"LaserBean_Food", 0.75f, 0.65f, 500, false},
    {"LightningReed_Nitro_Storm", 0.65f, 0.60f, 450, false},
    {"LightningReed_Fire_PF", 0.50f, 0.50f, 250, false, 200},
    {"LightningReed_Electrocute_PF", 0.50f, 0.50f, 250, false, 200},
    {"Peashooter_Food", 0.55f, 0.45f, 350, false, 200},
    {"PeaPod_Fire_PF", 0.55f, 0.45f, 300, false, 200},
    {"Peapod_Impact_Nitro", 0.45f, 0.35f, 150, false, 200},
    {"PrimalPeaShooter_Nitro", 0.65f, 0.55f, 400, false},
    {"Peanut_PF_Attack", 0.55f, 0.45f, 250, false, 200},
    {"SnowPea_PF", 0.50f, 0.45f, 300, false, 200},
    {"IcebergLettuce_Freeze_PF", 0.60f, 0.55f, 350, false},
    {"Spikerock_Nitro", 0.65f, 0.50f, 400, false},
    {"SpikeWeed_PF", 0.55f, 0.45f, 350, false},
    {"BonkChoy_Impact_Final", 0.60f, 0.45f, 220, false, 150},
    {"BonkChoy_Impact_Nitro", 0.40f, 0.30f, 120, false, 200},
    {"BonkChoy_Nitro", 0.55f, 0.45f, 350, false},
    {"SpringBean_Impact_Nitro", 0.60f, 0.45f, 250, false, 150},
    {"SpringBean_PF", 0.55f, 0.45f, 300, false},
    {"StarFruit_Nitro", 0.55f, 0.45f, 350, false},
    {"Strawburst_PF_Fire", 0.50f, 0.40f, 200, false, 200},
    {"PhatBeet_PlantFood_Impact", 0.70f, 0.55f, 350, false, 200},
    {"KiwiBeast_Plantfood_Impact", 0.65f, 0.55f, 300, false, 200},
    {"Guacodile_PlantFood_Land", 0.60f, 0.45f, 250, false},
    {"Stunion_PlantFood", 0.55f, 0.45f, 350, false},
    {"Endurian_Plantfood", 0.50f, 0.40f, 300, false},
    {"Potato_Nitro", 0.40f, 0.35f, 250, false, 600},
    {"Blover_Attack", 0.45f, 0.60f, 500, false},
    {"Hurrikale_Attack", 0.40f, 0.50f, 400, false, 400},

    /* Heavy single hits. */
    {"Zomboss_Damage_Impact", 0.60f, 0.80f, 300, false},
    {"Zomboss_Attack_Projectile_Impact", 0.70f, 0.50f, 300, false},
    {"Zomboss_Attack_Rush", 0.80f, 0.60f, 450, false},
    {"Lawnmower", 0.45f, 0.35f, 500, false},
    {"IcebergLettuce_Freeze", 0.35f, 0.35f, 150, false},
    {"IceBlock_Freeze", 0.35f, 0.35f, 150, false},
    {"Chomper_Attack_Gulp", 0.35f, 0.25f, 140, false, 300},
    {"GraveBusterChomp", 0.30f, 0.25f, 150, false, 400},
    {"Guacodile_Attack_02_Land", 0.55f, 0.40f, 220, false, 200},
    {"KiwiBeast_Attack_Stage3_Impact", 0.50f, 0.35f, 180, false, 300},
    {"PhatBeet_Attack_Impact", 0.35f, 0.25f, 120, false, 350},
    {"AppleMortar_Impact", 0.45f, 0.35f, 160, false, 300},
    {"PepperPult_Impact", 0.40f, 0.30f, 140, false, 300},
    {"MelonPult_Impact", 0.35f, 0.25f, 120, false, 350},
    {"SpringBean_Activate", 0.40f, 0.30f, 160, false, 300},
    {"ToadStool_Attack_Swallow", 0.30f, 0.25f, 140, false, 400},
    {"TangleKelp_Attack_Emerge", 0.30f, 0.20f, 120, false},

    /* World events: hazards, mechanics and big zombie moves of each world (graves rising, sandstorms, traps,
     * tides, winds, dinosaurs, genre changes...). Gargantuar smashes and Zomboss blows count too. */
    {"Gargantuar_Mvmt_Attack_Weapon_Impact", 0.70f, 0.50f, 300, false, 200},
    {"Gargantuar_Weapon_Impact", 0.70f, 0.50f, 300, false, 200},
    {"Gargantuar_Mvmt_Attack_Melee_Impact", 0.70f, 0.50f, 300, false, 200},
    {"Gargantuar_Mvmt_Cannon_Launch", 0.40f, 0.30f, 180, false, 300},
    {"Gargantuar_Mvmt_Attack_Throw", 0.30f, 0.25f, 150, false, 300},
    {"Zomboss_Mvmt_Jump_Land", 0.65f, 0.45f, 350, false},
    {"Zomboss_Intro_Land", 0.65f, 0.45f, 400, false},
    {"Zomboss_Wave_Change", 0.40f, 0.40f, 300, false},
    {"Zomboss_Attack_Portal_Start", 0.40f, 0.35f, 300, false, 500},
    {"Zomboss_Dino_Rocket_Fire", 0.60f, 0.45f, 300, false, 200},
    {"Zomboss_Dino_Laser_Fire", 0.50f, 0.50f, 400, false, 300},
    {"Zomboss_SlingShot_IceImpact", 0.55f, 0.40f, 300, false, 200},
    {"Zomboss_Fireball_Impact", 0.60f, 0.45f, 300, false, 200},
    {"Zomboss_Sandbag_Impact", 0.60f, 0.45f, 300, false, 200},
    {"Zomboss_Eighties_SpeakerLand", 0.55f, 0.40f, 300, false, 300},
    {"Beach_Zomboss_Emerge", 0.50f, 0.40f, 400, false},
    /* Ancient Egypt and Dark Ages: graves rising (and necromancy), sandstorms, Ra stealing sun. */
    {"Gravestone_rumble", 0.35f, 0.30f, 250, false, 400},
    {"TombRaiser_Grave_Rise", 0.40f, 0.30f, 250, false, 400},
    {"Grave_Crumble", 0.30f, 0.20f, 150, false, 300},
    {"Dirt_Rise", 0.30f, 0.25f, 200, false, 300},
    {"Egypt_Sandstorm_Start", 0.55f, 0.45f, 600, false, 1000},
    {"RaZombie_SunSuck", 0.20f, 0.25f, 200, false, 800},
    {"DarkAges_Wizard_Casting_Fire", 0.40f, 0.35f, 250, false, 400},
    {"DarkAges_Sheep_Transform", 0.30f, 0.25f, 200, false, 400},
    {"DarkAges_King_Knight_Wand", 0.30f, 0.25f, 200, false, 400},
    /* Pirate Seas and Wild West. */
    {"Pirate_Imp_Mvmt_Cannon_Final", 0.60f, 0.45f, 300, false, 300},
    {"BarrelBreak", 0.40f, 0.30f, 200, false, 300},
    {"Prospector_TakeOff", 0.50f, 0.40f, 250, false, 300},
    {"Prospector_Land", 0.30f, 0.20f, 120, false, 300},
    {"WildWest_Bull_Yell_Throw", 0.45f, 0.35f, 250, false, 300},
    /* Frostbite Caves: ice storms, freezing wind gusts, sliding tiles, blocks pushed by Troglobites. */
    {"IceAge_IceStorm_Start", 0.50f, 0.60f, 600, false, 1000},
    {"ChillWind", 0.30f, 0.45f, 500, false, 1500},
    {"TileSlider_Start", 0.30f, 0.30f, 300, false, 600},
    {"Troglobite_PushBlock", 0.40f, 0.30f, 300, false, 500},
    {"IceAge_Hunter_Impact", 0.30f, 0.25f, 150, false, 400},
    /* Lost City: boulder, flame and trigger-plate traps, airdropped zombies. */
    {"LostCity_Trap_Boulder_Start", 0.60f, 0.50f, 400, false},
    {"LostCity_Trap_Boulder_Rolling_Bounce", 0.45f, 0.35f, 200, false, 250},
    {"LostCity_Trap_Flame_Start", 0.45f, 0.40f, 300, false, 400},
    {"LostCity_Trap_TriggerPlate", 0.20f, 0.15f, 100, false, 300},
    {"LostCity_Pilot_Fall_Impact", 0.45f, 0.35f, 220, false, 300},
    {"LostCity_Excavator_Shovel_Impact", 0.30f, 0.25f, 150, false, 400},
    {"LostCity_Jane_Impact_Bounce", 0.30f, 0.20f, 120, false, 400},
    /* Big Wave Beach: the tide moving, surfers landing, octopus and fisherman hits. */
    {"Beach_Tide_Increase", 0.35f, 0.45f, 700, false, 1500},
    {"Beach_Tide_Decrease", 0.30f, 0.40f, 600, false, 1500},
    {"Surfer_Board_Slam_Impact", 0.50f, 0.40f, 250, false, 300},
    {"Surfer_Board_Impact", 0.30f, 0.20f, 120, false, 300},
    {"SurferZombie_ImpactBoard", 0.30f, 0.20f, 120, false, 300},
    {"Beach_Octopus_Attack_Plant", 0.35f, 0.25f, 180, false, 400},
    {"Beach_Fisher_Hook_Impact", 0.35f, 0.25f, 180, false, 400},
    /* Far Future, Neon Mixtape Tour, Jurassic Marsh, Modern Day. */
    {"Future_Football_Mvmt_Fling", 0.45f, 0.35f, 250, false, 300},
    {"Eighties_Genre_Transition", 0.35f, 0.35f, 350, false, 1000},
    {"Eighties_Arcade_BreakCabinet", 0.45f, 0.35f, 250, false, 300},
    {"Eighties_Arcade_PushCabinet", 0.25f, 0.20f, 150, false, 500},
    {"Breakdancer_Kick_Impact", 0.30f, 0.25f, 150, false, 400},
    {"Dino_Trex_Enter", 0.55f, 0.45f, 500, false},
    {"Dino_Trex_Roar", 0.45f, 0.40f, 400, false, 800},
    {"Dino_Raptor_Kick", 0.30f, 0.25f, 150, false, 400},
    {"Stegosaurus_Tail_Flipped_Impact", 0.40f, 0.30f, 200, false, 400},
    {"Stegosaurus_Tail_Smash_Charmed_Impact", 0.40f, 0.30f, 200, false, 400},
    {"Ankylosaurus_Attack_Whip", 0.40f, 0.30f, 200, false, 400},
    {"Pterodactyl_Grab", 0.35f, 0.25f, 180, false, 400},
    {"Modern_Portal_Start", 0.40f, 0.35f, 300, false, 500},
    {"Modern_Allstar_Tackle", 0.35f, 0.25f, 180, false, 400},

    /* Ordinary attacks: a light tap, never more than about twice a second. */
    {"PrimalPeaShooter_Attack", 0.20f, 0.15f, 70, false, 450},
    {"LaserBean_Fire", 0.20f, 0.20f, 80, false, 450},
    {"Spikerock_Attack", 0.18f, 0.12f, 60, false, 500},
    {"WasabiWhip_Impact", 0.18f, 0.12f, 60, false, 500},
    {"CeleryStalker_Attack_Hit", 0.20f, 0.12f, 60, false, 500},
    {"HotPotato_Attack", 0.25f, 0.20f, 100, false, 500},
    {"Bloomerange_Impact", 0.12f, 0.10f, 50, false, 600},

    /* "Ready... Set... PLANT!" at the start of a level */
    {"Wave_Ready", 0.25f, 0.25f, 120, true},
    {"Wave_Set", 0.35f, 0.35f, 140, true},
    {"Wave_Plant", 0.65f, 0.65f, 280, true},
};
constexpr std::size_t kSoundRumbleCount = sizeof(kSoundRumbles) / sizeof(kSoundRumbles[0]);

bool icontains(const std::string &hay, const char *needle) {
    const std::size_t n = std::strlen(needle);
    if (n == 0 || hay.size() < n) return false;
    for (std::size_t i = 0; i + n <= hay.size(); ++i) {
        std::size_t k = 0;
        while (k < n && std::tolower((unsigned char)hay[i + k]) == std::tolower((unsigned char)needle[k])) ++k;
        if (k == n) return true;
    }
    return false;
}

std::atomic<bool> g_level_has_conveyor{false};
std::atomic<bool> g_level_last_stand{false};
std::atomic<int> g_level_minigame_kind{PVZ2_MINIGAME_NONE};
std::atomic<bool> g_level_has_seed_bank{false};
std::atomic<bool> g_level_has_railcarts{false};
/* When each row's lawn mower was last seen standing ready (SDL ticks, 0 = never). */
std::atomic<std::uint32_t> g_mower_seen_ms[5] = {};
/* The level being played is a Battlez one: matches are played as the game made them, whatever difficulty
 * is chosen (both players must face the same level). */
std::atomic<bool> g_level_is_joust{false};

/* The level being played is a minigame (cannons, Mummy Memory, Wall-nut bowling, Beghouled, Vasebreaker...):
 * left as the game made it unless [game] difficulty_minigames is on. Last Stand is not on this list. */
std::atomic<bool> g_level_is_minigame{false};

/* The chosen difficulty mode, or nullptr ("auto": the game's own) while a Battlez level -- or a minigame,
 * unless the player asked for difficulties there too -- is played. */
const char *difficulty_for_level() {
    if (g_level_is_joust.load()) return nullptr;
    if (g_level_is_minigame.load() && !pvz2_config_get_difficulty_minigames()) return nullptr;
    return pvz2_config_get_difficulty();
}

void rumble_for_sound(const std::string &name) {
    if (name.size() < 6 || std::strncmp(name.c_str(), "Play_", 5) != 0) return;
    if (icontains(name, "_Stop")) return; /* the end of a looping sound, not an event */
    if (icontains(name, "Lawnmower")) pvz2_gamepad_note_mower_sound();
    /* [gamepad] rumble_game_sounds = 0 turns these off; rumble_off lists plants / sounds that never vibrate. */
    const pvz2_config_t *cfg = pvz2_config();
    if (!cfg->gamepad_rumble || !cfg->gamepad_rumble_game_sounds) return;
    if (cfg->gamepad_rumble_off[0] != '\0') {
        const char *p = cfg->gamepad_rumble_off;
        while (*p) {
            while (*p == ',' || *p == ' ' || *p == ';') ++p;
            const char *e = p;
            while (*e && *e != ',' && *e != ';') ++e;
            std::string part(p, e);
            while (!part.empty() && part.back() == ' ') part.pop_back();
            if (!part.empty() && icontains(name, part.c_str())) return;
            p = e;
        }
    }
    /* When each entry last rumbled (ms on the steady clock), for the cooldowns. */
    static std::atomic<std::int64_t> s_last[kSoundRumbleCount];
    for (std::size_t i = 0; i < kSoundRumbleCount; ++i) {
        const SoundRumble &r = kSoundRumbles[i];
        if (!icontains(name, r.part)) continue;
        if (r.ms == 0) return;
        if (!r.any_time && !pvz2_game_is_in_level()) return;
        if (r.cooldown_ms != 0) {
            const std::int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
                                         std::chrono::steady_clock::now().time_since_epoch())
                                         .count();
            const std::int64_t last = s_last[i].load(std::memory_order_relaxed);
            if (last != 0 && now - last < (std::int64_t)r.cooldown_ms) return;
            s_last[i].store(now, std::memory_order_relaxed);
        }
        pvz2_gamepad_rumble(r.low, r.high, r.ms);
        if (pvz2_config()->verbose) pvz2_log("[rumble] %s", name.c_str());
        return;
    }
}


/* ARM (never Thumb here -- the engine's ARM32 code in both mapped builds is
 * A32): cond 1011 imm24 is BL. Masking the condition off means a conditional
 * BL still matches, and B (1010) still does not. */
constexpr std::uint32_t kOpcodeMask = 0x0F000000u;
constexpr std::uint32_t kOpcodeBl   = 0x0B000000u;

/* MOV R0, #1 -- the value the patched-out call used to return for "online". */
constexpr std::uint32_t kMovR0One = 0xE3A00001u;

/* ARM NOP (MOV R0, R0) -- used to neutralize early-exit BNEs on LoD apply. */
constexpr std::uint32_t kNopMovR0R0 = 0xE1A00000u;

/* The two receipt instructions, before and after. MOV R1,#1 -> #0 turns "POST
 * this receipt and wait" into "finish it now"; MOV R0,#0 -> #1 turns that
 * branch's verdict from "not validated" into "validated". */
constexpr std::uint32_t kMovR1One  = 0xE3A01001u;
constexpr std::uint32_t kMovR1Zero = 0xE3A01000u;
constexpr std::uint32_t kMovR0Zero = 0xE3A00000u;

bool in_image(const pvz2_elf_image_t *img, std::uint32_t offset) {
    const std::uint64_t addr = (std::uint64_t)img->so_base + offset;
    return offset != 0 && addr + 4 <= img->mem_size;
}

std::uint32_t read_word(const pvz2_elf_image_t *img, std::uint32_t offset) {
    std::uint32_t w = 0;
    std::memcpy(&w, &img->mem[img->so_base + offset], 4);
    return w;
}

void write_word(pvz2_elf_image_t *img, std::uint32_t offset, std::uint32_t word) {
    std::memcpy(&img->mem[img->so_base + offset], &word, 4);
}

/* Every probe below replaces one instruction, the `PUSH {regs, lr}` at a function's entry, with an SVC into
 * the host. The handler has to leave the guest as that PUSH would have: registers stored in ascending order
 * with `saved_lr` above them, sp lowered to match. The caller passes the real lr to run the function
 * unchanged, or an exit stub to see it return. Execution then resumes at the next instruction. */
void emulate_push(GuestCall &c, std::initializer_list<int> regs, std::uint32_t saved_lr) {
    const std::uint32_t count = (std::uint32_t)regs.size();
    const std::uint32_t sp = c.sp() - 4 * (count + 1);
    std::uint32_t slot = sp;
    for (int r : regs) {
        c.write32(slot, c.regs[r]);
        slot += 4;
    }
    c.write32(slot, saved_lr);
    c.regs[13] = sp;
}

/* emulate_push for a `PUSH {regs, lr}` given as its instruction word. */
void emulate_push_word(GuestCall &c, std::uint32_t push, std::uint32_t saved_lr) {
    const std::uint32_t count = (std::uint32_t)__builtin_popcount(push & 0x3fffu);
    const std::uint32_t sp = c.sp() - 4 * (count + 1);
    std::uint32_t slot = sp;
    for (int r = 0; r < 14; ++r) {
        if ((push >> r) & 1u) {
            c.write32(slot, c.regs[r]);
            slot += 4;
        }
    }
    c.write32(slot, saved_lr);
    c.regs[13] = sp;
}

/* A guest libc++ wide string (32-bit characters) {short: size*2 in byte 0, text at +4 | long: cap|1, size, data},
 * as ASCII, when it is at most `max` characters long and all of them are ASCII; false otherwise. */
bool guest_wstring_ascii(GuestCall &c, std::uint32_t str, std::size_t max, std::string &out) {
    if (!c.in_bounds(str, 12)) return false;
    const std::uint32_t head = c.read32(str);
    const bool is_long = (head & 1u) != 0;
    const std::uint32_t size = is_long ? c.read32(str + 4u) : ((head & 0xffu) >> 1);
    const std::uint32_t data = is_long ? c.read32(str + 8u) : str + 4u;
    if (size > max || !c.in_bounds(data, size * 4u)) return false;
    out.clear();
    for (std::uint32_t i = 0; i < size; ++i) {
        const std::uint32_t ch = c.read32(data + i * 4u);
        if (ch == 0 || ch > 0x7f) return false;
        out.push_back((char)ch);
    }
    return true;
}

/* Writes UTF-8 `text` to the guest wide string at `out`, always in the long form {capacity|1, size, data} (the
 * short form holds one character), in a buffer the game frees with operator delete. */
bool write_guest_wstring(GuestCall &c, std::uint32_t out, const std::string &text) {
    std::vector<std::uint32_t> wide;
    for (std::size_t i = 0; i < text.size();) {
        const unsigned char ch = (unsigned char)text[i];
        std::uint32_t cp = ch;
        int extra = 0;
        if (ch >= 0xF0) { cp = ch & 0x07; extra = 3; }
        else if (ch >= 0xE0) { cp = ch & 0x0F; extra = 2; }
        else if (ch >= 0xC0) { cp = ch & 0x1F; extra = 1; }
        ++i;
        for (int k = 0; k < extra && i < text.size(); ++k, ++i) cp = (cp << 6) | ((unsigned char)text[i] & 0x3F);
        wide.push_back(cp);
    }
    const std::uint32_t n = (std::uint32_t)wide.size();
    const std::uint32_t cap = (n + 4) & ~3u;
    const std::uint32_t data = c.rt->heap.alloc(cap * 4, c.lr());
    if (data == 0) return false;
    for (std::uint32_t i = 0; i < n; ++i) c.write32(data + i * 4, wide[i]);
    c.write32(data + n * 4, 0);
    c.write32(out, cap | 1u);
    c.write32(out + 4, n);
    c.write32(out + 8, data);
    return true;
}

/* A text key ("[KEY]") the port answers: a line of the sandbox level's dialogues, or one of the welcome window's
 * Discord box. */
bool port_text_for_key(GuestCall &c, std::uint32_t key, std::string &text) {
    const bool sandbox = pvz2_sandbox_active(), welcome = sym().patch.welcome_box_update_fn != 0;
    std::string k;
    if ((!sandbox && !welcome) || !guest_wstring_ascii(c, key, 48, k)) return false;
    if (k.size() < 3 || k.front() != '[' || k.back() != ']') return false;
    k = k.substr(1, k.size() - 2);
    return (welcome && discord_welcome::text_for_key(k, text)) || (sandbox && sandbox_dialogue_line(k, text));
}

/* Rewrites one `BL <online?>` into `MOV R0, #1`, i.e. makes that one call site
 * read "connected" without changing what the callee returns to anyone else.
 * Refuses -- loudly -- if the instruction is not the BL the table promised,
 * because writing over something else would corrupt the engine silently. */
bool force_online_call(pvz2_elf_image_t *img, std::uint32_t offset, const char *kind) {
    if (!in_image(img, offset)) {
        pvz2_log("[patch] %s gate 0x%x is outside the image -- skipped", kind, offset);
        return false;
    }
    const std::uint32_t word = read_word(img, offset);
    if ((word & kOpcodeMask) != kOpcodeBl) {
        pvz2_log("[patch] %s gate 0x%x is not a BL (found 0x%08x) -- skipped; the "
                 "address in src/game/symbols.cpp is wrong for this build",
                 kind, offset, word);
        return false;
    }
    write_word(img, offset, kMovR0One);
    return true;
}

/* Same, but the call site is made to read "offline" (MOV R0, #0). */
bool force_offline_call(pvz2_elf_image_t *img, std::uint32_t offset, const char *kind) {
    if (!in_image(img, offset)) {
        pvz2_log("[patch] %s gate 0x%x is outside the image -- skipped", kind, offset);
        return false;
    }
    const std::uint32_t word = read_word(img, offset);
    if ((word & kOpcodeMask) != kOpcodeBl) {
        pvz2_log("[patch] %s gate 0x%x is not a BL (found 0x%08x) -- skipped; the "
                 "address in src/game/symbols.cpp is wrong for this build",
                 kind, offset, word);
        return false;
    }
    write_word(img, offset, kMovR0Zero);
    return true;
}

unsigned patch_gate_list(pvz2_elf_image_t *img, const std::uint32_t *gates, std::size_t count,
                         const char *kind, bool online = true) {
    unsigned patched = 0;
    for (std::size_t i = 0; i < count && gates[i] != 0; ++i) {
        if (online ? force_online_call(img, gates[i], kind) : force_offline_call(img, gates[i], kind))
            ++patched;
    }
    return patched;
}

bool install_svc_at(pvz2_elf_image_t *img, std::uint32_t offset, std::uint32_t expect_word,
                    const char *enter_name, ImportHandler enter_fn, const char *what);

/* Replaces one instruction, but only if it is exactly the one the table
 * promised -- a mismatch means the address belongs to another build and writing
 * over it would corrupt the engine silently, so it is reported and skipped. */
bool rewrite_word(pvz2_elf_image_t *img, std::uint32_t offset, std::uint32_t expect,
                  std::uint32_t replace, const char *what) {
    if (offset == 0) return false;
    if (!in_image(img, offset)) {
        pvz2_log("[patch] %s (0x%x) is outside the image -- skipped", what, offset);
        return false;
    }
    const std::uint32_t word = read_word(img, offset);
    if (word != expect) {
        pvz2_log("[patch] %s (0x%x) is 0x%08x, expected 0x%08x -- skipped; the address in "
                 "src/game/symbols.cpp is wrong for this build",
                 what, offset, word, expect);
        return false;
    }
    write_word(img, offset, replace);
    return true;
}

/* ARM BL encoding: PC-relative, PC = from + 8. */
std::uint32_t encode_bl(std::uint32_t from, std::uint32_t to) {
    const std::int32_t delta = (std::int32_t)(to - (from + 8));
    return 0xEB000000u | (((std::uint32_t)delta >> 2) & 0x00FFFFFFu);
}

/* 4.5.2: wire the LoD manager into the real apply (sub_3487AC) instead of the
 * BX LR stubs at sub_40F440, and NOP the two property-gate BNEs that otherwise
 * exit before schedule matching on this offline port. The map-tick BLEQ is left
 * alone -- forcing it unconditional invoked apply with r0=predicate (0/1). */
bool force_lod_apply(pvz2_elf_image_t *img) {
    bool any = false;
    /* BNE that skips the apply BL when the LevelOfTheDay toggle probe != 1. */
    if (rewrite_word(img, sym().patch.lod_apply_stub_skip_bne, 0x1A000001u, kNopMovR0R0,
                     "lod: stub skip BNE->NOP"))
        any = true;
    const std::uint32_t stub = sym().patch.lod_apply_stub_call;
    if (stub != 0) {
        /* Expected: BL sub_40F440. Replacement: BL real apply. */
        const std::uint32_t apply = sym().patch.lod_apply_fn;
        const std::uint32_t expect = encode_bl(stub, 0x40f440);
        const std::uint32_t replace = encode_bl(stub, apply != 0 ? apply : 0x3487ac);
        if (rewrite_word(img, stub, expect, replace, "lod: stub->apply"))
            any = true;
    }
    /* BNE after CMP R0,#1 (ready gate) -- expected imm24 encodes +0x21. */
    if (rewrite_word(img, sym().patch.lod_apply_ready_bne, 0x1A000021u, kNopMovR0R0,
                     "lod: ready BNE->NOP"))
        any = true;
    /* BNE after second property gate inside sub_40F44C. */
    if (rewrite_word(img, sym().patch.lod_apply_match_bne, 0x1A000060u, kNopMovR0R0,
                     "lod: match BNE->NOP"))
        any = true;
    /* BNE when profile +0x178 < +0x184 -- sticky Active LoD after a write that
     * refreshed alod/end but not the "last scheduled" field. */
    if (pvz2_config()->lod_force_repeat &&
        rewrite_word(img, sym().patch.lod_match_progress_bne, 0x1A000035u, kNopMovR0R0,
                     "lod: progress BNE->NOP"))
        any = true;
    /* BLS skipping UID writer when schedule_uid <= +0x178. */
    if (pvz2_config()->lod_force_repeat &&
        rewrite_word(img, sym().patch.lod_match_uid_bls, 0x9A000008u, kNopMovR0R0,
                     "lod: uid-order BLS->NOP"))
        any = true;
    return any;
}

/* "Is the engine clock synced with the game server?" (sub_81E948: `VLDR S0,[R0,#0x48]; MOV R0,#0; VCMPE; VMRS; MOVWNE R0,#1;
 * BX LR`, true when the server-time offset at clock+0x48 is non-zero). The port has no server, so it was always false, and
 * the world-map banner then never finds the next Level of the Day (sub_4117D4 returns null at once), so the countdown to the
 * next piñata ("10h 32m 33s hasta la siguiente fiesta") was never shown. The engine's own "now" (sub_81E960) is already
 * replaced by game_install_engine_clock with what the original returned once synced, so the flag is made to say so:
 * `MOV R0,#1; BX LR`. Also read by sub_69F830 (time left of the active event), which then takes its synced branch. */
bool enable_company_link_all_locales(pvz2_elf_image_t *img) {
    bool ok = false;
    const std::uint32_t fn = sym().patch.company_link_allowed_fn;
    if (fn != 0 && in_image(img, fn + 4)) {
        write_word(img, fn, kMovR0One);
        write_word(img, fn + 4, 0xE12FFF1Eu); /* BX LR */
        ok = true;
    }
    const std::uint32_t branch = sym().patch.company_button_skip_branch;
    if (branch != 0 && in_image(img, branch)) {
        write_word(img, branch, kNopMovR0R0); /* NOP the skip branch so the cloud button is always instantiated */
        ok = true;
    }
    /* The news button comes first and takes the company button's place (6.6.1 has the switch on): make its
     * skip branch (BNE) unconditional (B) so the menu always goes on to the cloud button. */
    const std::uint32_t news = sym().patch.news_button_branch;
    if (news != 0 && in_image(img, news)) {
        const std::uint32_t w = read_word(img, news);
        if ((w & 0xFF000000u) == 0x1A000000u)
            write_word(img, news, (w & 0x00FFFFFFu) | 0xEA000000u);
        else
            pvz2_log("[patch] news button branch (0x%x) is not the expected BNE -- skipped", news);
    }
    /* The Google Play (controller) button, which opens the port's settings, only exists when the age-gate
     * check passes: answer it with yes at the menu's call sites. */
    for (const std::uint32_t call : sym().patch.play_button_gate_calls) {
        if (call == 0 || !in_image(img, call)) continue;
        if ((read_word(img, call) & 0xFF000000u) == 0xEB000000u)
            write_word(img, call, kMovR0One);
        else
            pvz2_log("[patch] Google Play button check (0x%x) is not the expected BL -- skipped", call);
    }
    return ok;
}

bool force_clock_synced(pvz2_elf_image_t *img) {
    const std::uint32_t fn = sym().patch.clock_synced_fn;
    if (fn == 0 || !in_image(img, fn + 4)) return false;
    if (read_word(img, fn) != 0xED900A12u || read_word(img, fn + 4) != kMovR0Zero) {
        pvz2_log("[patch] clock synced (0x%x) is not the expected function -- skipped; the address in "
                 "src/game/symbols.cpp is wrong for this build",
                 fn);
        return false;
    }
    write_word(img, fn, kMovR0One);
    write_word(img, fn + 4, 0xE12FFF1Eu); /* BX LR */
    return true;
}

/* Makes a completed payment finish locally AND finish as validated. Both halves
 * are required: the first alone leaves the engine at its "Unable to contact
 * store" dialog, because the branch it selects is the one that records a receipt
 * as unvalidated. */
bool accept_receipt_locally(pvz2_elf_image_t *img) {
    const bool finish_now = rewrite_word(img, sym().patch.purchase_local_receipt, kMovR1One,
                                         kMovR1Zero, "receipt: finish without the server");
    const bool verdict = rewrite_word(img, sym().patch.purchase_receipt_verdict, kMovR0Zero,
                                      kMovR0One, "receipt: verdict");
    if (sym().patch.purchase_delivery_gate != 0) {
        const std::uint32_t gate = sym().patch.purchase_delivery_gate;
        if (in_image(img, gate)) {
            const std::uint32_t w = read_word(img, gate);
            if ((w & 0xFF000000u) == 0x0A000000u) {
                write_word(img, gate, kNopMovR0R0);
                pvz2_log("[patch] purchase delivery gate at 0x%x bypassed (forced delivered)", gate);
            }
        }
    }
    if (finish_now == verdict) return finish_now;

    /* Exactly one landed. Say so plainly rather than leaving a half-patched
     * flow to be diagnosed from the game's behaviour. */
    pvz2_log("[patch] only half of the receipt patch applied -- purchases will %s",
             finish_now ? "report \"Unable to contact store\""
                        : "hang waiting for server validation");
    return false;
}

static std::string s_locked_boss_name;

void zomboss_stage_hook(GuestCall &call) {
    const std::uint32_t zomboss = call.arg(0);
    const std::uint32_t stage_arg = call.arg(1);
    /* In 6.6.1 stage is already 1-indexed (1, 2, 3...); in 4.5.2 it is 0-indexed (0, 1, 2...). */
    const std::uint32_t phase = (std::strcmp(sym().version, "6.6.1") == 0) ? stage_arg : (stage_arg + 1);
    if (pvz2_presence_enabled()) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "Board BossPhase=%u", phase);
        pvz2_presence_note("state", buf);

        std::string detected_boss;
        if (phase <= 1) {
            s_locked_boss_name.clear();
        } else if (phase > 3) {
            detected_boss = "eighties";
            s_locked_boss_name = "eighties";
        } else if (!s_locked_boss_name.empty()) {
            detected_boss = s_locked_boss_name;
        }

        if (detected_boss.empty() && zomboss != 0 && call.in_bounds(zomboss, 0x800)) {
            // Check RtWeakString at zomboss + 0x50
            if (call.in_bounds(zomboss + 0x50, 8)) {
                const std::uint32_t pstr = call.read32(zomboss + 0x50);
                if (pstr > 0x10000 && call.in_bounds(pstr, 16)) {
                    std::string s = call.cstr(pstr, 64);
                    for (char &c : s) c = (char)std::tolower((unsigned char)c);
                    if (s.find("eighties") != std::string::npos) detected_boss = "eighties";
                    else if (s.find("pirate") != std::string::npos) detected_boss = "pirate";
                    else if (s.find("cowboy") != std::string::npos) detected_boss = "cowboy";
                    else if (s.find("future") != std::string::npos) detected_boss = "future";
                    else if (s.find("dark") != std::string::npos) detected_boss = "dark";
                    else if (s.find("beach") != std::string::npos) detected_boss = "beach";
                    else if (s.find("iceage") != std::string::npos) detected_boss = "iceage";
                    else if (s.find("lostcity") != std::string::npos) detected_boss = "lostcity";
                    else if (s.find("dino") != std::string::npos) detected_boss = "dino";
                    else if (s.find("egypt") != std::string::npos) detected_boss = "egypt";
                }
            }
            // Check pointers inside the object for boss identifiers
            for (std::uint32_t off = 0; detected_boss.empty() && off < 0x800; off += 4) {
                const std::uint32_t val = call.read32(zomboss + off);
                if (val > 0x10000 && call.in_bounds(val, 16)) {
                    std::string s = call.cstr(val, 64);
                    if (!s.empty()) {
                        for (char &c : s) c = (char)std::tolower((unsigned char)c);
                        if (s.find("eighties") != std::string::npos ||
                            s.find("multiescenario") != std::string::npos) {
                            detected_boss = "eighties";
                            break;
                        } else if (s.find("pirate") != std::string::npos) {
                            detected_boss = "pirate";
                        } else if (s.find("cowboy") != std::string::npos) {
                            detected_boss = "cowboy";
                        } else if (s.find("future") != std::string::npos) {
                            detected_boss = "future";
                        } else if (s.find("dark") != std::string::npos) {
                            detected_boss = "dark";
                        } else if (s.find("beach") != std::string::npos) {
                            detected_boss = "beach";
                        } else if (s.find("iceage") != std::string::npos) {
                            detected_boss = "iceage";
                        } else if (s.find("lostcity") != std::string::npos) {
                            detected_boss = "lostcity";
                        } else if (s.find("dino") != std::string::npos) {
                            detected_boss = "dino";
                        } else if (s.find("egypt") != std::string::npos) {
                            detected_boss = "egypt";
                        }
                    }
                }
            }
            // Also check inline bytes on stage 0/1 in case strings are short/inline
            if (detected_boss.empty() && phase <= 1) {
                for (std::uint32_t off = 0; off + 8 <= 0x800; ++off) {
                    char b[9];
                    for (int k = 0; k < 8; ++k) b[k] = (char)std::tolower((unsigned char)call.read8(zomboss + off + k));
                    b[8] = '\0';
                    if (std::memcmp(b, "eighties", 8) == 0) {
                        detected_boss = "eighties";
                        break;
                    }
                }
            }
            if (!detected_boss.empty() && s_locked_boss_name.empty()) {
                s_locked_boss_name = detected_boss;
            }
        }

        if (!detected_boss.empty()) {
            pvz2_presence_note("state", ("Board BossName=" + detected_boss).c_str());
            if (detected_boss == "eighties") {
                pvz2_presence_note("state", "Board EightiesBoss=true");
            }
        }
    }
    call.returns = false;
    call.regs[15] = call.img->so_base + sym().patch.zomboss_setup_stage;
}

bool patch_call_site(pvz2_elf_image_t *img, std::uint32_t call_offset, std::uint32_t target_addr) {
    if (!in_image(img, call_offset)) return false;
    const std::uint32_t word = read_word(img, call_offset);
    if ((word & kOpcodeMask) != kOpcodeBl) {
        std::printf("pvz2: [patch] call site 0x%x is not a BL (found 0x%08x)\n", call_offset, word);
        return false;
    }
    const std::uint32_t pc = img->so_base + call_offset;
    const std::int32_t diff = (std::int32_t)target_addr - (std::int32_t)(pc + 8);
    const std::uint32_t imm24 = ((std::uint32_t)(diff >> 2)) & 0x00FFFFFFu;
    const std::uint32_t new_bl = 0xEB000000u | imm24;
    write_word(img, call_offset, new_bl);
    return true;
}

std::uint32_t read_guest_lawn_app(GuestCall &c) {
    if (sym().global.lawn_app_got == 0) return 0;
    const std::uint32_t got_slot = c.img->so_base + sym().global.lawn_app_got;
    if (!c.in_bounds(got_slot, 4)) return 0;
    const std::uint32_t ptr_addr = c.read32(got_slot);
    if (ptr_addr == 0 || !c.in_bounds(ptr_addr, 4)) return 0;
    return c.read32(ptr_addr);
}

}  // namespace

void game_apply_patches(pvz2_elf_image_t *img) {
    if (img == nullptr) return;

    /* LoD/CDN sites are independent of the emulated store: they separate "apply
     * schedule while online" from GetNetworkStatus during boot (wifi-global
     * hangs the loading screen on resumable/PvZ2Web waits). */
    {
        const std::uint32_t *gates = sym().patch.lod_cdn_online_gate;
        const std::size_t count = sizeof(sym().patch.lod_cdn_online_gate) / sizeof(gates[0]);
        const unsigned n = patch_gate_list(img, gates, count, "lod/cdn");
        if (n != 0) {
            pvz2_log("[patch] lod/cdn: %u connectivity check(s) forced to \"online\" "
                     "so LoD can apply while boot stays offline",
                     n);
        }
    }

    /* LoD schedule commit (alod / wm) -- independent of connectivity patches. */
    if (force_lod_apply(img)) {
        pvz2_log("[patch] lod apply: stub->real apply, ready/match gates NOP'd so schedule can "
                 "commit Active LoD (tick BLEQ left alone)%s",
                 pvz2_config()->lod_force_repeat
                     ? "; force-repeat: progress + uid-order gates NOP'd, completed-field reset on"
                     : "; the engine's own completed-level rules are kept");
    }

    if (force_clock_synced(img)) {
        pvz2_log("[patch] engine clock reports \"synced\" so the world map can find the next Level of the Day "
                 "(countdown to the next piñata)");
    }

    if (enable_company_link_all_locales(img)) {
        pvz2_log("[patch] main menu port buttons enabled (\"P\" shown as the Cloud Save button in every locale, "
                 "Google Play button opens the settings)");
    }

    /* With the emulated store off the engine is meant to find no store at all,
     * and "no connection" is a perfectly good reason for it to say so. The
     * broker's connectivity checks read GetNetworkStatus, which is promoted to
     * wifi after boot (so LoD/CDN work); left alone they would let a purchase
     * start, RequestPayment is ignored and the dialog would sit on "Buying..."
     * forever. Force them offline instead. */
    if (pvz2_config()->emulate_iap == 0) {
        const std::uint32_t *gates = sym().patch.purchase_online_gate;
        const std::size_t count = sizeof(sym().patch.purchase_online_gate) / sizeof(gates[0]);
        const unsigned n = patch_gate_list(img, gates, count, "purchase", false);
        if (n != 0) {
            pvz2_log("[patch] purchase broker: %u connectivity check(s) forced to \"offline\" "
                     "(emulate_iap=0) so Buy reports \"no connection\" instead of hanging",
                     n);
        }
        return;
    }

    {
        const std::uint32_t *gates = sym().patch.purchase_online_gate;
        const std::size_t count = sizeof(sym().patch.purchase_online_gate) / sizeof(gates[0]);
        const unsigned patched = patch_gate_list(img, gates, count, "purchase");
        unsigned listed = 0;
        for (std::size_t i = 0; i < count && gates[i] != 0; ++i) ++listed;
        if (patched != 0) {
            pvz2_log("[patch] purchase broker: %u connectivity check(s) forced to \"online\" "
                     "so the emulated store is reachable offline",
                     patched);
        }
        if (patched < listed) {
            pvz2_log("[patch] %u purchase gate(s) left alone -- buying will report "
                     "\"Service Unavailable\"",
                     listed - patched);
        }
    }

    if (accept_receipt_locally(img)) {
        pvz2_log("[patch] purchase receipts are accepted locally, exactly as a validation "
                 "server answering \"passed\"");
    }
}

void game_apply_late_patches(pvz2_elf_image_t *img) {
    if (img == nullptr) return;

    /* Dynamic Difficulty override hook */
    if (sym().patch.dynamic_difficulty_fn != 0) {
        const std::uint32_t dda_target = sym().patch.dynamic_difficulty_fn;
        constexpr std::uint32_t kDdaPush = 0xe92d4830u; /* push {r4, r5, fp, lr} */
        install_svc_at(img, dda_target, kDdaPush, "board.dynamic_difficulty", [](GuestCall &call) {
            const char *mode = difficulty_for_level();
            if (!mode || std::strcmp(mode, "auto") == 0) {
                emulate_push(call, {4, 5, 11}, call.lr());
                call.no_return();
                call.regs[15] = call.img->so_base + sym().patch.dynamic_difficulty_fn + 4;
                return;
            }

            std::uint32_t tier = 999;
            if (std::strcmp(mode, "off") == 0) {
                tier = 999;
            } else if (mode[0] >= '1' && mode[0] <= '8' && mode[1] == '\0') {
                tier = static_cast<std::uint32_t>(mode[0] - '1');
            } else if (std::strcmp(mode, "hard_plus") == 0 ||
                       std::strcmp(mode, "hard_plus_plus") == 0 ||
                       std::strcmp(mode, "point_zero") == 0) {
                tier = 7;
            }
            call.set_result(tier);
        }, "dynamic difficulty override");
    }

    /* Lawnmower suppression for hard_plus_plus and point_zero */
    if (sym().patch.show_lawn_mowers_fn != 0) {
        const std::uint32_t slm_target = sym().patch.show_lawn_mowers_fn;
        const bool is_661 = (std::strcmp(sym().version, "6.6.1") == 0);
        const std::uint32_t kSlmExpect = is_661 ? 0xe92d4df0u : 0xe92d47f0u;
        install_svc_at(img, slm_target, kSlmExpect, "board.spawn_lawn_mower", [](GuestCall &call) {
            const char *mode = difficulty_for_level();
            if (mode && (std::strcmp(mode, "hard_plus_plus") == 0 || std::strcmp(mode, "point_zero") == 0)) {
                call.set_result(0);
                return;
            }
            const bool is_v661 = (std::strcmp(sym().version, "6.6.1") == 0);
            if (is_v661) {
                emulate_push(call, {4, 5, 6, 7, 8, 10, 11}, call.lr());
            } else {
                emulate_push(call, {4, 5, 6, 7, 8, 9, 10}, call.lr());
            }
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.show_lawn_mowers_fn + 4;
        }, "spawn lawn mower suppression");
    }

    /* Which rows have a lawn mower ready: the controller's box only goes onto those. */
    if (sym().patch.lawn_mower_update_fn != 0) {
        constexpr std::uint32_t kMowerUpdatePush = 0xe92d4ff0u; /* push {r4-r11, lr} */
        install_svc_at(img, sym().patch.lawn_mower_update_fn, kMowerUpdatePush, "lawn_mower.update",
                       [](GuestCall &call) {
            const std::uint32_t mower = call.regs[0];
            if (call.in_bounds(mower + sym().patch.lawn_mower_row_at, 8)) {
                const std::uint32_t row = call.read32(mower + sym().patch.lawn_mower_row_at);
                const std::uint32_t state = call.read32(mower + sym().patch.lawn_mower_state_at);
                if (row < 5) g_mower_seen_ms[row].store(state == 1 || state == 2 ? SDL_GetTicks() | 1u : 0u);
            }
            emulate_push_word(call, kMowerUpdatePush, call.lr());
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.lawn_mower_update_fn + 4u;
        }, "lawn mowers ready per row");
    }

    /* Hard++ and Point Zero change the level files themselves (see level_mods.h): the engine hands each RTON
     * file to its reader as one buffer, and when that file is a level the reader gets a modified copy
     * instead. The copy is never freed -- the reader keeps pointing into it while the level is built, and a
     * level is a few KB. */
    if (sym().patch.rton_open_memory_fn != 0) {
        const bool is_661 = (std::strcmp(sym().version, "6.6.1") == 0);
        const std::uint32_t kRtonOpenPush = is_661 ? 0xe92d4df0u  /* push {r4-r8, sl, fp, lr} */
                                                   : 0xe92d48f0u; /* push {r4-r7, fp, lr} */
        install_svc_at(img, sym().patch.rton_open_memory_fn, kRtonOpenPush, "rton.open_memory", [](GuestCall &call) {
            const std::uint32_t data = call.regs[1];
            std::uint32_t size = call.regs[2];
            static const char kLevelClass[] = "LevelDefinition";
            const std::uint8_t *bytes = static_cast<const std::uint8_t *>(
                size > 0 && size < (4u << 20) ? call.ptr(data, size) : nullptr);
            const bool is_level =
                bytes != nullptr &&
                std::search(bytes, bytes + size, kLevelClass, kLevelClass + sizeof(kLevelClass) - 1) != bytes + size;
            bool sandbox_replaced = false;
            if (is_level && pvz2_sandbox_active()) {
                const std::vector<std::uint8_t> sb = sandbox_pending_level_rton();
                if (!sb.empty()) {
                    const std::uint32_t copy = call.rt->heap.alloc((std::uint32_t)sb.size(), call.lr());
                    if (copy != 0) {
                        const std::uint32_t orig_size = size;
                        std::memcpy(call.ptr(copy, (std::uint32_t)sb.size()), sb.data(), sb.size());
                        call.regs[1] = copy;
                        call.regs[2] = (std::uint32_t)sb.size();
                        bytes = static_cast<const std::uint8_t *>(call.ptr(copy, (std::uint32_t)sb.size()));
                        size = (std::uint32_t)sb.size();
                        sandbox_replaced = true;
                        pvz2_log("[sandbox] replaced level buffer (%u -> %zu bytes)", orig_size, sb.size());
                    }
                }
            }
            if (is_level) {
                /* The level the game is about to play is the last one it read: remember whether it runs a
                 * conveyor belt (the controller's lawn mode lays its seed slots out differently). */
                static const char kConveyor[] = "ConveyorSeedBankProperties";
                g_level_has_conveyor.store(std::search(bytes, bytes + size, kConveyor,
                                                       kConveyor + sizeof(kConveyor) - 1) != bytes + size);
                static const char kLastStand[] = "LastStandMinigameProperties";
                g_level_last_stand.store(std::search(bytes, bytes + size, kLastStand,
                                                     kLastStand + sizeof(kLastStand) - 1) != bytes + size);
                const auto has = [&](const char *text) {
                    return std::search(bytes, bytes + size, text, text + std::strlen(text)) != bytes + size;
                };
                g_level_minigame_kind.store(has("BeghouledPresetProperties")    ? PVZ2_MINIGAME_BEGHOULED
                                            : has("VaseBreakerPresetProperties") ||
                                                    has("VaseBreakerEndlessProperties")
                                                ? PVZ2_MINIGAME_VASEBREAKER
                                            : has("CamelMinigameProperties")  ? PVZ2_MINIGAME_CAMELS
                                            : has("CannonMinigameProperties") ? PVZ2_MINIGAME_CANNONS
                                                                              : PVZ2_MINIGAME_NONE);
                g_level_has_seed_bank.store(has("SeedBank"));
                g_level_has_railcarts.store(has("RailcartProperties"));
                for (auto &seen : g_mower_seen_ms) seen.store(0);
                static const char *const kMinigameClasses[] = {
                    "CannonMinigameProperties", "CamelMinigameProperties", "CowboyMinigameProperties",
                    "BowlingMinigameProperties", "BeghouledPresetProperties", "BeghouledArcadeModuleProperties",
                    "VaseBreakerPresetProperties", "VaseBreakerArcadeModuleProperties", "VaseBreakerEndlessProperties",
                };
                bool minigame = false;
                for (const char *cls : kMinigameClasses) {
                    const std::size_t n = std::strlen(cls);
                    if (std::search(bytes, bytes + size, cls, cls + n) != bytes + size) {
                        minigame = true;
                        break;
                    }
                }
                g_level_is_minigame.store(minigame);
                static const char kJoust[] = "JoustGameModuleProperties";
                g_level_is_joust.store(std::search(bytes, bytes + size, kJoust, kJoust + sizeof(kJoust) - 1) !=
                                       bytes + size);
            }
            const char *mode = difficulty_for_level();
            LevelMods mods;
            if (mode != nullptr && std::strcmp(mode, "point_zero") == 0) {
                mods.potions = true;
                mods.horde_multiplier = 4;
                mods.no_mowers = true;
            } else if (mode != nullptr && std::strcmp(mode, "hard_plus_plus") == 0) {
                mods.horde_multiplier = 3;
                mods.no_mowers = true;
            }
            if (!sandbox_replaced && (mods.potions || mods.horde_multiplier > 1 || mods.no_mowers) && is_level) {
                const std::vector<std::uint8_t> level =
                    level_with_mods(std::vector<std::uint8_t>(bytes, bytes + size), mods);
                const std::uint32_t copy =
                    level.empty() ? 0 : call.rt->heap.alloc((std::uint32_t)level.size(), call.lr());
                if (copy != 0) {
                    std::memcpy(call.ptr(copy, (std::uint32_t)level.size()), level.data(), level.size());
                    call.regs[1] = copy;
                    call.regs[2] = (std::uint32_t)level.size();
                    pvz2_log("[difficulty] %s: level file modified (potions=%d, hordes x%d, no mowers=%d, %u -> %zu bytes)",
                             mode, (int)mods.potions, mods.horde_multiplier, (int)mods.no_mowers, size, level.size());
                }
            }
            /* Battlez: the tournament's plant (owner's panel) replaces the one the level forces. */
            if (is_level && g_level_is_joust.load()) {
                const std::string plant = dex::joust_forced_plant();
                const std::uint32_t data = call.regs[1], len = call.regs[2];
                const std::uint8_t *cur = (data != 0 && call.in_bounds(data, len)) ? static_cast<const std::uint8_t *>(call.ptr(data, len)) : nullptr;
                const std::vector<std::uint8_t> level =
                    (plant.empty() || cur == nullptr) ? std::vector<std::uint8_t>{}
                                                      : level_with_forced_plant(std::vector<std::uint8_t>(cur, cur + len), plant);
                const std::uint32_t copy =
                    level.empty() ? 0 : call.rt->heap.alloc((std::uint32_t)level.size(), call.lr());
                if (copy != 0) {
                    std::memcpy(call.ptr(copy, (std::uint32_t)level.size()), level.data(), level.size());
                    call.regs[1] = copy;
                    call.regs[2] = (std::uint32_t)level.size();
                    pvz2_log("[joust] Battlez level: forced plant set to %s (%u -> %zu bytes)", plant.c_str(), len,
                             level.size());
                }
            }
            if (std::strcmp(sym().version, "6.6.1") == 0) {
                emulate_push(call, {4, 5, 6, 7, 8, 10, 11}, call.lr());
            } else {
                emulate_push(call, {4, 5, 6, 7, 11}, call.lr());
            }
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.rton_open_memory_fn + 4;
        }, "difficulty level mods");
    }

    /* The sponsors' section of the game's credits. The text has just been read into a Buffer: {vtable, begin, end,
     * capacity, bits, read position, write position}, the last three counted in bits. It gets a longer copy,
     * which the Buffer frees like its own. */
    if (sym().patch.credits_text_at != 0) {
        sponsors::start();
        install_svc_at(img, sym().patch.credits_text_at, sym().patch.credits_text_word, "credits.text",
                       [](GuestCall &call) {
            const bool from_fp = sym().patch.credits_text_word == 0xe24b0c01u;
            const std::uint32_t buf = from_fp ? call.regs[11] - 0x100u : call.regs[13] + 0x198u;
            call.regs[0] = buf;
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.credits_text_at + 4u;
            if (!call.in_bounds(buf, 0x1c)) return;
            const std::uint32_t begin = call.read32(buf + 4u), end = call.read32(buf + 8u);
            if (begin == 0 || end <= begin || end - begin > (1u << 20) || !call.in_bounds(begin, end - begin)) return;
            const char *text = static_cast<const char *>(call.ptr(begin, end - begin));
            const std::string grown = sponsors::add_to_credits(std::string(text, end - begin));
            if (grown.empty()) return;
            const std::uint32_t size = (std::uint32_t)grown.size();
            const std::uint32_t copy = call.rt->heap.alloc(size, call.lr());
            if (copy == 0) return;
            std::memcpy(call.ptr(copy, size), grown.data(), size);
            call.write32(buf + 4u, copy);
            call.write32(buf + 8u, copy + size);
            call.write32(buf + 12u, copy + size);
            call.write32(buf + 16u, size * 8u);
            call.write32(buf + 24u, size * 8u);
            call.rt->heap.free_ptr(begin, call.lr());
            pvz2_log("[sponsors] section added to the credits (%u -> %u bytes)", end - begin, size);
        }, "sponsors in the credits");
    }

    /* The sandbox's dialogues: its level names its own narratives, whose lines are text keys the game's table does
     * not have; the sandbox answers them (sandbox_dialogue_line). The welcome window's Facebook box gets its
     * Discord texts the same way. Every other key goes to the game. */
    if (sym().patch.text_exists_fn != 0 && sym().patch.text_translate_fn != 0) {
        install_svc_at(img, sym().patch.text_exists_fn, sym().patch.text_exists_push, "text.exists",
                       [](GuestCall &call) {
            std::string text;
            if (port_text_for_key(call, call.regs[0], text)) {
                call.set_result(1);
                return;
            }
            emulate_push_word(call, sym().patch.text_exists_push, call.lr());
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.text_exists_fn + 4u;
        }, "the port's own texts (exists)");
        install_svc_at(img, sym().patch.text_translate_fn, sym().patch.text_translate_push, "text.translate",
                       [](GuestCall &call) {
            std::string text;
            const std::uint32_t out = call.regs[0];
            if (port_text_for_key(call, call.regs[1], text) && write_guest_wstring(call, out, text)) {
                call.set_result(out);
                return;
            }
            emulate_push_word(call, sym().patch.text_translate_push, call.lr());
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.text_translate_fn + 4u;
        }, "the port's own texts");
    }

    /* The sandbox's mold on 4.5.2, tile by tile. */
    if (sym().patch.mold_place_cmp != 0) {
        install_svc_at(img, sym().patch.mold_place_cmp, 0xe3500005u /* cmp r0, #5 */, "mold.place", [](GuestCall &call) {
            const auto &p = sym().patch;
            const std::uint32_t tile = (call.regs[5] - 0x174u) / 4u;
            const bool skip = call.regs[0] == 5u || pvz2_sandbox_mold_at((int)(tile / 5u), (int)(tile % 5u)) == 0;
            call.no_return();
            call.regs[15] = call.img->so_base + (skip ? p.mold_place_skip : p.mold_place_cover);
        }, "sandbox mold tiles");
        install_svc_at(img, sym().patch.mold_plant_cmp, 0xe1510007u /* cmp r1, r7 */, "mold.plant", [](GuestCall &call) {
            const auto &p = sym().patch;
            const std::int32_t column = (std::int32_t)call.regs[1], first = (std::int32_t)call.regs[7];
            const std::int32_t end = (std::int32_t)call.read32(call.regs[0] + 0x1cu);
            const int listed = pvz2_sandbox_mold_at(column, (int)call.read32(call.regs[5] + 4u));
            const bool refuse = listed >= 0 ? listed == 1 : (column >= first && column < end);
            call.no_return();
            call.regs[15] = call.img->so_base + (refuse ? p.mold_plant_refuse : p.mold_plant_allow);
        }, "sandbox mold planting");
    }

    /* The sandbox's Modern Day with bare rows, like the first levels of the tutorial: the board is told which rows
     * are earth and the turf is drawn only on the others. */
    if (sym().patch.turf_draw_at != 0) {
        install_svc_at(img, sym().patch.turf_draw_at, sym().patch.turf_draw_word, "sandbox.turf", [](GuestCall &call) {
            const auto &p = sym().patch;
            const std::uint32_t base = call.img->so_base;
            const std::uint32_t next = p.turf_draw_next != 0 ? base + p.turf_draw_next : call.lr();
            const int rows = pvz2_sandbox_sod_rows();
            const std::uint32_t g = call.regs[0], image = call.regs[1], x = call.regs[2], y = call.regs[3];
            call.no_return();
            if (rows < 0 || !call.in_bounds(image, 0x38)) {
                call.regs[14] = next;
                call.regs[15] = base + p.turf_draw_fn;
                return;
            }
            const std::uint32_t slot = call.read32(base + p.turf_app_got);
            const std::uint32_t app = slot != 0 && call.in_bounds(slot, 4) ? call.read32(slot) : 0;
            const std::uint32_t at = app + sym().global.lawn_app_board;
            const std::uint32_t board = app != 0 && call.in_bounds(at, 4) ? call.read32(at) : 0;
            if (board != 0 && call.in_bounds(board, 0x300))
                for (std::uint32_t row = 0; row < 5; ++row) {
                    if ((rows >> row) & 1) continue;
                    if (((pvz2_sandbox_sod_zombie_rows() >> row) & 1) == 0) {
                        call.write32(board + p.board_row_kind_at + 4u * row, 0);
                        call.write8(board + p.board_row_mower_at + row, 0);
                    }
                    for (std::uint32_t column = 0; column < 9; ++column)
                        call.write8(board + p.board_tile_locked_at + column * 5u + row, 1);
                }
            /* The pictures of the edges (sandbox_art.h). They come with the lawn's own atlas, but the game never asks
             * for them, so it has no reference to them: these are ours, and stay in the guest's memory. */
            using namespace sandbox_art;
            static std::uint32_t s_refs[2] = {0, 0};
            const std::uint32_t h = call.read32(image + 0x34u);
            std::uint32_t edges[2] = {0, 0};
            for (int i = 0; i < 2; ++i) {
                if (s_refs[i] == 0 && (s_refs[i] = call.rt->heap.alloc(64, call.lr())) != 0) {
                    for (std::uint32_t at = 0; at < 64; at += 4) call.write32(s_refs[i] + at, 0);
                    call.put_cstr(s_refs[i] + 24u, kTurfEdges[i].image);
                    call.write32(s_refs[i] + 0xcu, s_refs[i] + 24u);
                }
                if (s_refs[i] != 0) edges[i] = call.call_guest(base + p.image_by_ref_fn, &s_refs[i], 1);
                if (edges[i] != 0 && !call.in_bounds(edges[i], 0x38)) edges[i] = 0;
            }
            const auto scaled = [h](int v) { return v * (int)h / kTurfRowTop[5]; };
            int left = 0, right = 1 << 20; /* the part of the lawn being drawn, from the turf's left side */
            /* Draws the strip [from, to) of a picture, both in its own pixels, with its top left corner at (px, py). */
            const auto strip = [&](std::uint32_t pic, int from, int to, int px, int py) {
                const int cut = std::max(0, left - px), end = std::min((int)call.read32(pic + 0x30u), right - px);
                if (end <= cut) return;
                const std::uint32_t source = call.sp() - 32u;
                call.write32(source, (std::uint32_t)cut);
                call.write32(source + 4u, (std::uint32_t)from);
                call.write32(source + 8u, (std::uint32_t)(end - cut));
                call.write32(source + 12u, (std::uint32_t)(to - from));
                const std::uint32_t args[5] = {g, pic, x + (std::uint32_t)(px + cut), y + (std::uint32_t)py, source};
                call.call_guest(base + p.image_part_fn, args, 5);
            };
            const auto lay = [&](int rows) {
                for (int row = 0; row < 5; ++row) {
                    if (((rows >> row) & 1) == 0) continue;
                    const int first = row;
                    while (row < 4 && ((rows >> (row + 1)) & 1) != 0) ++row;
                    const int in = turf_edge_in(first, row);
                    const int top = scaled(kTurfRowTop[first]), bottom = scaled(kTurfRowTop[row + 1]);
                    strip(image, top, bottom, 0, top);
                    if (first > 0 && edges[first & 1] != 0) {
                        const TurfEdge &e = kTurfEdges[first & 1];
                        strip(edges[first & 1], 0, scaled(e.top + in), scaled(e.x), top - scaled(e.top));
                    }
                    if (row < 4 && edges[row & 1] != 0) {
                        const TurfEdge &e = kTurfEdges[row & 1];
                        strip(edges[row & 1], scaled(e.bottom - in), (int)call.read32(edges[row & 1] + 0x34u), scaled(e.x),
                              bottom - scaled(in));
                    }
                }
            };
            const int rolled = pvz2_sandbox_sod_roll_rows();
            std::uint32_t camera = 0;
            float place = 0;
            if (rolled != 0 && call.in_bounds(g + 8u, 4)) camera = call.read32(g + 8u);
            std::memcpy(&place, &camera, 4);
            const int reach = rolled != 0 ? std::min(pvz2_sandbox_sod_reach(place), 2000) : 2000;
            /* Behind the rolls all the turf is there; ahead of them, that of the other rows. */
            right = scaled(reach);
            if (reach > 0) lay(rows);
            if (reach < 800) {
                left = std::max(0, right);
                right = 1 << 20;
                lay(rows & ~rolled);
            }
            call.regs[15] = next;
        }, "sandbox bare rows");
    }

    /* Controller rumble from the game's own sounds: every sound event is played by name and the name is
     * hashed by Wwise's GetIDFromString first, so seeing the name is seeing the event. */
    if (sym().patch.wwise_id_from_string_fn != 0) {
        constexpr std::uint32_t kIdFromStringPush = 0xe92d4070u; /* push {r4, r5, r6, lr} */
        install_svc_at(img, sym().patch.wwise_id_from_string_fn, kIdFromStringPush, "wwise.id_from_string",
                       [](GuestCall &call) {
            const std::uint32_t name_ptr = call.regs[0];
            if (name_ptr != 0 && call.in_bounds(name_ptr, 1)) {
                const std::string ev = call.cstr(name_ptr, 96);
                /* So for some reason there was a bug making the Pianist Zombie play his dying sound at the
                 * start of every level that features him. This patch fixes that and also replaces the stupid
                 * loud music in Battlez with a better one.
                 * Preview Pianist zombies are removed when leaving the seed chooser ("LevelIntro") and
                 * ZombiePiano::OnRemoveFromBoard unconditionally fires Play_Zomb_Piano_Music_Destroy; we
                 * return 0 while !pvz2_game_is_in_level(). On 6.6.1, Play_Joust_Dashboard_Music is redirected
                 * to the OBB PvZ Heroes event intro+loop via joust_music_start(). */
                if (ev == "Play_Zomb_Piano_Music_Destroy" && !pvz2_game_is_in_level()) {
                    call.regs[0] = 0;
                    return;
                }
                rumble_for_sound(ev);
                if (std::strcmp(sym().version, "6.6.1") == 0) {
                    if (ev == "Play_Joust_Dashboard_Music") {
                        if (joust_music_start()) {
                            call.regs[0] = 0;
                            return;
                        }
                    } else if (ev == "Stop_Joust_Dashboard_Music" ||
                               ev == "Play_Music_Opening_Splash" ||
                               ev == "Play_Music_World" ||
                               ev == "Play_Zen_Garden_Music" ||
                               ev == "Play_Zomboss_Music") {
                        joust_music_fade_out();
                    }
                }
            }
            emulate_push(call, {4, 5, 6}, call.lr());
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.wwise_id_from_string_fn + 4;
        }, "sound rumble");
    }

    /* Another weird visual bug in this game version I had to patch because who knows how the OG devs
     * didn't notice something so obvious.
     * On 4.5.2, PlantNightshade::Init (0x61fa30) calls SetNumPetals(this, 3) before zeroing
     * this->m_pfPetals (+0x10), so uninitialized heap garbage makes freshly planted Nightshades show
     * their glowing blue Plant Food petals. Clear +0x10 on entry so SetNumPetals sees false. */
    if (sym().patch.nightshade_init_fn != 0) {
        constexpr std::uint32_t kNightshadeInitPush = 0xe92d4010u; /* push {r4, lr} */
        install_svc_at(img, sym().patch.nightshade_init_fn, kNightshadeInitPush, "nightshade.init",
                       [](GuestCall &call) {
            const std::uint32_t self = call.regs[0];
            if (self != 0 && call.in_bounds(self + 0x10u, 1)) {
                *static_cast<std::uint8_t *>(call.ptr(self + 0x10u, 1)) = 0;
            }
            emulate_push(call, {4}, call.lr());
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.nightshade_init_fn + 4;
        }, "Nightshade uninitialized petals fix");
    }

    /* Fix for the Zomboss level unlock animation playing twice.
     * On 4.5.2, SetupZombossNodeState (0x8b3120, 0x8b31cc) called vtable[+0x88] (PlayRevealAnim)
     * instead of vtable[+0x8c] (SetUnlocked), playing the reveal early on map load; and
     * ActionUnlockNodesSequence (0x8c62a4) only checked IsPlayingLabel("active") without the variant
     * suffix ("active2"/"active3" on Modern Day 32-34), skipping SetLocked() before the light beam. */
    for (std::uint32_t addr : sym().patch.zomboss_node_init_reveal) {
        if (addr != 0) {
            rewrite_word(img, addr, 0xe5901088u, 0xe590108cu, "WorldMap Zomboss init state");
        }
    }
    if (sym().patch.unlock_seq_child_check != 0) {
        constexpr std::uint32_t kCmpR7One = 0xe3570001u; /* cmp r7, #1 */
        install_svc_at(img, sym().patch.unlock_seq_child_check, kCmpR7One, "worldmap.unlock_child",
                       [](GuestCall &call) {
            bool should_lock = (call.regs[7] == 1);
            if (!should_lock && call.regs[6] != 0 && call.in_bounds(call.regs[6] + 0x168u, 4)) {
                std::int32_t variant = 0;
                std::memcpy(&variant, call.ptr(call.regs[6] + 0x168u, 4), 4);
                if (variant > 0 && call.regs[10] != 0 && call.in_bounds(call.regs[10] + 0xcu, 4)) {
                    std::uint32_t child = 0;
                    std::memcpy(&child, call.ptr(call.regs[10] + 0xcu, 4), 4);
                    if (child != 0 && call.in_bounds(child + 0xe1u, 2)) {
                        const auto *flags = static_cast<const std::uint8_t *>(call.ptr(child + 0xe1u, 2));
                        if (flags[0] != 0 && flags[1] == 0) {
                            should_lock = true;
                        }
                    }
                }
            }
            /* Replicate 0x8c62a8 (ldr r7, [sp, #0x14]) and 0x8c62ac (bne 0x8c6324). */
            if (call.in_bounds(call.regs[13] + 0x14u, 4)) {
                std::memcpy(&call.regs[7], call.ptr(call.regs[13] + 0x14u, 4), 4);
            }
            call.no_return();
            const std::uint32_t base = sym().patch.unlock_seq_child_check;
            call.regs[15] = call.img->so_base + (should_lock ? (base + 0xcu) : (base + 0x80u));
        }, "WorldMap boss node unlock sequence fix");
    }

    /* Gamepad auto-pickup sweep filter: prevent synthetic sun/coin pickup taps from firing or arming
     * tappable plants (Banana Launcher, Coconut Cannon, Magnifying Grass, Strawburst, Missile Toe,
     * Holly Barrier, Jack O' Lantern, Escape Root) or triggering railcarts, vases, and manual mowers. */
    if (sym().patch.touch_dispatch_blx != 0) {
        constexpr std::uint32_t kTouchDispatchBlx = 0xE12FFF32u; /* blx r2 */
        install_svc_at(img, sym().patch.touch_dispatch_blx, kTouchDispatchBlx, "touch.dispatch.blx",
                       [](GuestCall &call) {
            const std::uint32_t entry = call.regs[0];
            const std::uint32_t touch = call.regs[1];
            const std::uint32_t ret_pc = call.img->so_base + sym().patch.touch_dispatch_blx + 4u;
            if (call.in_bounds(touch, 8) && call.in_bounds(entry + 0x30u, 4)) {
                const std::uint32_t id0 = call.read32(touch);
                const std::uint32_t id1 = call.read32(touch + 4u);
                if ((id0 & 0xFFFF0000u) == 0x504B0000u || (id1 & 0xFFFF0000u) == 0x504B0000u) {
                    const std::uint32_t pri = call.read32(entry + 0x30u);
                    if (pri == 1u || pri == 2u || pri == 3u || pri == 6u) {
                        call.regs[0] = 0;
                        call.no_return();
                        call.regs[15] = ret_pc;
                        return;
                    }
                }
            }
            call.regs[14] = ret_pc;
            call.no_return();
            call.regs[15] = call.regs[2];
        }, "gamepad pickup sweep plant filter");
    }

    /* Battlez names: the game carries a player's name as a number and builds the text key of one of its
     * own names from it here. For our numbers (Discord accounts, see joust_local.cpp) the result is the
     * Discord name itself -- plain text, which the game shows as it is. */
    if (sym().patch.joust_avatar_name_fn != 0) {
        constexpr std::uint32_t kAvatarNamePush = 0xe92d4df0u; /* push {r4-r8, sl, fp, lr} */
        install_svc_at(img, sym().patch.joust_avatar_name_fn, kAvatarNamePush, "joust.avatar_name",
                       [](GuestCall &call) {
            std::string name;
            const std::uint32_t out = call.regs[0];
            if (pvz2_config()->verbose)
                pvz2_log("[joust] name id %d requested (lr=0x%08x)", (std::int32_t)call.regs[1],
                         call.lr() - call.img->so_base);
            if (dex::joust_player_name((std::int32_t)call.regs[1], name) && !name.empty()) {
                /* The result is a WIDE string (libc++ std::basic_string of 32-bit chars -- "onyxdum" written
                 * as bytes came out as "odnn"), always written in the long form {capacity|1, size, data}:
                 * the short one only holds one character. The UTF-8 name is decoded to code points. The
                 * game frees the buffer with operator delete, which lands in the same guest heap. */
                std::vector<std::uint32_t> wide;
                for (std::size_t i = 0; i < name.size();) {
                    const unsigned char c = (unsigned char)name[i];
                    std::uint32_t cp = c;
                    int extra = 0;
                    if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
                    else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
                    else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
                    ++i;
                    for (int k = 0; k < extra && i < name.size(); ++k, ++i)
                        cp = (cp << 6) | ((unsigned char)name[i] & 0x3F);
                    wide.push_back(cp);
                }
                const std::uint32_t n = (std::uint32_t)wide.size();
                bool written = false;
                {
                    const std::uint32_t cap = (n + 4) & ~3u; /* in characters */
                    const std::uint32_t data = call.rt->heap.alloc(cap * 4, call.lr());
                    if (data != 0) {
                        for (std::uint32_t i = 0; i < n; ++i) call.write32(data + i * 4, wide[i]);
                        call.write32(data + n * 4, 0);
                        call.write32(out, cap | 1u);
                        call.write32(out + 4, n);
                        call.write32(out + 8, data);
                        written = true;
                    }
                }
                if (written) {
                    call.set_result(out);
                    return;
                }
            }
            emulate_push(call, {4, 5, 6, 7, 8, 10, 11}, call.lr());
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.joust_avatar_name_fn + 4;
        }, "Battlez Discord names");
    }

    /* World map invite button (the envelope with a "+"): it opened the Facebook friends dialog, which has no
     * Facebook here. Its click handler now opens the port's own friends list (friends_screen.h), whose
     * "Invite" button copies the Discord invite link (social_invite.h). */
    if (sym().patch.social_button_click_fn != 0) {
        constexpr std::uint32_t kSocialClickPush = 0xe92d4800u; /* push {fp, lr} */
        install_svc_at(img, sym().patch.social_button_click_fn, kSocialClickPush, "worldmap.social_click",
                       [](GuestCall &) { friends_screen_request_open(); }, "friends list button");
        /* The game only shows the button with the "Social" switch on and the age gate passed. */
        const std::uint32_t br = sym().patch.social_button_switch_branch;
        const std::uint32_t bl = sym().patch.social_button_agegate_call;
        if (br != 0 && bl != 0 && in_image(img, bl) && (read_word(img, br) & 0xFF000000u) == 0x1A000000u &&
            (read_word(img, bl) & 0xFF000000u) == 0xEB000000u) {
            write_word(img, br, 0xE320F000u); /* NOP */
            write_word(img, bl, 0xE3A00001u); /* MOV R0,#1 */
            pvz2_log("[patch] world map invite button always shown");
        } else if (br != 0) {
            pvz2_log("[patch] world map invite button visibility check is not the expected code -- skipped");
        }
    }

    /* The Facebook box of the "Welcome!" window is the port's Discord sign-in (discord_welcome.h). */
    if (sym().patch.welcome_box_update_fn != 0) {
        constexpr std::uint32_t kUpdatePush = 0xe92d4070u; /* push {r4-r6, lr} */
        install_svc_at(img, sym().patch.welcome_box_update_fn, kUpdatePush, "welcome.update", [](GuestCall &call) {
            /* Linked or unlinked since it was built: "signed in", which the driver denies, has it built again. */
            static std::uint32_t box = 0, built = 0;
            const std::uint32_t self = call.arg(0), now = discord_welcome::state();
            if (box == self && built != now && call.in_bounds(self + 0x8cu, 1)) call.img->mem[self + 0x8cu] = 1;
            box = self;
            built = now;
            emulate_push_word(call, kUpdatePush, call.lr());
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.welcome_box_update_fn + 4u;
        }, "welcome window's Discord box");
        constexpr std::uint32_t kOnlineTest = 0xe3500000u; /* cmp r0, #0 */
        install_svc_at(img, sym().patch.welcome_box_click_at, kOnlineTest, "welcome.click", [](GuestCall &call) {
            discord_welcome::clicked();
            /* Leave the handler: pop {r4-r8, pc}. */
            const std::uint32_t sp = call.sp();
            for (int r = 0; r < 5; ++r) call.regs[4 + r] = call.read32(sp + 4u * (std::uint32_t)r);
            call.no_return();
            call.regs[15] = call.read32(sp + 20u);
            call.regs[13] = sp + 24u;
        }, "welcome window's Discord button");
        /* The box asks for its texts by plain string; only its own keys are looked at here. */
        install_svc_at(img, sym().patch.text_translate_cstr_fn, sym().patch.text_translate_push, "text.translate_cstr",
                       [](GuestCall &call) {
            const std::uint32_t out = call.regs[0], key = call.regs[1];
            std::string k, text;
            for (std::uint32_t i = 0; i < 40 && call.in_bounds(key + i * 4u, 4); ++i) {
                const std::uint32_t ch = call.read32(key + i * 4u);
                if (ch == 0 || ch > 0x7f || (i == 1 && ch != 'F')) break;
                k.push_back((char)ch);
            }
            if (k.size() > 2 && k.front() == '[' && k.back() == ']' &&
                discord_welcome::text_for_key(k.substr(1, k.size() - 2), text) && write_guest_wstring(call, out, text)) {
                call.set_result(out);
                return;
            }
            emulate_push_word(call, sym().patch.text_translate_push, call.lr());
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.text_translate_cstr_fn + 4u;
        }, "welcome window's Discord texts");
        rewrite_word(img, sym().patch.welcome_box_disable_at, kMovR1One, kMovR1Zero,
                     "welcome window's Discord button (always enabled)");
    }

    /* 6.6.1 removed the world-map Facebook/social button. Hook UIWorldMapNewsButton::Update (vtable slot 25)
     * so the port knows every frame when the top-left WorldMap / PlayModes HUD bar is visible (and not
     * covered by an in-game modal dialog) and draws its own native Friends button right next to News. */
    if (sym().patch.worldmap_news_draw_vslot != 0 && sym().patch.worldmap_news_draw_fn != 0 &&
        in_image(img, sym().patch.worldmap_news_draw_vslot)) {
        const std::uint32_t cur = read_word(img, sym().patch.worldmap_news_draw_vslot);
        const std::uint32_t expected_rel = img->so_base + sym().patch.worldmap_news_draw_fn;
        if (cur == expected_rel || cur == sym().patch.worldmap_news_draw_fn) {
            const std::uint32_t stub = make_guest_callback("worldmap.news_update", [](GuestCall &call) {
                const std::uint32_t self = call.arg(0);
                bool visible =
                    (self != 0 && call.in_bounds(self + 0x64u, 4) && (call.read32(self + 0x64u) & 1u) != 0);
                if (visible) {
                    const std::uint32_t lawn_app = read_guest_lawn_app(call);
                    if (lawn_app != 0 && call.in_bounds(lawn_app + 0x2d0u, 4)) {
                        const std::uint32_t widget_mgr = call.read32(lawn_app + 0x2d0u);
                        if (widget_mgr != 0 && call.in_bounds(widget_mgr + 0xb4u, 4)) {
                            if (call.read32(widget_mgr + 0x88u) != 0 || call.read32(widget_mgr + 0xb0u) != 0) {
                                visible = false;
                            }
                        }
                    }
                }
                friends_screen_set_hud_visible(visible ? 1 : 0);
                call.no_return();
                call.regs[15] = call.img->so_base + sym().patch.worldmap_news_draw_fn;
            });
            if (stub != 0) {
                write_word(img, sym().patch.worldmap_news_draw_vslot, stub);
                pvz2_log("[patch] hooked UIWorldMapNewsButton::Update for native Friends HUD button");
            }
        } else {
            pvz2_log("[patch] UIWorldMapNewsButton::Update vslot (0x%x) has 0x%08x (expected 0x%08x) -- skipped",
                     sym().patch.worldmap_news_draw_vslot, cur, expected_rel);
        }
    }

    /* Live Battlez (6.6.1): sync local score out, inject real-time rival score into the HUD meter & results
     * screen, and synchronize match start after plant selection. */
    static std::atomic<int> g_live_last_pushed_rival{-1};
    if (sym().patch.joust_hud_set_left_score_fn != 0) {
        install_svc_at(img, sym().patch.joust_hud_set_left_score_fn, 0xe92d4830u, "joust.set_left_score",
                       [](GuestCall &call) {
                           dex::joust_live_on_local_score((int)call.arg(1));
                           emulate_push(call, {4, 5, 11}, call.lr());
                           call.no_return();
                           call.regs[15] = call.img->so_base + sym().patch.joust_hud_set_left_score_fn + 4;
                       },
                       "Live Battlez local score");
    }
    if (sym().patch.joust_hud_set_right_score_fn != 0) {
        install_svc_at(img, sym().patch.joust_hud_set_right_score_fn, 0xe92d48f0u, "joust.set_right_score",
                       [](GuestCall &call) {
                           if (dex::joust_live_is_active()) {
                               const int rscore = dex::joust_live_rival_score();
                               call.regs[1] = (std::uint32_t)rscore;
                               g_live_last_pushed_rival.store(rscore, std::memory_order_relaxed);
                           }
                           emulate_push(call, {4, 5, 6, 7, 11}, call.lr());
                           call.no_return();
                           call.regs[15] = call.img->so_base + sym().patch.joust_hud_set_right_score_fn + 4;
                       },
                       "Live Battlez rival score");
    }
    if (sym().patch.joust_hud_set_timer_fn != 0) {
        install_svc_at(img, sym().patch.joust_hud_set_timer_fn, 0xe92d48f0u, "joust.set_timer",
                       [](GuestCall &call) {
                           if (dex::joust_live_is_active() && sym().patch.joust_hud_set_right_score_fn != 0) {
                               const int rscore = dex::joust_live_rival_score();
                               const std::uint32_t hud = call.arg(0);
                               if (hud != 0 && rscore != g_live_last_pushed_rival.load(std::memory_order_relaxed)) {
                                   g_live_last_pushed_rival.store(rscore, std::memory_order_relaxed);
                                   const std::uint32_t saved_r0 = call.regs[0];
                                   const std::uint32_t saved_r1 = call.regs[1];
                                   const std::uint32_t saved_r2 = call.regs[2];
                                   const std::uint32_t saved_r3 = call.regs[3];
                                   const std::uint32_t args[2] = {hud, (std::uint32_t)rscore};
                                   call.call_guest(call.img->so_base + sym().patch.joust_hud_set_right_score_fn,
                                                   args, 2);
                                   call.regs[0] = saved_r0;
                                   call.regs[1] = saved_r1;
                                   call.regs[2] = saved_r2;
                                   call.regs[3] = saved_r3;
                               }
                           }
                           emulate_push(call, {4, 5, 6, 7, 11}, call.lr());
                           call.no_return();
                           call.regs[15] = call.img->so_base + sym().patch.joust_hud_set_timer_fn + 4;
                       },
                       "Live Battlez HUD tick");
    }
    /* The opponent's score on the results screen is data+0x64 of the results data the screen copies in; for a
     * live match it is the rival's live score (kept below ours when the rival gave up). */
    if (sym().patch.joust_results_set_data_fn != 0) {
        install_svc_at(img, sym().patch.joust_results_set_data_fn, 0xe92d4c10u, "joust.results_set_data",
                       [](GuestCall &call) {
                           const std::uint32_t data = call.arg(1);
                           if (dex::joust_live_is_active() && data != 0 && call.in_bounds(data + 0x64u, 4)) {
                               call.write32(data + 0x64u, (std::uint32_t)dex::joust_live_rival_score());
                           }
                           emulate_push(call, {4, 10, 11}, call.lr());
                           call.no_return();
                           call.regs[15] = call.img->so_base + sym().patch.joust_results_set_data_fn + 4;
                       },
                       "Live Battlez results score");
    }
    if (sym().patch.joust_finish_match_fn != 0) {
        install_svc_at(img, sym().patch.joust_finish_match_fn, 0xe92d4c10u, "joust.finish_match",
                       [](GuestCall &call) {
                           if (dex::joust_live_is_active()) {
                               dex::joust_live_on_local_finished();
                               const std::uint32_t mod = call.arg(0);
                               if (mod != 0 && call.in_bounds(mod + 0x18u, 4)) {
                                   const std::uint32_t hud = call.read32(mod + 0x18u);
                                   if (hud != 0 && call.in_bounds(hud + 0xa4u, 4)) {
                                       call.write32(hud + 0xa4u, (std::uint32_t)dex::joust_live_rival_score());
                                   }
                               }
                           }
                           emulate_push(call, {4, 10, 11}, call.lr());
                           call.no_return();
                           call.regs[15] = call.img->so_base + sym().patch.joust_finish_match_fn + 4;
                       },
                       "Live Battlez match finish");
    }
    /* Live Battlez: when the rival gives up (or vanishes), end this player's match now. Every frame of the level
     * passes through JoustGameModule::Update; on the frame the rival's surrender is known, it is replaced by
     * the game's own "end the match now" (timer cleared, then FinishMatch), which shows the victory screen --
     * joust_live_rival_score() already keeps a surrendered rival's score below ours. */
    if (sym().patch.joust_module_update_fn != 0 && sym().patch.joust_end_match_now_fn != 0) {
        install_svc_at(img, sym().patch.joust_module_update_fn, 0xe92d4c70u, "joust.module_update",
                       [](GuestCall &call) {
                           const std::uint32_t module = call.arg(0);
                           /* +0x1c: the level is running (Update itself returns at once otherwise). */
                           const bool running =
                               module != 0 && call.in_bounds(module + 0x1cu, 1) && call.read8(module + 0x1cu) != 0;
                           /* First frame of the match clock: the rival's score is pushed to the HUD anew. */
                           if (running && dex::joust_live_on_level_frame())
                               g_live_last_pushed_rival.store(-1, std::memory_order_relaxed);
                           if (running && dex::joust_live_take_forced_end()) {
                               pvz2_log("[joust-live] rival gave up: ending the match (module 0x%08x)", module);
                               call.no_return();
                               call.regs[15] = call.img->so_base + sym().patch.joust_end_match_now_fn;
                               return;
                           }
                           emulate_push(call, {4, 5, 6, 10, 11}, call.lr());
                           call.no_return();
                           call.regs[15] = call.img->so_base + sym().patch.joust_module_update_fn + 4;
                       },
                       "Live Battlez rival surrender");
    }
    if (sym().patch.joust_matchmaking_enter_fn != 0) {
        install_svc_at(img, sym().patch.joust_matchmaking_enter_fn, 0xe92d4c70u, "joust.mm_enter",
                       [](GuestCall &call) {
                           dex::joust_set_matchmaking_adaptor(call.arg(0));
                           emulate_push(call, {4, 5, 6, 10, 11}, call.lr());
                           call.no_return();
                           call.regs[15] = call.img->so_base + sym().patch.joust_matchmaking_enter_fn + 4;
                       },
                       "Battlez matchmaking enter");
    }
    if (sym().patch.joust_matchmaking_dtor_fn != 0) {
        install_svc_at(img, sym().patch.joust_matchmaking_dtor_fn, 0xe92d4c10u, "joust.mm_dtor",
                       [](GuestCall &call) {
                           if (dex::joust_get_matchmaking_adaptor() == call.arg(0)) {
                               dex::joust_set_matchmaking_adaptor(0);
                           }
                           emulate_push(call, {4, 10, 11}, call.lr());
                           call.no_return();
                           call.regs[15] = call.img->so_base + sym().patch.joust_matchmaking_dtor_fn + 4;
                       },
                       "Battlez matchmaking destroy");
    }

    if (sym().patch.zomboss_setup_stage == 0) return;

    /* Hook ZombieZombossMech::SetupStage directly at its entry point */
    const std::uint32_t target = sym().patch.zomboss_setup_stage;
    const std::uint32_t expect = (std::strcmp(sym().version, "6.6.1") == 0) ? 0xe92d4ff0u : 0xe92d48f0u;
    if (in_image(img, target) && read_word(img, target) == expect) {
        install_svc_at(img, target, expect, "zomboss.stage.enter", [](GuestCall &call) {
            zomboss_stage_hook(call);
            if (std::strcmp(sym().version, "6.6.1") == 0) {
                emulate_push(call, {4, 5, 6, 7, 8, 9, 10, 11}, call.lr());
            } else {
                emulate_push(call, {4, 5, 6, 7, 11}, call.lr());
            }
            call.no_return();
            call.regs[15] = call.img->so_base + sym().patch.zomboss_setup_stage + 4;
        }, "zomboss stage probe");
        pvz2_log("[patch] hooked zomboss stage entry at 0x%x directly", target);
        return;
    }

    const std::uint32_t trampoline =
        make_guest_callback("ZombieZombossMech.SetupStage", zomboss_stage_hook);
    if (trampoline == 0) {
        std::printf("pvz2: [patch] failed to allocate trampoline for ZombieZombossMech.SetupStage\n");
        return;
    }

    if (sym().patch.zomboss_stage_init_call != 0) {
        patch_call_site(img, sym().patch.zomboss_stage_init_call, trampoline);
    }
    if (sym().patch.zomboss_stage_change_call != 0) {
        patch_call_site(img, sym().patch.zomboss_stage_change_call, trampoline);
    }
}

namespace {

/* Runtime probes for sub_3487AC / sub_40F44C. Entry is overwritten with SVC
 * (same index as a make_guest_callback stub). The handler emulates the original
 * PUSH but parks an exit trampoline as the saved LR so the matching POP reports
 * the return value without a nested call_guest (which would lose stack args). */
constexpr std::uint32_t kLodApplyPush = 0xE92D4070u; /* PUSH {r4,r5,r6,lr} */
constexpr std::uint32_t kLodMatchPush = 0xE92D4BF0u; /* PUSH {r4-r9,r11,lr} */
constexpr std::uint32_t kLodWriterPush = 0xE92D4010u; /* PUSH {r4,lr} */

/* Profile/LoD object fields touched by sub_69F8DC / getters next to it. */
constexpr std::uint32_t kLodOffPrev = 0x178;
constexpr std::uint32_t kLodOffAlod = 0x184;
constexpr std::uint32_t kLodOffWmish = 0x190;

struct LodProbeFrame {
    std::uint32_t lr = 0;
    std::uint32_t r0 = 0, r1 = 0, r2 = 0, r3 = 0;
    std::uint32_t seq = 0;
    std::uint32_t pre_178 = 0, pre_184 = 0, pre_190 = 0;
    bool obj_ok = false;
    std::chrono::steady_clock::time_point t0{};
};

thread_local std::vector<LodProbeFrame> g_lod_apply_frames;
thread_local std::vector<LodProbeFrame> g_lod_match_frames;
std::uint32_t g_lod_apply_exit_stub = 0;
std::uint32_t g_lod_match_exit_stub = 0;
std::atomic<std::uint32_t> g_lod_apply_seq{0};
std::atomic<std::uint32_t> g_lod_match_seq{0};

bool lod_obj_readable(GuestCall &c, std::uint32_t obj) {
    return obj >= 0x01000000u && c.in_bounds(obj, 0x200);
}

bool lod_interesting_str(const std::string &s) {
    if (s == "none" || s == "default" || s == "Default") return true;
    if (s.size() >= 5 && s.compare(0, 4, "lod_") == 0) return true;
    return false;
}

/* Dump alod-ish dwords + any nearby cstring/"none"/"lod_*" pointers or SSO. */
void dump_lod_object_state(GuestCall &c, std::uint32_t obj, const char *tag, std::uint32_t pre_178,
                           std::uint32_t pre_184, std::uint32_t pre_190, bool have_pre) {
    if (!lod_obj_readable(c, obj)) {
        c.log("[lod-apply] %s obj=0x%08x not a dumpable pointer", tag, obj);
        return;
    }
    const std::uint32_t v178 = c.read32(obj + kLodOffPrev);
    const std::uint32_t v184 = c.read32(obj + kLodOffAlod);
    const std::uint32_t v190 = c.read32(obj + kLodOffWmish);
    if (have_pre) {
        c.log("[lod-apply] %s obj=0x%08x +0x178=%u->%u +0x184(alod?)=%u->%u +0x190=%u->%u", tag,
              obj, pre_178, v178, pre_184, v184, pre_190, v190);
    } else {
        c.log("[lod-apply] %s obj=0x%08x +0x178=%u +0x184(alod?)=%u +0x190=%u", tag, obj, v178,
              v184, v190);
    }

    unsigned hits = 0;
    for (std::uint32_t off = 0; off < 0x200 && hits < 12; off += 4) {
        /* Inline short string (SSO / embedded). */
        if (c.in_bounds(obj + off, 8)) {
            const std::string inline_s = c.cstr(obj + off, 16);
            if (lod_interesting_str(inline_s)) {
                c.log("[lod-apply] %s obj+0x%x inline \"%s\"", tag, off, inline_s.c_str());
                ++hits;
                continue;
            }
        }
        const std::uint32_t p = c.read32(obj + off);
        if (!c.in_bounds(p, 8)) continue;
        const std::string s = c.cstr(p, 32);
        if (!lod_interesting_str(s)) continue;
        c.log("[lod-apply] %s obj+0x%x -> \"%s\" (ptr=0x%08x)", tag, off, s.c_str(), p);
        ++hits;
    }
}

void lod_apply_exit(GuestCall &c) {
    if (g_lod_apply_frames.empty()) {
        c.log("[lod-apply] EXIT without matching ENTER (r0=0x%08x lr=0x%08x) -- probe stack "
              "corrupt?",
              c.arg(0), c.lr());
        return;
    }
    const LodProbeFrame fr = g_lod_apply_frames.back();
    g_lod_apply_frames.pop_back();
    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                             fr.t0)
                        .count();
    const std::time_t wall = (std::time_t)(std::time(nullptr) + pvz2_time_offset_sec());
    c.log("[lod-apply] EXIT  #%u r0=0x%08x (%.3f ms) wall=%lld caller_lr=0x%08x "
          "enter_args=(0x%08x,0x%08x,0x%08x,0x%08x)",
          fr.seq, c.arg(0), ms, (long long)wall, fr.lr, fr.r0, fr.r1, fr.r2, fr.r3);
    if (fr.obj_ok) {
        dump_lod_object_state(c, fr.r0, "post", fr.pre_178, fr.pre_184, fr.pre_190, true);
    } else if (lod_obj_readable(c, fr.r0)) {
        dump_lod_object_state(c, fr.r0, "post", 0, 0, 0, false);
    }
    c.regs[14] = fr.lr;
}

void lod_apply_enter(GuestCall &c) {
    LodProbeFrame fr;
    fr.lr = c.lr();
    fr.r0 = c.arg(0);
    fr.r1 = c.arg(1);
    fr.r2 = c.arg(2);
    fr.r3 = c.arg(3);
    fr.seq = g_lod_apply_seq.fetch_add(1) + 1;
    fr.t0 = std::chrono::steady_clock::now();
    fr.obj_ok = lod_obj_readable(c, fr.r0);
    if (fr.obj_ok) {
        fr.pre_178 = c.read32(fr.r0 + kLodOffPrev);
        fr.pre_184 = c.read32(fr.r0 + kLodOffAlod);
        fr.pre_190 = c.read32(fr.r0 + kLodOffWmish);
    }
    g_lod_apply_frames.push_back(fr);

    const std::time_t wall = (std::time_t)(std::time(nullptr) + pvz2_time_offset_sec());
    c.log("[lod-apply] ENTER #%u r0=0x%08x r1=0x%08x r2=0x%08x r3=0x%08x lr=0x%08x "
          "sp=0x%08x wall=%lld",
          fr.seq, fr.r0, fr.r1, fr.r2, fr.r3, fr.lr, c.sp(), (long long)wall);
    if (fr.obj_ok) {
        dump_lod_object_state(c, fr.r0, "pre", fr.pre_178, fr.pre_184, fr.pre_190, false);
    }

    /* PUSH {r4,r5,r6,lr} with the exit stub as the saved return address. */
    emulate_push(c, {4, 5, 6}, g_lod_apply_exit_stub);
    /* Resume at the instruction after the SVC we planted (original SUB sp,#8). */
    c.no_return();
}

/* Profile object is r1 (sb) in sub_40F44C -- r0 is the LoD props/manager. */
constexpr std::uint32_t kLodMaxSaneEndSkewSec = 2u * 86400u; /* LoD days are 1-long */

void lod_match_exit(GuestCall &c) {
    if (g_lod_match_frames.empty()) {
        c.log("[lod-match] EXIT without matching ENTER (r0=0x%08x lr=0x%08x) -- probe stack "
              "corrupt?",
              c.arg(0), c.lr());
        return;
    }
    const LodProbeFrame fr = g_lod_match_frames.back();
    g_lod_match_frames.pop_back();
    const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                             fr.t0)
                        .count();
    const std::time_t wall = (std::time_t)(std::time(nullptr) + pvz2_time_offset_sec());

    /* sub_40F44C keeps the out-byte in R6 (= original R2). The path that
     * actually runs the UID writer (BL 69F8DC) then falls into the epilogue
     * with the writer's R0 (=0) and never executes the success STRB R0,[R6]
     * at 0x40F564. Apply reads that stack byte to arm the map LoD strip --
     * so a fresh commit looks "applied" in the profile but the banner stays
     * dark. Force the out-flag + return when Active LoD landed. */
    if (fr.obj_ok && lod_obj_readable(c, fr.r1)) {
        const std::uint32_t alod = c.read32(fr.r1 + kLodOffAlod);
        const std::uint32_t end = c.read32(fr.r1 + kLodOffWmish);
        const std::uint32_t now = (std::uint32_t)(std::time(nullptr) + pvz2_time_offset_sec());
        const bool active = alod != 0 && end > now && (end - now) <= kLodMaxSaneEndSkewSec;
        if (active) {
            if (c.in_bounds(fr.r2, 1)) {
                const std::uint8_t prev = c.read8(fr.r2);
                if (prev != 1) {
                    c.write8(fr.r2, 1);
                    c.log("[lod-match] force out-flag @0x%08x %u -> 1 (alod=%u end=%u)", fr.r2,
                          prev, alod, end);
                }
            }
            if (c.arg(0) == 0) {
                c.regs[0] = 1;
                c.log("[lod-match] force return 1 (writer left r0=0 after alod=%u)", alod);
            }
        }
    }

    c.log("[lod-match] EXIT  #%u r0=0x%08x (%.3f ms) wall=%lld caller_lr=0x%08x "
          "enter_args=(0x%08x,0x%08x,0x%08x,0x%08x)",
          fr.seq, c.arg(0), ms, (long long)wall, fr.lr, fr.r0, fr.r1, fr.r2, fr.r3);
    if (fr.obj_ok) {
        dump_lod_object_state(c, fr.r1, "profile-post", fr.pre_178, fr.pre_184, fr.pre_190, true);
    } else if (lod_obj_readable(c, fr.r1)) {
        dump_lod_object_state(c, fr.r1, "profile-post", 0, 0, 0, false);
    }
    c.regs[14] = fr.lr;
}

void lod_match_enter(GuestCall &c) {
    LodProbeFrame fr;
    fr.lr = c.lr();
    fr.r0 = c.arg(0);
    fr.r1 = c.arg(1);
    fr.r2 = c.arg(2);
    fr.r3 = c.arg(3);
    fr.seq = g_lod_match_seq.fetch_add(1) + 1;
    fr.t0 = std::chrono::steady_clock::now();
    /* Active-UID fields live on the profile (r1), not the props object (r0). */
    fr.obj_ok = lod_obj_readable(c, fr.r1);
    if (fr.obj_ok) {
        fr.pre_178 = c.read32(fr.r1 + kLodOffPrev);
        fr.pre_184 = c.read32(fr.r1 + kLodOffAlod);
        fr.pre_190 = c.read32(fr.r1 + kLodOffWmish);

        const std::uint32_t now = (std::uint32_t)(std::time(nullptr) + pvz2_time_offset_sec());
        /* Far-future alodet (e.g. 2031 birthday) sticks the map banner at
         * ~40000h and blocks re-match. Clear so today's schedule can commit. */
        if (fr.pre_190 > now && fr.pre_190 - now > kLodMaxSaneEndSkewSec) {
            c.log("[lod-match] clearing stale Active LoD alod=%u end=%u (now=%u, +%.1f days) "
                  "on profile 0x%08x",
                  fr.pre_184, fr.pre_190, now, (fr.pre_190 - now) / 86400.0, fr.r1);
            c.write32(fr.r1 + kLodOffPrev, 0);
            c.write32(fr.r1 + kLodOffAlod, 0);
            c.write32(fr.r1 + kLodOffWmish, 0);
            fr.pre_178 = fr.pre_184 = fr.pre_190 = 0;
        } else if (pvz2_config()->lod_force_repeat && fr.pre_184 != 0 && fr.pre_178 == fr.pre_184 && fr.pre_190 > now &&
                   (fr.pre_190 - now) <= kLodMaxSaneEndSkewSec) {
            /* Prior probe sync set +0x178==alod; that makes apply's R4!=0 and
             * clobbers the map out-flag. Real writer leaves +0x178 behind. */
            c.log("[lod-match] un-sync +0x178 %u -> 0 (was == alod; map out-flag needs "
                  "+0x178 < +0x184) on 0x%08x",
                  fr.pre_178, fr.r1);
            c.write32(fr.r1 + kLodOffPrev, 0);
            fr.pre_178 = 0;
        }
        /* Do NOT raise +0x178 to match alod — see above. */
    }
    g_lod_match_frames.push_back(fr);

    const std::time_t wall = (std::time_t)(std::time(nullptr) + pvz2_time_offset_sec());
    c.log("[lod-match] ENTER #%u r0=0x%08x r1=0x%08x r2=0x%08x r3=0x%08x lr=0x%08x "
          "sp=0x%08x wall=%lld",
          fr.seq, fr.r0, fr.r1, fr.r2, fr.r3, fr.lr, c.sp(), (long long)wall);
    if (fr.obj_ok) {
        dump_lod_object_state(c, fr.r1, "profile-pre", fr.pre_178, fr.pre_184, fr.pre_190, false);
    }

    /* PUSH {r4-r9,r11,lr} with the exit stub as the saved return address. */
    emulate_push(c, {4, 5, 6, 7, 8, 9, 11}, g_lod_match_exit_stub);
    /* Resume at SUB sp,#0x10 after the SVC. */
    c.no_return();
}

/* sub_69F8DC -- Active UID / state writer (STR to +0x184 / +0x190). Enter-only. */
void lod_uid_writer_enter(GuestCall &c) {
    const std::uint32_t obj = c.arg(0);
    const std::uint32_t a = c.arg(1);
    const std::uint32_t b = c.arg(2);
    const std::uint32_t prev_alod =
        lod_obj_readable(c, obj) ? c.read32(obj + kLodOffAlod) : 0xffffffffu;
    if (a != prev_alod) {
        c.log("[lod-apply] UID-WRITER obj=0x%08x alod %u -> %u end=%u lr=0x%08x", obj, prev_alod, a,
              b, c.lr());
    }
    /* Leave +0x178 alone — see lod_match_enter. Syncing it to alod made
     * apply's R4!=0 path clobber the world-map LoD out-flag. */
    /* PUSH {r4,lr} with the real return address. */
    emulate_push(c, {4}, c.lr());
    c.no_return();
}

bool install_svc_at(pvz2_elf_image_t *img, std::uint32_t offset, std::uint32_t expect_word,
                    const char *enter_name, ImportHandler enter_fn, const char *what) {
    if (offset == 0) return false;
    if (!in_image(img, offset)) {
        pvz2_log("[lod-apply] %s skipped -- 0x%x outside image", what, offset);
        return false;
    }
    const std::uint32_t word = read_word(img, offset);
    if (word != expect_word) {
        pvz2_log("[lod-apply] %s skipped -- entry 0x%x is 0x%08x, expected 0x%08x", what, offset,
                 word, expect_word);
        return false;
    }
    const std::uint32_t enter_stub = make_guest_callback(enter_name, enter_fn);
    if (enter_stub == 0) {
        pvz2_log("[lod-apply] %s skipped -- trampoline table full", what);
        return false;
    }
    std::uint32_t svc = 0;
    std::memcpy(&svc, &img->mem[enter_stub], 4);
    write_word(img, offset, svc);
    pvz2_log("[lod-apply] %s armed at 0x%x (svc via 0x%08x)", what, offset, enter_stub);
    return true;
}

}  // namespace

void game_install_lod_apply_probe(pvz2_elf_image_t *img) {
    if (img == nullptr) return;

    g_lod_apply_exit_stub = make_guest_callback("lod.apply.exit", lod_apply_exit);
    if (g_lod_apply_exit_stub == 0) {
        pvz2_log("[lod-apply] probe skipped -- trampoline table full (exit stub)");
        return;
    }
    g_lod_match_exit_stub = make_guest_callback("lod.match.exit", lod_match_exit);
    if (g_lod_match_exit_stub == 0) {
        pvz2_log("[lod-match] probe skipped -- trampoline table full (exit stub)");
        return;
    }

    install_svc_at(img, sym().patch.lod_apply_fn, kLodApplyPush, "lod.apply.enter", lod_apply_enter,
                   "apply probe");
    install_svc_at(img, sym().patch.lod_match_fn, kLodMatchPush, "lod.match.enter", lod_match_enter,
                   "match probe");
    install_svc_at(img, sym().patch.lod_uid_writer_fn, kLodWriterPush, "lod.uid.writer",
                   lod_uid_writer_enter, "UID-writer probe");
}

/* --- reward-screen singleton fix ------------------------------------------ *
 *
 * Each handler runs in place of ONE instruction (the PUSH at a function entry), so it
 * has to do what that instruction did; install_svc_at checks it is that instruction. */
namespace {

constexpr std::uint32_t kScrCreatePush = 0xE92D48F0u;  /* PUSH {r4-r7,fp,lr} */
constexpr std::uint32_t kScrDestroyPush = 0xE92D4070u; /* PUSH {r4,r5,r6,lr} */

/* The reward-screen singleton (see GameSymbols::patch.scr_global).
 *
 * Its create function stores the new object in a global without
 * checking it, and its destroy function destroys whatever the global holds. The epic
 * finale opens two of these at once -- the journal's "continue / back to map" screen,
 * then the quest-award screen a second later -- so the first is orphaned: the award
 * screen's destroy clears the global, and when the journal screen later closes itself
 * its destroy finds 0 and does nothing. The screen stays registered as a widget and
 * swallows every click on the map afterwards.
 *
 * Nested screens are meant to behave like a stack, so that is what this makes them:
 * create remembers the instance it is about to overwrite, and a destroy that finds the
 * global empty takes the remembered one back out first. Plain, non-overlapping use
 * (the only case that worked before) never touches the stack. */
std::vector<std::uint32_t> g_scr_stack;

/* A libc++ std::string (12 bytes, short-string flag in bit 0 of byte 0). */
std::string guest_std_string(GuestCall &c, std::uint32_t p) {
    if (!c.in_bounds(p, 12)) return "<unreadable>";
    std::uint32_t size, data;
    const std::uint8_t b0 = c.read8(p);
    if (b0 & 1) {
        size = c.read32(p + 4);
        data = c.read32(p + 8);
    } else {
        size = b0 >> 1;
        data = p + 1;
    }
    if (size > 4000) size = 4000;
    if (!c.in_bounds(data, size)) return "<unreadable>";
    std::string out;
    out.reserve(size);
    for (std::uint32_t i = 0; i < size; ++i) out.push_back((char)c.read8(data + i));
    return out;
}

std::uint32_t read_guest_gsm(GuestCall &c) {
    if (sym().global.gsm_got == 0) return 0;
    const std::uint32_t got_slot = c.img->so_base + sym().global.gsm_got;
    if (!c.in_bounds(got_slot, 4)) return 0;
    const std::uint32_t ptr_addr = c.read32(got_slot);
    if (ptr_addr == 0 || !c.in_bounds(ptr_addr, 4)) return 0;
    return c.read32(ptr_addr);
}

std::string read_guest_worldmap_node(GuestCall &c) {
    if (!c.img || c.img->so_base == 0) return "";
    if (sym().global.world_map_slot == 0) return "";
    const std::uint32_t slot = c.img->so_base + sym().global.world_map_slot;
    if (!c.in_bounds(slot, 4)) return "";
    const std::uint32_t mgr = c.read32(slot);
    if (mgr == 0 || !c.in_bounds(mgr + 0x84u, 12)) return "";
    return guest_std_string(c, mgr + 0x84u);
}

bool is_modern34_board_context(GuestCall &c) {
    const std::string node = read_guest_worldmap_node(c);
    if (node == "modern34") return true;
    if (credits_is_modern34_won()) return true;
    if (credits_get_modern34_active()) return true;

    const std::string b_lvl = dex::current_board_level();
    const std::int32_t known_num = dex::current_board_level_number();
    const bool is_modern = (dex::current_world() == "modern" || b_lvl.find("modern") != std::string::npos ||
                            node.rfind("modern", 0) == 0);
    const bool is_day34 = (known_num == 34 || b_lvl.find("34") != std::string::npos ||
                           b_lvl == "modern34" || (is_modern && b_lvl.find("modern_zomboss_") != std::string::npos));
    return is_modern && is_day34;
}

void scr_create(GuestCall &c) {
    const std::uint32_t global = c.img->so_base + sym().patch.scr_global;
    const std::uint32_t live = c.read32(global);
    if (live != 0) {
        g_scr_stack.push_back(live);
        pvz2_log("[screen] a reward screen is created while 0x%08x is still alive (caller .so+0x%x, "
                 "board '%s'): keeping it so its own destroy still finds it (%zu nested)", live,
                 c.lr() - c.img->so_base, dex::current_board_level().c_str(), g_scr_stack.size());
    }
    pvz2native::diagnostics::vlog("screen", "CREATE  reward-screen singleton, caller .so+0x%x "
                                  "(board='%s', live=0x%08x)", c.lr() - c.img->so_base,
                                  dex::current_board_level().c_str(), live);

    const std::uint32_t lawn_app = read_guest_lawn_app(c);
    const bool in_board = (lawn_app != 0 && c.in_bounds(lawn_app + 0x684u, 4) && c.read32(lawn_app + 0x684u) != 0);
    const std::string node = read_guest_worldmap_node(c);
    const std::string b_lvl = dex::current_board_level();
    const std::int32_t known_num = dex::current_board_level_number();
    const bool is_modern = (dex::current_world() == "modern" || b_lvl.find("modern") != std::string::npos ||
                            node.rfind("modern", 0) == 0);
    const bool is_day34 = (known_num == 34 || b_lvl.find("34") != std::string::npos ||
                           b_lvl == "modern34" || node == "modern34" ||
                           (is_modern && b_lvl.find("modern_zomboss_") != std::string::npos));

    if (credits_is_modern34_won() || (in_board && is_modern && is_day34)) {
        credits_notify_modern34_reward_create();
        credits_mark_modern34_won();
        pvz2_log("[credits] Modern Day 34 reward screen created (in_board=%d, node='%s', board='%s')",
                 in_board ? 1 : 0, node.c_str(), b_lvl.c_str());
    }
    emulate_push(c, {4, 5, 6, 7, 11}, c.lr());
    c.no_return();
}

/* Native post-Modern-Day-34 Credits screen state & hooks (4.5.2) */
constexpr std::uint32_t kGsmTransitionToFn     = 0x34bcdcu;
constexpr std::uint32_t kGsmTransitionToPush   = 0xE92D4BF0u; /* PUSH {r4-r9,r11,lr} */
constexpr std::uint32_t kGsmEnterMainMenuFn    = 0x3484acu;
constexpr std::uint32_t kGsmEnterMainMenuPush  = 0xE92D48F0u; /* PUSH {r4-r7,r11,lr} */
constexpr std::uint32_t kMainMenuUpdateFn      = 0x451f18u;
constexpr std::uint32_t kMainMenuUpdatePush    = 0xE92D47F0u; /* PUSH {r4-r10,lr} */
constexpr std::uint32_t kRewardBtnCreateFn     = 0x4b3164u;
constexpr std::uint32_t kRewardBtnCreatePush   = 0xE92D4BF0u; /* PUSH {r4-r9,r11,lr} */
constexpr std::uint32_t kCreditsWidgetCtorFn   = 0x4adb68u;
constexpr std::uint32_t kCreditsWidgetCtorPush = 0xE92D4FF0u; /* PUSH {r4-r11,lr} */
constexpr std::uint32_t kCreditsWidgetUpdFn    = 0x4b0ebcu;
constexpr std::uint32_t kCreditsWidgetUpdPush  = 0xE92D4070u; /* PUSH {r4-r6,lr} */

/* Travel Log (QuestHotListDialog) open & destroy hooks for Discord Rich Presence (4.5.2) */
constexpr std::uint32_t kQuestDialogOpenFn    = 0x748390u;
constexpr std::uint32_t kQuestDialogOpenPush  = 0xE92D4FF0u; /* PUSH {r4-r11,lr} */
constexpr std::uint32_t kQuestDialogDtorFn    = 0x748550u;
constexpr std::uint32_t kQuestDialogDtorPush  = 0xE92D48F0u; /* PUSH {r4-r7,r11,lr} */

bool g_pending_md34_credits = false;
bool g_md34_credits_mode = false;
bool g_md34_exit_triggered = false;
std::uint32_t g_md34_credits_widget = 0;
std::uint32_t g_menu_credits_widget = 0;
std::uint32_t g_md34_hidden_mainmenu = 0;
std::uint32_t g_md34_dummy_mainmenu = 0;
std::uint32_t g_md34_str_modern = 0;
std::uint32_t g_md34_wstr_view_credits = 0;
std::uint32_t g_gsm_enter_mainmenu_exit = 0;
std::vector<std::uint32_t> g_gsm_enter_mainmenu_lrs;
std::uint32_t g_credits_music_started_widget = 0;
std::uint32_t g_cr_state2_widget = 0;
std::chrono::steady_clock::time_point g_cr_state2_enter_time;

const char32_t *localized_view_credits_wstr() {
    const pvz2_config_t *cfg = pvz2_config();
    const char *loc = cfg ? cfg->user_locale : nullptr;
    if (!loc || !loc[0]) return U"Ver los cr\u00e9ditos";
    if (std::strncmp(loc, "es", 2) == 0) return U"Ver los cr\u00e9ditos";
    if (std::strncmp(loc, "en", 2) == 0) return U"View Credits";
    if (std::strncmp(loc, "fr", 2) == 0) return U"Voir les cr\u00e9dits";
    if (std::strncmp(loc, "de", 2) == 0) return U"Abspann ansehen";
    if (std::strncmp(loc, "pt", 2) == 0) return U"Ver os cr\u00e9ditos";
    if (std::strncmp(loc, "it", 2) == 0) return U"Vedi i crediti";
    return U"View Credits";
}

std::uint32_t ensure_guest_view_credits_wstring(GuestCall &c) {
    const char32_t *ws = localized_view_credits_wstr();
    std::uint32_t len = 0;
    while (ws[len] != 0 && len < 48u) ++len;

    if (g_md34_wstr_view_credits == 0) {
        g_md34_wstr_view_credits = c.rt->heap.alloc(16u + 64u * 4u);
        if (g_md34_wstr_view_credits == 0) return 0;
    }

    const std::uint32_t block = g_md34_wstr_view_credits;
    const std::uint32_t data_ptr = block + 16u;
    for (std::uint32_t i = 0; i <= len; ++i) {
        c.write32(data_ptr + i * 4u, (std::uint32_t)ws[i]);
    }
    const std::uint32_t cap = (len + 4u) & ~3u;
    c.write32(block + 0u, cap | 1u); /* ARMv7 libc++ std::wstring long-mode cap | 1 */
    c.write32(block + 4u, len);      /* length in 4-byte wchar_t codepoints */
    c.write32(block + 8u, data_ptr);
    return block;
}

std::uint32_t ensure_guest_const_string(GuestCall &c, std::uint32_t &slot, const char *s) {
    if (slot != 0) return slot;
    const std::uint32_t len = (std::uint32_t)std::strlen(s);
    const std::uint32_t block = c.rt->heap.alloc(16u + len + 1u);
    if (block == 0) return 0;
    const std::uint32_t data_ptr = block + 16u;
    for (std::uint32_t i = 0; i <= len; ++i) {
        c.write8(data_ptr + i, (std::uint8_t)s[i]);
    }
    c.write32(block + 0u, ((len + 16u) & ~15u) | 1u); /* libc++ long-string cap | 1 */
    c.write32(block + 4u, len);
    c.write32(block + 8u, data_ptr);
    slot = block;
    return slot;
}

void gsm_transition_to_enter(GuestCall &c) {
    const std::uint32_t next_state = c.arg(1);
    if ((g_pending_md34_credits || credits_is_modern34_won() || credits_is_modern34_reward_active()) &&
        (next_state == 6u || next_state == 12u)) {
        g_pending_md34_credits = false;
        credits_notify_modern34_reward_destroy();
        credits_set_modern34_active(0);
        g_md34_credits_mode = true;
        g_md34_exit_triggered = false;
        g_md34_credits_widget = 0;
        c.regs[1] = 4u; /* GAME_MainMenu (loads MainMenu_Background swirl + UI_MainMenu) */
        if (c.regs[2] == 0u) c.regs[2] = 5u; /* smooth black fade-out */
        if (c.regs[3] == 0u) c.regs[3] = 5u; /* smooth black fade-in */
        pvz2_log("[credits] Redirecting post-MD34 transition (state %u -> GAME_MainMenu) for native credits",
                 next_state);
    }
    emulate_push(c, {4, 5, 6, 7, 8, 9, 11}, c.lr());
    c.no_return();
}

void gsm_enter_mainmenu_enter(GuestCall &c) {
    if (!g_md34_credits_mode) {
        g_md34_hidden_mainmenu = 0;
    }
    if (g_gsm_enter_mainmenu_exit != 0) {
        g_gsm_enter_mainmenu_lrs.push_back(c.lr());
        emulate_push(c, {4, 5, 6, 7, 11}, g_gsm_enter_mainmenu_exit);
    } else {
        emulate_push(c, {4, 5, 6, 7, 11}, c.lr());
    }
    c.no_return();
}

void gsm_enter_mainmenu_exit(GuestCall &c) {
    if (g_gsm_enter_mainmenu_lrs.empty()) return;
    const std::uint32_t ret_lr = g_gsm_enter_mainmenu_lrs.back();
    g_gsm_enter_mainmenu_lrs.pop_back();

    if (g_md34_credits_mode) {
        const std::uint32_t lawn_app = read_guest_lawn_app(c);
        const std::uint32_t gsm = read_guest_gsm(c);
        if (lawn_app != 0 && gsm != 0) {
            /* 1. Stop any lingering Wwise world/splash music.
             * Silence during fade transition into credits. */
            const std::uint32_t stop_world_args[2] = {lawn_app, c.img->so_base + 0x1039c6du};
            c.call_guest(c.img->so_base + 0x3f9920u, stop_world_args, 2);
            const std::uint32_t stop_splash_args[2] = {lawn_app, c.img->so_base + 0x101cb1au};
            c.call_guest(c.img->so_base + 0x3f9920u, stop_splash_args, 2);
            c.write8(gsm + 0x615u, 0u); /* m_isStartupMusicPlaying = false */
            c.write8(gsm + 0x616u, 1u); /* m_hasStoppedStartupMusic = true */

            /* 2. Hide and disable MainMenu's own buttons while keeping its swirl + vignette background */
            const std::uint32_t main_menu = c.read32(lawn_app + 0x744u);
            if (main_menu != 0) {
                g_md34_hidden_mainmenu = main_menu;
                c.write32(main_menu + 0xa0u, 0u); /* 0.0f UI alpha */
                c.write8(main_menu + 0x9cu, 1u);  /* disable MainMenu button callbacks */
            }

            /* 3. Construct native CreditsWidget with dummy MainMenu target so real MainMenu stays at 0.0f */
            if (g_md34_dummy_mainmenu == 0) {
                g_md34_dummy_mainmenu = c.rt->heap.alloc(0xa4u);
                if (g_md34_dummy_mainmenu != 0) {
                    for (std::uint32_t off = 0; off < 0xa4u; off += 4u) {
                        c.write32(g_md34_dummy_mainmenu + off, 0u);
                    }
                }
            }

            const std::uint32_t widget_mgr = c.read32(lawn_app + 0x2d0u);
            if (widget_mgr != 0 && g_md34_dummy_mainmenu != 0) {
                const std::uint32_t alloc_args[1] = {0xa4u};
                const std::uint32_t widget = c.call_guest(c.img->so_base + 0xd854cu, alloc_args, 1);
                if (widget != 0) {
                    const std::uint32_t ctor_args[2] = {widget, g_md34_dummy_mainmenu};
                    c.call_guest(c.img->so_base + 0x4adb68u, ctor_args, 2);
                    /* Note: leaving m_stateStartTime at current time lets state 0 run during black fade-in,
                     * followed by state 1 smoothly fading in credits over the visible swirling background. */

                    const std::uint32_t wm_vt = c.read32(widget_mgr);
                    const std::uint32_t add_fn = c.read32(wm_vt + 0x28u);
                    const std::uint32_t front_fn = c.read32(wm_vt + 0x54u);
                    const std::uint32_t wm_args[2] = {widget_mgr, widget};
                    c.call_guest(add_fn, wm_args, 2);
                    c.call_guest(front_fn, wm_args, 2);

                    /* Keep GameStateTransitionController's black fade overlay above CreditsWidget */
                    const std::uint32_t app_args[1] = {lawn_app};
                    c.call_guest(c.img->so_base + 0x3e7330u, app_args, 1);

                    g_md34_credits_widget = widget;
                    if (pvz2_presence_enabled()) {
                        pvz2_presence_note("state", "Credits Shown=true");
                    }
                    pvz2_log("[credits] Native CreditsWidget 0x%08x active for post-MD34 credits", widget);
                }
            }
        }
    }

    c.regs[14] = ret_lr;
}

void mainmenu_update_enter(GuestCall &c) {
    const std::uint32_t main_menu = c.arg(0);
    if (main_menu != 0 && main_menu == g_md34_hidden_mainmenu) {
        c.write32(main_menu + 0xa0u, 0u); /* keep MainMenu UI invisible */
        c.write8(main_menu + 0x9cu, 1u);  /* keep MainMenu buttons disabled */
    }

    if (g_md34_credits_mode && !g_md34_exit_triggered && g_md34_credits_widget != 0 &&
        c.in_bounds(g_md34_credits_widget + 0x98u, 4)) {
        const std::uint32_t cr_state = c.read32(g_md34_credits_widget + 0x98u);
        if (cr_state == 3u) {
            credits_music_fade_out();
        } else if (cr_state >= 4u) {
            credits_music_stop();
            g_credits_music_started_widget = 0;
            g_cr_state2_widget = 0;
            g_md34_exit_triggered = true;
            g_md34_credits_mode = false;
            const std::uint32_t widget = g_md34_credits_widget;
            g_md34_credits_widget = 0;

            const std::uint32_t lawn_app = read_guest_lawn_app(c);
            const std::uint32_t gsm = read_guest_gsm(c);
            if (lawn_app != 0) {
                const std::uint32_t widget_mgr = c.read32(lawn_app + 0x2d0u);
                if (widget_mgr != 0) {
                    const std::uint32_t wm_vt = c.read32(widget_mgr);
                    const std::uint32_t rem_fn = c.read32(wm_vt + 0x2cu);
                    const std::uint32_t rem_args[2] = {widget_mgr, widget};
                    c.call_guest(rem_fn, rem_args, 2);
                }
                const std::uint32_t w_vt = c.read32(widget);
                const std::uint32_t dtor_fn = c.read32(w_vt + 0x0cu);
                const std::uint32_t dtor_args[1] = {widget};
                c.call_guest(dtor_fn, dtor_args, 1);
            }

            if (pvz2_presence_enabled()) {
                pvz2_presence_note("state", "Credits Shown=false");
            }

            if (gsm != 0) {
                const std::uint32_t str_modern =
                    ensure_guest_const_string(c, g_md34_str_modern, "modern");
                if (str_modern != 0) {
                    const std::uint32_t map_args[4] = {gsm, str_modern, 5u, 5u};
                    pvz2_log("[credits] Credits finished/dismissed -- transitioning smoothly to Modern Day map");
                    c.call_guest(c.img->so_base + 0x346024u, map_args, 4);
                }
            }
        }
    }

    emulate_push(c, {4, 5, 6, 7, 8, 9, 10}, c.lr());
    c.no_return();
}

void reward_btn_create_enter(GuestCall &c) {
    if (!g_md34_credits_mode &&
        (credits_is_modern34_reward_active() || credits_is_modern34_won() || is_modern34_board_context(c))) {
        const std::uint32_t btn_id = c.arg(1);
        if (btn_id == 0x3e8u) {
            const std::uint32_t wstr = ensure_guest_view_credits_wstring(c);
            if (wstr != 0) {
                c.regs[2] = wstr;
                pvz2_log("[credits] Replaced MD34 native Continue button (id=0x%x) with localized 'Ver los creditos'",
                         btn_id);
            }
        }
    }
    emulate_push(c, {4, 5, 6, 7, 8, 9, 11}, c.lr());
    c.no_return();
}

void credits_widget_ctor_enter(GuestCall &c) {
    if (!g_md34_credits_mode) {
        g_menu_credits_widget = c.arg(0);
        g_credits_music_started_widget = 0;
        g_cr_state2_widget = 0;
        const std::uint32_t lawn_app = read_guest_lawn_app(c);
        if (lawn_app != 0) {
            const std::uint32_t stop_splash_args[2] = {lawn_app, c.img->so_base + 0x101cb1au};
            c.call_guest(c.img->so_base + 0x3f9920u, stop_splash_args, 2);
        }
        if (pvz2_presence_enabled()) {
            pvz2_presence_note("state", "Credits Shown=true");
        }
        pvz2_log("[credits] Menu CreditsWidget 0x%08x opened", g_menu_credits_widget);
    }
    emulate_push(c, {4, 5, 6, 7, 8, 9, 10, 11}, c.lr());
    c.no_return();
}

void credits_widget_update_enter(GuestCall &c) {
    const std::uint32_t widget = c.arg(0);
    const bool is_target_widget = (widget != 0 && (widget == g_menu_credits_widget || widget == g_md34_credits_widget));
    if (is_target_widget && c.in_bounds(widget + 0x98u, 4)) {
        const std::uint32_t cr_state = c.read32(widget + 0x98u);

        /* Start music when credits reach state 2 (and begin scrolling downward) */
        if (cr_state == 2u) {
            if (g_cr_state2_widget != widget) {
                g_cr_state2_widget = widget;
                g_cr_state2_enter_time = std::chrono::steady_clock::now();
            }
            if (g_credits_music_started_widget != widget) {
                const std::uint32_t scroll = (c.in_bounds(widget + 0x88u, 4)) ? c.read32(widget + 0x88u) : 0u;
                const bool scroll_started = (scroll != 0 && c.in_bounds(scroll + 0x9cu, 1) && c.read8(scroll + 0x9cu) != 0);
                const auto elapsed_sec = std::chrono::duration<float>(std::chrono::steady_clock::now() - g_cr_state2_enter_time).count();
                if (scroll_started || elapsed_sec >= 3.6f) {
                    g_credits_music_started_widget = widget;
                    credits_music_start();
                    pvz2_log("[credits] Started 'Zombie Time' credits music (widget=0x%08x, scroll_started=%d, elapsed=%.2fs)",
                             widget, scroll_started ? 1 : 0, elapsed_sec);
                }
            }
        } else if (g_cr_state2_widget == widget) {
            g_cr_state2_widget = 0;
        }

        /* Fade out music when user presses back button or credits finish */
        if (cr_state == 3u) {
            credits_music_fade_out();
        } else if (cr_state >= 4u) {
            credits_music_stop();
            g_credits_music_started_widget = 0;

            if (!g_md34_credits_mode && widget == g_menu_credits_widget) {
                g_menu_credits_widget = 0;
                if (pvz2_presence_enabled()) {
                    pvz2_presence_note("state", "Credits Shown=false");
                }
                const std::uint32_t lawn_app = read_guest_lawn_app(c);
                const std::uint32_t gsm = read_guest_gsm(c);
                if (lawn_app != 0 && gsm != 0 && c.read8(gsm + 0x615u) != 0) {
                    const std::uint32_t play_splash_args[2] = {lawn_app, c.img->so_base + 0x101ca96u};
                    c.call_guest(c.img->so_base + 0x3f9920u, play_splash_args, 2);
                }
            }
        }
    }
    emulate_push(c, {4, 5, 6}, c.lr());
    c.no_return();
}

void quest_dialog_open_enter(GuestCall &c) {
    if (pvz2_presence_enabled()) {
        pvz2_presence_note("state", "TravelLog Shown=true");
    }
    emulate_push(c, {4, 5, 6, 7, 8, 9, 10, 11}, c.lr());
    c.no_return();
}

void quest_dialog_dtor_enter(GuestCall &c) {
    if (pvz2_presence_enabled()) {
        pvz2_presence_note("state", "TravelLog Shown=false");
    }
    emulate_push(c, {4, 5, 6, 7, 11}, c.lr());
    c.no_return();
}

void scr_destroy(GuestCall &c) {
    const std::uint32_t global = c.img->so_base + sym().patch.scr_global;
    std::uint32_t live = c.read32(global);
    if (live == 0) {
        /* Only take back a remembered screen that is still what we think it is: a live
         * heap block whose vptr is this class's. Anything else was freed or reused by the
         * engine in the meantime and must not be touched. */
        while (!g_scr_stack.empty()) {
            const std::uint32_t cand = g_scr_stack.back();
            g_scr_stack.pop_back();
            if (c.rt->heap.size_of(cand) != 0 && c.read32(cand) == c.img->so_base + sym().patch.scr_vtable) {
                live = cand;
                c.write32(global, live);
                pvz2_log("[screen] destroy found no screen (caller .so+0x%x): destroying the one "
                         "that was orphaned, 0x%08x (%zu nested left)", c.lr() - c.img->so_base,
                         live, g_scr_stack.size());
                break;
            }
            pvz2_log("[screen] dropped remembered screen 0x%08x: no longer a live screen object",
                     cand);
        }
    }
    pvz2native::diagnostics::vlog("screen", "DESTROY reward-screen singleton, caller .so+0x%x "
                                  "(live=0x%08x)", c.lr() - c.img->so_base, live);
    if (credits_is_modern34_reward_active() || credits_is_modern34_won()) {
        pvz2_log("[screen] Modern 34 reward screen dismissed -- arming native credits transition");
        g_pending_md34_credits = true;
    }
    emulate_push(c, {4, 5, 6}, c.lr());
    c.no_return();
}

/* PopAnim and UI state controller null pointer guards */
constexpr std::uint32_t kPopAnimAttachFn   = 0x6b7bfcu;
constexpr std::uint32_t kPopAnimAttachPush = 0xE92D4830u; /* PUSH {r4,r5,fp,lr} */
constexpr std::uint32_t kPopAnimCreateFn   = 0x33fcd0u;
constexpr std::uint32_t kPopAnimCreatePush = 0xE92D41F0u; /* PUSH {r4-r8,lr} */
constexpr std::uint32_t kZenStateGuardFn   = 0x3a0808u;
constexpr std::uint32_t kZenStateGuardWord = 0xE5940000u; /* LDR r0, [r4] */

void popanim_attach_enter(GuestCall &c) {
    const std::uint32_t obj = c.arg(0);
    const std::uint32_t factory = c.arg(1);
    if (factory == 0 || !c.in_bounds(factory + 0xc, 4)) {
        pvz2_log("[popanim] 0x6b7bfc called with null/invalid factory (obj=0x%08x, lr=0x%08x) -- skipping attach",
                 obj, c.lr());
        c.set_result(0);
        return;
    }
    const std::uint32_t create_fn = c.read32(factory + 0xc);
    if (create_fn == 0) {
        pvz2_log("[popanim] 0x6b7bfc factory has null creator fn (obj=0x%08x, lr=0x%08x) -- skipping attach",
                 obj, c.lr());
        c.set_result(0);
        return;
    }
    emulate_push(c, {4, 5, 11}, c.lr());
    c.no_return();
}

void popanim_create_enter(GuestCall &c) {
    const std::uint32_t factory = c.arg(0);
    if (factory == 0 || !c.in_bounds(factory + 0xc, 4)) {
        pvz2_log("[popanim] 0x33fcd0 called with null/invalid factory (lr=0x%08x) -- returning null", c.lr());
        c.set_result(0);
        return;
    }
    const std::uint32_t create_fn = c.read32(factory + 0xc);
    if (create_fn == 0) {
        pvz2_log("[popanim] 0x33fcd0 factory has null creator fn (lr=0x%08x) -- returning null", c.lr());
        c.set_result(0);
        return;
    }
    emulate_push(c, {4, 5, 6, 7, 8}, c.lr());
    c.no_return();
}

void zen_state_guard_enter(GuestCall &c) {
    const std::uint32_t r4_val = c.regs[4];
    if (r4_val == 0 || !c.in_bounds(r4_val, 4)) {
        pvz2_log("[state] 0x3a0808 null controller guard triggered (r4=0x%08x, sp=0x%08x) -- skipping virtual call",
                 r4_val, c.sp());
        const std::uint32_t sp = c.regs[13];
        c.regs[4]  = c.read32(sp + 8);
        c.regs[5]  = c.read32(sp + 12);
        c.regs[11] = c.read32(sp + 16);
        const std::uint32_t ret_pc = c.read32(sp + 20);
        c.regs[13] = sp + 24;
        c.regs[14] = ret_pc;
        c.set_result(0);
        return;
    }
    c.regs[0] = c.read32(r4_val);
    c.no_return();
}

}  // namespace

void game_install_reward_screen_fix(pvz2_elf_image_t *img) {
    if (img == nullptr) return;
    /* The reward screen fix and MD34 credits hooks are strictly mapped for 4.5.2 */
    if (std::strcmp(sym().version, "4.5.2") != 0) return;
    const auto &p = sym().patch;
    install_svc_at(img, p.scr_create, kScrCreatePush, "scr.create", scr_create, "screen create");
    install_svc_at(img, p.scr_destroy, kScrDestroyPush, "scr.destroy", scr_destroy, "screen destroy");

    g_gsm_enter_mainmenu_exit = make_guest_callback("gsm.mainmenu.exit", gsm_enter_mainmenu_exit);
    install_svc_at(img, kGsmTransitionToFn, kGsmTransitionToPush, "gsm.transition", gsm_transition_to_enter,
                   "post-MD34 credits transition");
    install_svc_at(img, kGsmEnterMainMenuFn, kGsmEnterMainMenuPush, "gsm.mainmenu.enter", gsm_enter_mainmenu_enter,
                   "post-MD34 credits setup");
    install_svc_at(img, kMainMenuUpdateFn, kMainMenuUpdatePush, "mainmenu.update", mainmenu_update_enter,
                   "post-MD34 credits update");
    install_svc_at(img, kRewardBtnCreateFn, kRewardBtnCreatePush, "reward.btn.create", reward_btn_create_enter,
                   "MD34 reward view-credits button");
    install_svc_at(img, kCreditsWidgetCtorFn, kCreditsWidgetCtorPush, "credits.ctor", credits_widget_ctor_enter,
                   "credits widget music start");
    install_svc_at(img, kCreditsWidgetUpdFn, kCreditsWidgetUpdPush, "credits.update", credits_widget_update_enter,
                   "credits widget music update");
    install_svc_at(img, kQuestDialogOpenFn, kQuestDialogOpenPush, "quest.dlg.open", quest_dialog_open_enter,
                   "travel log open tap");
    install_svc_at(img, kQuestDialogDtorFn, kQuestDialogDtorPush, "quest.dlg.dtor", quest_dialog_dtor_enter,
                   "travel log close tap");
    install_svc_at(img, kPopAnimAttachFn, kPopAnimAttachPush, "popanim.attach", popanim_attach_enter,
                   "popanim attach null factory guard");
    install_svc_at(img, kPopAnimCreateFn, kPopAnimCreatePush, "popanim.create", popanim_create_enter,
                   "popanim create null factory guard");
    install_svc_at(img, kZenStateGuardFn, kZenStateGuardWord, "zen.state.guard", zen_state_guard_enter,
                   "state controller null virtual dispatch guard");
}

/* --- quest trace (verbose only) --------------------------------------------- *
 *
 * Read-only probes on the quest manager's pick path, so the log says what the engine picked and
 * why: which candidates a slot had, how many it added, and the engine's own "Pick Time /
 * Limiters / + Add N quests from slot X" text. Nothing here changes what the engine does -- each
 * handler logs and then does what the instruction it replaced did. Installed only with
 * [log] verbose=1; the save-file side of the trace is diagnostics/quest_trace.cpp. */
namespace {

constexpr std::uint32_t kQuestPickPush = 0xE92D4FF0u;     /* PUSH {r4-r8,sb,sl,fp,lr} */
constexpr std::uint32_t kQuestSlotPickPush = 0xE92D4BF0u; /* PUSH {r4-r8,sb,fp,lr} */
constexpr std::uint32_t kQuestCandidatePush = 0xE92D47F0u; /* PUSH {r4-r8,sb,sl,lr} */
constexpr std::uint32_t kQuestAddPush = 0xE92D41F0u;      /* PUSH {r4-r8,lr} */

/* QuestMgr field offsets (4.5.2). The active list is a vector of 8-byte weak handles. */
constexpr std::uint32_t kMgrActiveBegin = 0x70;
constexpr std::uint32_t kMgrActiveEnd = 0x74;
constexpr std::uint32_t kMgrPickPending = 0x90;
constexpr std::uint32_t kMgrPickLog = 0x94; /* std::string */

std::uint32_t g_quest_pick_exit = 0;
std::uint32_t g_quest_slot_exit = 0;

struct QuestFrame {
    std::uint32_t lr;
    std::uint32_t mgr;
    std::uint32_t active;
    std::int32_t want;
    bool pending;
};
std::vector<QuestFrame> g_quest_pick_frames, g_quest_slot_frames;

std::uint32_t quest_active_count(GuestCall &c, std::uint32_t mgr) {
    if (!c.in_bounds(mgr + kMgrActiveBegin, 8)) return 0;
    const std::uint32_t b = c.read32(mgr + kMgrActiveBegin), e = c.read32(mgr + kMgrActiveEnd);
    return e >= b ? (e - b) / 8 : 0;
}

namespace dg = pvz2native::diagnostics;

void quest_pick_exit(GuestCall &c) {
    if (g_quest_pick_frames.empty()) return;
    const QuestFrame fr = g_quest_pick_frames.back();
    g_quest_pick_frames.pop_back();
    if (fr.pending) {
        dg::vlog("quest", "PICK done: active quests %u -> %u", fr.active, quest_active_count(c, fr.mgr));
        const std::string text = guest_std_string(c, fr.mgr + kMgrPickLog);
        std::size_t at = 0;
        while (at < text.size()) {
            std::size_t nl = text.find('\n', at);
            if (nl == std::string::npos) nl = text.size();
            if (nl > at) dg::vlog("quest", "pick-log| %s", text.substr(at, nl - at).c_str());
            at = nl + 1;
        }
    }
    c.regs[14] = fr.lr;
}

void quest_pick_enter(GuestCall &c) {
    QuestFrame fr{};
    fr.lr = c.lr();
    fr.mgr = c.arg(0);
    fr.active = quest_active_count(c, fr.mgr);
    fr.pending = c.in_bounds(fr.mgr + kMgrPickPending, 1) && c.read8(fr.mgr + kMgrPickPending) != 0;
    g_quest_pick_frames.push_back(fr);
    if (fr.pending) {
        dg::vlog("quest", "PICK start: mgr=0x%08x active=%u caller=.so+0x%x board='%s' callers:%s", fr.mgr, fr.active,
                 fr.lr - c.img->so_base, dex::current_board_level().c_str(), dg::guess_callers(c, 14).c_str());
    }
    emulate_push(c, {4, 5, 6, 7, 8, 9, 10, 11}, g_quest_pick_exit);
    c.no_return();
}

void quest_slot_exit(GuestCall &c) {
    if (g_quest_slot_frames.empty()) return;
    const QuestFrame fr = g_quest_slot_frames.back();
    g_quest_slot_frames.pop_back();
    const std::int32_t missing = (std::int32_t)c.arg(0);
    dg::vlog("quest", "slot-pick done: wanted %d, still missing %d -> picked %d, active %u -> %u", fr.want, missing,
             fr.want - missing, fr.active, quest_active_count(c, fr.mgr));
    c.regs[14] = fr.lr;
}

void quest_slot_enter(GuestCall &c) {
    QuestFrame fr{};
    fr.lr = c.lr();
    fr.mgr = c.arg(0);
    fr.want = (std::int32_t)c.arg(2);
    fr.active = quest_active_count(c, fr.mgr);
    g_quest_slot_frames.push_back(fr);
    const std::uint32_t slot_info = c.arg(1);
    dg::vlog("quest", "slot-pick start: slotInfo=0x%08x slot-id=%u wants %d, active=%u", slot_info,
             c.in_bounds(slot_info + 4, 4) ? c.read32(slot_info + 4) : 0xFFFFFFFFu, fr.want, fr.active);
    emulate_push(c, {4, 5, 6, 7, 8, 9, 11}, g_quest_slot_exit);
    c.no_return();
}

/* One call per candidate that passed the slot and eligibility filters; arg 2 is its id. */
void quest_candidate_enter(GuestCall &c) {
    dg::vlog("quest", "  candidate '%s' (active=%u)", guest_std_string(c, c.arg(2)).c_str(),
             quest_active_count(c, c.arg(1)));
    emulate_push(c, {4, 5, 6, 7, 8, 9, 10}, c.lr());
    c.no_return();
}

void quest_add_enter(GuestCall &c) {
    const std::uint32_t h = c.arg(2);
    dg::vlog("quest", "  ADD quest to the active list: data handle=%08x:%08x active=%u (the new id shows in the next [quest-save])",
             c.in_bounds(h, 8) ? c.read32(h) : 0u, c.in_bounds(h, 8) ? c.read32(h + 4) : 0u,
             quest_active_count(c, c.arg(1)));
    emulate_push(c, {4, 5, 6, 7, 8}, c.lr());
    c.no_return();
}

}  // namespace

void game_install_quest_trace(pvz2_elf_image_t *img) {
    if (img == nullptr || !pvz2native::diagnostics::verbose()) return;
    const auto &p = sym().patch;
    if (p.quest_pick_fn == 0) return;

    g_quest_pick_exit = make_guest_callback("quest.pick.exit", quest_pick_exit);
    g_quest_slot_exit = make_guest_callback("quest.slot.exit", quest_slot_exit);
    if (g_quest_pick_exit == 0 || g_quest_slot_exit == 0) {
        pvz2_log("[quest] trace skipped -- trampoline table full");
        return;
    }
    install_svc_at(img, p.quest_pick_fn, kQuestPickPush, "quest.pick.enter", quest_pick_enter, "quest pick trace");
    install_svc_at(img, p.quest_slot_pick_fn, kQuestSlotPickPush, "quest.slot.enter", quest_slot_enter,
                   "quest slot-pick trace");
    install_svc_at(img, p.quest_candidate_fn, kQuestCandidatePush, "quest.cand.enter", quest_candidate_enter,
                   "quest candidate trace");
    install_svc_at(img, p.quest_add_fn, kQuestAddPush, "quest.add.enter", quest_add_enter, "quest add trace");
}

/* --- quest pick randomisation ----------------------------------------------- *
 *
 * The engine picks a slot's quests by std::random_shuffle over the eligible candidates and
 * taking the first ones. libc++'s random_shuffle draws from std::__rs_default, a static
 * std::mt19937 built the first time it is used, from the fixed default seed 5489. In a process
 * that has just started, the first shuffle is therefore always the same permutation: this port
 * starts a fresh process on every launch, and the same quest (Generic slot -> "Defeat the
 * Gargantuars" 2) was picked every time. On a phone the process lives for hours and the draws
 * before a pick vary, which hid it.
 *
 * Each shuffle entry reseeds that generator in guest memory from host entropy. The state layout
 * (guard byte, 624 words, index) is the one std::mt19937's constructor and operator() in the .so
 * use; the handler runs in place of the shuffle's PUSH and does what it did. */
namespace {

constexpr std::uint32_t kShufflePush = 0xE92D4FF0u; /* PUSH {r4-r8,sb,sl,fp,lr} */
constexpr std::uint32_t kRsGuard = 0x4;
constexpr std::uint32_t kRsState = 0x8;
constexpr std::uint32_t kRsIndex = 0x9c8;
constexpr std::uint32_t kRsWords = 624;

void quest_shuffle_enter(GuestCall &c) {
    const std::uint32_t base = c.img->so_base + sym().patch.rs_default_state;
    if (c.in_bounds(base, kRsIndex + 4)) {
        static std::mt19937_64 host_rng{[] {
            std::random_device rd;
            return ((std::uint64_t)rd() << 32) ^ rd() ^
                   (std::uint64_t)std::chrono::steady_clock::now().time_since_epoch().count();
        }()};
        const std::uint32_t seed = (std::uint32_t)host_rng();
        std::uint32_t w = seed;
        c.write32(base + kRsState, w);
        for (std::uint32_t i = 1; i < kRsWords; ++i) {
            w = 1812433253u * (w ^ (w >> 30)) + i;
            c.write32(base + kRsState + 4 * i, w);
        }
        c.write32(base + kRsIndex, 0);
        c.write8(base + kRsGuard, 1); /* the lazy initialiser must not run over our state */
        pvz2native::diagnostics::vlog("quest", "shuffle: generator reseeded (seed=0x%08x), %u candidate(s)", seed,
                                      c.regs[1] >= c.regs[0] ? (c.regs[1] - c.regs[0]) / 8 : 0u);
    }
    emulate_push(c, {4, 5, 6, 7, 8, 9, 10, 11}, c.lr());
    c.no_return();
}

}  // namespace

void game_install_quest_shuffle_seed(pvz2_elf_image_t *img) {
    if (img == nullptr) return;
    const auto &p = sym().patch;
    if (p.quest_shuffle_fn == 0 || p.rs_default_state == 0) return;
    install_svc_at(img, p.quest_shuffle_fn, kShufflePush, "quest.shuffle.enter", quest_shuffle_enter,
                   "quest shuffle reseed");
}

/* --- engine clock ------------------------------------------------------------ *
 *
 * The engine does not compare dates in UTC. Its clock function returns `UTC + tm_gmtoff`: the player's wall
 * clock written as if it were UTC. The Level of the Day schedule dates (00:00 UTC, one entry per calendar
 * day) are compared with that, so a day starts at the player's own midnight, and the end of the active event
 * is worked out as mktime(gmtime(start)) + days, the matching local midnight. Everything lives in the same
 * "local clock" space, in any time zone.
 *
 * The engine's own clock is a float counter plus an offset that the game server sets. Without a server it
 * reads ~2030, which sent the schedule to far-future events, so the port made the function return plain
 * time(). That dropped the offset: the start was then compared in UTC and the end in local time, and for
 * UTC-3 the next day's event appeared three hours early with 26 h left (in UTC-8, eight hours early). The
 * function is now replaced by one that returns the real time plus the host's offset, which is what the
 * original returned once the server had set its clock. [log] force_date is part of time(), so it carries
 * through. */
namespace {

constexpr std::uint32_t kEngineClockPush = 0xE92D4010u; /* PUSH {r4,lr} */
constexpr std::uint32_t kClockUseDeviceTime = 0x54;     /* byte: the engine's own "use time()" switch */

void engine_clock(GuestCall &c) {
    const std::int64_t utc = (std::int64_t)std::time(nullptr) + pvz2_time_offset_sec();
    const std::uint32_t clock = c.arg(0);
    const bool device_time = c.in_bounds(clock + kClockUseDeviceTime, 1) && c.read8(clock + kClockUseDeviceTime) != 0;
    c.set_result((std::uint32_t)(device_time ? utc : utc + host_time::utc_offset((std::time_t)utc)));
    /* Returns to the caller: the function's body never runs. */
}

}  // namespace

void game_install_engine_clock(pvz2_elf_image_t *img) {
    if (img == nullptr) return;
    install_svc_at(img, sym().patch.engine_clock_fn, kEngineClockPush, "engine.clock", engine_clock,
                   "engine clock (UTC + local offset)");
}

}  // namespace pvz2native

extern "C" int pvz2_game_level_has_conveyor(void) {
    return pvz2native::g_level_has_conveyor.load() ? 1 : 0;
}

extern "C" int pvz2_game_level_minigame(void) { return pvz2native::g_level_minigame_kind.load(); }

extern "C" int pvz2_game_level_has_seed_bank(void) { return pvz2native::g_level_has_seed_bank.load() ? 1 : 0; }

extern "C" int pvz2_game_level_has_railcarts(void) { return pvz2native::g_level_has_railcarts.load() ? 1 : 0; }

extern "C" int pvz2_game_mower_in_row(int row) {
    /* The mowers do not update while the game is paused: they count as they were until a moment after it. */
    static std::atomic<std::uint32_t> paused_ms{0};
    const std::uint32_t now = SDL_GetTicks();
    if (pvz2_game_is_paused()) paused_ms.store(now);
    if (row < 1 || row > 5) return 0;
    const std::uint32_t seen = pvz2native::g_mower_seen_ms[row - 1].load();
    return seen != 0 && (now - seen < 1000u || now - paused_ms.load() < 1000u) ? 1 : 0;
}

extern "C" int pvz2_game_level_last_stand(void) {
    return pvz2native::g_level_last_stand.load() ? 1 : 0;
}
