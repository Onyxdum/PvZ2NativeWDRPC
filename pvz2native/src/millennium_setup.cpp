/* millennium_setup.cpp — offers the "Non-Steam Achievements" Millennium plugin.
 *
 * Plugin:     https://github.com/Onyxdum/nonsteam-achievements (main branch zip, MIT). Copied as Millennium
 *             expects it: plugin.json, backend/*.lua, frontend/index.js -> .millennium/Dist/index.js.
 * Folders:    Windows <Steam>/millennium/plugins, config <Steam>/millennium/config/config.json.
 *             Linux   $XDG_DATA_HOME/millennium/plugins, config $XDG_CONFIG_HOME/millennium/config.json.
 * Millennium: Windows -> its signed installer (github.com/SteamClientHomebrew/Installer) is downloaded
 *             and opened. Linux -> its install guide is opened (curl ... | bash needs sudo in a terminal;
 *             Flatpak/Snap Steam is not supported by Millennium).
 * config.ini [steam]: asked_millennium = 1 (asked once), millennium_plugin = 1 (player said yes: the plugin
 *             is put back at start-up when Millennium is there and the plugin is missing). */

#include <pvz2native/millennium_setup.h>
#include <pvz2native/config.h>
#include <pvz2native/host_paths.h>
#include <pvz2native/log.h>

#include "minizip/unzip.h"

#include <SDL.h>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#else
#include <dirent.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

const char *kPluginName = "nonsteam-achievements";
const char *kPluginZipUrl = "https://codeload.github.com/Onyxdum/nonsteam-achievements/zip/refs/heads/main";
const char *kPluginPage = "https://github.com/Onyxdum/nonsteam-achievements";
#ifdef _WIN32
const char *kInstallerUrl =
    "https://github.com/SteamClientHomebrew/Installer/releases/latest/download/MillenniumInstaller-Windows.exe";
#else
const char *kLinuxGuide = "https://docs.steambrew.app/users/getting-started/installation";
#endif

/* ------------------------------------------------------------------ texts (en es fr de pt it) */
enum Txt {
    T_TITLE, T_LABEL, T_PROMPT_NEW, T_PROMPT_HAS, T_YES, T_NO, T_DONE_ENABLED, T_DONE_MANUAL,
    T_WIN_INSTALLER, T_WIN_INSTALLER_FAIL, T_LINUX_MANUAL, T_FAIL, T_NO_STEAM,
    T_ST_DONE, T_ST_INSTALLER, T_ST_LINUX, T_ST_FAIL, T_ST_NO_STEAM,
    T_POPUP_QUESTION, T_POPUP_OFF, T_POPUP_KEEP, T_COUNT
};

