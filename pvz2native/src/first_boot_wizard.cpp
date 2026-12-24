#include <pvz2native/first_boot_wizard.h>
#include <pvz2native/config.h>
#include <pvz2native/game/symbols.h>
#include <pvz2native/host_paths.h>
#include <pvz2native/log.h>
#include <pvz2native/millennium_setup.h>
#include <pvz2native/steam_shortcut.h>
#include <pvz2native/version_select.h>
#include "minizip/unzip.h"

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#else
#include <sys/wait.h>
#endif

namespace fs = std::filesystem;

namespace {

/* =========================================================================
 * Texts (the game's language from config.ini, else the system's)
 * ========================================================================= */

int wizard_lang() {
    static const char *const kCodes[] = {"en", "es", "fr", "de", "pt", "it"};
    auto pick = [](const char *loc) {
        if (!loc) return -1;
        for (int i = 0; i < 6; ++i)
            if (std::strncmp(loc, kCodes[i], 2) == 0) return i;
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

/* The panel's font has Latin-1 only: no bullets, curly quotes or ellipsis characters in these texts. */
enum Text {
    T_TITLE_FIRST, T_TITLE_ADD, T_STEP_GAME, T_STEP_DATA, T_STEP_DONE,
    T_WELCOME, T_GAME, T_DATA, T_NUMBER, T_DONE_FIRST, T_DONE_ADD,
    T_READING, T_COPYING, T_ADB_LOOKING, T_ADB_COPYING,
    T_OK_GAME, T_OK_OBB_NEXT_TO_APK,
    T_ERR_NO_SO, T_ERR_UNSUPPORTED, T_ERR_READ, T_ERR_ALREADY,
    T_ERR_OBB_NOT, T_ERR_OBB_SMALL, T_ERR_OBB_OTHER, T_WARN_OBB_UNKNOWN, T_ERR_COPY, T_ERR_INSTALL,
    T_ERR_ADB_NONE, T_ERR_ADB_NODEV, T_ERR_ADB_NOFILE,
    T_BTN_START, T_BTN_EXIT, T_BTN_CANCEL, T_BTN_BACK, T_BTN_PICK_APK, T_BTN_PICK_OBB, T_BTN_ADB,
    T_BTN_ANYWAY, T_BTN_OTHER_OBB, T_BTN_PLAY, T_BTN_OK,
    T_DLG_APK, T_DLG_OBB, T_FILTER_APK, T_FILTER_OBB, T_FILTER_ALL,
    T_STEP_STEAM, T_BTN_ADD_STEAM, T_BTN_NO_THANKS, T_INSTALLING_PLUGIN, T_ACH_TITLE,
    T_ERR_NO_DIALOG,
    T_COUNT
};

const char *tx(Text t) {
    static const char *const kText[6][T_COUNT] = {
        { /* en */
            "Set up Plants vs. Zombies 2", "Add another version", "Game", "Data", "Ready",
            "To play you need two files from your copy of Plants vs. Zombies 2 for Android, version 4.5.2 "
            "or 6.6.1:\n"
            "- The game: its APK, or an XAPK or ZIP that contains it.\n"
            "- Its data: the OBB file, about 600 MB.\n"
            "This port includes no game files: both come from your own copy.",
            "Choose the APK of Plants vs. Zombies 2, version 4.5.2 or 6.6.1. An XAPK or a ZIP that contains it "
            "works too; if it also holds the OBB, that is used as well.\n"
            "The wizard checks that it is a version this port can run.",
            "The game's data file (OBB) for version %s is missing: %s, about %s.\n"
            "How to get it legally:\n"
            "1. Install that same APK on your phone or on an Android emulator signed in with your Google "
            "account, and open it: on its first start it downloads its data.\n"
            "2. Connect the phone to the PC over USB and choose \"File transfer\" on the phone.\n"
            "3. On the PC, open Android > obb > %s, copy the file and choose it with \"Choose OBB...\".\n"
            "With USB debugging turned on, \"Copy from phone\" does it for you.",
            "number",
            "Plants vs. Zombies 2 %s is ready to play.",
            "Version %s is installed. You can now pick it in the list of versions.",
            "Reading the file...", "Copying the game data...", "Looking for your phone...",
            "Copying the OBB from your phone...",
            "Game recognised: Plants vs. Zombies 2 %s.", "The OBB next to the APK was used: %s",
            "That file does not contain the game (libPVZ2.so). Choose the APK of Plants vs. Zombies 2.",
            "That APK is a version this port cannot run. It needs 4.5.2 or 6.6.1.",
            "The file could not be read: it may be damaged or incomplete.",
            "Version %s is already installed.",
            "That file is not an OBB of Plants vs. Zombies 2.",
            "That OBB is incomplete: it is %s, and this version's is about %s.",
            "That OBB belongs to version %s, and the game you chose is %s. Both have to be from the same "
            "version.",
            "I do not recognise that OBB: it may be from another version or modified. If you know it is the "
            "right one, press \"Use it anyway\".",
            "The OBB could not be copied. Check that there is free space on the disk.",
            "The files could not be saved in the versions folder.",
            "ADB, the Android tool needed to copy from the phone, was not found. Copy the OBB with your file "
            "explorer and press \"Choose OBB...\".",
            "No phone or emulator with USB debugging turned on is connected.",
            "The OBB is not on the phone (Android/obb/com.ea.game.pvz2_...). Open the game on the phone so "
            "it downloads it.",
            "Start", "Exit", "Cancel", "Back", "Choose file...", "Choose OBB...", "Copy from phone",
            "Use it anyway", "Choose another", "Play", "OK",
            "Choose the APK, XAPK or ZIP of Plants vs. Zombies 2", "Choose the OBB of Plants vs. Zombies 2",
            "Android packages", "Game data (OBB)", "All files",
            "Steam", "Add to Steam", "No, thanks", "Installing the plugin...", "Achievements in Steam",
            "No program to choose files was found. Install \"zenity\" (or \"kdialog\") with your system's package manager and try again.",
        },
        { /* es */
            "Preparar Plants vs. Zombies 2", "Añadir otra versión", "Juego", "Datos", "Listo",
            "Para jugar hacen falta dos archivos de tu copia de Plants vs. Zombies 2 para Android, de la "
            "versión 4.5.2 o de la 6.6.1:\n"
            "- El juego: su APK, o un XAPK o ZIP que lo contenga.\n"
            "- Sus datos: el archivo OBB, de unos 600 MB.\n"
            "El port no trae ningún archivo del juego: los dos salen de tu copia.",
            "Elige el APK de Plants vs. Zombies 2, versión 4.5.2 o 6.6.1. También vale un XAPK o un ZIP que "
            "lo contenga; si trae el OBB dentro, se usa también.\n"
            "El asistente comprueba que sea una versión que el port puede ejecutar.",
            "Falta el archivo de datos (OBB) de la versión %s: %s, de unos %s.\n"
            "Cómo conseguirlo de forma legal:\n"
            "1. Instala ese mismo APK en tu móvil o en un emulador de Android con tu cuenta de Google y "
            "ábrelo: al empezar descarga sus datos.\n"
            "2. Conecta el móvil al PC por USB y elige «Transferencia de archivos» en el móvil.\n"
            "3. En el PC entra en Android > obb > %s, copia el archivo y elígelo con «Elegir OBB...».\n"
            "Si tienes la depuración USB activada, «Copiar del móvil» lo hace por ti.",
            "número",
            "Plants vs. Zombies 2 %s está listo para jugar.",
            "La versión %s está instalada. Ya puedes elegirla en la lista de versiones.",
            "Leyendo el archivo...", "Copiando los datos del juego...", "Buscando tu móvil...",
            "Copiando el OBB del móvil...",
            "Juego reconocido: Plants vs. Zombies 2 %s.", "Se ha usado el OBB que estaba junto al APK: %s",
            "Ese archivo no contiene el juego (libPVZ2.so). Elige el APK de Plants vs. Zombies 2.",
            "Ese APK es de una versión que el port no puede ejecutar. Hace falta la 4.5.2 o la 6.6.1.",
            "No se pudo leer el archivo: puede estar dañado o incompleto.",
            "La versión %s ya está instalada.",
            "Ese archivo no es un OBB de Plants vs. Zombies 2.",
            "Ese OBB está incompleto: pesa %s, y el de esta versión pesa unos %s.",
            "Ese OBB es de la versión %s, y el juego elegido es la %s. Los dos tienen que ser de la misma "
            "versión.",
            "No reconozco ese OBB: puede ser de otra versión o estar modificado. Si sabes que es el bueno, "
            "pulsa «Usar igualmente».",
            "No se pudo copiar el OBB. Comprueba que hay espacio libre en el disco.",
            "No se pudieron guardar los archivos en la carpeta versions.",
            "No encuentro ADB, la herramienta de Android para copiar desde el móvil. Copia el OBB con el "
            "Explorador y pulsa «Elegir OBB...».",
            "No hay ningún móvil ni emulador conectado con la depuración USB activada.",
            "El OBB no está en el móvil (Android/obb/com.ea.game.pvz2_...). Abre el juego en el móvil para "
            "que lo descargue.",
            "Empezar", "Salir", "Cancelar", "Atrás", "Elegir archivo...", "Elegir OBB...", "Copiar del móvil",
            "Usar igualmente", "Elegir otro", "Jugar", "Aceptar",
            "Elige el APK, XAPK o ZIP de Plants vs. Zombies 2", "Elige el OBB de Plants vs. Zombies 2",
            "Paquetes de Android", "Datos del juego (OBB)", "Todos los archivos",
            "Steam", "Añadir a Steam", "No, gracias", "Instalando el plugin...", "Logros en Steam",
            "No se ha encontrado un programa para elegir archivos. Instala \"zenity\" (o \"kdialog\") con el gestor de paquetes de tu sistema y prueba otra vez.",
        },
        { /* fr */
            "Préparer Plants vs. Zombies 2", "Ajouter une autre version", "Jeu", "Données", "Prêt",
            "Pour jouer, il faut deux fichiers de ta copie de Plants vs. Zombies 2 pour Android, en version "
            "4.5.2 ou 6.6.1 :\n"
            "- Le jeu : son APK, ou un XAPK ou ZIP qui le contient.\n"
            "- Ses données : le fichier OBB, d'environ 600 Mo.\n"
            "Ce portage ne contient aucun fichier du jeu : les deux viennent de ta copie.",
            "Choisis l'APK de Plants vs. Zombies 2, version 4.5.2 ou 6.6.1. Un XAPK ou un ZIP qui le contient "
            "convient aussi ; s'il contient l'OBB, il est utilisé également.\n"
            "L'assistant vérifie que c'est une version que le portage sait lancer.",
            "Il manque le fichier de données (OBB) de la version %s : %s, d'environ %s.\n"
            "Comment l'obtenir légalement :\n"
            "1. Installe ce même APK sur ton téléphone ou sur un émulateur Android connecté à ton compte "
            "Google, et ouvre-le : au premier lancement, il télécharge ses données.\n"
            "2. Branche le téléphone au PC en USB et choisis « Transfert de fichiers » sur le téléphone.\n"
            "3. Sur le PC, ouvre Android > obb > %s, copie le fichier et choisis-le avec « Choisir l'OBB... ».\n"
            "Si le débogage USB est activé, « Copier du téléphone » le fait pour toi.",
            "numéro",
            "Plants vs. Zombies 2 %s est prêt.",
            "La version %s est installée. Tu peux la choisir dans la liste des versions.",
            "Lecture du fichier...", "Copie des données du jeu...", "Recherche de ton téléphone...",
            "Copie de l'OBB depuis le téléphone...",
            "Jeu reconnu : Plants vs. Zombies 2 %s.", "L'OBB placé à côté de l'APK a été utilisé : %s",
            "Ce fichier ne contient pas le jeu (libPVZ2.so). Choisis l'APK de Plants vs. Zombies 2.",
            "Cet APK est d'une version que le portage ne sait pas lancer. Il faut la 4.5.2 ou la 6.6.1.",
            "Impossible de lire le fichier : il est peut-être endommagé ou incomplet.",
            "La version %s est déjà installée.",
            "Ce fichier n'est pas un OBB de Plants vs. Zombies 2.",
            "Cet OBB est incomplet : il pèse %s, et celui de cette version pèse environ %s.",
            "Cet OBB est de la version %s, et le jeu choisi est la %s. Les deux doivent être de la même "
            "version.",
            "Je ne reconnais pas cet OBB : il est peut-être d'une autre version ou modifié. Si tu sais que "
            "c'est le bon, appuie sur « L'utiliser quand même ».",
            "Impossible de copier l'OBB. Vérifie qu'il reste de la place sur le disque.",
            "Impossible d'enregistrer les fichiers dans le dossier versions.",
            "ADB, l'outil Android nécessaire pour copier depuis le téléphone, est introuvable. Copie l'OBB "
            "avec l'explorateur de fichiers et appuie sur « Choisir l'OBB... ».",
            "Aucun téléphone ni émulateur avec le débogage USB activé n'est connecté.",
            "L'OBB n'est pas sur le téléphone (Android/obb/com.ea.game.pvz2_...). Ouvre le jeu sur le "
            "téléphone pour qu'il le télécharge.",
            "Commencer", "Quitter", "Annuler", "Retour", "Choisir un fichier...", "Choisir l'OBB...",
            "Copier du téléphone", "L'utiliser quand même", "En choisir un autre", "Jouer", "OK",
            "Choisis l'APK, le XAPK ou le ZIP de Plants vs. Zombies 2", "Choisis l'OBB de Plants vs. Zombies 2",
            "Paquets Android", "Données du jeu (OBB)", "Tous les fichiers",
            "Steam", "Ajouter à Steam", "Non merci", "Installation du plugin...", "Succès dans Steam",
            "Aucun programme pour choisir des fichiers n'a été trouvé. Installe \"zenity\" (ou \"kdialog\") avec le gestionnaire de paquets de ton système et réessaie.",
        },
        { /* de */
            "Plants vs. Zombies 2 einrichten", "Weitere Version hinzufügen", "Spiel", "Daten", "Fertig",
            "Zum Spielen brauchst du zwei Dateien aus deiner Kopie von Plants vs. Zombies 2 für Android, "
            "Version 4.5.2 oder 6.6.1:\n"
            "- Das Spiel: seine APK oder eine XAPK oder ZIP, die sie enthält.\n"
            "- Seine Daten: die OBB-Datei, etwa 600 MB.\n"
            "Dieser Port enthält keine Spieldateien: Beide stammen aus deiner Kopie.",
            "Wähle die APK von Plants vs. Zombies 2, Version 4.5.2 oder 6.6.1. Eine XAPK oder ZIP, die sie "
            "enthält, geht auch; enthält sie die OBB, wird diese ebenfalls verwendet.\n"
            "Der Assistent prüft, ob es eine Version ist, die der Port starten kann.",
            "Die Datendatei (OBB) der Version %s fehlt: %s, etwa %s.\n"
            "So bekommst du sie legal:\n"
            "1. Installiere genau diese APK auf deinem Handy oder in einem Android-Emulator mit deinem "
            "Google-Konto und öffne sie: Beim ersten Start lädt sie ihre Daten herunter.\n"
            "2. Verbinde das Handy per USB mit dem PC und wähle auf dem Handy \"Dateiübertragung\".\n"
            "3. Öffne am PC Android > obb > %s, kopiere die Datei und wähle sie mit \"OBB wählen...\".\n"
            "Mit aktiviertem USB-Debugging erledigt \"Vom Handy kopieren\" das für dich.",
            "Nummer",
            "Plants vs. Zombies 2 %s ist spielbereit.",
            "Version %s ist installiert. Du kannst sie jetzt in der Versionsliste wählen.",
            "Datei wird gelesen...", "Spieldaten werden kopiert...", "Handy wird gesucht...",
            "OBB wird vom Handy kopiert...",
            "Spiel erkannt: Plants vs. Zombies 2 %s.", "Die OBB neben der APK wurde verwendet: %s",
            "Diese Datei enthält das Spiel nicht (libPVZ2.so). Wähle die APK von Plants vs. Zombies 2.",
            "Diese APK ist eine Version, die der Port nicht starten kann. Nötig ist 4.5.2 oder 6.6.1.",
            "Die Datei konnte nicht gelesen werden: Sie ist vielleicht beschädigt oder unvollständig.",
            "Version %s ist bereits installiert.",
            "Diese Datei ist keine OBB von Plants vs. Zombies 2.",
            "Diese OBB ist unvollständig: Sie hat %s, die dieser Version hat etwa %s.",
            "Diese OBB gehört zu Version %s, und das gewählte Spiel ist %s. Beide müssen von derselben "
            "Version sein.",
            "Ich erkenne diese OBB nicht: Sie ist vielleicht von einer anderen Version oder verändert. Wenn "
            "du weißt, dass sie stimmt, drücke \"Trotzdem verwenden\".",
            "Die OBB konnte nicht kopiert werden. Prüfe, ob auf der Festplatte genug Platz frei ist.",
            "Die Dateien konnten nicht im Ordner versions gespeichert werden.",
            "ADB, das Android-Werkzeug zum Kopieren vom Handy, wurde nicht gefunden. Kopiere die OBB mit dem "
            "Datei-Explorer und drücke \"OBB wählen...\".",
            "Kein Handy oder Emulator mit aktiviertem USB-Debugging ist verbunden.",
            "Die OBB ist nicht auf dem Handy (Android/obb/com.ea.game.pvz2_...). Öffne das Spiel auf dem "
            "Handy, damit es sie herunterlädt.",
            "Starten", "Beenden", "Abbrechen", "Zurück", "Datei wählen...", "OBB wählen...",
            "Vom Handy kopieren", "Trotzdem verwenden", "Andere wählen", "Spielen", "OK",
            "APK, XAPK oder ZIP von Plants vs. Zombies 2 wählen", "OBB von Plants vs. Zombies 2 wählen",
            "Android-Pakete", "Spieldaten (OBB)", "Alle Dateien",
            "Steam", "Zu Steam hinzufügen", "Nein, danke", "Plugin wird installiert...", "Erfolge in Steam",
            "Es wurde kein Programm zur Dateiauswahl gefunden. Installiere \"zenity\" (oder \"kdialog\") über die Paketverwaltung deines Systems und versuche es erneut.",
        },
        { /* pt */
            "Preparar Plants vs. Zombies 2", "Adicionar outra versão", "Jogo", "Dados", "Pronto",
            "Para jogar são necessários dois arquivos da sua cópia de Plants vs. Zombies 2 para Android, da "
            "versão 4.5.2 ou 6.6.1:\n"
            "- O jogo: o APK dele, ou um XAPK ou ZIP que o contenha.\n"
            "- Os dados: o arquivo OBB, de cerca de 600 MB.\n"
            "Este port não traz nenhum arquivo do jogo: os dois vêm da sua cópia.",
            "Escolha o APK de Plants vs. Zombies 2, versão 4.5.2 ou 6.6.1. Também serve um XAPK ou ZIP que o "
            "contenha; se trouxer o OBB dentro, ele também é usado.\n"
            "O assistente verifica se é uma versão que o port consegue executar.",
            "Falta o arquivo de dados (OBB) da versão %s: %s, de cerca de %s.\n"
            "Como consegui-lo de forma legal:\n"
            "1. Instale esse mesmo APK no seu celular ou num emulador de Android com a sua conta do Google e "
            "abra-o: ao começar, ele baixa os dados.\n"
            "2. Conecte o celular ao PC por USB e escolha \"Transferência de arquivos\" no celular.\n"
            "3. No PC, abra Android > obb > %s, copie o arquivo e escolha-o com \"Escolher OBB...\".\n"
            "Com a depuração USB ativada, \"Copiar do celular\" faz isso por você.",
            "número",
            "Plants vs. Zombies 2 %s está pronto para jogar.",
            "A versão %s está instalada. Agora você pode escolhê-la na lista de versões.",
            "Lendo o arquivo...", "Copiando os dados do jogo...", "Procurando o seu celular...",
            "Copiando o OBB do celular...",
            "Jogo reconhecido: Plants vs. Zombies 2 %s.", "Foi usado o OBB que estava ao lado do APK: %s",
            "Esse arquivo não contém o jogo (libPVZ2.so). Escolha o APK de Plants vs. Zombies 2.",
            "Esse APK é de uma versão que o port não consegue executar. É preciso a 4.5.2 ou a 6.6.1.",
            "Não foi possível ler o arquivo: ele pode estar danificado ou incompleto.",
            "A versão %s já está instalada.",
            "Esse arquivo não é um OBB de Plants vs. Zombies 2.",
            "Esse OBB está incompleto: tem %s, e o desta versão tem cerca de %s.",
            "Esse OBB é da versão %s, e o jogo escolhido é a %s. Os dois precisam ser da mesma versão.",
            "Não reconheço esse OBB: pode ser de outra versão ou estar modificado. Se você sabe que é o certo, "
            "toque em \"Usar mesmo assim\".",
            "Não foi possível copiar o OBB. Verifique se há espaço livre no disco.",
            "Não foi possível salvar os arquivos na pasta versions.",
            "Não encontrei o ADB, a ferramenta do Android para copiar do celular. Copie o OBB com o "
            "explorador de arquivos e toque em \"Escolher OBB...\".",
            "Não há nenhum celular nem emulador conectado com a depuração USB ativada.",
            "O OBB não está no celular (Android/obb/com.ea.game.pvz2_...). Abra o jogo no celular para que "
            "ele o baixe.",
            "Começar", "Sair", "Cancelar", "Voltar", "Escolher arquivo...", "Escolher OBB...",
            "Copiar do celular", "Usar mesmo assim", "Escolher outro", "Jogar", "OK",
            "Escolha o APK, XAPK ou ZIP de Plants vs. Zombies 2", "Escolha o OBB de Plants vs. Zombies 2",
            "Pacotes Android", "Dados do jogo (OBB)", "Todos os arquivos",
            "Steam", "Adicionar ao Steam", "Não, obrigado", "Instalando o plugin...", "Conquistas no Steam",
            "Nenhum programa para escolher arquivos foi encontrado. Instale o \"zenity\" (ou o \"kdialog\") com o gerenciador de pacotes do seu sistema e tente de novo.",
        },
        { /* it */
            "Prepara Plants vs. Zombies 2", "Aggiungi un'altra versione", "Gioco", "Dati", "Pronto",
            "Per giocare servono due file della tua copia di Plants vs. Zombies 2 per Android, versione 4.5.2 "
            "o 6.6.1:\n"
            "- Il gioco: il suo APK, o un XAPK o ZIP che lo contiene.\n"
            "- I suoi dati: il file OBB, di circa 600 MB.\n"
            "Questo port non include nessun file del gioco: entrambi vengono dalla tua copia.",
            "Scegli l'APK di Plants vs. Zombies 2, versione 4.5.2 o 6.6.1. Va bene anche un XAPK o uno ZIP che "
            "lo contiene; se contiene anche l'OBB, viene usato pure quello.\n"
            "La procedura controlla che sia una versione che il port sa avviare.",
            "Manca il file di dati (OBB) della versione %s: %s, di circa %s.\n"
            "Come ottenerlo in modo legale:\n"
            "1. Installa lo stesso APK sul tuo telefono o su un emulatore Android con il tuo account Google e "
            "aprilo: al primo avvio scarica i suoi dati.\n"
            "2. Collega il telefono al PC via USB e scegli \"Trasferimento file\" sul telefono.\n"
            "3. Sul PC apri Android > obb > %s, copia il file e sceglilo con \"Scegli OBB...\".\n"
            "Con il debug USB attivo, \"Copia dal telefono\" lo fa per te.",
            "numero",
            "Plants vs. Zombies 2 %s è pronto.",
            "La versione %s è installata. Ora puoi sceglierla nell'elenco delle versioni.",
            "Lettura del file...", "Copia dei dati del gioco...", "Ricerca del telefono...",
            "Copia dell'OBB dal telefono...",
            "Gioco riconosciuto: Plants vs. Zombies 2 %s.", "È stato usato l'OBB accanto all'APK: %s",
            "Questo file non contiene il gioco (libPVZ2.so). Scegli l'APK di Plants vs. Zombies 2.",
            "Questo APK è di una versione che il port non sa avviare. Serve la 4.5.2 o la 6.6.1.",
            "Impossibile leggere il file: potrebbe essere danneggiato o incompleto.",
            "La versione %s è già installata.",
            "Questo file non è un OBB di Plants vs. Zombies 2.",
            "Questo OBB è incompleto: pesa %s, e quello di questa versione pesa circa %s.",
            "Questo OBB è della versione %s, e il gioco scelto è la %s. Devono essere della stessa versione.",
            "Non riconosco questo OBB: potrebbe essere di un'altra versione o modificato. Se sai che è quello "
            "giusto, premi \"Usa comunque\".",
            "Impossibile copiare l'OBB. Controlla che ci sia spazio libero sul disco.",
            "Impossibile salvare i file nella cartella versions.",
            "Non trovo ADB, lo strumento Android per copiare dal telefono. Copia l'OBB con Esplora file e "
            "premi \"Scegli OBB...\".",
            "Non è collegato nessun telefono o emulatore con il debug USB attivo.",
            "L'OBB non è sul telefono (Android/obb/com.ea.game.pvz2_...). Apri il gioco sul telefono perché "
            "lo scarichi.",
            "Inizia", "Esci", "Annulla", "Indietro", "Scegli file...", "Scegli OBB...", "Copia dal telefono",
            "Usa comunque", "Scegline un altro", "Gioca", "OK",
            "Scegli l'APK, XAPK o ZIP di Plants vs. Zombies 2", "Scegli l'OBB di Plants vs. Zombies 2",
            "Pacchetti Android", "Dati del gioco (OBB)", "Tutti i file",
            "Steam", "Aggiungi a Steam", "No, grazie", "Installazione del plugin...", "Obiettivi su Steam",
            "Nessun programma per scegliere i file trovato. Installa \"zenity\" (o \"kdialog\") con il gestore di pacchetti del tuo sistema e riprova.",
        },
    };
    static const int lang = wizard_lang();
    return kText[lang][t];
}

std::string fmt(const char *f, const std::string &a = {}, const std::string &b = {}, const std::string &c = {},
                const std::string &d = {}) {
    char buf[2048];
    std::snprintf(buf, sizeof(buf), f, a.c_str(), b.c_str(), c.c_str(), d.c_str());
    return buf;
}

/* =========================================================================
 * Files
 * ========================================================================= */

fs::path u8path(const std::string &s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string to_lower_str(std::string s) {
    for (char &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

bool ends_with(const std::string &s, const char *tail) {
    const std::size_t n = std::strlen(tail);
    return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
}

long long file_size_of(const std::string &path) {
    std::error_code ec;
    const auto n = fs::file_size(u8path(path), ec);
    return ec ? -1 : (long long)n;
}

bool file_exists_and_not_empty(const std::string &path) { return !path.empty() && file_size_of(path) > 0; }

std::string mb(long long bytes) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld MB", (bytes + 500000) / 1000000);
    return buf;
}

#ifdef _WIN32
std::wstring utf8_to_wide(const std::string &str) {
    if (str.empty()) return L"";
    int size = MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), NULL, 0);
    std::wstring w(size, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), &w[0], size);
    return w;
}

std::string wide_to_utf8(const std::wstring &wstr) {
    if (wstr.empty()) return "";
    int size = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), NULL, 0, NULL, NULL);
    std::string s(size, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), &s[0], size, NULL, NULL);
    return s;
}

