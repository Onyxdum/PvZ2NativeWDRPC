#include <pvz2native/first_boot_wizard.h>
#include <pvz2native/config.h>
#include <pvz2native/host_paths.h>
#include <pvz2native/version_select.h>
#include "minizip/unzip.h"

#include <SDL.h>

#include <string>
#include <vector>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <cstdio>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#endif

namespace fs = std::filesystem;

namespace {

/* Wizard language: the game's language from config.ini, else the system's. 0 en, 1 es, 2 fr, 3 de, 4 pt, 5 it. */
static int wizard_lang() {
    static const char *const kCodes[] = {"en", "es", "fr", "de", "pt", "it"};
    auto pick = [](const char *loc) {
        if (!loc) return -1;
        for (int i = 0; i < 6; ++i)
            if (strncmp(loc, kCodes[i], 2) == 0) return i;
        return -1;
    };
    const pvz2_config_t *cfg = pvz2_config();
    int l = cfg ? pick(cfg->user_locale) : -1;
    if (l >= 0) return l;
    if (SDL_Locale *locs = SDL_GetPreferredLocales()) {
        l = pick(locs[0].language);
        SDL_free(locs);
    }
    return l >= 0 ? l : 0;
}

enum WizText {
    W_TITLE, W_WELCOME, W_START, W_EXIT, W_PICK_APK, W_NO_SO, W_OBB_INFO, W_PICK_OBB, W_OBB_COPY_FAIL,
    W_INSTALL_FAIL, W_SUCCESS, W_ADD_TITLE, W_ALREADY, W_FILTER_APK, W_FILTER_OBB, W_ALL_FILES, W_COUNT
};

static const char *wt(int lang, WizText t) {
    static const char *const kText[6][W_COUNT] = {
        { /* en */
            "PvZ2Native - Setup Wizard",
            "Welcome to Plants vs. Zombies 2 Native for PC!\n\n"
            "To start playing, original Android game files are required (supporting versions 4.5.2 and 6.6.1).\n\n"
            "The setup wizard will automatically extract the required libraries (.so) and game data (.obb) from your official APK, XAPK, or ZIP archive.\n\n"
            "Would you like to start the setup wizard now to select your files?",
            "Start Wizard", "Exit",
            "Select PvZ 2 APK, XAPK or ZIP (v4.5.2 or v6.6.1)",
            "Could not find libPVZ2.so inside the selected archive.\n\n"
            "Please ensure you select a valid version 4.5.2 or 6.6.1 APK or XAPK (32-bit armeabi-v7a architecture).",
            "Game libraries extracted successfully.\n\n"
            "Now please select the matching PvZ 2 OBB data file (.obb) for your version (v4.5.2 or v6.6.1).\n\n"
            "The APK does not contain the OBB: on Android, Google Play downloads it separately. To get it from your phone:\n"
            "1. Install that same game version on the phone and open it once, until it finishes downloading its data.\n"
            "2. Connect the phone to the PC over USB and choose \"File transfer\".\n"
            "3. On the PC, open Android\\obb\\com.ea.game.pvz2_na (or pvz2_row).\n"
            "4. Copy main.<number>.com.ea.game.pvz2_na.obb (about 550 MB) to the PC and select it in the next window.\n\n"
            "The OBB must be from the same version as the APK.",
            "Select PvZ 2 OBB file (v4.5.2 or v6.6.1)",
            "Error copying the OBB file to the game directory.",
            "The game files could not be installed into the versions folder.",
            "Plants vs. Zombies 2 (version %s) configured successfully!\n\nLaunching the game...",
            "PvZ2Native - Add version",
            "That version is already installed, or the files are not valid.",
            "Android packages", "PvZ 2 OBB data", "All files",
        },
        { /* es */
            "PvZ2Native - Asistente de configuración",
            "¡Bienvenido a Plants vs. Zombies 2 Native para PC!\n\n"
            "Para comenzar a jugar, es necesario suministrar los archivos del juego original de Android (compatible con versiones 4.5.2 y 6.6.1).\n\n"
            "El asistente extraerá automáticamente las librerías necesarias (.so) y el archivo de datos (.obb) a partir del APK, XAPK o ZIP oficial del juego.\n\n"
            "¿Deseas iniciar el asistente para seleccionar tus archivos?",
            "Iniciar asistente", "Salir",
            "Selecciona el archivo APK, XAPK o ZIP de PvZ 2 (v4.5.2 o v6.6.1)",
            "No se pudo encontrar libPVZ2.so dentro del archivo seleccionado.\n\n"
            "Asegúrate de seleccionar un paquete APK o XAPK válido de la versión 4.5.2 o 6.6.1 (arquitectura armeabi-v7a de 32 bits).",
            "Librerías del juego preparadas con éxito.\n\n"
            "Ahora selecciona el archivo de datos OBB (.obb) correspondiente a tu versión (v4.5.2 o v6.6.1).\n\n"
            "El APK no trae el OBB: en Android lo descarga Google Play aparte. Para sacarlo de tu móvil:\n"
            "1. Instala esa misma versión del juego en el móvil y ábrela una vez, hasta que termine de descargar sus datos.\n"
            "2. Conecta el móvil al PC por USB y elige \"Transferencia de archivos\".\n"
            "3. En el PC entra en Android\\obb\\com.ea.game.pvz2_na (o pvz2_row).\n"
            "4. Copia el archivo main.<número>.com.ea.game.pvz2_na.obb (unos 550 MB) al PC y selecciónalo en la ventana siguiente.\n\n"
            "El OBB tiene que ser de la misma versión que el APK.",
            "Selecciona el archivo OBB de PvZ 2 (v4.5.2 o v6.6.1)",
            "Error al copiar el archivo OBB al directorio del juego.",
            "No se pudieron instalar los archivos del juego en la carpeta versions.",
            "¡Plants vs. Zombies 2 (versión %s) configurado con éxito!\n\nIniciando el juego...",
            "PvZ2Native - Añadir versión",
            "Esa versión ya está instalada o los archivos no son válidos.",
            "Paquetes de Android", "Datos OBB de PvZ 2", "Todos los archivos",
        },
        { /* fr */
            "PvZ2Native - Assistant de configuration",
            "Bienvenue dans Plants vs. Zombies 2 Native pour PC !\n\n"
            "Pour commencer à jouer, il faut fournir les fichiers du jeu Android d'origine (versions 4.5.2 et 6.6.1 prises en charge).\n\n"
            "L'assistant extraira automatiquement les bibliothèques nécessaires (.so) et le fichier de données (.obb) depuis l'APK, le XAPK ou le ZIP officiel du jeu.\n\n"
            "Veux-tu lancer l'assistant pour choisir tes fichiers ?",
            "Lancer l'assistant", "Quitter",
            "Choisis le fichier APK, XAPK ou ZIP de PvZ 2 (v4.5.2 ou v6.6.1)",
            "Impossible de trouver libPVZ2.so dans le fichier choisi.\n\n"
            "Vérifie que tu as choisi un APK ou XAPK valide de la version 4.5.2 ou 6.6.1 (architecture armeabi-v7a 32 bits).",
            "Bibliothèques du jeu prêtes.\n\n"
            "Choisis maintenant le fichier de données OBB (.obb) de ta version (v4.5.2 ou v6.6.1).\n\n"
            "L'APK ne contient pas l'OBB : sur Android, Google Play le télécharge à part. Pour le récupérer depuis ton téléphone :\n"
            "1. Installe cette même version du jeu sur le téléphone et ouvre-la une fois, jusqu'à la fin du téléchargement de ses données.\n"
            "2. Branche le téléphone au PC en USB et choisis « Transfert de fichiers ».\n"
            "3. Sur le PC, ouvre Android\\obb\\com.ea.game.pvz2_na (ou pvz2_row).\n"
            "4. Copie main.<numéro>.com.ea.game.pvz2_na.obb (environ 550 Mo) sur le PC et choisis-le dans la fenêtre suivante.\n\n"
            "L'OBB doit être de la même version que l'APK.",
            "Choisis le fichier OBB de PvZ 2 (v4.5.2 ou v6.6.1)",
            "Erreur lors de la copie du fichier OBB dans le dossier du jeu.",
            "Impossible d'installer les fichiers du jeu dans le dossier versions.",
            "Plants vs. Zombies 2 (version %s) configuré avec succès !\n\nLancement du jeu...",
            "PvZ2Native - Ajouter une version",
            "Cette version est déjà installée, ou les fichiers ne sont pas valides.",
            "Paquets Android", "Données OBB de PvZ 2", "Tous les fichiers",
        },
        { /* de */
            "PvZ2Native - Einrichtungsassistent",
            "Willkommen bei Plants vs. Zombies 2 Native für PC!\n\n"
            "Zum Spielen werden die Dateien des originalen Android-Spiels benötigt (unterstützt werden die Versionen 4.5.2 und 6.6.1).\n\n"
            "Der Assistent entpackt die benötigten Bibliotheken (.so) und die Spieldaten (.obb) automatisch aus der offiziellen APK-, XAPK- oder ZIP-Datei.\n\n"
            "Möchtest du den Assistenten jetzt starten, um deine Dateien auszuwählen?",
            "Assistent starten", "Beenden",
            "PvZ 2 APK-, XAPK- oder ZIP-Datei auswählen (v4.5.2 oder v6.6.1)",
            "libPVZ2.so wurde in der ausgewählten Datei nicht gefunden.\n\n"
            "Wähle eine gültige APK oder XAPK der Version 4.5.2 oder 6.6.1 (32-Bit-Architektur armeabi-v7a).",
            "Spielbibliotheken erfolgreich vorbereitet.\n\n"
            "Wähle jetzt die passende OBB-Datendatei (.obb) für deine Version (v4.5.2 oder v6.6.1).\n\n"
            "Die APK enthält die OBB nicht: Unter Android lädt Google Play sie separat herunter. So holst du sie von deinem Handy:\n"
            "1. Installiere genau diese Spielversion auf dem Handy und öffne sie einmal, bis ihre Daten fertig heruntergeladen sind.\n"
            "2. Verbinde das Handy per USB mit dem PC und wähle \"Dateiübertragung\".\n"
            "3. Öffne am PC Android\\obb\\com.ea.game.pvz2_na (oder pvz2_row).\n"
            "4. Kopiere main.<Nummer>.com.ea.game.pvz2_na.obb (etwa 550 MB) auf den PC und wähle sie im nächsten Fenster aus.\n\n"
            "Die OBB muss von derselben Version sein wie die APK.",
            "PvZ 2 OBB-Datei auswählen (v4.5.2 oder v6.6.1)",
            "Fehler beim Kopieren der OBB-Datei in den Spielordner.",
            "Die Spieldateien konnten nicht im Ordner versions installiert werden.",
            "Plants vs. Zombies 2 (Version %s) erfolgreich eingerichtet!\n\nSpiel wird gestartet...",
            "PvZ2Native - Version hinzufügen",
            "Diese Version ist bereits installiert, oder die Dateien sind ungültig.",
            "Android-Pakete", "PvZ 2 OBB-Daten", "Alle Dateien",
        },
        { /* pt */
            "PvZ2Native - Assistente de configuração",
            "Bem-vindo ao Plants vs. Zombies 2 Native para PC!\n\n"
            "Para começar a jogar, é preciso fornecer os arquivos do jogo original de Android (compatível com as versões 4.5.2 e 6.6.1).\n\n"
            "O assistente vai extrair automaticamente as bibliotecas necessárias (.so) e o arquivo de dados (.obb) do APK, XAPK ou ZIP oficial do jogo.\n\n"
            "Deseja iniciar o assistente para selecionar seus arquivos?",
            "Iniciar assistente", "Sair",
            "Selecione o arquivo APK, XAPK ou ZIP do PvZ 2 (v4.5.2 ou v6.6.1)",
            "Não foi possível encontrar libPVZ2.so no arquivo selecionado.\n\n"
            "Certifique-se de selecionar um APK ou XAPK válido da versão 4.5.2 ou 6.6.1 (arquitetura armeabi-v7a de 32 bits).",
            "Bibliotecas do jogo preparadas com sucesso.\n\n"
            "Agora selecione o arquivo de dados OBB (.obb) da sua versão (v4.5.2 ou v6.6.1).\n\n"
            "O APK não traz o OBB: no Android, o Google Play o baixa à parte. Para tirá-lo do seu celular:\n"
            "1. Instale essa mesma versão do jogo no celular e abra-a uma vez, até terminar de baixar os dados.\n"
            "2. Conecte o celular ao PC por USB e escolha \"Transferência de arquivos\".\n"
            "3. No PC, abra Android\\obb\\com.ea.game.pvz2_na (ou pvz2_row).\n"
            "4. Copie main.<número>.com.ea.game.pvz2_na.obb (cerca de 550 MB) para o PC e selecione-o na próxima janela.\n\n"
            "O OBB precisa ser da mesma versão do APK.",
            "Selecione o arquivo OBB do PvZ 2 (v4.5.2 ou v6.6.1)",
            "Erro ao copiar o arquivo OBB para a pasta do jogo.",
            "Não foi possível instalar os arquivos do jogo na pasta versions.",
            "Plants vs. Zombies 2 (versão %s) configurado com sucesso!\n\nIniciando o jogo...",
            "PvZ2Native - Adicionar versão",
            "Essa versão já está instalada, ou os arquivos não são válidos.",
            "Pacotes Android", "Dados OBB do PvZ 2", "Todos os arquivos",
        },
        { /* it */
            "PvZ2Native - Configurazione guidata",
            "Benvenuto in Plants vs. Zombies 2 Native per PC!\n\n"
            "Per iniziare a giocare servono i file del gioco Android originale (sono supportate le versioni 4.5.2 e 6.6.1).\n\n"
            "La procedura estrarrà automaticamente le librerie necessarie (.so) e il file di dati (.obb) dall'APK, XAPK o ZIP ufficiale del gioco.\n\n"
            "Vuoi avviare la procedura per scegliere i tuoi file?",
            "Avvia procedura", "Esci",
            "Scegli il file APK, XAPK o ZIP di PvZ 2 (v4.5.2 o v6.6.1)",
            "Impossibile trovare libPVZ2.so nel file scelto.\n\n"
            "Assicurati di scegliere un APK o XAPK valido della versione 4.5.2 o 6.6.1 (architettura armeabi-v7a a 32 bit).",
            "Librerie del gioco pronte.\n\n"
            "Ora scegli il file di dati OBB (.obb) della tua versione (v4.5.2 o v6.6.1).\n\n"
            "L'APK non contiene l'OBB: su Android lo scarica Google Play a parte. Per prenderlo dal tuo telefono:\n"
            "1. Installa la stessa versione del gioco sul telefono e aprila una volta, finché non ha scaricato i suoi dati.\n"
            "2. Collega il telefono al PC via USB e scegli \"Trasferimento file\".\n"
            "3. Sul PC apri Android\\obb\\com.ea.game.pvz2_na (o pvz2_row).\n"
            "4. Copia main.<numero>.com.ea.game.pvz2_na.obb (circa 550 MB) sul PC e sceglilo nella finestra successiva.\n\n"
            "L'OBB deve essere della stessa versione dell'APK.",
            "Scegli il file OBB di PvZ 2 (v4.5.2 o v6.6.1)",
            "Errore durante la copia del file OBB nella cartella del gioco.",
            "Impossibile installare i file del gioco nella cartella versions.",
            "Plants vs. Zombies 2 (versione %s) configurato correttamente!\n\nAvvio del gioco...",
            "PvZ2Native - Aggiungi versione",
            "Questa versione è già installata, oppure i file non sono validi.",
            "Pacchetti Android", "Dati OBB di PvZ 2", "Tutti i file",
        },
    };
    if (lang < 0 || lang > 5) lang = 0;
    return kText[lang][t];
}

static bool file_exists_and_not_empty(const std::string &path) {
    if (path.empty()) return false;
    SDL_RWops *f = SDL_RWFromFile(path.c_str(), "rb");
    if (!f) return false;
    Sint64 size = SDL_RWsize(f);
    SDL_RWclose(f);
    return size > 0;
}

static std::string to_lower_str(std::string s) {
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

#ifdef _WIN32
static std::wstring utf8_to_wide(const std::string &str) {
    if (str.empty()) return L"";
    int size = MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), NULL, 0);
    std::wstring w(size, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), &w[0], size);
    return w;
}