const char *const kText[6][T_COUNT] = {
    { /* en */
        "Steam achievements (Millennium)",
        "Steam achievements (Millennium)",
        "Do you want to see this game's achievements in Steam?\n\n"
        "This installs Millennium (a free, unofficial Steam mod made by other people) and the "
        "\"Non-Steam Achievements\" plugin. The achievements then appear on the game's page in your Steam library, "
        "with Steam's own look, and you get Steam's notification when you unlock one.\n\n"
        "They are not real Steam achievements: only you see them, on this computer.\n\n"
        "You can do this later from Settings > Cloud save.",
        "Millennium is installed. Do you want to add the \"Non-Steam Achievements\" plugin so this game's "
        "achievements appear in your Steam library, with Steam's own look and notifications?\n\n"
        "They are not real Steam achievements: only you see them, on this computer.",
        "Install", "Not now",
        "The plugin is installed and enabled. Start Steam (or restart it) to see the achievements on the game's page.",
        "The plugin is installed. In Steam, open Millennium > Plugins, turn on \"Non-Steam Achievements\" and "
        "let Steam reload.",
        "The plugin is ready. Millennium's installer is opening now: follow its steps.\n\n"
        "Then start Steam, open Millennium > Plugins and turn on \"Non-Steam Achievements\".",
        "Millennium's installer could not be downloaded. Get it from docs.steambrew.app and the plugin will be "
        "ready when you start the game again.",
        "The plugin is ready. Millennium itself has to be installed from a terminal (it asks for your password):\n\n"
        "curl -fsSL \"https://steambrew.app/install.sh\" | bash\n\n"
        "Arch Linux: install it from the AUR. Steam from Flatpak or Snap is not supported by Millennium.\n"
        "Its guide is opening in your browser. Afterwards, open Millennium > Plugins in Steam and turn on "
        "\"Non-Steam Achievements\".",
        "The plugin could not be downloaded (no connection?). Try again later from Settings > Cloud save.",
        "Steam was not found on this computer.",
        "Steam achievements plugin installed.", "Millennium installer opened.", "Plugin ready: install Millennium from its guide.",
        "Could not download the plugin.", "Steam not found.",
        "With the plugin, Steam shows its own notice when you unlock an achievement. Do you want to turn off this "
        "game's own notice, so you do not get two?\n\n"
        "Steam's notice only appears while Steam is open and the plugin is on. You can change this at any time in "
        "Settings > Achievement Notifications.",
        "Only Steam's", "Keep both",
    },
    { /* es */
        "Logros en Steam (Millennium)",
        "Logros en Steam (Millennium)",
        "¿Quieres ver los logros de este juego en Steam?\n\n"
        "Esto instala Millennium (un modificador de Steam gratuito y no oficial, hecho por otras personas) y el "
        "plugin \"Non-Steam Achievements\". Los logros saldrán en la página del juego de tu biblioteca de Steam, "
        "con el aspecto de Steam, y tendrás el aviso de Steam al desbloquear uno.\n\n"
        "No son logros reales de Steam: solo los ves tú, en este ordenador.\n\n"
        "Puedes hacerlo más tarde desde Ajustes > Guardado en la nube.",
        "Millennium está instalado. ¿Quieres añadir el plugin \"Non-Steam Achievements\" para que los logros de "
        "este juego salgan en tu biblioteca de Steam, con el aspecto y los avisos de Steam?\n\n"
        "No son logros reales de Steam: solo los ves tú, en este ordenador.",
        "Instalar", "Ahora no",
        "El plugin está instalado y activado. Abre Steam (o reinícialo) para ver los logros en la página del juego.",
        "El plugin está instalado. En Steam, abre Millennium > Plugins, activa \"Non-Steam Achievements\" y "
        "deja que Steam se recargue.",
        "El plugin está listo. Ahora se abre el instalador de Millennium: sigue sus pasos.\n\n"
        "Después abre Steam, entra en Millennium > Plugins y activa \"Non-Steam Achievements\".",
        "No se pudo descargar el instalador de Millennium. Descárgalo de docs.steambrew.app; el plugin estará "
        "listo cuando vuelvas a abrir el juego.",
        "El plugin está listo. Millennium se instala desde una terminal (te pedirá tu contraseña):\n\n"
        "curl -fsSL \"https://steambrew.app/install.sh\" | bash\n\n"
        "Arch Linux: instálalo desde AUR. Millennium no funciona con Steam de Flatpak ni de Snap.\n"
        "Se abre su guía en el navegador. Después, en Steam, abre Millennium > Plugins y activa "
        "\"Non-Steam Achievements\".",
        "No se pudo descargar el plugin (¿sin conexión?). Vuelve a intentarlo desde Ajustes > Guardado en la nube.",
        "No se encontró Steam en este ordenador.",
        "Plugin de logros de Steam instalado.", "Instalador de Millennium abierto.", "Plugin listo: instala Millennium con su guía.",
        "No se pudo descargar el plugin.", "No se encontró Steam.",
        "Con el plugin, Steam muestra su propio aviso cuando consigues un logro. ¿Quieres desactivar el aviso del "
        "juego, para que no salgan dos?\n\n"
        "El aviso de Steam solo sale con Steam abierto y el plugin activado. Puedes cambiarlo cuando quieras en "
        "Ajustes > Notificaciones de logros.",
        "Solo el de Steam", "Mantener los dos",
    },
    { /* fr */
        "Succès dans Steam (Millennium)",
        "Succès dans Steam (Millennium)",
        "Veux-tu voir les succès de ce jeu dans Steam ?\n\n"
        "Cela installe Millennium (un mod de Steam gratuit et non officiel, fait par d'autres personnes) et le "
        "plugin « Non-Steam Achievements ». Les succès apparaîtront sur la page du jeu dans ta bibliothèque Steam, "
        "avec l'apparence de Steam, et tu auras la notification de Steam en en débloquant un.\n\n"
        "Ce ne sont pas de vrais succès Steam : toi seul les vois, sur cet ordinateur.\n\n"
        "Tu peux le faire plus tard dans Paramètres > Sauvegarde dans le cloud.",
        "Millennium est installé. Veux-tu ajouter le plugin « Non-Steam Achievements » pour voir les succès de ce "
        "jeu dans ta bibliothèque Steam, avec l'apparence et les notifications de Steam ?\n\n"
        "Ce ne sont pas de vrais succès Steam : toi seul les vois, sur cet ordinateur.",
        "Installer", "Plus tard",
        "Le plugin est installé et activé. Lance Steam (ou relance-le) pour voir les succès sur la page du jeu.",
        "Le plugin est installé. Dans Steam, ouvre Millennium > Plugins, active « Non-Steam Achievements » et "
        "laisse Steam se recharger.",
        "Le plugin est prêt. L'installateur de Millennium s'ouvre : suis ses étapes.\n\n"
        "Ensuite lance Steam, ouvre Millennium > Plugins et active « Non-Steam Achievements ».",
        "Impossible de télécharger l'installateur de Millennium. Récupère-le sur docs.steambrew.app ; le plugin "
        "sera prêt au prochain lancement du jeu.",
        "Le plugin est prêt. Millennium s'installe depuis un terminal (il demande ton mot de passe) :\n\n"
        "curl -fsSL \"https://steambrew.app/install.sh\" | bash\n\n"
        "Arch Linux : installe-le depuis l'AUR. Millennium ne prend pas en charge Steam en Flatpak ou Snap.\n"
        "Son guide s'ouvre dans ton navigateur. Ensuite, dans Steam, ouvre Millennium > Plugins et active "
        "« Non-Steam Achievements ».",
        "Impossible de télécharger le plugin (pas de connexion ?). Réessaie plus tard dans Paramètres.",
        "Steam est introuvable sur cet ordinateur.",
        "Plugin des succès Steam installé.", "Installateur de Millennium ouvert.", "Plugin prêt : installe Millennium avec son guide.",
        "Impossible de télécharger le plugin.", "Steam introuvable.",
        "Avec le plugin, Steam affiche sa propre notification quand tu débloques un succès. Veux-tu désactiver celle "
        "du jeu, pour ne pas en voir deux ?\n\n"
        "La notification de Steam n'apparaît que si Steam est ouvert et le plugin activé. Tu peux changer cela à tout "
        "moment dans Paramètres > Notifications de succès.",
        "Seulement Steam", "Garder les deux",
    },
    { /* de */
        "Steam-Erfolge (Millennium)",
        "Steam-Erfolge (Millennium)",
        "Möchtest du die Erfolge dieses Spiels in Steam sehen?\n\n"
        "Dabei werden Millennium (eine kostenlose, inoffizielle Steam-Mod von anderen Leuten) und das Plugin "
        "„Non-Steam Achievements“ installiert. Die Erfolge erscheinen dann auf der Spielseite deiner Steam-Bibliothek, "
        "im Stil von Steam, und du bekommst die Steam-Benachrichtigung, wenn du einen freischaltest.\n\n"
        "Es sind keine echten Steam-Erfolge: nur du siehst sie, auf diesem Computer.\n\n"
        "Du kannst das später unter Einstellungen > Cloud-Speicher nachholen.",
        "Millennium ist installiert. Möchtest du das Plugin „Non-Steam Achievements“ hinzufügen, damit die Erfolge "
        "dieses Spiels in deiner Steam-Bibliothek erscheinen, mit Steams Aussehen und Benachrichtigungen?\n\n"
        "Es sind keine echten Steam-Erfolge: nur du siehst sie, auf diesem Computer.",
        "Installieren", "Jetzt nicht",
        "Das Plugin ist installiert und aktiviert. Starte Steam (neu), um die Erfolge auf der Spielseite zu sehen.",
        "Das Plugin ist installiert. Öffne in Steam Millennium > Plugins, schalte „Non-Steam Achievements“ ein und "
        "lass Steam neu laden.",
        "Das Plugin ist bereit. Der Millennium-Installer öffnet sich jetzt: folge seinen Schritten.\n\n"
        "Starte danach Steam, öffne Millennium > Plugins und schalte „Non-Steam Achievements“ ein.",
        "Der Millennium-Installer konnte nicht heruntergeladen werden. Hol ihn von docs.steambrew.app; das Plugin "
        "ist beim nächsten Spielstart bereit.",
        "Das Plugin ist bereit. Millennium wird in einem Terminal installiert (es fragt nach deinem Passwort):\n\n"
        "curl -fsSL \"https://steambrew.app/install.sh\" | bash\n\n"
        "Arch Linux: aus dem AUR installieren. Steam als Flatpak oder Snap wird von Millennium nicht unterstützt.\n"
        "Die Anleitung öffnet sich im Browser. Öffne danach in Steam Millennium > Plugins und schalte "
        "„Non-Steam Achievements“ ein.",
        "Das Plugin konnte nicht heruntergeladen werden (keine Verbindung?). Versuche es später in den Einstellungen.",
        "Steam wurde auf diesem Computer nicht gefunden.",
        "Steam-Erfolge-Plugin installiert.", "Millennium-Installer geöffnet.", "Plugin bereit: Millennium per Anleitung installieren.",
        "Plugin konnte nicht geladen werden.", "Steam nicht gefunden.",
        "Mit dem Plugin zeigt Steam eine eigene Meldung, wenn du einen Erfolg freischaltest. Möchtest du die "
        "Meldung des Spiels ausschalten, damit nicht zwei erscheinen?\n\n"
        "Die Meldung von Steam erscheint nur, wenn Steam geöffnet und das Plugin aktiv ist. Du kannst das "
        "jederzeit unter Einstellungen > Erfolgs-Benachrichtigungen ändern.",
        "Nur die von Steam", "Beide behalten",
    },
    { /* pt */
        "Conquistas na Steam (Millennium)",
        "Conquistas na Steam (Millennium)",
        "Quer ver as conquistas deste jogo na Steam?\n\n"
        "Isto instala o Millennium (um mod da Steam gratuito e não oficial, feito por outras pessoas) e o plugin "
        "\"Non-Steam Achievements\". As conquistas aparecem na página do jogo na sua biblioteca da Steam, com o "
        "visual da Steam, e você recebe o aviso da Steam ao desbloquear uma.\n\n"
        "Não são conquistas reais da Steam: só você as vê, neste computador.\n\n"
        "Pode fazer isto mais tarde em Configurações > Salvamento na nuvem.",
        "O Millennium está instalado. Quer adicionar o plugin \"Non-Steam Achievements\" para que as conquistas "
        "deste jogo apareçam na sua biblioteca da Steam, com o visual e os avisos da Steam?\n\n"
        "Não são conquistas reais da Steam: só você as vê, neste computador.",
        "Instalar", "Agora não",
        "O plugin está instalado e ativado. Abra a Steam (ou reinicie-a) para ver as conquistas na página do jogo.",
        "O plugin está instalado. Na Steam, abra Millennium > Plugins, ative \"Non-Steam Achievements\" e deixe "
        "a Steam recarregar.",
        "O plugin está pronto. O instalador do Millennium está abrindo: siga os passos.\n\n"
        "Depois abra a Steam, entre em Millennium > Plugins e ative \"Non-Steam Achievements\".",
        "Não foi possível baixar o instalador do Millennium. Baixe-o em docs.steambrew.app; o plugin estará "
        "pronto quando abrir o jogo de novo.",
        "O plugin está pronto. O Millennium é instalado por um terminal (pede a sua senha):\n\n"
        "curl -fsSL \"https://steambrew.app/install.sh\" | bash\n\n"
        "Arch Linux: instale pelo AUR. O Millennium não funciona com a Steam do Flatpak nem do Snap.\n"
        "O guia abre no navegador. Depois, na Steam, abra Millennium > Plugins e ative \"Non-Steam Achievements\".",
        "Não foi possível baixar o plugin (sem conexão?). Tente de novo mais tarde nas Configurações.",
        "A Steam não foi encontrada neste computador.",
        "Plugin de conquistas da Steam instalado.", "Instalador do Millennium aberto.", "Plugin pronto: instale o Millennium pelo guia.",
        "Não foi possível baixar o plugin.", "Steam não encontrada.",
        "Com o plugin, a Steam mostra o aviso dela quando você desbloqueia uma conquista. Quer desativar o aviso "
        "do próprio jogo, para não receber dois?\n\n"
        "O aviso da Steam só aparece com a Steam aberta e o plugin ativado. Você pode mudar isso quando quiser nas "
        "Configurações > Notificações de conquistas.",
        "Só o da Steam", "Manter os dois",
    },
    { /* it */
        "Obiettivi su Steam (Millennium)",
        "Obiettivi su Steam (Millennium)",
        "Vuoi vedere gli obiettivi di questo gioco su Steam?\n\n"
        "Verranno installati Millennium (una mod di Steam gratuita e non ufficiale, fatta da altre persone) e il "
        "plugin \"Non-Steam Achievements\". Gli obiettivi compariranno nella pagina del gioco della tua libreria "
        "Steam, con l'aspetto di Steam, e riceverai la notifica di Steam quando ne sblocchi uno.\n\n"
        "Non sono veri obiettivi di Steam: li vedi solo tu, su questo computer.\n\n"
        "Puoi farlo più tardi da Impostazioni > Salvataggio nel cloud.",
        "Millennium è installato. Vuoi aggiungere il plugin \"Non-Steam Achievements\" per vedere gli obiettivi di "
        "questo gioco nella tua libreria Steam, con l'aspetto e le notifiche di Steam?\n\n"
        "Non sono veri obiettivi di Steam: li vedi solo tu, su questo computer.",
        "Installa", "Non ora",
        "Il plugin è installato e attivo. Avvia Steam (o riavvialo) per vedere gli obiettivi nella pagina del gioco.",
        "Il plugin è installato. In Steam apri Millennium > Plugins, attiva \"Non-Steam Achievements\" e lascia "
        "che Steam si ricarichi.",
        "Il plugin è pronto. Si sta aprendo l'installer di Millennium: segui i suoi passaggi.\n\n"
        "Poi avvia Steam, apri Millennium > Plugins e attiva \"Non-Steam Achievements\".",
        "Impossibile scaricare l'installer di Millennium. Scaricalo da docs.steambrew.app; il plugin sarà pronto "
        "al prossimo avvio del gioco.",
        "Il plugin è pronto. Millennium si installa da un terminale (chiede la tua password):\n\n"
        "curl -fsSL \"https://steambrew.app/install.sh\" | bash\n\n"
        "Arch Linux: installalo da AUR. Millennium non supporta Steam in Flatpak o Snap.\n"
        "La sua guida si apre nel browser. Poi in Steam apri Millennium > Plugins e attiva \"Non-Steam Achievements\".",
        "Impossibile scaricare il plugin (nessuna connessione?). Riprova più tardi dalle Impostazioni.",
        "Steam non è stato trovato su questo computer.",
        "Plugin degli obiettivi Steam installato.", "Installer di Millennium aperto.", "Plugin pronto: installa Millennium con la guida.",
        "Impossibile scaricare il plugin.", "Steam non trovato.",
        "Con il plugin, Steam mostra la sua notifica quando sblocchi un obiettivo. Vuoi disattivare la notifica del "
        "gioco, per non riceverne due?\n\n"
        "La notifica di Steam compare solo con Steam aperto e il plugin attivo. Puoi cambiare questa scelta quando "
        "vuoi in Impostazioni > Notifiche obiettivi.",
        "Solo quella di Steam", "Tieni entrambe",
    },
};