/* "<name> (<pattern>)\0<pattern>\0<all files> (*.*)\0*.*\0\0" for the open-file dialog. */
std::wstring file_filter(Text name, const wchar_t *pattern) {
    std::wstring f = utf8_to_wide(tx(name)) + L" (" + pattern + L")";
    f.push_back(L'\0');
    f += pattern;
    f.push_back(L'\0');
    f += utf8_to_wide(tx(T_FILTER_ALL)) + L" (*.*)";
    f.push_back(L'\0');
    f += L"*.*";
    f.push_back(L'\0');
    f.push_back(L'\0');
    return f;
}

std::string open_file_dialog(Text title, Text filter_name, const wchar_t *pattern, const wchar_t *def_ext,
                             const std::string &start_dir) {
    std::string result;
    wchar_t original_cwd[MAX_PATH * 2] = {0};
    GetCurrentDirectoryW(MAX_PATH * 2, original_cwd);
    const std::wstring filter = file_filter(filter_name, pattern), wtitle = utf8_to_wide(tx(title));
    const std::wstring wdir = utf8_to_wide(start_dir);
    std::thread t([&]() {
        HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        wchar_t buf[MAX_PATH * 2] = {0};
        OPENFILENAMEW ofn;
        ZeroMemory(&ofn, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.lpstrFilter = filter.c_str();
        ofn.lpstrFile = buf;
        ofn.nMaxFile = sizeof(buf) / sizeof(buf[0]);
        ofn.lpstrTitle = wtitle.c_str();
        ofn.lpstrDefExt = def_ext;
        ofn.lpstrInitialDir = wdir.empty() ? NULL : wdir.c_str();
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
        if (GetOpenFileNameW(&ofn)) result = wide_to_utf8(buf);
        if (SUCCEEDED(hr)) CoUninitialize();
    });
    t.join();
    if (original_cwd[0] != L'\0') SetCurrentDirectoryW(original_cwd);
    return result;
}
#else
std::string shell_quote(const std::string &s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out.push_back(c);
    }
    return out + "'";
}

