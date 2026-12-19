#include <pvz2native/discord_welcome.h>

#include <pvz2native/cloud_save.h>
#include <pvz2native/config.h>
#include <pvz2native/log.h>

#include <atomic>
#include <cstring>

namespace pvz2native {
namespace discord_welcome {
namespace {

std::atomic<bool> g_clicked{false};

struct Texts {
    const char *locale;
    const char *offer, *waiting, *linked, *change;
};
constexpr Texts kTexts[] = {
    {"en", "Cloud saves and friends", "Continue in your browser", "Connected: ", "Change account"},
    {"es", "Partida en la nube y amigos", "Sigue en el navegador", "Conectado: ", "Cambiar cuenta"},
    {"fr", "Sauvegarde en ligne et amis", "Continuez dans le navigateur", "Connecté : ", "Changer de compte"},
    {"de", "Cloud-Speicher und Freunde", "Weiter im Browser", "Verbunden: ", "Konto wechseln"},
    {"it", "Salvataggi cloud e amici", "Continua nel browser", "Connesso: ", "Cambia account"},
    {"pt", "Save na nuvem e amigos", "Continue no navegador", "Conectado: ", "Trocar conta"},
};

const Texts &texts() {
    const char *loc = pvz2_config() ? pvz2_config()->user_locale : "";
    for (const Texts &t : kTexts)
        if (std::strncmp(loc, t.locale, 2) == 0) return t;
    return kTexts[0];
}

const Pvz2CloudConfig *cloud() {
    pvz2_cloud_init();
    return pvz2_cloud_config();
}

}  // namespace

bool text_for_key(const std::string &key, std::string &text) {
    if (key == "FACEBOOK") {
        text = "DISCORD";
        return true;
    }
    if (key == "FACEBOOK_CONNECT_WITH_FRIENDS") {
        const Pvz2CloudConfig *c = cloud();
        if (pvz2_cloud_is_auth_in_progress()) text = texts().waiting;
        else if (c->auth_discord_id[0]) text = texts().linked + std::string(c->auth_discord_name[0] ? c->auth_discord_name : "Discord");
        else text = texts().offer;
        return true;
    }
    if (key == "FACEBOOK_LOGIN" && cloud()->auth_discord_id[0]) {
        text = texts().change;
        return true;
    }
    return false; /* not linked: the game's own "Log in" */
}

void clicked() { g_clicked.store(true); }

std::uint32_t state() { return cloud()->auth_discord_id[0] ? 2u : 1u; }

}  // namespace discord_welcome
}  // namespace pvz2native

/* Main thread, once per frame (config_screen.cpp). */
extern "C" void pvz2_discord_welcome_tick(void) {
    using namespace pvz2native;
    if (!discord_welcome::g_clicked.exchange(false)) return;
    pvz2_log("[welcome] Discord sign-in opened in the browser");
    pvz2_cloud_start_discord_auth(pvz2_config() ? pvz2_config()->user_locale : nullptr);
}