static std::string wide_to_utf8(const std::wstring &wstr) {
    if (wstr.empty()) return "";
    int size = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), NULL, 0, NULL, NULL);
    std::string s(size, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), &s[0], size, NULL, NULL);
    return s;
}

static std::string open_file_dialog_win(const wchar_t *title, const wchar_t *filter, const wchar_t *def_ext) {
    std::string result = "";
    wchar_t original_cwd[MAX_PATH * 2] = {0};
    GetCurrentDirectoryW(MAX_PATH * 2, original_cwd);

    std::thread t([&]() {
        HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

        wchar_t buf[MAX_PATH * 2] = {0};
        OPENFILENAMEW ofn;
        ZeroMemory(&ofn, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = NULL;
        ofn.lpstrFilter = filter;
        ofn.lpstrFile = buf;
        ofn.nMaxFile = sizeof(buf) / sizeof(buf[0]);
        ofn.lpstrTitle = title;
        ofn.lpstrDefExt = def_ext;
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;

        if (GetOpenFileNameW(&ofn)) {
            result = wide_to_utf8(buf);
        }

        if (SUCCEEDED(hr)) {
            CoUninitialize();
        }
    });
    t.join();

    if (original_cwd[0] != L'\0') {
        SetCurrentDirectoryW(original_cwd);
    }
    return result;
}

static bool copy_file_platform(const std::string &src, const std::string &dst) {
    std::wstring wsrc = utf8_to_wide(src);
    std::wstring wdst = utf8_to_wide(dst);
    return CopyFileW(wsrc.c_str(), wdst.c_str(), FALSE) != FALSE;
}
#else
static std::string open_file_dialog_linux(const char *title, const char *filter) {
    char cmd[1024];
    std::snprintf(cmd, sizeof(cmd), "zenity --file-selection --title=\"%s\" --file-filter=\"%s\" 2>/dev/null", title, filter);
    FILE *f = popen(cmd, "r");
    if (!f) return "";
    char buf[1024] = {0};
    if (fgets(buf, sizeof(buf), f)) {
        size_t len = strlen(buf);
        while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
            buf[len - 1] = '\0';
            len--;
        }
        pclose(f);
        return std::string(buf);
    }
    pclose(f);
    return "";
}