bool g_dialog_missing = false; /* neither zenity nor kdialog is installed */

/* Runs one file picker. Returns its exit code (127 = not installed) and what it printed. */
int run_picker(const std::string &cmd, std::string *out) {
    out->clear();
    FILE *f = popen((cmd + " 2>/dev/null").c_str(), "r");
    if (!f) return 127;
    char buf[4096];
    std::size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out->append(buf, n);
    const int st = pclose(f);
    while (!out->empty() && (out->back() == '\n' || out->back() == '\r')) out->pop_back();
    return st >= 0 && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

std::string open_file_dialog(Text title, Text filter_name, const char *pattern, const char *,
                             const std::string &start_dir) {
    g_dialog_missing = false;
    std::string out;
    std::string cmd = "zenity --file-selection --title=" + shell_quote(tx(title)) + " --file-filter=" +
                      shell_quote(std::string(tx(filter_name)) + " | " + pattern);
    if (!start_dir.empty()) cmd += " --filename=" + shell_quote(start_dir + "/");
    int rc = run_picker(cmd, &out);
    if (rc == 127) { /* KDE desktops often have only kdialog */
        const char *home = std::getenv("HOME");
        rc = run_picker("kdialog --title " + shell_quote(tx(title)) + " --getopenfilename " +
                            shell_quote(!start_dir.empty() ? start_dir : std::string(home ? home : "/")) + " " +
                            shell_quote(std::string(pattern) + "|" + tx(filter_name)),
                        &out);
    }
    g_dialog_missing = rc == 127;
    return rc == 0 ? out : std::string();
}
#endif

FILE *open_file(const std::string &path, const char *mode) {
#ifdef _WIN32
    return _wfopen(utf8_to_wide(path).c_str(), utf8_to_wide(mode).c_str());
#else
    return std::fopen(path.c_str(), mode);
#endif
}

/* =========================================================================
 * What a supported version looks like
 * ========================================================================= */

struct KnownVersion {
    const char *version;
    int obb_code;            /* main.<code>.<package>.obb, 0 = several in the wild */
    long long obb_size;      /* bytes, for the "about ..." text */
    unsigned char obb_head[12]; /* bytes 12..23 of the OBB (its RSB header), the same in every copy */
};
const KnownVersion kKnown[] = {
    {"4.5.2", 0, 656855040, {0x00, 0xc0, 0x1b, 0x00, 0x60, 0x12, 0x04, 0x00, 0x70, 0x00, 0x00, 0x00}},
    {"6.6.1", 316, 571113472, {0x00, 0x80, 0x21, 0x00, 0xb4, 0x3f, 0x05, 0x00, 0x70, 0x00, 0x00, 0x00}},
};

const KnownVersion *known(const std::string &ver) {
    for (const KnownVersion &k : kKnown)
        if (ver == k.version) return &k;
    return nullptr;
}

struct ObbCheck {
    enum Kind { Ok, NotObb, TooSmall, OtherVersion, Unknown } kind = NotObb;
    std::string version; /* what the OBB is, when recognised */
    long long size = 0;
};

/* An OBB against the game version it is for. */
ObbCheck check_obb(const std::string &path, const std::string &want) {
    ObbCheck r;
    r.size = file_size_of(path);
    unsigned char head[24] = {};
    FILE *f = open_file(path, "rb");
    const bool read = f && std::fread(head, 1, sizeof(head), f) == sizeof(head);
    if (f) std::fclose(f);
    if (!read || std::memcmp(head, "1bsr", 4) != 0) return r;
    for (const KnownVersion &k : kKnown)
        if (std::memcmp(head + 12, k.obb_head, sizeof(k.obb_head)) == 0) r.version = k.version;
    const KnownVersion *w = known(want);
    if (w && r.size < w->obb_size * 9 / 10 && (r.version.empty() || r.version == want)) {
        r.kind = ObbCheck::TooSmall;
    } else if (!r.version.empty()) {
        r.kind = r.version == want ? ObbCheck::Ok : ObbCheck::OtherVersion;
    } else {
        r.kind = ObbCheck::Unknown;
    }
    return r;
}

std::string package_from_name(const std::string &name) {
    const std::string l = to_lower_str(name);
    if (l.find("pvz2_row") != std::string::npos) return "com.ea.game.pvz2_row";
    if (l.find("pvz2_na") != std::string::npos) return "com.ea.game.pvz2_na";
    return {};
}

/* =========================================================================
 * Archive reading (APK / XAPK / ZIP)
 * ========================================================================= */

/* Shared libraries that newer builds list in DT_NEEDED and that ship inside the APK next to libPVZ2.so:
 * 6.6.1 needs libNimble.so, 9.6.1 additionally libc++_shared.so. The ELF loader maps them only when they
 * sit beside libPVZ2.so. Only 32-bit ARM copies: an arm64 or x86 library is no use to the emulator. */
const char *wanted_lib(const std::string &lower_entry) {
    if (lower_entry.find("arm64") != std::string::npos || lower_entry.find("x86") != std::string::npos)
        return nullptr;
    static const char *const kLibs[] = {"libPVZ2.so", "libNimble.so", "libc++_shared.so"};
    for (const char *name : kLibs) {
        const std::string lower_name = to_lower_str(name);
        const std::size_t n = lower_name.size();
        if (ends_with(lower_entry, lower_name.c_str()) &&
            (lower_entry.size() == n || lower_entry[lower_entry.size() - n - 1] == '/'))
            return name;
    }
    return nullptr;
}

bool extract_current(unzFile uf, const std::string &dest, std::atomic<long long> &done) {
    if (unzOpenCurrentFile(uf) != UNZ_OK) return false;
    FILE *out = open_file(dest, "wb");
    if (!out) {
        unzCloseCurrentFile(uf);
        return false;
    }
    std::vector<char> buf(1 << 18);
    int r = 0;
    bool ok = true;
    while ((r = unzReadCurrentFile(uf, buf.data(), (unsigned)buf.size())) > 0) {
        if (std::fwrite(buf.data(), 1, (size_t)r, out) != (size_t)r) {
            ok = false;
            break;
        }
        done += r;
    }
    if (r < 0) ok = false;
    std::fclose(out);
    unzCloseCurrentFile(uf);
    return ok;
}

struct ArchiveResult {
    bool opened = false, so = false, obb = false;
    std::string package;
};

/* Takes libPVZ2.so (+ companions) and any OBB out of `archive` into `dest_dir`; an XAPK's inner APK is
 * opened in turn. `total`/`done` follow the bytes written, for the progress bar. */
ArchiveResult read_archive(const std::string &archive, const std::string &dest_dir, std::atomic<long long> &total,
                           std::atomic<long long> &done, int depth = 0) {
    ArchiveResult res;
    res.package = package_from_name(fs::path(u8path(archive)).filename().string());
#ifdef _WIN32
    /* minizip opens files with the ANSI fopen: give it the short 8.3 name when the path is not plain ASCII. */
    std::string open_path = archive;
    {
        const std::wstring w = utf8_to_wide(archive);
        wchar_t shortp[MAX_PATH * 2] = {0};
        if (GetShortPathNameW(w.c_str(), shortp, MAX_PATH * 2) > 0) open_path = wide_to_utf8(shortp);
    }
    unzFile uf = unzOpen64(open_path.c_str());
#else
    unzFile uf = unzOpen64(archive.c_str());
#endif
    if (!uf) return res;
    res.opened = true;
    /* First pass: what is in it, and how many bytes that is. */
    std::vector<std::string> inner_apks;
    if (unzGoToFirstFile(uf) == UNZ_OK) {
        do {
            unz_file_info64 fi;
            char name[512] = {0};
            if (unzGetCurrentFileInfo64(uf, &fi, name, sizeof(name) - 1, NULL, 0, NULL, 0) != UNZ_OK) continue;
            const std::string lower = to_lower_str(name);
            if (wanted_lib(lower) || ends_with(lower, ".obb")) total += (long long)fi.uncompressed_size;
            else if (ends_with(lower, ".apk")) inner_apks.push_back(name);
        } while (unzGoToNextFile(uf) == UNZ_OK);
    }
    if (unzGoToFirstFile(uf) == UNZ_OK) {
        do {
            unz_file_info64 fi;
            char name[512] = {0};
            if (unzGetCurrentFileInfo64(uf, &fi, name, sizeof(name) - 1, NULL, 0, NULL, 0) != UNZ_OK) continue;
            const std::string lower = to_lower_str(name);
            if (const char *lib = wanted_lib(lower)) {
                const bool ok = extract_current(uf, dest_dir + lib, done);
                if (ok && std::strcmp(lib, "libPVZ2.so") == 0) res.so = true;
            } else if (ends_with(lower, ".obb") && !res.obb) {
                if (extract_current(uf, dest_dir + "data.obb", done)) {
                    res.obb = true;
                    const std::string p = package_from_name(lower);
                    if (!p.empty()) res.package = p;
                }
            }
        } while (unzGoToNextFile(uf) == UNZ_OK);
    }
    /* An XAPK: the game is in one of the APKs inside (the base one, or a split with the native libraries). */
    if (!res.so && depth == 0) {
        for (const std::string &apk : inner_apks) {
            if (unzLocateFile(uf, apk.c_str(), 1) != UNZ_OK) continue;
            const std::string temp = dest_dir + "__setup_inner.apk";
            std::atomic<long long> ignored{0};
            if (!extract_current(uf, temp, ignored)) continue;
            ArchiveResult in = read_archive(temp, dest_dir, total, done, 1);
            std::error_code ec;
            fs::remove(u8path(temp), ec);
            if (res.package.empty()) res.package = package_from_name(apk);
            if (in.so) {
                res.so = true;
                if (!in.package.empty() && res.package.empty()) res.package = in.package;
                break;
            }
        }
    }
    unzClose(uf);
    return res;
}

bool copy_with_progress(const std::string &from, const std::string &to, std::atomic<long long> &total,
                        std::atomic<long long> &done) {
    total = file_size_of(from);
    FILE *in = open_file(from, "rb");
    if (!in) return false;
    FILE *out = open_file(to, "wb");
    if (!out) {
        std::fclose(in);
        return false;
    }
    std::vector<char> buf(1 << 20);
    std::size_t n;
    bool ok = true;
    while ((n = std::fread(buf.data(), 1, buf.size(), in)) > 0) {
        if (std::fwrite(buf.data(), 1, n, out) != n) {
            ok = false;
            break;
        }
        done += (long long)n;
    }
    if (std::ferror(in)) ok = false;
    std::fclose(in);
    if (std::fclose(out) != 0) ok = false;
    return ok;
}

/* =========================================================================
 * ADB (only when the player presses "Copy from phone")
 * ========================================================================= */

/* Only plain characters go to adb: serials and paths come from adb's own output. */
bool plain_arg(const std::string &s) {
    if (s.empty() || s.size() > 512) return false;
    for (char c : s)
        if (!(std::isalnum((unsigned char)c) || std::strchr("-._:/@", c))) return false;
    return true;
}

/* Runs adb with `args` (each already plain) and returns its standard output; exit code in *rc. */
std::string run_adb(const std::string &adb, const std::vector<std::string> &args, int *rc, int timeout_ms) {
    std::string out;
    *rc = -1;
#ifdef _WIN32
    std::wstring cmd = L"\"" + utf8_to_wide(adb) + L"\"";
    for (const std::string &a : args) cmd += L" " + utf8_to_wide(a);
    SECURITY_ATTRIBUTES sa{sizeof(sa), NULL, TRUE};
    HANDLE rd = NULL, wr = NULL;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return out;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> line(cmd.begin(), cmd.end());
    line.push_back(0);
    const BOOL started = CreateProcessW(NULL, line.data(), NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    CloseHandle(wr);
    if (!started) {
        CloseHandle(rd);
        return out;
    }
    std::thread reader([&]() {
        char buf[4096];
        DWORD n = 0;
        while (ReadFile(rd, buf, sizeof(buf), &n, NULL) && n > 0) out.append(buf, n);
    });
    if (WaitForSingleObject(pi.hProcess, (DWORD)timeout_ms) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 1);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    reader.join();
    CloseHandle(rd);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    *rc = (int)code;
#else
    (void)timeout_ms;
    std::string cmd = "timeout 1800 " + shell_quote(adb);
    for (const std::string &a : args) cmd += " " + shell_quote(a);
    cmd += " 2>&1";
    FILE *p = popen(cmd.c_str(), "r");
    if (!p) return out;
    char buf[4096];
    std::size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), p)) > 0) out.append(buf, n);
    const int st = pclose(p);
    *rc = (st >= 0 && WIFEXITED(st)) ? WEXITSTATUS(st) : -1;