int lang_from_locale(const char *loc) {
    static const char *const kCodes[] = {"en", "es", "fr", "de", "pt", "it"};
    if (loc)
        for (int i = 0; i < 6; ++i)
            if (std::strncmp(loc, kCodes[i], 2) == 0) return i;
    return -1;
}

int startup_lang() {
    const pvz2_config_t *cfg = pvz2_config();
    int l = lang_from_locale(cfg ? cfg->user_locale : nullptr);
    if (l >= 0) return l;
    if (SDL_Locale *locs = SDL_GetPreferredLocales()) {
        l = lang_from_locale(locs[0].language);
        SDL_free(locs);
    }
    return l >= 0 ? l : 0;
}

const char *tx(int lang, Txt t) { return kText[(lang >= 0 && lang < 6) ? lang : 0][t]; }

/* ------------------------------------------------------------------ config.ini [steam] */
std::string trim(const std::string &s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

std::string lower(std::string s) {
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string ini_path() {
    if (char *base = pvz2_host_data_path()) {
        std::string p = std::string(base) + "config.ini";
        SDL_free(base);
        return p;
    }
    return "config.ini";
}

bool ini_flag(const char *key) {
    std::ifstream f(ini_path());
    std::string line, section;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') { section = lower(line.substr(1, line.size() - 2)); continue; }
        if (section != "steam") continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos || lower(trim(line.substr(0, eq))) != key) continue;
        const std::string v = lower(trim(line.substr(eq + 1)));
        return v == "1" || v == "true" || v == "yes";
    }
    return false;
}