static bool copy_file_platform(const std::string &src, const std::string &dst) {
    std::error_code ec;
    return fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
}
#endif

static bool extract_current_unz_file(unzFile uf, const std::string &dest_path) {
    if (unzOpenCurrentFile(uf) != UNZ_OK) return false;
    FILE *fout = fopen(dest_path.c_str(), "wb");
    if (!fout) {
        unzCloseCurrentFile(uf);
        return false;
    }
    char buf[65536];
    int r = 0;
    bool ok = true;
    while ((r = unzReadCurrentFile(uf, buf, sizeof(buf))) > 0) {
        if (fwrite(buf, 1, r, fout) != (size_t)r) {
            ok = false;
            break;
        }
    }
    fclose(fout);
    unzCloseCurrentFile(uf);
    return ok;
}

/* Shared libraries that newer builds list in DT_NEEDED and that ship inside
 * the APK next to libPVZ2.so: 6.6.1 needs libNimble.so, 9.6.1 additionally
 * libc++_shared.so. The ELF loader maps them only when they sit beside
 * libPVZ2.so, so they are extracted to the same folder. Only the 32-bit ARM
 * copies are taken -- an arm64 library would be unusable by the emulator.
 * Returns the destination file name, or nullptr if the entry is not one. */
static const char *companion_lib_name(const std::string &lower_entry) {
    if (lower_entry.find("arm64") != std::string::npos) return nullptr;
    if (lower_entry.find("x86") != std::string::npos) return nullptr;
    static const char *const kCompanions[] = {"libNimble.so", "libc++_shared.so"};
    for (const char *name : kCompanions) {
        const std::string lower_name = to_lower_str(name);
        const std::size_t n = lower_name.size();
        if (lower_entry.size() >= n &&
            lower_entry.compare(lower_entry.size() - n, n, lower_name) == 0 &&
            (lower_entry.size() == n || lower_entry[lower_entry.size() - n - 1] == '/')) {
            return name;
        }
    }
    return nullptr;
}