#endif
    return out;
}

/* adb from the PATH, the Android SDK, or an emulator the player installed (LDPlayer, BlueStacks, MuMu,
 * Nox): only these program folders are looked at, never the player's files. */
std::string find_adb() {
    std::vector<fs::path> candidates;
#ifdef _WIN32
    wchar_t found[MAX_PATH * 2] = {0};
    if (SearchPathW(NULL, L"adb.exe", NULL, MAX_PATH * 2, found, NULL) > 0) candidates.push_back(found);
    if (const char *la = std::getenv("LOCALAPPDATA"))
        candidates.push_back(u8path(la) / "Android" / "Sdk" / "platform-tools" / "adb.exe");
    std::error_code ec;
    for (const char *root : {"C:\\LDPlayer", "D:\\LDPlayer"})
        for (const auto &e : fs::directory_iterator(root, ec)) candidates.push_back(e.path() / "adb.exe");
    for (const char *pf : {"C:\\Program Files", "C:\\Program Files (x86)"}) {
        candidates.push_back(fs::path(pf) / "BlueStacks_nxt" / "HD-Adb.exe");
        candidates.push_back(fs::path(pf) / "Nox" / "bin" / "adb.exe");
        for (const auto &e : fs::directory_iterator(fs::path(pf) / "Netease", ec)) {
            candidates.push_back(e.path() / "shell" / "adb.exe");
            candidates.push_back(e.path() / "nx_main" / "adb.exe");
        }
    }
#else
    if (const char *path = std::getenv("PATH")) {
        std::string p = path;
        std::size_t start = 0;
        while (start <= p.size()) {
            const std::size_t end = p.find(':', start);
            const std::string dir = p.substr(start, end == std::string::npos ? std::string::npos : end - start);
            if (!dir.empty()) candidates.push_back(fs::path(dir) / "adb");
            if (end == std::string::npos) break;
            start = end + 1;
        }
    }
    if (const char *home = std::getenv("HOME")) candidates.push_back(fs::path(home) / "Android/Sdk/platform-tools/adb");
#endif
    for (const fs::path &c : candidates) {
        std::error_code ec;
        if (fs::is_regular_file(c, ec)) {
            const std::u8string s = c.u8string();
            return std::string(s.begin(), s.end());
        }
    }
    return {};
}