void ini_set_flag(const char *key) {
    const std::string path = ini_path();
    std::vector<std::string> lines;
    {
        std::ifstream f(path);
        std::string l;
        while (std::getline(f, l)) {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            lines.push_back(l);
        }
    }
    const std::string entry = std::string(key) + " = 1";
    int sec_start = -1, sec_end = (int)lines.size();
    for (int i = 0; i < (int)lines.size(); ++i) {
        const std::string t = trim(lines[i]);
        if (!t.empty() && t.front() == '[' && t.back() == ']') {
            if (sec_start >= 0) { sec_end = i; break; }
            if (lower(t.substr(1, t.size() - 2)) == "steam") sec_start = i;
        }
    }
    if (sec_start < 0) {
        if (!lines.empty() && !trim(lines.back()).empty()) lines.push_back("");
        lines.push_back("[steam]");
        lines.push_back(entry);
    } else {
        bool done = false;
        for (int i = sec_start + 1; i < sec_end; ++i) {
            const auto eq = lines[i].find('=');
            if (eq != std::string::npos && lower(trim(lines[i].substr(0, eq))) == key) { lines[i] = entry; done = true; break; }
        }
        if (!done) {
            int at = sec_end;
            while (at > sec_start + 1 && trim(lines[at - 1]).empty()) --at;
            lines.insert(lines.begin() + at, entry);
        }
    }
    std::ofstream out(path, std::ios::trunc);
    for (const auto &l : lines) out << l << '\n';
}