static bool scan_and_extract_archive(const std::string &archive_path, const std::string &dest_dir,
                                     bool &out_so, bool &out_obb, std::string &out_pkg) {
    unzFile uf = unzOpen64(archive_path.c_str());
    if (!uf) return false;

    if (unzGoToFirstFile(uf) != UNZ_OK) {
        unzClose(uf);
        return false;
    }

    std::string inner_apk_name = "";

    do {
        unz_file_info64 fi;
        char name_buf[512] = {0};
        if (unzGetCurrentFileInfo64(uf, &fi, name_buf, sizeof(name_buf) - 1, NULL, 0, NULL, 0) == UNZ_OK) {
            std::string entry_name = name_buf;
            std::string lower_entry = to_lower_str(entry_name);

            /* Check for libPVZ2.so */
            if (lower_entry.find("libpvz2.so") != std::string::npos) {
                const std::string dest_so = dest_dir + "libPVZ2.so";
                if (extract_current_unz_file(uf, dest_so)) {
                    out_so = true;
                }
            }
            /* Companion libraries (libNimble.so, libc++_shared.so) */
            else if (const char *companion = companion_lib_name(lower_entry)) {
                extract_current_unz_file(uf, dest_dir + companion);
            }
            /* Check for .obb file */
            else if (lower_entry.size() > 4 && lower_entry.compare(lower_entry.size() - 4, 4, ".obb") == 0) {
                const std::string dest_obb = dest_dir + "data.obb";
                if (extract_current_unz_file(uf, dest_obb)) {
                    out_obb = true;
                    if (lower_entry.find("row") != std::string::npos) out_pkg = "com.ea.game.pvz2_row";
                    else if (lower_entry.find("na") != std::string::npos) out_pkg = "com.ea.game.pvz2_na";
                }
            }
            /* Check for inner APK (e.g. in XAPK packages) */
            else if (lower_entry.size() > 4 && lower_entry.compare(lower_entry.size() - 4, 4, ".apk") == 0) {
                inner_apk_name = entry_name;
                if (lower_entry.find("row") != std::string::npos && out_pkg.empty()) out_pkg = "com.ea.game.pvz2_row";
                else if (lower_entry.find("na") != std::string::npos && out_pkg.empty()) out_pkg = "com.ea.game.pvz2_na";
            }
        }
    } while (unzGoToNextFile(uf) == UNZ_OK);

    /* If libPVZ2.so wasn't in the root, but an inner APK was found, extract from inner APK */
    if (!out_so && !inner_apk_name.empty()) {
        if (unzLocateFile(uf, inner_apk_name.c_str(), 1) == UNZ_OK) {
            const std::string temp_apk = dest_dir + "__temp_setup.apk";
            if (extract_current_unz_file(uf, temp_apk)) {
                unzFile inner_uf = unzOpen64(temp_apk.c_str());
                if (inner_uf) {
                    if (unzGoToFirstFile(inner_uf) == UNZ_OK) {
                        do {
                            unz_file_info64 fi;
                            char name_buf[512] = {0};
                            if (unzGetCurrentFileInfo64(inner_uf, &fi, name_buf, sizeof(name_buf) - 1, NULL, 0, NULL, 0) == UNZ_OK) {
                                std::string lower_entry = to_lower_str(name_buf);
                                if (lower_entry.find("libpvz2.so") != std::string::npos) {
                                    const std::string dest_so = dest_dir + "libPVZ2.so";
                                    if (extract_current_unz_file(inner_uf, dest_so)) {
                                        out_so = true;
                                    }
                                } else if (const char *companion = companion_lib_name(lower_entry)) {
                                    extract_current_unz_file(inner_uf, dest_dir + companion);
                                }
                            }
                        } while (unzGoToNextFile(inner_uf) == UNZ_OK);
                    }
                    unzClose(inner_uf);
                }
                std::remove(temp_apk.c_str());
            }
        }
    }

    unzClose(uf);
    return out_so || out_obb;
}