std::vector<std::string> lines_of(const std::string &s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == '\n') {
            while (!cur.empty() && (cur.back() == '\r' || cur.back() == ' ')) cur.pop_back();
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

/* =========================================================================
 * The wizard
 * ========================================================================= */

enum class Step { Welcome, Game, Busy, Data, Steam, Achievements, Popup, Done };
enum class Job { None, ReadArchive, CopyObb, AdbPull };

struct Wizard {
    std::mutex mu;
    bool add_mode = false;
    Step step = Step::Welcome, after_busy = Step::Data;
    int result = 0;             /* 0 running, 1 installed, -1 cancelled */
    std::string staging;        /* <game>/versions/.staging/ with a trailing slash */
    std::string apk_dir;        /* where the chosen APK is: the OBB dialog opens there */
    std::string version, package;
    std::string status;
    int status_kind = 0;        /* 0 none, 1 info, 2 ok, 3 warning, 4 error */
    std::string anyway_obb;     /* an OBB not recognised, which the player may still take */
    Text busy_text = T_READING;
    std::atomic<long long> total{0}, done{0};
    std::thread worker;
    std::string installed;
    bool steam_page = false;    /* the Steam questions come after the data (first boot, when there are any) */
    std::string notes;          /* what the Steam questions did, shown on the last page */
};

Wizard &wz() {
    static Wizard *w = new Wizard;
    return *w;
}

void set_status(Wizard &w, int kind, const std::string &text) {
    w.status_kind = kind;
    w.status = text;
}

/* With w.mu held. */
void start_job(Wizard &w, Text busy, void (*fn)(Wizard &)) {
    if (w.worker.joinable()) w.worker.join();
    w.total = 0;
    w.done = 0;
    w.busy_text = busy;
    w.after_busy = w.step;
    w.step = Step::Busy;
    w.worker = std::thread([&w, fn]() { fn(w); });
}

/* Worker: staging holds libPVZ2.so and data.obb; move them to versions/<ver>/ and set the version up. */
void install(Wizard &w) {
    char ver[16] = "";
    const bool ok = pvz2_version_commit_staging(ver, (int)sizeof(ver)) != 0;
    std::lock_guard<std::mutex> lk(w.mu);
    if (!ok) {
        set_status(w, 4, tx(T_ERR_INSTALL));
        w.step = Step::Data;
        return;
    }
    const std::string pkg = w.package.empty() ? "com.ea.game.pvz2_row" : w.package;
    pvz2_version_set_key(ver, "game.package_name", pkg.c_str());
    pvz2_version_set_key(ver, "game.product_version_string", ver);
    w.installed = ver;
    set_status(w, 0, "");
    /* First boot: the two Steam questions, each on its own page, when they apply. */
    if (!w.add_mode && pvz2_steam_shortcut_should_ask()) w.step = Step::Steam;
    else if (!w.add_mode && pvz2_millennium_should_ask()) w.step = Step::Achievements;
    else w.step = Step::Done;
    pvz2_log("[setup] installed Plants vs. Zombies 2 %s (%s)", ver, pkg.c_str());
}

/* With w.mu held: what to say about an OBB that does not fit; true when it does. */
bool accept_obb(Wizard &w, const std::string &path, bool *unknown) {
    const ObbCheck c = check_obb(path, w.version);
    const KnownVersion *k = known(w.version);
    *unknown = false;
    switch (c.kind) {
        case ObbCheck::Ok: return true;
        case ObbCheck::NotObb: set_status(w, 4, tx(T_ERR_OBB_NOT)); return false;
        case ObbCheck::TooSmall:
            set_status(w, 4, fmt(tx(T_ERR_OBB_SMALL), mb(c.size), mb(k ? k->obb_size : 0)));
            return false;
        case ObbCheck::OtherVersion: set_status(w, 4, fmt(tx(T_ERR_OBB_OTHER), c.version, w.version)); return false;
        case ObbCheck::Unknown:
            *unknown = true;
            set_status(w, 3, tx(T_WARN_OBB_UNKNOWN));
            return false;
    }
    return false;
}

std::string g_job_path; /* the file a job works on (set with w.mu held, before the job starts) */

void job_copy_obb(Wizard &w) {
    std::string from, to;
    {
        std::lock_guard<std::mutex> lk(w.mu);
        from = g_job_path;
        to = w.staging + "data.obb";
    }
    if (!copy_with_progress(from, to, w.total, w.done)) {
        std::error_code ec;
        fs::remove(u8path(to), ec);
        std::lock_guard<std::mutex> lk(w.mu);
        set_status(w, 4, tx(T_ERR_COPY));
        w.notes.clear();
        w.step = Step::Data;
        return;
    }
    install(w);
}

void job_read_archive(Wizard &w) {
    std::string archive, staging;
    {
        std::lock_guard<std::mutex> lk(w.mu);
        archive = g_job_path;
        staging = w.staging;
    }
    /* A fresh staging folder: nothing left from an earlier try. */
    staging = std::string(pvz2_version_staging_dir());
    if (!staging.empty() && staging.back() != '/' && staging.back() != '\\') staging += '/';
    const ArchiveResult res = read_archive(archive, staging, w.total, w.done);
    const char *ver = res.so ? pvz2native::game_symbols_identify_file((staging + "libPVZ2.so").c_str()) : nullptr;

    std::unique_lock<std::mutex> lk(w.mu);
    w.staging = staging;
    if (!res.opened || !res.so) {
        set_status(w, 4, tx(res.opened ? T_ERR_NO_SO : T_ERR_READ));
        w.step = Step::Game;
        return;
    }
    if (ver == nullptr || !known(ver)) {
        pvz2_log("[setup] %s: libPVZ2.so is %s", archive.c_str(), ver ? ver : "no known build");
        set_status(w, 4, tx(T_ERR_UNSUPPORTED));
        w.step = Step::Game;
        return;
    }
    for (int k = 0; k < pvz2_version_count(); ++k) {
        if (std::strcmp(pvz2_version_at(k), ver) == 0) {
            set_status(w, 4, fmt(tx(T_ERR_ALREADY), ver));
            w.step = Step::Game;
            return;
        }
    }
    w.version = ver;
    w.package = res.package;
    w.notes.clear();
    w.anyway_obb.clear();
    pvz2_log("[setup] %s: Plants vs. Zombies 2 %s (%s)%s", archive.c_str(), ver,
             res.package.empty() ? "package unknown" : res.package.c_str(), res.obb ? ", with its OBB" : "");

    /* The OBB: inside the archive, else next to it (the folder the player chose the APK from). */
    if (res.obb) {
        bool unknown = false;
        if (accept_obb(w, staging + "data.obb", &unknown)) {
            lk.unlock();
            install(w);
            return;
        }
        std::error_code ec;
        fs::remove(u8path(staging + "data.obb"), ec);
        w.step = Step::Data;
        return;
    }
    std::error_code ec;
    std::string best;
    for (const auto &e : fs::directory_iterator(u8path(w.apk_dir), ec)) {
        const std::u8string u = e.path().u8string();
        const std::string p(u.begin(), u.end());
        if (!ends_with(to_lower_str(p), ".obb")) continue;
        if (check_obb(p, w.version).kind == ObbCheck::Ok) {
            best = p;
            break;
        }
    }
    if (best.empty()) {
        set_status(w, 2, fmt(tx(T_OK_GAME), ver));
        w.step = Step::Data;
        return;
    }
    if (w.package.empty()) w.package = package_from_name(best);
    /* Taken without asking: the last page says which file it was. */
    w.notes = fmt(tx(T_OK_OBB_NEXT_TO_APK), best.substr(best.find_last_of("/\\") + 1));
    g_job_path = best;
    w.busy_text = T_COPYING;
    w.total = 0;
    w.done = 0;
    lk.unlock();
    job_copy_obb(w);
}

/* A picker that cannot open looks like a button that does nothing: say what is missing. */
void report_missing_dialog(Wizard &w) {
#ifndef _WIN32
    if (!g_dialog_missing) return;
    std::lock_guard<std::mutex> lk(w.mu);
    set_status(w, 4, tx(T_ERR_NO_DIALOG));
#else
    (void)w;
#endif
}

void job_install_plugin(Wizard &w) {
    char said[1024] = "";
    pvz2_millennium_answer(1, said, (int)sizeof(said), nullptr);
    std::lock_guard<std::mutex> lk(w.mu);
    if (said[0]) w.notes += std::string(w.notes.empty() ? "" : "\n") + said;
    w.step = pvz2_millennium_should_ask_popup() ? Step::Popup : Step::Done;
}

void job_adb_pull(Wizard &w) {
    std::string version, package, staging;
    {
        std::lock_guard<std::mutex> lk(w.mu);
        version = w.version;
        package = w.package;
        staging = w.staging;
    }
    auto fail = [&](Text t) {
        std::lock_guard<std::mutex> lk(w.mu);
        set_status(w, 4, tx(t));
        w.step = Step::Data;
    };
    const std::string adb = find_adb();
    if (adb.empty()) return fail(T_ERR_ADB_NONE);
    int rc = 0;
    std::vector<std::string> devices;
    for (const std::string &l : lines_of(run_adb(adb, {"devices"}, &rc, 20000))) {
        const std::size_t tab = l.find('\t');
        if (tab != std::string::npos && l.substr(tab + 1) == "device" && plain_arg(l.substr(0, tab)))
            devices.push_back(l.substr(0, tab));
    }
    pvz2_log("[setup] adb %s: %zu device(s)", adb.c_str(), devices.size());
    if (devices.empty()) return fail(T_ERR_ADB_NODEV);

    /* The OBB of this version: main.<code>.<package>.obb in Android/obb/<package>/. */
    const KnownVersion *k = known(version);
    std::string device, remote;
    long long remote_size = 0;
    for (const std::string &d : devices) {
        const std::string listing =
            run_adb(adb, {"-s", d, "shell", "ls", "-l", "/sdcard/Android/obb/com.ea.game.pvz2_row/",
                          "/sdcard/Android/obb/com.ea.game.pvz2_na/"}, &rc, 20000);
        std::string dir;
        for (const std::string &l : lines_of(listing)) {
            if (ends_with(l, ":")) {
                dir = l.substr(0, l.size() - 1);
                if (!dir.empty() && dir.back() != '/') dir += '/';
                continue;
            }
            const std::size_t sp = l.rfind(' ');
            if (sp == std::string::npos || dir.empty()) continue;
            const std::string name = l.substr(sp + 1);
            if (name.rfind("main.", 0) != 0 || !ends_with(name, ".obb") || !plain_arg(dir + name)) continue;
            const std::string pkg = package_from_name(name);
            if (!package.empty() && !pkg.empty() && pkg != package) continue;
            if (k && k->obb_code > 0 && name.find("main." + std::to_string(k->obb_code) + ".") != 0) continue;
            /* ls -l: permissions links owner group SIZE date time name */
            long long size = 0;
            {
                std::vector<std::string> parts;
                std::string cur;
                for (char c : l) {
                    if (c == ' ') {
                        if (!cur.empty()) parts.push_back(cur);
                        cur.clear();
                    } else {
                        cur.push_back(c);
                    }
                }
                if (parts.size() >= 5) size = std::atoll(parts[4].c_str());
            }
            if (size > remote_size) {
                device = d;
                remote = dir + name;
                remote_size = size;
            }
        }
        if (!remote.empty()) break;
    }
    if (remote.empty()) return fail(T_ERR_ADB_NOFILE);
    pvz2_log("[setup] pulling %s from %s (%lld bytes)", remote.c_str(), device.c_str(), remote_size);

    const std::string local = staging + "data.obb";
    w.total = remote_size;
    std::atomic<bool> pulling{true};
    std::thread watch([&]() {
        while (pulling) {
            const long long n = file_size_of(local);
            if (n > 0) w.done = n;
            SDL_Delay(200);
        }
    });
    std::string local_arg = local;
#ifdef _WIN32
    for (char &c : local_arg)
        if (c == '/') c = '\\';
    run_adb(adb, {"-s", device, "pull", remote, "\"" + local_arg + "\""}, &rc, 30 * 60 * 1000);
#else
    run_adb(adb, {"-s", device, "pull", remote, local_arg}, &rc, 30 * 60 * 1000);
#endif
    pulling = false;
    watch.join();
    if (rc != 0 || file_size_of(local) <= 0) {
        std::error_code ec;
        fs::remove(u8path(local), ec);
        return fail(T_ERR_COPY);
    }
    {
        std::unique_lock<std::mutex> lk(w.mu);
        if (w.package.empty()) w.package = package_from_name(remote);
        bool unknown = false;
        if (!accept_obb(w, local, &unknown)) {
            std::error_code ec;
            fs::remove(u8path(local), ec);
            w.step = Step::Data;
            return;
        }
    }
    install(w);
}

}  // namespace