/* ------------------------------------------------------------------ paths */
fs::path env_path(const char *name) {
#ifdef _WIN32
    wchar_t wname[64];
    std::mbstowcs(wname, name, 63);
    wchar_t buf[32768];
    const DWORD n = GetEnvironmentVariableW(wname, buf, 32768);
    return (n > 0 && n < 32768) ? fs::path(std::wstring(buf, n)) : fs::path();
#else
    const char *v = std::getenv(name);
    return (v && *v) ? fs::path(v) : fs::path();
#endif
}

fs::path steam_dir() {
    std::error_code ec;
#ifdef _WIN32
    wchar_t buf[MAX_PATH * 2];
    DWORD size = sizeof(buf);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, buf, &size) ==
        ERROR_SUCCESS) {
        fs::path p(buf);
        if (fs::exists(p / "steam.exe", ec)) return p;
    }
    fs::path def = L"C:\\Program Files (x86)\\Steam";
    return fs::exists(def / "steam.exe", ec) ? def : fs::path();
#else
    const fs::path home = env_path("HOME");
    if (home.empty()) return {};
    for (const fs::path &p : {home / ".steam" / "steam", home / ".local" / "share" / "Steam"})
        if (fs::exists(p / "steam.sh", ec) || fs::exists(p / "ubuntu12_32", ec)) return fs::canonical(p, ec);
    return {};
#endif
}

#ifndef _WIN32
fs::path xdg(const char *var, const char *fallback) {
    fs::path p = env_path(var);
    if (!p.empty()) return p;
    const fs::path home = env_path("HOME");
    return home.empty() ? fs::path() : home / fallback;
}
#endif

fs::path plugins_dir(const fs::path &steam) {
#ifdef _WIN32
    std::error_code ec;
    if (!fs::exists(steam / "millennium", ec) && fs::exists(steam / "plugins", ec)) return steam / "plugins"; /* old releases */
    return steam / "millennium" / "plugins";
#else
    (void)steam;
    const fs::path d = xdg("XDG_DATA_HOME", ".local/share");
    return d.empty() ? fs::path() : d / "millennium" / "plugins";
#endif
}

fs::path millennium_config(const fs::path &steam) {
#ifdef _WIN32
    return steam / "millennium" / "config" / "config.json";
#else
    (void)steam;
    const fs::path d = xdg("XDG_CONFIG_HOME", ".config");
    return d.empty() ? fs::path() : d / "millennium" / "config.json";
#endif
}

bool millennium_installed(const fs::path &steam) {
    std::error_code ec;
#ifdef _WIN32
    return fs::exists(steam / "millennium" / "lib" / "millennium.dll", ec) || fs::exists(steam / "millennium.dll", ec) ||
           (fs::exists(steam / "user32.dll", ec) && fs::exists(steam / "plugins", ec));
#else
    (void)steam;
    return fs::exists("/usr/lib/millennium", ec) || fs::exists(millennium_config(steam).parent_path(), ec);
#endif
}

bool plugin_installed(const fs::path &steam) {
    std::error_code ec;
    const fs::path d = plugins_dir(steam);
    return !d.empty() && fs::exists(d / kPluginName / "plugin.json", ec) &&
           fs::exists(d / kPluginName / ".millennium" / "Dist" / "index.js", ec);
}