static void show_message_box(const char *title, const char *msg, Uint32 flags = SDL_MESSAGEBOX_INFORMATION) {
    SDL_ShowSimpleMessageBox(flags, title, msg, NULL);
}

static std::string detect_lib_version(const std::string &so_path, const std::string &base_dir) {
    if (file_exists_and_not_empty(base_dir + "libNimble.so") ||
        file_exists_and_not_empty(base_dir + "lib/libNimble.so")) {
        return "6.6.1";
    }
    if (FILE *f = fopen(so_path.c_str(), "rb")) {
        char buf[65536];
        size_t n = fread(buf, 1, sizeof(buf), f);
        fclose(f);
        if (n > 0) {
            std::string header(buf, n);
            if (header.find("libNimble.so") != std::string::npos) {
                return "6.6.1";
            }
        }
    }
    return "4.5.2";
}

/* Steps A and B of the wizard: ask for the APK/XAPK/ZIP (unless found_so is already set) and the OBB
 * (unless found_obb is), extracting/copying them into dest_dir as libPVZ2.so / data.obb. */
#ifdef _WIN32
/* "<name> (<pattern>)\0<pattern>\0<all files> (*.*)\0*.*\0\0" for the open-file dialog. */
static std::wstring file_filter(int lang, WizText name, const wchar_t *pattern) {
    std::wstring f = utf8_to_wide(wt(lang, name)) + L" (" + pattern + L")";
    f.push_back(L'\0');
    f += pattern;
    f.push_back(L'\0');
    f += utf8_to_wide(wt(lang, W_ALL_FILES)) + L" (*.*)";
    f.push_back(L'\0');
    f += L"*.*";
    f.push_back(L'\0');
    f.push_back(L'\0');
    return f;
}
#endif