/* =========================================================================
 * Public API
 * ========================================================================= */

extern "C" int pvz2_ensure_required_files(const pvz2_config_t *cfg) {
    if (!cfg) return 0;

    /* 1. If configured files exist and are not empty, boot immediately */
    if (file_exists_and_not_empty(cfg->so_path) && file_exists_and_not_empty(cfg->obb_path)) return 1;

    char *base = pvz2_host_data_path();
    const std::string base_dir = base ? base : "";
    if (base) SDL_free(base);

    /* 2. Files already sitting in base_dir or base_dir/lib (an older single-version install). */
    std::string found_so, found_obb, detected_pkg;
    if (file_exists_and_not_empty(base_dir + "libPVZ2.so")) found_so = base_dir + "libPVZ2.so";
    else if (file_exists_and_not_empty(base_dir + "lib/libPVZ2.so")) found_so = base_dir + "lib/libPVZ2.so";

    if (file_exists_and_not_empty(base_dir + "data.obb")) {
        found_obb = base_dir + "data.obb";
    } else {
        std::error_code ec;
        for (const std::string &dir_path : {base_dir, base_dir + "lib"}) {
            for (const auto &entry : fs::directory_iterator(u8path(dir_path), ec)) {
                const std::string filename = entry.path().filename().string();
                if (!entry.is_regular_file(ec) || !ends_with(to_lower_str(filename), ".obb")) continue;
                const std::u8string u = entry.path().u8string();
                found_obb = std::string(u.begin(), u.end());
                detected_pkg = package_from_name(filename);
                break;
            }
            if (!found_obb.empty()) break;
        }
    }
    if (!found_so.empty() && !found_obb.empty()) {
        const char *ver = pvz2_version_detect_so(found_so.c_str());
        pvz2_config_set_paths_and_package(found_so.c_str(), found_obb.c_str(),
                                          detected_pkg.empty() ? nullptr : detected_pkg.c_str(), ver);
        return 1;
    }

    /* 3. Missing files: the setup wizard, in the settings panel once the window is up. */
    return 2;
}

