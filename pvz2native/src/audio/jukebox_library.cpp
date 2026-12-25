/* jukebox_library.cpp -- the game's songs, from the player's .obb (see jukebox_library.h). */

#include <pvz2native/audio/jukebox_library.h>
#include <pvz2native/audio/wem_to_ogg.h>
#include <pvz2native/log.h>

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace pvz2native {
namespace jukebox {
namespace {

enum class Group { General, Egypt, Pirate, West, Future, Dark, Beach, Ice, LostCity, Neon, Dino, Modern, Zomboss, Pinata };

/* The worlds, people and parties are called what the game calls them in each language (LAWNSTRINGS.TXT). */
const char *const kGroups[][kLangs] = {
    {"General", "General", "Général", "Allgemein", "Geral", "Generale"},
    {"Ancient Egypt", "Antiguo Egipto", "Égypte antique", "Altes Ägypten", "Egito Antigo", "Antico Egitto"},
    {"Pirate Seas", "Mares piratas", "Mers pirates", "Piratensee", "Mar dos Piratas", "Mari dei pirati"},
    {"Wild West", "Salvaje Oeste", "Far West", "Wilder Westen", "Velho Oeste", "Selvaggio west"},
    {"Far Future", "Futuro lejano", "Futur éloigné", "Ferne Zukunft", "Futuro Distante", "Futuro lontano"},
    {"Dark Ages", "Edad Oscura", "L'Âge des ténèbres", "Mittelalter", "Idade das Trevas", "Secoli bui"},
    {"Big Wave Beach", "Playa de la gran ola", "Plage des déferlantes", "Riesenwellen-Strand", "Praia da Boa Onda",
     "Grande orda sulla spiaggia"},
    {"Frostbite Caves", "Cuevas congeladas", "Grottes glaciaires", "Frostbeulen-Höhlen", "Cavernas da Geladura",
     "Grotte congelate"},
    {"Lost City", "Ciudad Perdida", "Cité perdue", "Verlorene Stadt", "Cidade Perdida", "Città perduta"},
    {"Neon Mixtape Tour", "Vueltacasete de neón", "Tournée Fluotonik", "Neon-Mixtape-Tour", "Turnê Idade da Juba",
     "Neon Discomix Tour"},
    {"Jurassic Marsh", "Pantano del jurásico", "Jurassic Mare", "Jurassisches Moor", "Pântano Jurássico",
     "Pantano giurassico"},
    {"Modern Day", "Tiempos modernos", "Temps modernes", "Moderne", "Vida Moderna", "Tempi moderni"},
    {"Dr. Zomboss", "Dr. Zombi", "Dr Zomboss", "Dr. Zomboss", "Dr. Zumbão", "Prof. Zombotron"},
    {"Piñata Party", "Fiesta de piñatas", "Partie de piñata", "Piñata-Party", "Festa Piñata", "Party della Piñata"},
};

enum class Kind {
    Title, Tutorial, Zen, Dave, Prize, ZombieTime,
    Choose, Main, Huge, Final, MiniA, MiniB,
    EightBit, SynthPop, PowerBallad, PostPunk, Rap, HairMetal,
    ZombossIntro, ZombossW1, ZombossW1Lost, ZombossW2, ZombossW3,
    Pin, PinHol, PinHall, PinBday, PinHero,
};

const char *const kKinds[][kLangs] = {
    {"Title screen", "Pantalla de título", "Écran titre", "Titelbildschirm", "Tela de título", "Schermata del titolo"},
    {"Tutorial", "Tutorial", "Didacticiel", "Tutorial", "Tutorial", "Tutorial"},
    {"Zen Garden", "Jardín Zen", "Jardin zen", "Zen-Garten", "Jardim Zen", "Giardino zen"},
    {"Crazy Dave's time machine", "La máquina del tiempo de Dave", "La machine à remonter le temps de Dave",
     "Daves Zeitmaschine", "A máquina do tempo do Dave", "La macchina del tempo di Dave"},
    {"Prizes", "Premios", "Récompenses", "Preise", "Prêmios", "Premi"},
    {"Zombie Time (credits)", "Zombie Time (créditos)", "Zombie Time (crédits)", "Zombie Time (Abspann)",
     "Zombie Time (créditos)", "Zombie Time (riconoscimenti)"},
    {"Choose your plants", "Elige tus plantas", "Choisissez vos plantes", "Wähle deine Pflanzen", "Escolha suas plantas",
     "Seleziona la tua flora"},
    {"Main theme", "Tema principal", "Thème principal", "Hauptthema", "Tema principal", "Tema principale"},
    {"Huge wave", "Gran horda", "Énorme vague", "Riesige Welle", "Grande horda", "Orda gigantesca"},
    {"Final wave", "Oleada final", "Dernière vague", "Letzte Welle", "Horda final", "Orda finale"},
    {"Minigame A", "Minijuego A", "Mini-jeu A", "Minispiel A", "Minijogo A", "Minigioco A"},
    {"Minigame B", "Minijuego B", "Mini-jeu B", "Minispiel B", "Minijogo B", "Minigioco B"},
    {"8-bit", "8 bits", "8 bits", "8-Bit", "8 bits", "8 bit"},
    {"Synth-pop", "Synth pop", "Synthpop", "Synthiepop", "Synthpop", "Synth pop"},
    {"Power ballad", "Balada rock", "Ballade rock", "Rockballade", "Balada rock", "Ballata rock"},
    {"Post-punk", "Post-punk", "Post-punk", "Post-Punk", "Pós-punk", "Post-punk"},
    {"Rap", "Rap", "Rap", "Rap", "Rap", "Rap"},
    {"Hair metal", "Hair metal", "Hair metal", "Hair Metal", "Hair metal", "Hair metal"},
    {"Zomboss speaks", "El Dr. Zombi habla", "Le Dr Zomboss parle", "Dr. Zomboss spricht", "O Dr. Zumbão fala",
     "Il Prof. Zombotron parla"},
    {"Battle, phase 1", "Combate, fase 1", "Combat, phase 1", "Kampf, Phase 1", "Batalha, fase 1", "Battaglia, fase 1"},
    {"Battle, phase 1 (Lost City)", "Combate, fase 1 (Ciudad Perdida)", "Combat, phase 1 (Cité perdue)",
     "Kampf, Phase 1 (Verlorene Stadt)", "Batalha, fase 1 (Cidade Perdida)", "Battaglia, fase 1 (Città perduta)"},
    {"Battle, phase 2", "Combate, fase 2", "Combat, phase 2", "Kampf, Phase 2", "Batalha, fase 2", "Battaglia, fase 2"},
    {"Battle, phase 3", "Combate, fase 3", "Combat, phase 3", "Kampf, Phase 3", "Batalha, fase 3", "Battaglia, fase 3"},
    {"Piñata Party", "Fiesta de piñatas", "Partie de piñata", "Piñata-Party", "Festa Piñata", "Party della Piñata"},
    {"Feastivus", "Festivus", "Fête du festin", "Feastivus", "Festivus", "Feastivus"},
    {"Halloween", "Halloween", "Halloween", "Halloween", "Halloween", "Halloween"},
    {"Birthdayz Party", "Fiezta de cumpleañoz", "Fête d'anniv", "Geburtztagsparty", "Fezta de Aniverzário",
     "Festa di Zombleanno"},
    {"Heroes", "Heroes", "Heroes", "Heroes", "Heroes", "Heroes"},
};

/* Segment ids of the game's music, zero-terminated: played once, then the loop. */
struct Row {
    Group group;
    Kind kind;
    std::uint32_t intro[4];
    std::uint32_t loop[7];
};

const Row kRows[] = {
    {Group::General, Kind::Title, {896387763}, {}},
    {Group::General, Kind::Tutorial, {}, {529118845}},
    {Group::General, Kind::Zen, {}, {1008833929, 104240109, 460928499, 146692634}},
    {Group::General, Kind::Dave, {}, {207955083}},
    {Group::General, Kind::Prize, {360830934, 360830934, 1036249369}, {}},
    {Group::General, Kind::ZombieTime, {53201787}, {}},
    {Group::Egypt, Kind::Choose, {}, {807074104, 807074104, 807074104, 361103847}},
    {Group::Egypt, Kind::Main, {}, {86516383}},
    {Group::Egypt, Kind::Huge, {}, {245025995, 677737164}},
    {Group::Egypt, Kind::Final, {}, {348546213, 501784084}},
    {Group::Egypt, Kind::MiniA, {}, {630614148}},
    {Group::Egypt, Kind::MiniB, {}, {465312718}},
    {Group::Pirate, Kind::Choose, {784151656}, {1018403097}},
    {Group::Pirate, Kind::Main, {}, {1034068410}},
    {Group::Pirate, Kind::Huge, {308541968, 806532459}, {628455001}},
    {Group::Pirate, Kind::Huge, {308541968, 121793625}, {380208548}},
    {Group::Pirate, Kind::Final, {671365597}, {726023268}},
    {Group::Pirate, Kind::MiniA, {}, {678643983}},
    {Group::Pirate, Kind::MiniB, {}, {483098317}},
    {Group::West, Kind::Choose, {589919341}, {27821122}},
    {Group::West, Kind::Main, {}, {271102506}},
    {Group::West, Kind::Huge, {517858416, 692727878, 889462419}, {498449667}},
    {Group::West, Kind::Huge, {517858416, 692727878, 858870653}, {554170613}},
    {Group::West, Kind::Final, {478575122}, {558092863}},
    {Group::West, Kind::MiniA, {}, {293515981}},
    {Group::West, Kind::MiniB, {}, {1012835250}},
    {Group::Future, Kind::Choose, {15214101}, {751321533}},
    {Group::Future, Kind::Main, {}, {680867433}},
    {Group::Future, Kind::Huge, {886436396}, {764306998}},
    {Group::Future, Kind::Huge, {513862357}, {204588385}},
    {Group::Future, Kind::Final, {12242659}, {1049714937}},
    {Group::Future, Kind::MiniA, {}, {643094014}},
    {Group::Future, Kind::MiniB, {}, {1052089979}},
    {Group::Dark, Kind::Choose, {741257649}, {375784622}},
    {Group::Dark, Kind::Main, {}, {277279345}},
    {Group::Dark, Kind::Huge, {809931918}, {475020792}},
    {Group::Dark, Kind::Huge, {747841235}, {403733490}},
    {Group::Dark, Kind::Final, {1005656669}, {580804926}},
    {Group::Dark, Kind::MiniA, {}, {109806582}},
    {Group::Dark, Kind::MiniB, {}, {723502198}},
    {Group::Beach, Kind::Choose, {703594822}, {761527368}},
    {Group::Beach, Kind::Main, {}, {75402854}},
    {Group::Beach, Kind::Huge, {397398594}, {1047423988}},
    {Group::Beach, Kind::Huge, {732662881}, {257011890}},
    {Group::Beach, Kind::Final, {925653543}, {823136018}},
    {Group::Beach, Kind::MiniA, {}, {525942133}},
    {Group::Ice, Kind::Choose, {257376440}, {228517958}},
    {Group::Ice, Kind::Main, {}, {600451037}},
    {Group::Ice, Kind::Huge, {827607476}, {218799514}},
    {Group::Ice, Kind::Huge, {227330304}, {577851559}},
    {Group::Ice, Kind::Final, {322631463}, {548221616}},
    {Group::Ice, Kind::MiniA, {}, {361882993}},
    {Group::Ice, Kind::MiniB, {}, {371086579}},
    {Group::LostCity, Kind::Choose, {607033973}, {33112064}},
    {Group::LostCity, Kind::Main, {}, {1001974297}},
    {Group::LostCity, Kind::Huge, {155357914}, {326493290}},
    {Group::LostCity, Kind::Huge, {393958264}, {1003904295}},
    {Group::LostCity, Kind::Final, {}, {464842207}},
    {Group::LostCity, Kind::MiniA, {}, {659164335}},
    {Group::LostCity, Kind::MiniB, {}, {165460935}},
    {Group::Neon, Kind::Choose, {901445746}, {14338525}},
    {Group::Neon, Kind::EightBit, {}, {1039414644}},
    {Group::Neon, Kind::SynthPop, {534809281}, {534809281, 819536313, 167260279, 51031214}},
    {Group::Neon, Kind::PowerBallad, {308816109}, {230169229}},
    {Group::Neon, Kind::PostPunk, {716734308}, {566178950}},
    {Group::Neon, Kind::Rap, {378250110}, {807398575, 447640424, 378250110, 362733831}},
    {Group::Neon, Kind::HairMetal, {757832708}, {21239004, 493190313, 116155830, 109769757, 165068794, 1044484932}},
    {Group::Dino, Kind::Choose, {931270783}, {622009891}},
    {Group::Dino, Kind::Main, {233245889}, {445436632}},
    {Group::Dino, Kind::Huge, {62994973}, {539343853}},
    {Group::Dino, Kind::Final, {}, {649753260}},
    {Group::Dino, Kind::MiniA, {}, {928199240}},
    {Group::Dino, Kind::MiniB, {}, {875554846}},
    {Group::Modern, Kind::Choose, {109339484}, {141539229}},
    {Group::Modern, Kind::Main, {}, {927965176}},
    {Group::Modern, Kind::Huge, {}, {221386458}},
    {Group::Modern, Kind::Huge, {980152660}, {1002831736}},
    {Group::Modern, Kind::Final, {}, {118376770}},
    {Group::Modern, Kind::MiniA, {}, {202130568}},
    {Group::Modern, Kind::MiniB, {}, {853429414}},
    {Group::Zomboss, Kind::ZombossIntro, {862879252}, {22697261}},
    {Group::Zomboss, Kind::ZombossW1, {1003314407}, {970275605}},
    {Group::Zomboss, Kind::ZombossW1Lost, {734329959}, {959692431}},
    {Group::Zomboss, Kind::ZombossW2, {}, {176284603}},
    {Group::Zomboss, Kind::ZombossW3, {990585767}, {312233223}},
    {Group::Pinata, Kind::Pin, {7037964}, {919277208}},
    {Group::Pinata, Kind::PinHol, {135827974}, {129537094}},
    {Group::Pinata, Kind::PinHall, {581289468}, {451312577}},
    {Group::Pinata, Kind::PinBday, {595507489}, {401460173}},
    {Group::Pinata, Kind::PinHero, {105483927}, {895459601}},
};
constexpr int kRowCount = (int)(sizeof(kRows) / sizeof(kRows[0]));

constexpr double kFadeSeconds = 6.0;      /* the loop goes on while it fades out */
constexpr double kLongLoopSeconds = 200.0; /* a loop this long is played once, not twice */

std::uint32_t rd32(const std::uint8_t *p) {
    return (std::uint32_t)p[0] | ((std::uint32_t)p[1] << 8) | ((std::uint32_t)p[2] << 16) | ((std::uint32_t)p[3] << 24);
}

struct TrieFile {
    std::string name;
    std::uint32_t off, size;
};

/* An RSG's file list: a trie of 32-bit cells, the low byte a character and the rest the cell where the branch
 * with the same prefix goes on. */
void walk_trie(const std::vector<std::uint8_t> &b, std::vector<TrieFile> &out) {
    const std::size_t cells = b.size() / 4;
    std::unordered_map<std::size_t, std::string> pending;
    std::string name;
    for (std::size_t i = 0; i < cells;) {
        if (auto it = pending.find(i); it != pending.end()) {
            name = std::move(it->second);
            pending.erase(it);
        }
        const std::uint32_t w = rd32(&b[i * 4]);
        ++i;
        if (w >> 8) pending[w >> 8] = name;
        if (const char ch = (char)(w & 0xff)) {
            name.push_back(ch);
            continue;
        }
        if (i + 3 > cells) return;
        const std::uint32_t type = rd32(&b[i * 4]);
        out.push_back({name, rd32(&b[(i + 1) * 4]), rd32(&b[(i + 2) * 4])});
        i += type == 1 ? 8 : 3; /* pictures carry their size too */
        name.clear();
    }
}

std::uint32_t wem_id(const std::string &name) {
    const std::size_t slash = name.find_last_of("\\/");
    const std::size_t at = slash == std::string::npos ? 0 : slash + 1;
    if (name.size() < at + 5 || name.compare(name.size() - 4, 4, ".WEM") != 0) return 0;
    return (std::uint32_t)std::strtoul(name.c_str() + at, nullptr, 10);
}

/* Little-endian reader over one bank object; throws past the end. */
struct Reader {
    const std::uint8_t *p, *end;
    void need(std::size_t n) const {
        if ((std::size_t)(end - p) < n) throw std::runtime_error("short object");
    }
    void skip(std::size_t n) { need(n); p += n; }
    std::uint8_t u8() { need(1); return *p++; }
    std::uint16_t u16() { need(2); const std::uint16_t v = (std::uint16_t)(p[0] | (p[1] << 8)); p += 2; return v; }
    std::uint32_t u32() { need(4); const std::uint32_t v = rd32(p); p += 4; return v; }
    float f32() { const std::uint32_t v = u32(); float f; std::memcpy(&f, &v, 4); return f; }
    double f64() { need(8); double d; std::memcpy(&d, p, 8); p += 8; return d; }
    /* A count of things at least `each` bytes long. */
    std::uint32_t count(std::size_t each) {
        const std::uint32_t n = u32();
        need((std::size_t)n * each);
        return n;
    }
};

/* The part every node of the sound tree shares (bank version 112). */
void read_base(Reader &r, std::uint32_t &parent, float &db) {
    r.u8();
    if (const int fx = r.u8()) r.skip(1 + 7 * (std::size_t)fx);
    r.u8();
    r.u32(); /* bus */
    parent = r.u32();
    r.u8();
    db = 0;
    const int props = r.u8();
    r.need((std::size_t)props * 5);
    const std::uint8_t *ids = r.p;
    r.skip((std::size_t)props);
    for (int i = 0; i < props; ++i) {
        const float v = r.f32();
        if (ids[i] == 0) db = v;
    }
    r.skip(9 * (std::size_t)r.u8());
    r.u8();
    if (r.u8() & 8) r.skip(16);
    r.skip(6);
    for (std::uint32_t n = r.count(7); n > 0; --n) {
        r.skip(5);
        r.skip(8 * (std::size_t)r.u16());
    }
    for (int n = r.u16(); n > 0; --n) {
        r.skip(12);
        r.skip(12 * (std::size_t)r.u16());
    }
}

/* Without what was left out at the start (the siren of a big wave) there may be a moment of silence. */
void drop_lead(Timeline &line) {
    double lead = 1e9;
    for (const Clip &c : line.clips) lead = std::min(lead, c.at);
    if (line.clips.empty() || lead <= 0.0) return;
    for (Clip &c : line.clips) c.at -= lead;
    line.total -= lead;
    if (line.fade_from >= 0.0) line.fade_from -= lead;
}

}  // namespace

const char *group_name(int group, int lang) {
    const int n = (int)(sizeof(kGroups) / sizeof(kGroups[0]));
    if (group < 0 || group >= n || lang < 0 || lang >= kLangs) return "";
    return kGroups[group][lang];
}

void Library::close() {
    if (f_) std::fclose(f_);
    f_ = nullptr;
    rsgs_.clear();
    wems_.clear();
    tracks_.clear();
    nodes_.clear();
    songs_.clear();
    rows_.clear();
}

bool Library::read_at(std::uint64_t off, void *dst, std::size_t n) {
    return f_ && std::fseek(f_, (long)off, SEEK_SET) == 0 && std::fread(dst, 1, n, f_) == n;
}

bool Library::open(const std::string &obb_path) {
    close();
    f_ = std::fopen(obb_path.c_str(), "rb");
    std::uint8_t h[0x40];
    if (!read_at(0, h, sizeof(h)) || std::memcmp(h, "1bsr", 4) != 0) {
        close();
        return false;
    }
    const std::uint32_t count = rd32(h + 0x28), at = rd32(h + 0x2c), each = rd32(h + 0x30);
    if (count > 100000 || each < 0x88 || each > 0x1000) {
        close();
        return false;
    }
    std::vector<std::uint8_t> table((std::size_t)count * each);
    if (!read_at(at, table.data(), table.size())) {
        close();
        return false;
    }
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint8_t *e = &table[(std::size_t)i * each];
        const char *name = (const char *)e;
        rsgs_[std::string(name, strnlen(name, 0x80))] = {rd32(e + 0x80), rd32(e + 0x84)};
    }

    if (auto sw = rsgs_.find("StreamingWave"); sw != rsgs_.end()) {
        std::uint8_t rh[0x60];
        const std::uint32_t base = sw->second.off;
        if (read_at(base, rh, sizeof(rh)) && std::memcmp(rh, "pgsr", 4) == 0 && rd32(rh + 0x48) < (4u << 20)) {
            std::vector<std::uint8_t> trie(rd32(rh + 0x48));
            std::vector<TrieFile> files;
            if (read_at((std::uint64_t)base + rd32(rh + 0x4c), trie.data(), trie.size())) walk_trie(trie, files);
            for (const TrieFile &t : files)
                if (const std::uint32_t id = wem_id(t.name)) wems_[id] = {base + rd32(rh + 0x14) + t.off, t.size};
        }
    }

    std::vector<std::uint8_t> bank;
    if (!read_bank("WiseAlwaysLoaded", "GLOBAL_DATA.BNK", bank)) {
        close();
        return false;
    }
    parse_music(bank);

    for (int r = 0; r < kRowCount; ++r) {
        bool ok = true;
        for (std::uint32_t s : kRows[r].intro) ok = ok && (s == 0 || playable(s));
        for (std::uint32_t s : kRows[r].loop) ok = ok && (s == 0 || playable(s));
        if (ok) rows_.push_back(r);
    }
    /* Songs of a world that share their name get a number. */
    for (int r : rows_) {
        int same = 0, place = 0;
        for (int o : rows_)
            if (kRows[o].group == kRows[r].group && kRows[o].kind == kRows[r].kind) {
                ++same;
                if (o <= r) ++place;
            }
        SongInfo s;
        s.group = (int)kRows[r].group;
        for (int l = 0; l < kLangs; ++l) {
            s.name[l] = kKinds[(int)kRows[r].kind][l];
            if (same > 1) s.name[l] += " " + std::to_string(place);
        }
        songs_.push_back(std::move(s));
    }
    pvz2_log("[jukebox] %zu songs in %s (%zu music files)", songs_.size(), obb_path.c_str(), wems_.size());
    return !songs_.empty();
}

bool Library::read_bank(const char *rsg_name, const char *bank, std::vector<std::uint8_t> &out) {
    const auto it = rsgs_.find(rsg_name);
    std::uint8_t h[0x60];
    if (it == rsgs_.end() || !read_at(it->second.off, h, sizeof(h)) || std::memcmp(h, "pgsr", 4) != 0) return false;
    const std::uint64_t base = it->second.off;
    const std::uint32_t off = rd32(h + 0x18), packed = rd32(h + 0x1c), size = rd32(h + 0x20);
    constexpr std::uint32_t kMax = 128u << 20;
    if (packed > kMax || size > kMax || rd32(h + 0x48) > (4u << 20)) return false;
    std::vector<std::uint8_t> trie(rd32(h + 0x48));
    std::vector<TrieFile> files;
    if (!read_at(base + rd32(h + 0x4c), trie.data(), trie.size())) return false;
    walk_trie(trie, files);
    const std::string want = std::string("\\") + bank;
    for (const TrieFile &t : files) {
        if (t.name.size() < want.size() || t.name.compare(t.name.size() - want.size(), want.size(), want) != 0) continue;
        if (!(rd32(h + 0x10) & 2)) {
            if (t.size > kMax) return false;
            out.resize(t.size);
            return read_at(base + off + t.off, out.data(), out.size());
        }
        std::vector<std::uint8_t> z(packed), raw(size);
        uLongf got = size;
        if (!read_at(base + off, z.data(), z.size()) || uncompress(raw.data(), &got, z.data(), packed) != Z_OK) return false;
        if (t.off > got || t.size > got - t.off) return false;
        out.assign(raw.begin() + t.off, raw.begin() + t.off + t.size);
        return true;
    }
    return false;
}

/* The bank's HIRC chunk: music segments (10), tracks (11), switches (12) and playlists (13). */
void Library::parse_music(const std::vector<std::uint8_t> &bank) {
    int bad = 0;
    for (std::size_t c = 0; c + 8 <= bank.size();) {
        const std::size_t size = rd32(&bank[c + 4]), body = c + 8;
        if (size > bank.size() - body) break;
        c = body + size;
        if (std::memcmp(&bank[body - 8], "HIRC", 4) != 0 || size < 4) continue;
        std::size_t p = body + 4;
        while (p + 9 <= c) {
            const int type = bank[p];
            const std::size_t len = rd32(&bank[p + 1]);
            const std::uint32_t id = rd32(&bank[p + 5]);
            if (len < 4 || len > c - (p + 5)) break;
            Reader r{&bank[p] + 9, &bank[p] + 5 + len};
            p += 5 + len;
            try {
                if (type == 11) {
                    Track t;
                    r.u8();
                    for (std::uint32_t n = r.count(18); n > 0; --n) {
                        r.u32();
                        const int stream = r.u8();
                        r.skip(8);
                        if (stream != 2) r.skip(4);
                        r.skip(5);
                    }
                    const std::uint32_t clips = r.count(40);
                    std::vector<std::uint32_t> lane(clips);
                    std::vector<SrcClip> all(clips);
                    for (std::uint32_t i = 0; i < clips; ++i) {
                        lane[i] = r.u32();
                        all[i].wem = r.u32();
                        const double at = r.f64(), begin = r.f64(), end = r.f64(), src = r.f64();
                        all[i].at = (at + begin) / 1000.0;
                        all[i].skip = begin / 1000.0;
                        all[i].len = (src - begin + end) / 1000.0;
                    }
                    if (clips) r.u32();
                    for (std::uint32_t n = r.count(12); n > 0; --n) {
                        const std::uint32_t clip = r.u32(), what = r.u32();
                        for (std::uint32_t k = r.count(12); k > 0; --k) {
                            Clip::Point pt;
                            pt.t = r.f32();
                            pt.v = r.f32();
                            pt.hold = r.u32() == 9;
                            if (clip >= clips) continue;
                            if (what == 0) all[clip].volume.push_back(pt);
                            else if (what == 3) all[clip].fade_in.push_back(pt);
                            else if (what == 4) all[clip].fade_out.push_back(pt);
                        }
                    }
                    read_base(r, t.parent, t.db);
                    for (SrcClip &s : all) /* nothing to hear once it has faded out */
                        if (!s.fade_out.empty() && s.fade_out.back().v <= 0.0f)
                            s.len = std::min(s.len, (double)s.fade_out.back().t);
                    /* A track with several lanes plays one of them, picked at random: here the first. */
                    for (std::uint32_t i = 0; i < clips; ++i)
                        if (lane[i] == 0 && all[i].len > 0.0) t.clips.push_back(std::move(all[i]));
                    tracks_[id] = std::move(t);
                } else if (type == 10 || type == 12 || type == 13) {
                    Node n;
                    r.u8();
                    read_base(r, n.parent, n.db);
                    for (std::uint32_t k = r.count(4); k > 0; --k) n.children.push_back(r.u32());
                    if (type == 10) {
                        r.skip(23); /* tempo grid */
                        r.skip(24 * (std::size_t)r.count(24));
                        n.segment = true;
                        n.length = r.f64() / 1000.0;
                        n.entry = 0;
                        n.exit = n.length;
                        bool first = true;
                        for (std::uint32_t k = r.count(16); k > 0; --k) {
                            r.u32();
                            const double at = r.f64() / 1000.0;
                            r.skip(r.u32());
                            n.entry = first ? at : std::min(n.entry, at);
                            n.exit = first ? at : std::max(n.exit, at);
                            first = false;
                        }
                    }
                    nodes_[id] = std::move(n);
                }
            } catch (const std::exception &) {
                ++bad;
            }
        }
    }
    if (bad) pvz2_log("[jukebox] %d music object(s) of the .obb could not be read", bad);
}

/* A segment's tracks. The segments that start a big wave also carry nine copies of the same siren, one per
 * echo; those belong to the level, not to the song. */
std::vector<const Library::Track *> Library::music_tracks(const Node &seg) const {
    std::vector<const Track *> all, out;
    for (std::uint32_t id : seg.children)
        if (auto t = tracks_.find(id); t != tracks_.end() && !t->second.clips.empty()) all.push_back(&t->second);
    for (const Track *t : all) {
        int same = 0;
        for (const Track *o : all) same += o->clips[0].wem == t->clips[0].wem;
        if (seg.children.size() < 9 || same < 5) out.push_back(t);
    }
    return out;
}

bool Library::playable(std::uint32_t id) const {
    const auto n = nodes_.find(id);
    return n != nodes_.end() && n->second.segment && n->second.exit > n->second.entry &&
           !music_tracks(n->second).empty();
}

/* Puts the segment on the time line with its entry marker at `t`, and moves `t` to its exit marker. What comes
 * before the entry and after the exit sounds over the neighbours, as in the game. */
void Library::place(std::uint32_t id, double &t, Timeline &out) const {
    const Node &seg = nodes_.at(id);
    const double start = t - seg.entry;
    for (const Track *tr : music_tracks(seg)) {
        float db = tr->db + seg.db;
        std::uint32_t up = seg.parent;
        for (int depth = 0; depth < 12 && up != 0; ++depth) {
            const auto p = nodes_.find(up);
            if (p == nodes_.end()) break;
            db += p->second.db;
            up = p->second.parent;
        }
        for (const SrcClip &s : tr->clips) {
            Clip c;
            c.wem = s.wem;
            c.at = start + s.at;
            c.skip = s.skip;
            c.len = s.len;
            c.gain = std::pow(10.0f, db / 20.0f);
            c.volume = s.volume;
            c.fade_in = s.fade_in;
            c.fade_out = s.fade_out;
            out.clips.push_back(std::move(c));
        }
    }
    t += seg.exit - seg.entry;
}

bool Library::timeline(int song, Timeline &out) const {
    out = Timeline{};
    if (song < 0 || song >= (int)rows_.size()) return false;
    const Row &row = kRows[rows_[(std::size_t)song]];
    double t = nodes_.at(row.intro[0] ? row.intro[0] : row.loop[0]).entry;
    for (std::uint32_t s : row.intro)
        if (s) place(s, t, out);
    if (row.loop[0] == 0) {
        for (const Clip &c : out.clips) out.total = std::max(out.total, c.at + c.len);
        if (row.kind == Kind::Prize) out.total -= 8.5; /* the recording ends with 9 s of silence */
        drop_lead(out);
        return out.total > 0.0;
    }
    const double loop_from = t;
    double once = 0.0;
    for (int pass = 0; pass < 2; ++pass) {
        for (std::uint32_t s : row.loop)
            if (s) place(s, t, out);
        if (pass == 0) once = t - loop_from;
        if (once > kLongLoopSeconds) break;
    }
    out.fade_from = t;
    out.total = t + kFadeSeconds;
    while (t < out.total)
        for (std::uint32_t s : row.loop)
            if (s && t < out.total) place(s, t, out);
    std::vector<Clip> &c = out.clips;
    c.erase(std::remove_if(c.begin(), c.end(), [&](const Clip &k) { return k.at >= out.total; }), c.end());
    drop_lead(out);
    return true;
}

bool Library::read_ogg(std::uint32_t wem, std::vector<std::uint8_t> &ogg) {
    std::vector<std::uint8_t> data;
    if (const auto it = wems_.find(wem); it != wems_.end()) {
        if (it->second.size > (64u << 20)) return false;
        data.resize(it->second.size);
        if (!read_at(it->second.off, data.data(), data.size())) return false;
        return audio::wem_to_ogg(data.data(), data.size(), ogg);
    }
    /* A few short ones travel inside a sound bank. */
    static const char *const kBanks[][2] = {
        {"StartupMusic", "MUSIC_STARTUP.BNK"},
        {"Music_MainPath_Pirate", "PIRATE_MUSIC.BNK"},
        {"LOD_World_SFX", "LOD_WORLD_SFX.BNK"},
    };
    for (const auto &b : kBanks) {
        if (!read_bank(b[0], b[1], data)) continue;
        std::size_t didx = 0, didx_n = 0, body = 0, body_n = 0;
        for (std::size_t c = 0; c + 8 <= data.size();) {
            const std::size_t n = rd32(&data[c + 4]);
            if (n > data.size() - c - 8) break;
            if (std::memcmp(&data[c], "DIDX", 4) == 0) { didx = c + 8; didx_n = n; }
            if (std::memcmp(&data[c], "DATA", 4) == 0) { body = c + 8; body_n = n; }
            c += 8 + n;
        }
        for (std::size_t i = 0; i + 12 <= didx_n; i += 12) {
            const std::uint8_t *e = &data[didx + i];
            const std::size_t off = rd32(e + 4), size = rd32(e + 8);
            if (rd32(e) == wem && off <= body_n && size <= body_n - off)
                return audio::wem_to_ogg(&data[body + off], size, ogg);
        }
    }
    return false;
}

}  // namespace jukebox
}  // namespace pvz2native