static bool pick_and_extract(const std::string &dest_dir, int lang, const char *title, std::string &found_so,
                             std::string &found_obb, std::string &detected_pkg) {
    bool has_so = !found_so.empty();
    bool has_obb = !found_obb.empty();
    std::string last_selected_dir = "";

    /* Step A: Ask for APK / XAPK if libPVZ2.so is missing */
    if (!has_so) {
#ifdef _WIN32
        const std::wstring filter_win = file_filter(lang, W_FILTER_APK, L"*.apk;*.xapk;*.zip");
        const std::wstring title_win = utf8_to_wide(wt(lang, W_PICK_APK));
        std::string chosen_apk = open_file_dialog_win(title_win.c_str(), filter_win.c_str(), L"apk");
#else
        std::string chosen_apk = open_file_dialog_linux(wt(lang, W_PICK_APK), "*.apk *.xapk *.zip");
#endif
        if (chosen_apk.empty()) {
            return false; /* User cancelled file picker */
        }

        std::error_code ec;
        last_selected_dir = fs::path(chosen_apk).parent_path().string();

        bool extracted_so = false;
        bool extracted_obb = false;
        std::string pkg_name = "";

        if (scan_and_extract_archive(chosen_apk, dest_dir, extracted_so, extracted_obb, pkg_name)) {
            if (extracted_so) {
                has_so = true;
                found_so = dest_dir + "libPVZ2.so";
            }
            if (extracted_obb) {
                has_obb = true;
                found_obb = dest_dir + "data.obb";
                if (!pkg_name.empty()) detected_pkg = pkg_name;
            }
        }

        if (!has_so) {
            show_message_box(title, wt(lang, W_NO_SO), SDL_MESSAGEBOX_ERROR);
            return false;
        }
    }

    /* Step B: Check for OBB if still missing */
    if (!has_obb) {
        /* Check if an OBB exists in the same folder as the APK */
        if (!last_selected_dir.empty()) {
            std::error_code ec;
            for (const auto &entry : fs::directory_iterator(last_selected_dir, ec)) {
                if (!entry.is_regular_file(ec)) continue;
                std::string fname = entry.path().filename().string();
                std::string lower = to_lower_str(fname);
                if (lower.size() > 4 && lower.compare(lower.size() - 4, 4, ".obb") == 0) {
                    const std::string dest = dest_dir + "data.obb";
                    if (copy_file_platform(entry.path().string(), dest)) {
                        has_obb = true;
                        found_obb = dest;
                        if (lower.find("row") != std::string::npos) detected_pkg = "com.ea.game.pvz2_row";
                        else if (lower.find("na") != std::string::npos) detected_pkg = "com.ea.game.pvz2_na";
                        break;
                    }
                }
            }
        }

        /* If still not found, prompt the user for the OBB */
        if (!has_obb) {
            show_message_box(title, wt(lang, W_OBB_INFO));

#ifdef _WIN32
            const std::wstring filter_obb = file_filter(lang, W_FILTER_OBB, L"*.obb");
            const std::wstring title_obb = utf8_to_wide(wt(lang, W_PICK_OBB));
            std::string chosen_obb = open_file_dialog_win(title_obb.c_str(), filter_obb.c_str(), L"obb");
#else
            std::string chosen_obb = open_file_dialog_linux(wt(lang, W_PICK_OBB), "*.obb");
#endif
            if (chosen_obb.empty()) {
                return false;
            }

            std::string lower_obb = to_lower_str(chosen_obb);
            if (lower_obb.find("row") != std::string::npos) detected_pkg = "com.ea.game.pvz2_row";
            else if (lower_obb.find("na") != std::string::npos) detected_pkg = "com.ea.game.pvz2_na";

            const std::string dest_obb = dest_dir + "data.obb";
            if (copy_file_platform(chosen_obb, dest_obb)) {
                has_obb = true;
                found_obb = dest_obb;
            } else {
                show_message_box(title, wt(lang, W_OBB_COPY_FAIL), SDL_MESSAGEBOX_ERROR);
                return false;
            }
        }
    }

    return has_so && has_obb;
}

} // namespace