bool steam_running() {
#ifdef _WIN32
    bool running = false;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    for (BOOL ok = Process32FirstW(snap, &pe); ok && !running; ok = Process32NextW(snap, &pe))
        running = _wcsicmp(pe.szExeFile, L"steam.exe") == 0;
    CloseHandle(snap);
    return running;
#else
    DIR *d = opendir("/proc");
    if (!d) return false;
    bool running = false;
    while (dirent *e = readdir(d)) {
        if (e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        std::ifstream f(std::string("/proc/") + e->d_name + "/comm");
        std::string comm;
        if (std::getline(f, comm) && (comm == "steam" || comm == "steamwebhelper")) { running = true; break; }
    }
    closedir(d);
    return running;
#endif
}

/* ------------------------------------------------------------------ download (curl, no shell) */
bool download(const std::string &url, const fs::path &out) {
    std::error_code ec;
    fs::create_directories(out.parent_path(), ec);
    fs::remove(out, ec);
#ifdef _WIN32
    std::wstring cmd = L"curl.exe -fsSL --retry 2 --connect-timeout 20 -m 180 -A PvZ2Native -o \"" + out.wstring() +
                       L"\" \"" + std::wstring(url.begin(), url.end()) + L"\"";
    STARTUPINFOW si{};
    PROCESS_INFORMATION pi{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    std::vector<wchar_t> buf(cmd.begin(), cmd.end());
    buf.push_back(L'\0');
    if (!CreateProcessW(nullptr, buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    DWORD code = 1;
    if (WaitForSingleObject(pi.hProcess, 200000) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 28);
    else GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (code != 0) return false;
#else
    const std::string o = out.string();
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        execlp("curl", "curl", "-fsSL", "--retry", "2", "--connect-timeout", "20", "-m", "180", "-A", "PvZ2Native",
               "-o", o.c_str(), url.c_str(), (char *)nullptr);
        _exit(127);
    }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) return false;
#endif
    return fs::file_size(out, ec) > 0 && !ec;
}

/* ------------------------------------------------------------------ plugin install */
bool write_bytes(const fs::path &p, const std::vector<char> &data) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    return f && f.write(data.data(), (std::streamsize)data.size());
}

/* Where an entry of the repository zip goes inside the plugin folder ("" = not needed). */
std::string target_for(const std::string &entry) {
    const auto slash = entry.find('/');
    if (slash == std::string::npos) return "";
    const std::string rel = entry.substr(slash + 1); /* drop "nonsteam-achievements-main/" */
    if (rel == "plugin.json" || rel == "README.md" || rel == "LICENSE") return rel;
    if (rel == "frontend/index.js") return ".millennium/Dist/index.js";
    if (rel.rfind("backend/", 0) == 0 && rel.size() > 12 && rel.compare(rel.size() - 4, 4, ".lua") == 0 &&
        rel.find('/', 8) == std::string::npos)
        return rel;
    return "";
}

/* Downloads the plugin and puts it in Millennium's plugin folder (replacing an older copy). */
bool install_plugin(const fs::path &steam) {
    const fs::path dir = plugins_dir(steam);
    if (dir.empty()) return false;
    const fs::path zip = fs::path("userdata") / "nonsteam-achievements.zip"; /* relative: minizip takes narrow paths */
    if (!download(kPluginZipUrl, zip)) {
        pvz2_log("[millennium] plugin download failed");
        return false;
    }
    std::error_code ec;
    const fs::path staging = dir / (std::string(kPluginName) + ".new");
    fs::remove_all(staging, ec);
    int files = 0;
    bool ok = true, has_main = false, has_js = false, has_json = false;
    unzFile uf = unzOpen64(zip.string().c_str());
    if (!uf) ok = false;
    for (int r = uf ? unzGoToFirstFile(uf) : UNZ_END_OF_LIST_OF_FILE; ok && r == UNZ_OK; r = unzGoToNextFile(uf)) {
        char name[512];
        unz_file_info64 info{};
        if (unzGetCurrentFileInfo64(uf, &info, name, sizeof(name), nullptr, 0, nullptr, 0) != UNZ_OK) { ok = false; break; }
        const std::string target = target_for(name);
        if (target.empty() || info.uncompressed_size > 8 * 1024 * 1024) continue;
        if (unzOpenCurrentFile(uf) != UNZ_OK) { ok = false; break; }
        std::vector<char> data((std::size_t)info.uncompressed_size);
        const int got = data.empty() ? 0 : unzReadCurrentFile(uf, data.data(), (unsigned)data.size());
        unzCloseCurrentFile(uf);
        if (got != (int)data.size() || !write_bytes(staging / target, data)) { ok = false; break; }
        ++files;
        has_main |= target == "backend/main.lua";
        has_js |= target == ".millennium/Dist/index.js";
        has_json |= target == "plugin.json";
    }
    if (uf) unzClose(uf);
    fs::remove(zip, ec);
    if (!ok || !has_main || !has_js || !has_json) {
        pvz2_log("[millennium] plugin archive incomplete (%d file(s))", files);
        fs::remove_all(staging, ec);
        return false;
    }
    const fs::path final_dir = dir / kPluginName;
    /* Keep the plugin's own state (which notifications were shown). */
    if (fs::exists(final_dir / "state.json", ec)) fs::copy_file(final_dir / "state.json", staging / "state.json", ec);
    fs::remove_all(final_dir, ec);
    fs::rename(staging, final_dir, ec);
    if (ec) {
        pvz2_log("[millennium] could not place the plugin in %s: %s", final_dir.string().c_str(), ec.message().c_str());
        return false;
    }
    pvz2_log("[millennium] plugin installed to %s (%d files)", final_dir.string().c_str(), files);
    return true;
}

/* `text` = Millennium's config.json. Puts `name` in plugins.enabledPlugins; a Millennium that never had a plugin has no
 * such list, or no "plugins" section at all. False = the file does not look as expected, nothing to write. */
bool json_enable_plugin(std::string &text, const std::string &name) {
    const std::string item = "\"" + name + "\"";
    const char *ws = " \t\r\n";
    const std::size_t npos = std::string::npos;
    const std::size_t key = text.find("\"enabledPlugins\"");
    if (key != npos) {
        const std::size_t open = text.find('[', key);
        const std::size_t close = open == npos ? npos : text.find(']', open);
        if (close == npos) return false;
        const std::string list = text.substr(open + 1, close - open - 1);
        if (list.find(item) != npos) return true;
        const std::size_t last = list.find_last_not_of(ws);
        text.insert(last == npos ? open + 1 : open + 1 + last + 1, (last == npos ? "" : ", ") + item);
        return true;
    }
    std::size_t brace = text.find_first_not_of(ws);
    if (brace == npos || text[brace] != '{') return false;
    std::string add = "\"enabledPlugins\": [" + item + "]";
    const std::size_t section = text.find("\"plugins\"");
    if (section != npos) {
        std::size_t at = text.find_first_not_of(ws, section + 9);
        if (at == npos || text[at] != ':') return false;
        at = text.find_first_not_of(ws, at + 1);
        if (at == npos || text[at] != '{') return false;
        brace = at;
    } else {
        add = "\"plugins\": {" + add + "}";
    }
    const std::size_t next = text.find_first_not_of(ws, brace + 1);
    if (next == npos) return false;
    text.insert(brace + 1, "\n  " + add + (text[next] == '}' ? "" : ","));
    return true;
}

/* Adds the plugin to Millennium's enabled list. Only while Steam is closed: Millennium keeps its own
 * copy of the settings and would write it back. False = the player has to switch it on in Millennium. */
bool enable_plugin(const fs::path &steam) {
    const fs::path cfg = millennium_config(steam);
    std::error_code ec;
    if (cfg.empty() || !fs::exists(cfg, ec) || steam_running()) return false;
    std::ifstream in(cfg, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    const std::string before = text;
    if (!json_enable_plugin(text, kPluginName)) return false;
    if (text == before) return true;
    const fs::path tmp = fs::path(cfg).concat(".pvz2tmp");
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!(out << text)) return false;
    }
    fs::rename(tmp, cfg, ec);
    if (ec) return false;
    pvz2_log("[millennium] plugin enabled in %s", cfg.string().c_str());
    return true;
}