extern "C" void pvz2_setup_begin(int add_version) {
    Wizard &w = wz();
    if (w.worker.joinable()) w.worker.join();
    std::lock_guard<std::mutex> lk(w.mu);
    w.add_mode = add_version != 0;
    w.step = add_version ? Step::Game : Step::Welcome;
    w.result = 0;
    w.version.clear();
    w.package.clear();
    w.installed.clear();
    w.anyway_obb.clear();
    w.notes.clear();
    w.steam_page = !w.add_mode && (pvz2_steam_shortcut_should_ask() || pvz2_millennium_should_ask());
    set_status(w, 0, "");
}

extern "C" void pvz2_setup_get_view(pvz2_setup_view *v) {
    if (!v) return;
    Wizard &w = wz();
    std::lock_guard<std::mutex> lk(w.mu);
    std::memset(v, 0, sizeof(*v));
    auto put = [](char *dst, std::size_t cap, const std::string &s) { SDL_strlcpy(dst, s.c_str(), cap); };
    put(v->title, sizeof(v->title), tx(w.add_mode ? T_TITLE_ADD : T_TITLE_FIRST));
    int n = 0;
    put(v->steps[n++], sizeof(v->steps[0]), tx(T_STEP_GAME));
    put(v->steps[n++], sizeof(v->steps[0]), tx(T_STEP_DATA));
    if (w.steam_page) put(v->steps[n++], sizeof(v->steps[0]), tx(T_STEP_STEAM));
    put(v->steps[n++], sizeof(v->steps[0]), tx(T_STEP_DONE));
    v->step_count = n;
    v->progress = -1.0f;
    const Step shown = w.step == Step::Busy ? w.after_busy : w.step;
    if (shown == Step::Done) v->step = n - 1;
    else if (shown == Step::Steam || shown == Step::Achievements || shown == Step::Popup) v->step = 2;
    else v->step = (shown == Step::Data || w.busy_text != T_READING) ? 1 : 0;
    std::vector<std::string> buttons;
    switch (w.step) {
        case Step::Welcome:
            put(v->body, sizeof(v->body), tx(T_WELCOME));
            buttons = {tx(T_BTN_START), tx(T_BTN_EXIT)};
            break;
        case Step::Game:
            put(v->body, sizeof(v->body), tx(T_GAME));
            buttons = {tx(T_BTN_PICK_APK), tx(w.add_mode ? T_BTN_CANCEL : T_BTN_BACK)};
            break;
        case Step::Busy: {
            put(v->body, sizeof(v->body), w.after_busy == Step::Game ? tx(T_GAME)
                                          : w.after_busy == Step::Achievements ? pvz2_millennium_question(nullptr) : "");
            const long long t = w.total, d = w.done;
            v->progress = t > 0 ? std::min(1.0f, (float)d / (float)t) : -1.0f; /* no bar while the size is unknown */
            if (w.after_busy == Step::Achievements) put(v->title, sizeof(v->title), tx(T_ACH_TITLE));
            v->busy = 1;
            std::string s = tx(w.busy_text);
            if (t > 0) s += "  " + mb(d) + " / " + mb(t);
            put(v->status, sizeof(v->status), s);
            v->status_kind = 1;
            break;
        }
        case Step::Data: {
            const KnownVersion *k = known(w.version);
            const std::string pkg = w.package.empty() ? "com.ea.game.pvz2_row" : w.package;
            const std::string code =
                (k && k->obb_code > 0) ? std::to_string(k->obb_code) : "<" + std::string(tx(T_NUMBER)) + ">";
            put(v->body, sizeof(v->body),
                fmt(tx(T_DATA), w.version, "main." + code + "." + pkg + ".obb", mb(k ? k->obb_size : 600000000), pkg));
            if (!w.anyway_obb.empty()) buttons = {tx(T_BTN_ANYWAY), tx(T_BTN_OTHER_OBB), tx(T_BTN_BACK)};
            else buttons = {tx(T_BTN_PICK_OBB), tx(T_BTN_ADB), tx(T_BTN_BACK)};
            break;
        }
        case Step::Steam:
            put(v->body, sizeof(v->body), pvz2_steam_shortcut_question(nullptr));
            buttons = {tx(T_BTN_ADD_STEAM), tx(T_BTN_NO_THANKS)};
            break;
        case Step::Achievements:
            put(v->title, sizeof(v->title), tx(T_ACH_TITLE));
            put(v->body, sizeof(v->body), pvz2_millennium_question(nullptr));
            buttons = {pvz2_millennium_button(1, nullptr), pvz2_millennium_button(0, nullptr)};
            break;
        case Step::Popup:
            put(v->title, sizeof(v->title), tx(T_ACH_TITLE));
            put(v->body, sizeof(v->body), pvz2_millennium_popup_question(nullptr));
            buttons = {pvz2_millennium_popup_button(1, nullptr), pvz2_millennium_popup_button(0, nullptr)};
            break;
        case Step::Done: {
            std::string body = fmt(tx(w.add_mode ? T_DONE_ADD : T_DONE_FIRST), w.installed);
            if (!w.notes.empty()) body += "\n\n" + w.notes;
            put(v->body, sizeof(v->body), body);
            buttons = {tx(w.add_mode ? T_BTN_OK : T_BTN_PLAY)};
            break;
        }
    }
    if (w.step != Step::Busy) {
        put(v->status, sizeof(v->status), w.status);
        v->status_kind = w.status_kind;
    }
    v->button_count = (int)std::min<std::size_t>(buttons.size(), 3);
    for (int i = 0; i < v->button_count; ++i) put(v->buttons[i], sizeof(v->buttons[i]), buttons[(std::size_t)i]);
}