extern "C" int pvz2_ensure_required_files(const pvz2_config_t *cfg) {
    if (!cfg) return 0;

    /* 1. If configured files exist and are not empty, boot immediately */
    if (file_exists_and_not_empty(cfg->so_path) && file_exists_and_not_empty(cfg->obb_path)) {
        return 1;
    }

    char *base = pvz2_host_data_path();
    const std::string base_dir = base ? base : "";
    if (base) SDL_free(base);

    /* 2. Check if files are already sitting in base_dir or base_dir/lib */
    std::string found_so = "";
    std::string found_obb = "";
    std::string detected_pkg = "";

    if (file_exists_and_not_empty(base_dir + "libPVZ2.so")) {
        found_so = base_dir + "libPVZ2.so";
    } else if (file_exists_and_not_empty(base_dir + "lib/libPVZ2.so")) {
        found_so = base_dir + "lib/libPVZ2.so";
    }

    if (file_exists_and_not_empty(base_dir + "data.obb")) {
        found_obb = base_dir + "data.obb";
    } else if (file_exists_and_not_empty(base_dir + "lib/main.147.com.ea.game.pvz2_row.obb")) {
        found_obb = base_dir + "lib/main.147.com.ea.game.pvz2_row.obb";
        detected_pkg = "com.ea.game.pvz2_row";
    } else {
        /* Scan base_dir and base_dir/lib for any *.obb file */
        std::error_code ec;
        for (const auto &dir_path : {base_dir, base_dir + "lib"}) {
            if (!fs::exists(dir_path, ec)) continue;
            for (const auto &entry : fs::directory_iterator(dir_path, ec)) {
                if (!entry.is_regular_file(ec)) continue;
                std::string filename = entry.path().filename().string();
                std::string lower = to_lower_str(filename);
                if (lower.size() > 4 && lower.compare(lower.size() - 4, 4, ".obb") == 0) {
                    found_obb = entry.path().string();
                    if (lower.find("row") != std::string::npos) detected_pkg = "com.ea.game.pvz2_row";
                    else if (lower.find("na") != std::string::npos) detected_pkg = "com.ea.game.pvz2_na";
                    break;
                }
            }
            if (!found_obb.empty()) break;
        }
    }

    /* If both were found already in folder, auto-configure and proceed without any prompt */
    if (!found_so.empty() && !found_obb.empty()) {
        std::string detected_ver = detect_lib_version(found_so, base_dir);
        pvz2_config_set_paths_and_package(found_so.c_str(), found_obb.c_str(),
                                          detected_pkg.empty() ? nullptr : detected_pkg.c_str(),
                                          detected_ver.c_str());
        return 1;
    }

    /* 3. Missing files -> First-boot setup wizard */
    const int lang = wizard_lang();

    const char *title = wt(lang, W_TITLE);
    const char *welcome_msg = wt(lang, W_WELCOME);

    const SDL_MessageBoxButtonData buttons[] = {
        { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, wt(lang, W_START) },
        { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, wt(lang, W_EXIT) },
    };

    const SDL_MessageBoxData mb_data = {
        SDL_MESSAGEBOX_INFORMATION,
        NULL,
        title,
        welcome_msg,
        (int)(sizeof(buttons) / sizeof(buttons[0])),
        buttons,
        NULL
    };

    int button_id = 0;
    if (SDL_ShowMessageBox(&mb_data, &button_id) < 0 || button_id != 1) {
        return 0; /* User cancelled or closed dialog */
    }

    std::string dest_dir = base_dir;
    const bool new_layout = found_so.empty() && found_obb.empty();
    if (new_layout) dest_dir = pvz2_version_staging_dir(); /* a fresh install goes to versions/<ver>/ */
    if (!pick_and_extract(dest_dir, lang, title, found_so, found_obb, detected_pkg)) return 0;

    if (new_layout) {
        char ver[16] = "";
        if (!pvz2_version_commit_staging(ver, (int)sizeof(ver)) || !pvz2_version_activate(ver, 1)) {
            show_message_box(title, wt(lang, W_INSTALL_FAIL), SDL_MESSAGEBOX_ERROR);
            return 0;
        }
        pvz2_version_set_key(ver, "game.package_name",
                             detected_pkg.empty() ? "com.ea.game.pvz2_row" : detected_pkg.c_str());
        pvz2_version_set_key(ver, "game.product_version_string", ver);
        char success_msg[512];
        std::snprintf(success_msg, sizeof(success_msg), wt(lang, W_SUCCESS), ver);
        show_message_box(title, success_msg);
        return 1;
    }

    /* Final verification */
    if (file_exists_and_not_empty(found_so) && file_exists_and_not_empty(found_obb)) {
        std::string detected_ver = detect_lib_version(found_so, base_dir);
        pvz2_config_set_paths_and_package("libPVZ2.so", "data.obb",
                                          detected_pkg.empty() ? "com.ea.game.pvz2_row" : detected_pkg.c_str(),
                                          detected_ver.c_str());

        char success_msg[512];
        std::snprintf(success_msg, sizeof(success_msg), wt(lang, W_SUCCESS), detected_ver.c_str());
        show_message_box(title, success_msg);
        return 1;
    }

    return 0;
}

extern "C" int pvz2_wizard_add_version(char *out_ver, int out_cap) {
    const int lang = wizard_lang();
    const char *title = wt(lang, W_ADD_TITLE);
    std::string so, obb, pkg;
    const std::string dest = pvz2_version_staging_dir();
    if (!pick_and_extract(dest, lang, title, so, obb, pkg)) return 0;
    char ver[16] = "";
    if (!pvz2_version_commit_staging(ver, (int)sizeof(ver))) {
        show_message_box(title, wt(lang, W_ALREADY), SDL_MESSAGEBOX_WARNING);
        return 0;
    }
    pvz2_version_set_key(ver, "game.package_name", pkg.empty() ? "com.ea.game.pvz2_row" : pkg.c_str());
    pvz2_version_set_key(ver, "game.product_version_string", ver);
    if (out_ver && out_cap > 0) std::snprintf(out_ver, (std::size_t)out_cap, "%s", ver);
    return 1;
}