/* ------------------------------------------------------------------ Millennium itself */
#ifdef _WIN32
bool open_windows_installer() {
    const fs::path exe = fs::absolute(fs::path("userdata") / "MillenniumInstaller-Windows.exe");
    if (!download(kInstallerUrl, exe)) return false;
    std::ifstream f(exe, std::ios::binary);
    char mz[2] = {};
    if (!f.read(mz, 2) || mz[0] != 'M' || mz[1] != 'Z') return false;
    f.close();
    return (INT_PTR)ShellExecuteW(nullptr, L"open", exe.wstring().c_str(), nullptr, exe.parent_path().wstring().c_str(),
                                  SW_SHOWNORMAL) > 32;
}
#endif

void message(int lang, const char *text, Uint32 flags = SDL_MESSAGEBOX_INFORMATION) {
    SDL_ShowSimpleMessageBox(flags, tx(lang, T_TITLE), text, nullptr);
}

bool ask(int lang, const char *text, const char *yes = nullptr, const char *no = nullptr) {
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, yes ? yes : tx(lang, T_YES)},
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, no ? no : tx(lang, T_NO)},
    };
    const SDL_MessageBoxData data = {SDL_MESSAGEBOX_INFORMATION, nullptr, tx(lang, T_TITLE), text, 2, buttons, nullptr};
    int id = 0;
    return SDL_ShowMessageBox(&data, &id) == 0 && id == 1;
}

/* The whole setup after a yes. Returns the short status line. With `said`, what to tell the player goes there
 * instead of into message boxes (the setup wizard shows it on its own page). */
const char *run_setup(int lang, const fs::path &steam, std::string *said = nullptr) {
    auto message = [&](int l, const char *text, Uint32 flags = SDL_MESSAGEBOX_INFORMATION) {
        if (said) *said = text;
        else ::message(l, text, flags);
    };
    ini_set_flag("asked_millennium");
    ini_set_flag("millennium_plugin");
    const bool had_millennium = millennium_installed(steam);
    const bool plugin_ok = install_plugin(steam);
    const bool enabled = plugin_ok && enable_plugin(steam);

    if (!had_millennium) {
#ifdef _WIN32
        if (open_windows_installer()) {
            message(lang, tx(lang, plugin_ok ? T_WIN_INSTALLER : T_FAIL));
            return tx(lang, T_ST_INSTALLER);
        }
        message(lang, tx(lang, T_WIN_INSTALLER_FAIL), SDL_MESSAGEBOX_WARNING);
        SDL_OpenURL("https://docs.steambrew.app/users/getting-started/installation");
        return tx(lang, plugin_ok ? T_ST_LINUX : T_ST_FAIL);
#else
        SDL_OpenURL(kLinuxGuide);
        message(lang, tx(lang, plugin_ok ? T_LINUX_MANUAL : T_FAIL));
        return tx(lang, plugin_ok ? T_ST_LINUX : T_ST_FAIL);
#endif
    }
    if (!plugin_ok) {
        message(lang, tx(lang, T_FAIL), SDL_MESSAGEBOX_WARNING);
        return tx(lang, T_ST_FAIL);
    }
    message(lang, tx(lang, enabled ? T_DONE_ENABLED : T_DONE_MANUAL));
    return tx(lang, T_ST_DONE);
}