extern "C" void pvz2_setup_press(int index) {
    Wizard &w = wz();
    Step step;
    {
        std::lock_guard<std::mutex> lk(w.mu);
        step = w.step;
    }
    switch (step) {
        case Step::Welcome: {
            std::lock_guard<std::mutex> lk(w.mu);
            if (index == 0) w.step = Step::Game;
            else w.result = -1;
            set_status(w, 0, "");
            break;
        }
        case Step::Game: {
            if (index != 0) {
                std::lock_guard<std::mutex> lk(w.mu);
                if (w.add_mode) w.result = -1;
                else w.step = Step::Welcome;
                set_status(w, 0, "");
                break;
            }
#ifdef _WIN32
            const std::string apk = open_file_dialog(T_DLG_APK, T_FILTER_APK, L"*.apk;*.xapk;*.apkm;*.zip", L"apk", "");
#else
            const std::string apk = open_file_dialog(T_DLG_APK, T_FILTER_APK, "*.apk *.xapk *.apkm *.zip", "", "");
#endif
            if (apk.empty()) {
                report_missing_dialog(w);
                break;
            }
            std::lock_guard<std::mutex> lk(w.mu);
            const std::u8string dir = u8path(apk).parent_path().u8string();
            w.apk_dir.assign(dir.begin(), dir.end());
            g_job_path = apk;
            set_status(w, 0, "");
            start_job(w, T_READING, job_read_archive);
            break;
        }
        case Step::Data: {
            bool anyway = false;
            std::string apk_dir;
            {
                std::lock_guard<std::mutex> lk(w.mu);
                anyway = !w.anyway_obb.empty();
                apk_dir = w.apk_dir;
                if (index == 2) {
                    w.step = Step::Game;
                    w.anyway_obb.clear();
                    set_status(w, 0, "");
                    break;
                }
                if (anyway && index == 0) {
                    g_job_path = w.anyway_obb;
                    w.anyway_obb.clear();
                    set_status(w, 0, "");
                    start_job(w, T_COPYING, job_copy_obb);
                    break;
                }
                if (!anyway && index == 1) {
                    set_status(w, 0, "");
                    start_job(w, T_ADB_LOOKING, job_adb_pull);
                    break;
                }
            }
            /* Choose an OBB (or another one). */
#ifdef _WIN32
            const std::string obb = open_file_dialog(T_DLG_OBB, T_FILTER_OBB, L"*.obb", L"obb", apk_dir);
#else
            const std::string obb = open_file_dialog(T_DLG_OBB, T_FILTER_OBB, "*.obb", "", apk_dir);
#endif
            if (obb.empty()) {
                report_missing_dialog(w);
                break;
            }
            std::lock_guard<std::mutex> lk(w.mu);
            w.anyway_obb.clear();
            bool unknown = false;
            if (accept_obb(w, obb, &unknown)) {
                if (w.package.empty()) w.package = package_from_name(obb);
                g_job_path = obb;
                set_status(w, 0, "");
                start_job(w, T_COPYING, job_copy_obb);
            } else if (unknown) {
                if (w.package.empty()) w.package = package_from_name(obb);
                w.anyway_obb = obb;
            }
            break;
        }
        case Step::Steam: {
            /* Writes Steam's shortcuts file: quick, done here. */
            char said[512] = "";
            pvz2_steam_shortcut_answer(index == 0, said, (int)sizeof(said), nullptr);
            const bool ach = pvz2_millennium_should_ask();
            std::lock_guard<std::mutex> lk(w.mu);
            if (said[0]) w.notes += std::string(w.notes.empty() ? "" : "\n") + said;
            w.step = ach ? Step::Achievements : Step::Done;
            break;
        }
        case Step::Achievements: {
            if (index != 0) {
                pvz2_millennium_answer(0, nullptr, 0, nullptr);
                std::lock_guard<std::mutex> lk(w.mu);
                w.step = Step::Done;
                break;
            }
            std::lock_guard<std::mutex> lk(w.mu);
            start_job(w, T_INSTALLING_PLUGIN, job_install_plugin);
            break;
        }
        case Step::Popup: {
            if (index == 0) pvz2_config_update_achievement_notifications(0);
            std::lock_guard<std::mutex> lk(w.mu);
            w.step = Step::Done;
            break;
        }
        case Step::Done: {
            std::lock_guard<std::mutex> lk(w.mu);
            w.result = 1;
            break;
        }
        case Step::Busy: break;
    }
}

extern "C" int pvz2_setup_result(char *ver_out, int cap) {
    Wizard &w = wz();
    std::lock_guard<std::mutex> lk(w.mu);
    if (w.result != 0 && w.worker.joinable() && w.step != Step::Busy) w.worker.join();
    if (w.result == 1 && ver_out && cap > 0) SDL_strlcpy(ver_out, w.installed.c_str(), (std::size_t)cap);
    return w.result;
}

extern "C" int pvz2_setup_is_busy(void) {
    Wizard &w = wz();
    std::lock_guard<std::mutex> lk(w.mu);
    return w.step == Step::Busy ? 1 : 0;
}