/* After installing the plugin: Steam's notice and the port's own would both appear for each unlock. Not asked while
 * Millennium itself is missing: until then the port's notice is the only one. */
void ask_popup(int lang, const fs::path &steam) {
    const pvz2_config_t *cfg = pvz2_config();
    if (!cfg || !cfg->achievement_notifications || !millennium_installed(steam) || !plugin_installed(steam)) return;
    if (ask(lang, tx(lang, T_POPUP_QUESTION), tx(lang, T_POPUP_OFF), tx(lang, T_POPUP_KEEP)))
        pvz2_config_update_achievement_notifications(0);
}

}  // namespace

extern "C" void pvz2_millennium_startup(void) {
    const fs::path steam = steam_dir();
    if (steam.empty()) return;

    if (ini_flag("millennium_plugin")) {
        /* Said yes before: once Millennium is there, make sure the plugin is too (quietly, off the main thread). */
        if (millennium_installed(steam) && !plugin_installed(steam)) {
            std::thread([steam] {
                if (install_plugin(steam)) enable_plugin(steam);
            }).detach();
        }
        return;
    }
    if (ini_flag("asked_millennium")) return;
    if (plugin_installed(steam)) {
        ini_set_flag("asked_millennium");
        return;
    }
    const int lang = startup_lang();
    const bool has = millennium_installed(steam);
    if (!ask(lang, tx(lang, has ? T_PROMPT_HAS : T_PROMPT_NEW))) {
        ini_set_flag("asked_millennium");
        return;
    }
    run_setup(lang, steam);
    ask_popup(lang, steam);
}

extern "C" int pvz2_millennium_should_ask(void) {
    const fs::path steam = steam_dir();
    if (steam.empty() || ini_flag("millennium_plugin") || ini_flag("asked_millennium")) return 0;
    if (plugin_installed(steam)) {
        ini_set_flag("asked_millennium");
        return 0;
    }
    return 1;
}

static int wizard_lang_of(const char *locale) {
    const int l = lang_from_locale(locale);
    return l >= 0 ? l : startup_lang();
}

extern "C" const char *pvz2_millennium_question(const char *locale) {
    const int lang = wizard_lang_of(locale);
    const fs::path steam = steam_dir();
    return tx(lang, !steam.empty() && millennium_installed(steam) ? T_PROMPT_HAS : T_PROMPT_NEW);
}

extern "C" const char *pvz2_millennium_button(int yes, const char *locale) {
    return tx(wizard_lang_of(locale), yes ? T_YES : T_NO);
}

extern "C" void pvz2_millennium_answer(int yes, char *said, int said_cap, const char *locale) {
    if (said && said_cap > 0) said[0] = '\0';
    if (!yes) {
        ini_set_flag("asked_millennium");
        return;
    }
    const int lang = wizard_lang_of(locale);
    const fs::path steam = steam_dir();
    std::string text = tx(lang, T_NO_STEAM);
    if (!steam.empty()) run_setup(lang, steam, &text);
    if (said && said_cap > 0) std::snprintf(said, (std::size_t)said_cap, "%s", text.c_str());
}

extern "C" int pvz2_millennium_should_ask_popup(void) {
    const pvz2_config_t *cfg = pvz2_config();
    const fs::path steam = steam_dir();
    return cfg && cfg->achievement_notifications && !steam.empty() && millennium_installed(steam) && plugin_installed(steam) ? 1 : 0;
}

extern "C" const char *pvz2_millennium_popup_question(const char *locale) {
    return tx(wizard_lang_of(locale), T_POPUP_QUESTION);
}

extern "C" const char *pvz2_millennium_popup_button(int turn_off, const char *locale) {
    return tx(wizard_lang_of(locale), turn_off ? T_POPUP_OFF : T_POPUP_KEEP);
}

extern "C" const char *pvz2_millennium_settings_label(const char *locale) {
    int l = lang_from_locale(locale);
    return tx(l >= 0 ? l : 0, T_LABEL);
}

extern "C" void pvz2_millennium_setup_interactive(char *status, int status_cap, const char *locale) {
    int lang = lang_from_locale(locale);
    if (lang < 0) lang = startup_lang();
    const fs::path steam = steam_dir();
    const char *result;
    if (steam.empty()) {
        message(lang, tx(lang, T_NO_STEAM), SDL_MESSAGEBOX_WARNING);
        result = tx(lang, T_ST_NO_STEAM);
    } else if (!ask(lang, tx(lang, millennium_installed(steam) ? T_PROMPT_HAS : T_PROMPT_NEW))) {
        ini_set_flag("asked_millennium");
        result = "";
    } else {
        result = run_setup(lang, steam);
        ask_popup(lang, steam);
    }
    if (status && status_cap > 0) std::snprintf(status, (std::size_t)status_cap, "%s", result);
    (void)kPluginPage;
}
