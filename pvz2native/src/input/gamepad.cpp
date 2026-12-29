#include "pvz2native/input/gamepad.h"
#include <pvz2native/log.h>

#include "pvz2native/config.h"
#include "pvz2native/config_screen.h"
#include "pvz2native/achievements.h"
#include "pvz2native/friends_screen.h"
#include "pvz2native/jukebox_screen.h"
#include "pvz2native/game/sandbox.h"
#include "pvz2native/input/input_queue.h"
#include "pvz2native/surface.h"
#include "pvz2native/game/symbols.h"
#include "pvz2native/host_files.h"
#include "gamepad_icons.h"

/* main.c: hides / shows the mouse pointer over the game window. */
extern "C" void pvz2_host_set_pointer_hidden(int hidden);

#include <glad/gl.h>

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <mutex>
#include <vector>

namespace {

enum class MenuId : int {
    Top = 0,
    Left = 1,
    Bottom = 2,
    Board = 3,
    Count = 4,
};

enum class DpadDir : int { None = 0, Up, Down, Left, Right };

struct FocusPoint {
    std::string name;
    float nx = 0.0f;
    float ny = 0.0f;
    MenuId menu = MenuId::Top;
    int row = 0;
    int col = 0;
};

struct DragGestureState {
    bool active = false;
    int step = 0;
    int start_x = 0;
    int start_y = 0;
    int end_x = 0;
    int end_y = 0;
    bool horizontal = false;
};

static const int kDragRepeats = 6;
static const int kDragBorderPad = 10;
static const float kDragCooldownSec = 0.10f;
static const float kDpadRepeatInitialSec = 0.18f;
static const float kDpadRepeatMinSec = 0.14f;
static const float kDpadRepeatAccelSec = 0.010f;
/* Lawn mode: how long the box waits after the seed chooser's card panel appears. */
static const float kChooserSettleSec = 0.3f;
/* Level objectives / info dialogs: the "Continue" button, at the centre and this fraction of the height. */
static const float kDialogContinueY = 0.7935f;
/* Pause menu ("Game paused": objective box, music/effects sliders, a row of buttons along the bottom), measured
 * at 1920x1080, in fractions of the screen height. The buttons are save & quit, retry and resume; the endless
 * zones have no retry. Where each one is across the screen is read from the frame. */
static const float kPauseButtonY = 0.8824f;
static const float kPauseButtonH = 0.075f;
/* 4.5.2's pause menu has no objective box: a plain brown panel (0.42..0.70 of the height) with the same
 * buttons, higher up. */
static const float kPauseButtonY452 = 0.752f;
/* The music and effects sliders: their rows (fractions of the height) in each layout, the track from the centre
 * (units of the height; the green fill starts at its left end), and how far the knob sits past the fill's end. */
static const float kSliderY661[2] = {0.685f, 0.755f}, kSliderY452[2] = {0.553f, 0.622f};
static const float kSliderLeft = -0.0815f, kSliderRight = 0.292f, kKnobPastFill = 0.027f;
static const float kSliderStep = 0.040f; /* one press: about a tenth of the track */
/* Zen Garden: 4 x 3 pots on the greenhouse tables (x from the centre in heights, y fractions of the height),
 * and its buttons (measured at 1920x1080). */
static const float kZenPotDx[4] = {-0.335f, -0.111f, 0.106f, 0.324f};
static const float kZenPotY[3] = {0.398f, 0.593f, 0.796f};
static const float kZenPotSize = 0.19f;
/* The selection box: a little above the pot's centre and shorter than wide, so it stays off the timer and the
 * gem button under growing pots. */
static const float kZenBoxDy = -0.025f, kZenBoxH = 0.16f;
/* A growing pot's gem "speed up" button, from the pot's centre (heights). */
static const float kZenGemDx = 0.068f, kZenGemDy = 0.083f;
static const float kZenBackX = 0.065f, kZenAlmanacX = 0.182f, kZenVaseX = 0.417f, kZenTopY = 0.051f; /* x: heights */
static const float kZenShopFromRight = 0.083f, kZenShopY = 0.069f, kZenShovelFromRight = 0.088f, kZenShovelY = 0.926f;
/* Main menu news carousel (EA's, 6.6.1): centred, its picture 0.285..0.632 of the height and 1.01 heights wide.
 * The right stick swipes it by this much of the height each way from the centre. */
static const float kCarouselY = 0.458f, kCarouselSwipeH = 0.35f;
static const float kCarouselHalfW = 0.505f, kCarouselBottom = 0.632f;

class GamepadModule {
public:
    void init(SDL_Window *window, int use_43);
    void shutdown();
    void reload();
    int handle_event(const SDL_Event *e);
    void tick(float dt_sec);

private:
    void try_open_controller();
    void rebuild_focus_points();
    void rebuild_bind_map();
    void refresh_config();

    MenuId classify_shortcut_menu(const char *name) const;
    const FocusPoint *find_board_cell(int row, int col) const;
    void get_default_menu_pos(MenuId menu, int *wx, int *wy) const;
    void goto_menu(MenuId target);
    void dpad_jump(DpadDir dir);
    void set_focus_index(int idx);
    int find_nearest_focus(float nx, float ny, MenuId only_menu, bool filter_menu) const;
    int find_focus_by_name(const char *name) const;
    void on_button_a_press();
    void on_button_a_release();
    void tap_bind(const char *bind_name);
    void inject_touch_down_at_cursor();
    void inject_touch_up_at_cursor();
    void inject_ui_mouse_down_at_cursor();
    void inject_ui_mouse_up_at_cursor();
    void warp_cursor(int wx, int wy);
    void norm_to_window(float nx, float ny, int *wx, int *wy) const;
    void cursor_to_norm(float *nx, float *ny) const;
    int map_window_to_touch(int wx, int wy, int *tx, int *ty) const;
    int map_norm_to_touch(float nx, float ny, int *tx, int *ty) const;
    void clamp_to_window(int *wx, int *wy) const;

    int handle_controller_button(const SDL_Event *e);
    DpadDir dpad_from_button(Uint8 button) const;
    void on_dpad_press(DpadDir dir);
    void on_dpad_release(DpadDir dir);
    void tick_left_stick(float dt_sec);
    void tick_right_stick(float dt_sec);
    void tick_right_stick_ui(float dt_sec);
    void tick_triggers();
    void tick_dpad_repeat(float dt_sec);

    /* Lawn mode (in a level): see the block comment above GamepadModule::grid_active. */
public:
    void draw(SDL_Window *window);
    void draw_focus_overlay(float x, float y, float w, float h, float ref_h);
    void request_rumble(float low, float high, unsigned ms);

private:
    bool grid_active() const;
    int handle_grid_button(SDL_GameControllerButton button, bool down);
    void nav_step(DpadDir dir);
    void grid_move(DpadDir dir);
    void tick_grid(float dt_sec);
    void tick_aim_trigger(float dt_sec);
    void tick_pending_taps(float dt_sec);
    void tick_rumble();
    void grid_cell_norm(float *nx, float *ny) const;
    void grid_tile_size_norm(float *tw, float *th) const;
    bool level_active() const;
    bool chooser_active() const;
    float aspect() const;
    int bank_slots() const;
    void bank_slot_center(int slot, bool conveyor, float *nx, float *ny) const;
    void bank_packet_size_px(float H, float *pw, float *ph) const;
    void chooser_cell_center(float *nx, float *ny) const;
    void chooser_move(DpadDir dir);
    int handle_chooser_button(SDL_GameControllerButton button, bool down);
    void tick_chooser(float dt_sec);
    void tick_stick_steps(float dt_sec, void (GamepadModule::*step)(DpadDir));
    void queue_touch(float delay_sec, int type, float nx, float ny);
    void queue_scroll_drag(float from_ny, float to_ny, float nx);
    void queue_swipe(float from_nx, float to_nx, float ny);
    bool menu_active() const;
    int current_mode() const;   /* 0 none, 1 level, 2 seed chooser */
    int game_mode() const;      /* the same, whatever device is in use */
    void probe_screen(SDL_Window *window);
    void probe_conveyor(SDL_Window *window);
    bool dialog_active() const;
    bool pause_menu_active() const;
    void pause_move(DpadDir dir);
    /* The game's own windows outside levels (travel log, settings, "use upgrade?"...): see probe_modal. */
    struct ModalTarget {
        int kind;         /* 0 purple button, 1 red close X, 2 slider, 3 orange "Cancel" */
        float x0, y0, x1, y1; /* box, fractions of the width / height */
        float knob;       /* sliders: the knob's x (fraction of the width) */
    };
    std::vector<ModalTarget> modal_targets_;
    bool modal_up_ = false;
    /* The window is a "are you sure?" over the pause menu (the box walks its buttons); other windows
     * (settings, travel log...) are left to the free cursor, like the rest of the menus. */
    bool modal_board_ = false;
    Uint32 pause_seen_ms_ = 0; /* last time the pause menu was on screen */
    int modal_focus_ = 0;
    float modal_focus_x_ = 0.5f, modal_focus_y_ = 0.5f;
    Uint32 modal_probe_ms_ = 0;
    std::vector<unsigned char> modal_buf_;
    void probe_modal(SDL_Window *window);
    bool modal_active() const;
    const ModalTarget *modal_back() const;
    void modal_move(DpadDir dir);
    int handle_modal_button(SDL_GameControllerButton button, bool down);
    void pause_slider_step(int slider, int dir);
    bool zen_active() const;
    void zen_move(DpadDir dir);
    int handle_zen_button(SDL_GameControllerButton button, bool down);
    void pause_button_center(int i, float *nx, float *ny) const;
    int pause_resume() const { return std::max(0, pause_btn_n_ - 1); } /* the button that goes on playing */
    bool map_active() const;
    std::string bound_action(SDL_GameControllerButton button) const;
    void lawn_action(const std::string &action);
    void activate_power(int n);
    float chooser_upgrade_x() const;
    float chooser_zen_x() const;
    int handle_map_button(SDL_GameControllerButton button, bool down);
    void tick_map_triggers();
    bool grid_ready() const;    /* active and past the intro wait */
    void tick_bank_right_stick(float dt_sec);
    void bank_step(int step);
    float right_edge_nx(float from_right_h) const;
    void queue_tap(float delay_sec, float nx, float ny);
    void queue_tap_bind(float delay_sec, const char *name);
    void sweep_tile_for_pickups();
    /* Minigames (see the comment above bank_shown). */
    bool bank_shown() const;
    bool swap_mode() const;
    bool bare_board() const;
    int max_grid_col() const;
    int min_grid_col(int row);
    void drop_pending_taps();
    void queue_tile_drag(int row, int col, DpadDir dir);
    void tick_cart_finger(float dt_sec);
    void buy_upgrade();
    void note_controller_used();
    bool ensure_icon_texture();
    bool port_menu_button(Uint32 type);
public:
    bool pointing() const { return panel_pointer_; }
    bool in_use() const { return controller_mode_ && controller_ready(); }
    bool draw_prompt(int icon, float cx, float cy, float h);
private:
    void draw_icon(int icon, float cx, float cy, float h) const;
    void draw_corner_box(float x, float y, float w, float h, int style, float pulse, float H) const;
    void draw_seed_frame(float x, float y, float w, float h, float pulse, float H) const;
    void draw_arrow(int icon, float tip_x, float tip_y, float sz, bool left) const;
    void draw_dir_arrow(DpadDir dir, float cx, float cy, float sz) const;
    void rumble_now(float low, float high, unsigned ms);
    void start_drag_gesture(int dir_x, int dir_y);
    void process_drag_gesture();
    void apply_border_pad(int touch_w, int touch_h, int *x, int *y) const;

    bool is_our_controller_instance(SDL_JoystickID instance_id) const;
    bool controller_ready() const;
    bool overlay_open() const;
    bool port_panel_open() const;
    bool panel_pointer_ = false; /* the stick is aiming the pointer in one of those panels */
    bool panel_was_open_ = false;

    SDL_Window *window_ = nullptr;
    SDL_GameController *controller_ = nullptr;
    int use_43_ = 0;
    int enabled_ = 0;
    int port_ = 0;
    float stick_speed_ = 1.6f;
    float stick_deadzone_ = 0.25f;
    float trigger_threshold_ = 0.50f;

    int cursor_x_ = 0;
    int cursor_y_ = 0;
    bool a_held_ = false;
    bool a_touch_down_ = false; /* ...and that press put a finger on the game */
    bool a_held_was_snap_ = false;
    MenuId active_menu_ = MenuId::Board;
    int current_focus_ = -1; /* index into focus_points_; source of truth for D-pad */
    bool snap_nav_ = false;  /* true after D-pad / shoulder menu jump; cleared by left stick */
    int menu_last_focus_[static_cast<int>(MenuId::Count)];
    int menu_last_x_[static_cast<int>(MenuId::Count)] = {};
    int menu_last_y_[static_cast<int>(MenuId::Count)] = {};
    bool menu_visited_[static_cast<int>(MenuId::Count)] = {};

    std::vector<FocusPoint> focus_points_;
    std::unordered_map<SDL_GameControllerButton, std::string> bind_by_button_;

    DpadDir dpad_held_ = DpadDir::None;
    float dpad_repeat_timer_ = 0.0f;
    float dpad_repeat_interval_ = kDpadRepeatInitialSec;

    bool l2_prev_ = false;
    bool r2_prev_ = false;
    float drag_cooldown_ = 0.0f;
    DragGestureState drag_;

    /* Lawn mode state */
    bool controller_mode_ = false;  /* last input came from the controller (mouse/keyboard clears it) */
    Uint32 ignore_mouse_until_ = 0; /* our own cursor warps produce motion events; not the player */
    bool aiming_ = false;           /* RT picked a plant that waits for a target (Banana Launcher...) */
    int aim_row_ = 0, aim_col_ = 0;
    float aim_timer_ = 0.0f;
    bool rt_prev_ = false;
    unsigned icon_tex_ = 0;
    bool grid_enabled_ = true;   /* R3 switches between lawn mode and the free cursor */
    bool grid_was_active_ = false;
    int grid_rows_ = 0, grid_cols_ = 0;
    int grid_row_ = 3, grid_col_ = 1;
    bool mower_held_ = false; /* A is holding a finger on a lawn mower (launch = press and hold) */
    float mower_hold_x_ = 0.0f, mower_hold_y_ = 0.0f;
    Uint32 mower_hold_ms_ = 0;
    bool swap_grab_ = false;      /* Beghouled: A holds the box's plant, the next direction swaps it */
    bool tile_power_ = false;     /* Beghouled: the shovel power-up waits for A on a tile */
    bool cart_rt_ = false;        /* RT is down on a minecart: a direction drags it, letting go aims as usual */
    bool cart_moved_ = false;
    bool cart_finger_ = false;    /* the finger that drags the cart is down, at cart_x_ / cart_y_ */
    float cart_x_ = 0.0f, cart_y_ = 0.0f;
public:
    /* Whether the player owns the store's mower upgrade, learnt from the game (see mower_column_allowed). */
    int mower_owned_ = -2; /* -2 not loaded yet, -1 unknown, 0 no, 1 yes */
    void set_mower_owned(int v);
    bool mower_column_allowed();
    void tick_mower_learning();
private:
    /* The lawn as a straight grid fitted to the [board] cells: x = ax + bx*col, y = ay + by*row. The
     * configured points are rounded to two decimals, so their spacing wobbles by a few pixels; the fit
     * gives evenly spaced tile centres and the true tile size. */
    float grid_ax_ = 0.0f, grid_bx_ = 0.07f, grid_ay_ = 0.0f, grid_by_ = 0.15f;
    int seed_slot_ = 1;          /* 1..8, 0 = none */
    float sweep_timer_ = 0.0f;
    DpadDir stick_dir_ = DpadDir::None;
    float stick_repeat_timer_ = 0.0f;
    float stick_repeat_interval_ = kDpadRepeatInitialSec;
    struct PendingTap {
        float delay;
        int type; /* PVZ2_TOUCH_DOWN / _MOVE / _UP, or -1 for a whole tap */
        float nx, ny;
        bool pickup = false;
    };
    std::vector<PendingTap> pending_taps_;
    bool tap_finger_down_ = false; /* the queue has put a finger down and not lifted it yet */
    int tap_finger_x_ = 0, tap_finger_y_ = 0;

    /* Seed chooser: column 0 is the seed bank on the left, columns 1..5 the cards; rows are screen rows
     * (the card list scrolls under the box when it goes past the top or bottom). */
    bool chooser_was_active_ = false;
    int chooser_col_ = 1, chooser_row_ = 1;

    /* The box waits a moment after a level or the chooser comes up: the camera is still panning over the
     * lawn, and "Ready, set, plant" plays. */
    int mode_ = 0;
    float intro_wait_ = 0.0f;

    /* What is on screen, read back from the frame every ~120 ms (see probe_screen): the rows of seed cards
     * currently visible in the chooser (centres, fractions of the height) and whether a dialog such as the
     * level objectives is up. */
    std::vector<float> chooser_rows_;
    bool chooser_panel_ = false;
    /* The rows only change once two probes in a row agree (a card being dragged, the list scrolling or an
     * animation in front of the panel made the box jump), and the panel is only lost after a few misses. */
    std::vector<float> chooser_cand_;
    int chooser_cand_n_ = 0, chooser_miss_ = 0;
    bool dialog_up_ = false;
    /* The pause menu is on screen (read from the frame too: the board's own pause flag is not always seen).
     * The lawn overlay hides and the D-pad walks its buttons, left to right; the last one is always resume. */
    bool pause_up_ = false;
    bool pause_was_active_ = false;
    int pause_focus_ = 0;
    int pause_layout_ = 0; /* 0: 6.6.1's menu (objective box), 1: 4.5.2's (brown panel only) */
    int pause_row_ = 2;    /* 0: music slider, 1: effects slider, 2: the buttons */
    /* The buttons as found on screen (centre x as a fraction of the width, width in heights): their number, size
     * and place change between screens ("Save and quit" in a level, "Exit to map" in the seed chooser, no retry
     * in the endless zones...). Two or three while pause_up_. */
    int pause_btn_n_ = 0;
    float pause_btn_cx_[3] = {}, pause_btn_w_[3] = {};
    float pause_knob_x_[2] = {-1.0f, -1.0f}; /* the sliders' knobs (fractions of the width), -1 = unknown */
    int zen_row_ = 0, zen_col_ = 0;
    bool zen_card_[3][4] = {};     /* the pot shows a boost card (yellow, bottom right): A taps the card */
    bool zen_gem_[3][4] = {};      /* the pot shows its gem "speed up" button (purple, below the pot) */
    bool zen_bee_ = false;         /* the bee is flying over the tables, at (zen_bee_x_, zen_bee_y_) */
    float zen_bee_x_ = 0.0f, zen_bee_y_ = 0.0f;
    bool zen_rt_prev_ = false;
    bool zen_loaded_ = false;      /* the garden is on screen (its green back arrow), not the loading screen */
    /* The bee as last read, its speed (fractions per second) and where its prompt is drawn now (eased). */
    Uint32 zen_bee_ms_ = 0, zen_bee_draw_ms_ = 0;
    float zen_bee_vx_ = 0.0f, zen_bee_vy_ = 0.0f, zen_bee_dx_ = -1.0f, zen_bee_dy_ = 0.0f;
    float carousel_cooldown_ = 0.0f; /* main menu: time until a held right stick swipes again */
    Uint32 probe_ms_ = 0;
    std::vector<unsigned char> probe_buf_;
    bool last_stand_started_ = false;
    /* Power-ups: Back picks one (1..3, 0 = none), A uses it; while one is active A taps the box's tile. */
    int power_sel_ = 0;
    bool power_active_ = false; /* a power-up is running: the free cursor aims it (see activate_power) */
    float power_timer_ = 0.0f;
    int pointer_hidden_ = -1;   /* last state sent to pvz2_host_set_pointer_hidden (-1 = never) */
    bool event_banner_ = false; /* world map: the "Play event" banner is showing */
    bool chooser_coin_up_ = false; /* 6.6.1 seed chooser: the purple coin "upgrade" button is showing */
    bool chooser_gem_up_ = false;  /* ... and the green gem one */
    const char *focus_version_ = nullptr; /* game version the focus points were built for */
    /* Prompts fade in a moment after the screen changes, once the game's own transition has played. */
    int draw_scene_ = 0;
    /* The game dims the screen before a window slides in (level objectives, "are you sure?"...): a coarse
     * grid of the frame's brightness against a slowly fading reference; much of it darker = dimmed. */
    float dim_ref_[96] = {};
    bool dim_ref_ok_ = false;
    bool screen_dim_ = false;
    Uint32 draw_scene_ms_ = 0;
    float draw_alpha_ = 1.0f;
    bool map_loaded_ = false;   /* world map: its buttons are on screen (not the loading screen) */
    bool chooser_lt_prev_ = false, chooser_rt_prev_ = false;

    /* Conveyor belt: the chosen packet is a position along the belt (fraction of the screen height), not a
     * slot, so it can follow a packet that is still moving; the right stick slides it. */
    float conveyor_y_ = 0.0f;
    bool conveyor_sliding_ = false;
    /* Live packet centres (fractions of the height, top to bottom), read every frame by probe_conveyor
     * from the silver left/right borders of the seed cards before the controller overlay is drawn. */
    std::vector<float> belt_packets_;
    std::vector<unsigned char> belt_buf_l_, belt_buf_r_;
    Uint32 belt_last_ms_ = 0;
    int belt_lost_frames_ = 0;
    bool nearest_belt_packet(float y, float max_dist, float *out) const;
    bool lt_prev_ = false;
    DpadDir rstick_dir_ = DpadDir::None;
    float rstick_timer_ = 0.0f;
    float rstick_interval_ = kDpadRepeatInitialSec;

    /* Rumble may be requested from a guest thread (sound hook); it is applied on the next tick. */
    std::mutex rumble_mu_;
    float rumble_low_ = 0.0f, rumble_high_ = 0.0f;
    unsigned rumble_ms_ = 0;
    Uint32 rumble_until_ = 0;
    float rumble_playing_ = 0.0f;
};

GamepadModule g_gamepad;
std::atomic<Uint32> g_mower_sound_ms{0}; /* when the game last played a mower launch sound */

/* The store's mower upgrade (hold a mower to launch it): the save keeps upgrades as ids the port cannot tell
 * apart, so the controller learns it from the game. Unknown: the selector may go onto the mowers; holding A on
 * one that launches (its sound plays) means the upgrade is owned; holding 2.5 s with nothing means it is not,
 * and the mower column closes. Opening the store forgets a "not owned" (it may have just been bought).
 * Remembered in userdata/gamepad_mowers.txt; [gamepad] manual_mowers = 1 forces it on. */
static const char *kMowerFile = "userdata/gamepad_mowers.txt";

void GamepadModule::set_mower_owned(int v) {
    if (mower_owned_ == v) return;
    mower_owned_ = v;
    if (v < 0) {
        pvz2native::host_files::write(kMowerFile, {});
    } else {
        const char c = v ? '1' : '0';
        pvz2native::host_files::write(kMowerFile, std::vector<std::uint8_t>{static_cast<std::uint8_t>(c)});
    }
    pvz2_log("[gamepad] mower upgrade: %s", v > 0 ? "owned" : v == 0 ? "not owned" : "unknown");
}

bool GamepadModule::mower_column_allowed() {
    if (pvz2_config()->gamepad_manual_mowers) return true;
    if (mower_owned_ == -2) {
        const std::vector<std::uint8_t> d = pvz2native::host_files::read(kMowerFile);
        mower_owned_ = d.empty() ? -1 : (d[0] == '1' ? 1 : d[0] == '0' ? 0 : -1);
    }
    return mower_owned_ != 0;
}

void GamepadModule::tick_mower_learning() {
    if (pvz2_game_in_store()) {
        if (mower_owned_ == 0) set_mower_owned(-1);
        return;
    }
    if (mower_held_) {
        /* Holding a mower: the longer it is held, the harder the controller shakes (full after ~1.5 s). */
        const float held = (SDL_GetTicks() - mower_hold_ms_) * 0.001f;
        const float k = std::min(1.0f, 0.15f + held / 1.5f * 0.85f);
        request_rumble(0.75f * k, k, 120);
    }
    if (!mower_held_ || pvz2_config()->gamepad_manual_mowers) return;
    const Uint32 now = SDL_GetTicks(), heard = g_mower_sound_ms.load();
    if (heard != 0 && heard >= mower_hold_ms_) {
        set_mower_owned(1);
    } else if (now - mower_hold_ms_ > 2500 && mower_owned_ != 1) {
        /* Held on the mower and nothing launched: no upgrade. Lift the finger and leave the mower column. */
        set_mower_owned(0);
        queue_touch(0.0f, PVZ2_TOUCH_UP, mower_hold_x_, mower_hold_y_);
        mower_held_ = false;
        if (grid_col_ == 0) grid_col_ = 1;
        rumble_now(0.0f, 0.10f, 40);
    }
}

static float axis_to_float(Sint16 v) {
    const float denom = 32767.0f;
    return std::max(-1.0f, std::min(1.0f, static_cast<float>(v) / denom));
}

static float trigger_to_float(Sint16 v) {
    return std::max(0.0f, std::min(1.0f, static_cast<float>(v) / 32767.0f));
}

static float clamp01(float v) {
    return std::max(0.0f, std::min(1.0f, v));
}

static SDL_GameControllerButton button_name_to_sdl(const char *name) {
    if (!name || name[0] == '\0') return static_cast<SDL_GameControllerButton>(-1);
    if (SDL_strcasecmp(name, "start") == 0) return SDL_CONTROLLER_BUTTON_START;
    if (SDL_strcasecmp(name, "back") == 0) return SDL_CONTROLLER_BUTTON_BACK;
    if (SDL_strcasecmp(name, "b") == 0) return SDL_CONTROLLER_BUTTON_B;
    if (SDL_strcasecmp(name, "x") == 0) return SDL_CONTROLLER_BUTTON_X;
    if (SDL_strcasecmp(name, "y") == 0) return SDL_CONTROLLER_BUTTON_Y;
    if (SDL_strcasecmp(name, "l3") == 0) return SDL_CONTROLLER_BUTTON_LEFTSTICK;
    if (SDL_strcasecmp(name, "r3") == 0) return SDL_CONTROLLER_BUTTON_RIGHTSTICK;
    if (SDL_strcasecmp(name, "a") == 0) return SDL_CONTROLLER_BUTTON_A;
    if (SDL_strcasecmp(name, "guide") == 0) return SDL_CONTROLLER_BUTTON_GUIDE;
    return static_cast<SDL_GameControllerButton>(-1);
}

bool GamepadModule::controller_ready() const {
    return enabled_ != 0 && controller_ != nullptr;
}

bool GamepadModule::overlay_open() const {
    /* Settings and quit-confirm both report open via this flag; the friends list has its own. */
    return config_screen_is_open() != 0 || friends_screen_is_open() != 0 ||
           port_panel_open();
}

/* The Sandbox and Jukebox panels: they take every button, and A clicks once the stick has moved the pointer. */
bool GamepadModule::port_panel_open() const {
    return pvz2_sandbox_ui_is_open() != 0 || jukebox_screen_is_open() != 0;
}

bool GamepadModule::is_our_controller_instance(SDL_JoystickID instance_id) const {
    if (!controller_) return false;
    SDL_Joystick *joy = SDL_GameControllerGetJoystick(controller_);
    if (!joy) return false;
    return SDL_JoystickInstanceID(joy) == instance_id;
}

void GamepadModule::refresh_config() {
    const pvz2_config_t *cfg = pvz2_config();
    enabled_ = cfg->gamepad_enabled;
    port_ = cfg->gamepad_port;
    stick_speed_ = cfg->gamepad_stick_speed;
    if (stick_speed_ <= 0.0f) stick_speed_ = 1.6f;
    stick_deadzone_ = cfg->gamepad_stick_deadzone;
    if (stick_deadzone_ < 0.0f || stick_deadzone_ > 0.9f) stick_deadzone_ = 0.25f;
    trigger_threshold_ = cfg->gamepad_trigger_threshold;
    if (trigger_threshold_ <= 0.0f) trigger_threshold_ = 0.50f;
}

void GamepadModule::init(SDL_Window *window, int use_43) {
    window_ = window;
    use_43_ = use_43 ? 1 : 0;
    refresh_config();
    rebuild_focus_points();
    rebuild_bind_map();

    pvz2_log("[gamepad] init enabled=%d port=%d stick_speed=%.2f deadzone=%.2f "
                "board_cells=%u binds=%u focus=%zu",
                enabled_, port_, stick_speed_, stick_deadzone_,
                pvz2_config()->board_count, pvz2_config()->gamepad_bind_count,
                focus_points_.size());

    if (window_) {
        SDL_GetMouseState(&cursor_x_, &cursor_y_);
    }

    active_menu_ = MenuId::Board;
    current_focus_ = -1;
    snap_nav_ = false;
    for (int i = 0; i < static_cast<int>(MenuId::Count); ++i) menu_last_focus_[i] = -1;
    std::memset(menu_last_x_, 0, sizeof(menu_last_x_));
    std::memset(menu_last_y_, 0, sizeof(menu_last_y_));
    std::memset(menu_visited_, 0, sizeof(menu_visited_));

    dpad_held_ = DpadDir::None;
    dpad_repeat_timer_ = 0.0f;
    dpad_repeat_interval_ = kDpadRepeatInitialSec;
    l2_prev_ = false;
    r2_prev_ = false;
    drag_cooldown_ = 0.0f;
    drag_ = {};
    a_held_ = false;
    a_held_was_snap_ = false;

    if (!enabled_) {
        pvz2_log("[gamepad] disabled in config ([gamepad] enabled = 0)");
        return;
    }

    try_open_controller();
}

void GamepadModule::shutdown() {
    if (a_held_) on_button_a_release();
    if (controller_) {
        SDL_GameControllerClose(controller_);
        controller_ = nullptr;
    }
    window_ = nullptr;
}

void GamepadModule::reload() {
    const int prev_enabled = enabled_;
    const int prev_port = port_;
    refresh_config();
    rebuild_focus_points();
    rebuild_bind_map();

    /* Only reopen when the selected device / enabled flag changes. Stick
     * speed & deadzone tweaks just need refresh_config above. */
    if (enabled_ == prev_enabled && port_ == prev_port &&
        (controller_ != nullptr || !enabled_)) {
        return;
    }

    if (a_held_) on_button_a_release();
    if (controller_) {
        SDL_GameControllerClose(controller_);
        controller_ = nullptr;
    }
    if (enabled_) try_open_controller();
}

void GamepadModule::try_open_controller() {
    if (!enabled_ || controller_) return;

    SDL_JoystickEventState(SDL_ENABLE);
    SDL_GameControllerEventState(SDL_ENABLE);

    const int n = SDL_NumJoysticks();
    pvz2_log("[gamepad] devices=%d preferred_port=%d", n, port_);
    for (int i = 0; i < n; ++i) {
        const char *name = SDL_JoystickNameForIndex(i);
        const int is_gc = SDL_IsGameController(i) ? 1 : 0;
        pvz2_log("[gamepad]   [%d] \"%s\"%s", i, name ? name : "?",
                    is_gc ? " [GameController]" : " [joystick only]");
    }

    auto try_index = [&](int index) -> bool {
        if (index < 0 || index >= n) return false;
        if (!SDL_IsGameController(index)) return false;
        SDL_GameController *c = SDL_GameControllerOpen(index);
        if (!c) return false;
        if (!SDL_GameControllerGetAttached(c)) {
            SDL_GameControllerClose(c);
            return false;
        }
        controller_ = c;
        const char *name = SDL_GameControllerName(c);
        pvz2_log("[gamepad] using \"%s\" (device index %d)", name ? name : "?", index);
        return true;
    };

    /* 1) Exact device index from config (Xbox wireless receivers often need 1..3). */
    if (try_index(port_)) return;

    /* 2) Treat port as Nth GameController among mapped pads (0 = first GC). */
    int gc_ordinal = 0;
    for (int i = 0; i < n; ++i) {
        if (!SDL_IsGameController(i)) continue;
        if (gc_ordinal == port_ && try_index(i)) return;
        ++gc_ordinal;
    }

    /* 3) First usable GameController on any index. */
    for (int i = 0; i < n; ++i) {
        if (try_index(i)) return;
    }

    pvz2_log("[gamepad] no usable GameController found "
                "(wireless 360: try port=1..3, or check xpad/xboxdrv)");
}

MenuId GamepadModule::classify_shortcut_menu(const char *name) const {
    if (!name) return MenuId::Top;
    if (std::strncmp(name, "plant_", 6) == 0 || std::strcmp(name, "replay") == 0) return MenuId::Left;
    if (std::strcmp(name, "back") == 0 || std::strcmp(name, "almanaq") == 0 ||
        std::strcmp(name, "connect") == 0 || std::strcmp(name, "vasebreaker") == 0 ||
        std::strcmp(name, "zen_garden") == 0 || std::strcmp(name, "speed") == 0 ||
        std::strcmp(name, "pause") == 0) {
        return MenuId::Top;
    }
    if (std::strcmp(name, "plant_food") == 0 || std::strncmp(name, "power_", 6) == 0 ||
        std::strcmp(name, "shovel") == 0) {
        return MenuId::Bottom;
    }
    return MenuId::Top;
}

static bool map_bar_661();

void GamepadModule::rebuild_focus_points() {
    focus_points_.clear();
    const pvz2_config_t *cfg = pvz2_config();

    for (unsigned i = 0; i < cfg->shortcut_count; ++i) {
        const pvz2_shortcut_binding_t *in = &cfg->shortcuts[i];
        FocusPoint fp;
        fp.name = in->name;
        if (use_43_ && in->has_43) {
            fp.nx = in->x43;
            fp.ny = in->y43;
        } else {
            fp.nx = in->x;
            fp.ny = in->y;
        }
        /* 6.6.1 moved the Plant Food leaf to the left of its bar; the default binding is 4.5.2's place. */
        if (!use_43_ && map_bar_661() && std::strcmp(in->name, "plant_food") == 0 && std::fabs(fp.nx - 0.37f) < 0.01f) {
            fp.nx = 0.172f;
            fp.ny = 0.946f;
        }
        fp.menu = classify_shortcut_menu(in->name);
        focus_points_.push_back(fp);
    }

    for (unsigned i = 0; i < cfg->board_count; ++i) {
        const pvz2_board_cell_t *cell = &cfg->board[i];
        FocusPoint fp;
        char buf[64];
        std::snprintf(buf, sizeof(buf), "position_%d_%d", cell->row, cell->col);
        fp.name = buf;
        if (use_43_ && cell->has_43) {
            fp.nx = cell->x43;
            fp.ny = cell->y43;
        } else {
            fp.nx = cell->x;
            fp.ny = cell->y;
        }
        fp.menu = MenuId::Board;
        fp.row = cell->row;
        fp.col = cell->col;
        focus_points_.push_back(fp);
    }

    grid_rows_ = grid_cols_ = 0;
    for (const FocusPoint &fp : focus_points_) {
        if (fp.menu != MenuId::Board) continue;
        grid_rows_ = std::max(grid_rows_, fp.row);
        grid_cols_ = std::max(grid_cols_, fp.col);
    }
    {
        /* Least-squares line through the cells, per axis. */
        double n = 0, sc = 0, sx = 0, scc = 0, scx = 0, sr = 0, sy = 0, srr = 0, sry = 0;
        for (const FocusPoint &fp : focus_points_) {
            if (fp.menu != MenuId::Board) continue;
            n += 1;
            sc += fp.col; sx += fp.nx; scc += (double)fp.col * fp.col; scx += fp.col * (double)fp.nx;
            sr += fp.row; sy += fp.ny; srr += (double)fp.row * fp.row; sry += fp.row * (double)fp.ny;
        }
        const double dc = n * scc - sc * sc, dr = n * srr - sr * sr;
        if (n >= 2 && dc > 0) {
            grid_bx_ = (float)((n * scx - sc * sx) / dc);
            grid_ax_ = (float)((sx - grid_bx_ * sc) / n);
        }
        if (n >= 2 && dr > 0) {
            grid_by_ = (float)((n * sry - sr * sy) / dr);
            grid_ay_ = (float)((sy - grid_by_ * sr) / n);
        }
    }

    current_focus_ = -1;
    snap_nav_ = false;
    for (int i = 0; i < static_cast<int>(MenuId::Count); ++i) menu_last_focus_[i] = -1;
}

void GamepadModule::rebuild_bind_map() {
    bind_by_button_.clear();
    const pvz2_config_t *cfg = pvz2_config();

    for (unsigned i = 0; i < cfg->gamepad_bind_count; ++i) {
        const pvz2_gamepad_bind_t *entry = &cfg->gamepad_binds[i];
        if (!entry->bind_name[0]) continue;
        if (SDL_strcasecmp(entry->bind_name, "NULL") == 0) continue;

        const SDL_GameControllerButton btn = button_name_to_sdl(entry->button);
        if (btn == static_cast<SDL_GameControllerButton>(-1)) continue;
        /* Reserved controls stay in code paths, not remappable here. */
        if (btn == SDL_CONTROLLER_BUTTON_A || btn == SDL_CONTROLLER_BUTTON_BACK ||
            btn == SDL_CONTROLLER_BUTTON_LEFTSHOULDER ||
            btn == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER ||
            btn == SDL_CONTROLLER_BUTTON_DPAD_UP || btn == SDL_CONTROLLER_BUTTON_DPAD_DOWN ||
            btn == SDL_CONTROLLER_BUTTON_DPAD_LEFT || btn == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
            continue;
        }

        bind_by_button_[btn] = entry->bind_name;
    }
}

const FocusPoint *GamepadModule::find_board_cell(int row, int col) const {
    for (const FocusPoint &fp : focus_points_) {
        if (fp.menu == MenuId::Board && fp.row == row && fp.col == col) return &fp;
    }
    return nullptr;
}

void GamepadModule::norm_to_window(float nx, float ny, int *wx, int *wy) const {
    int ww = 0;
    int wh = 0;
    if (window_) SDL_GetWindowSize(window_, &ww, &wh);
    if (ww <= 0) ww = static_cast<int>(pvz2_surface_width());
    if (wh <= 0) wh = static_cast<int>(pvz2_surface_height());

    const float denom_w = (ww > 1) ? static_cast<float>(ww - 1) : 1.0f;
    const float denom_h = (wh > 1) ? static_cast<float>(wh - 1) : 1.0f;
    *wx = static_cast<int>(clamp01(nx) * denom_w + 0.5f);
    *wy = static_cast<int>(clamp01(ny) * denom_h + 0.5f);
}

void GamepadModule::cursor_to_norm(float *nx, float *ny) const {
    int ww = 0;
    int wh = 0;
    if (window_) SDL_GetWindowSize(window_, &ww, &wh);
    if (ww <= 0) ww = static_cast<int>(pvz2_surface_width());
    if (wh <= 0) wh = static_cast<int>(pvz2_surface_height());

    const float denom_w = (ww > 1) ? static_cast<float>(ww - 1) : 1.0f;
    const float denom_h = (wh > 1) ? static_cast<float>(wh - 1) : 1.0f;
    *nx = static_cast<float>(cursor_x_) / denom_w;
    *ny = static_cast<float>(cursor_y_) / denom_h;
}

void GamepadModule::clamp_to_window(int *wx, int *wy) const {
    int ww = 0;
    int wh = 0;
    if (window_) SDL_GetWindowSize(window_, &ww, &wh);
    if (ww <= 0) ww = static_cast<int>(pvz2_surface_width());
    if (wh <= 0) wh = static_cast<int>(pvz2_surface_height());

    if (ww > 0) *wx = std::max(0, std::min(*wx, ww - 1));
    if (wh > 0) *wy = std::max(0, std::min(*wy, wh - 1));
}

void GamepadModule::warp_cursor(int wx, int wy) {
    clamp_to_window(&wx, &wy);
    cursor_x_ = wx;
    cursor_y_ = wy;
    if (window_) {
        ignore_mouse_until_ = SDL_GetTicks() + 120;
        SDL_WarpMouseInWindow(window_, wx, wy);
    }

    /* Keep the guest touch in sync while A is held — D-pad snaps and stick
     * moves both go through here, so drag/hold gestures track the cursor. */
    if (a_held_ && !overlay_open()) {
        int tx = 0;
        int ty = 0;
        if (map_window_to_touch(cursor_x_, cursor_y_, &tx, &ty))
            pvz2_input_push_touch(PVZ2_TOUCH_MOVE, tx, ty);
    }
}

int GamepadModule::map_window_to_touch(int wx, int wy, int *tx, int *ty) const {
    int ww = 0;
    int wh = 0;
    if (window_) SDL_GetWindowSize(window_, &ww, &wh);
    if (ww <= 0) ww = static_cast<int>(pvz2_surface_width());
    if (wh <= 0) wh = static_cast<int>(pvz2_surface_height());

    const float tw = static_cast<float>(pvz2_touch_space_width());
    const float th = static_cast<float>(pvz2_touch_space_height());
    if (ww <= 0 || wh <= 0 || tw <= 0.0f || th <= 0.0f) return 0;
    if (wx < 0 || wy < 0 || wx >= ww || wy >= wh) return 0;

    const float denom_w = (ww > 1) ? static_cast<float>(ww - 1) : 1.0f;
    const float denom_h = (wh > 1) ? static_cast<float>(wh - 1) : 1.0f;
    *tx = static_cast<int>((static_cast<float>(wx) / denom_w) * (tw - 1.0f) + 0.5f);
    *ty = static_cast<int>((static_cast<float>(wy) / denom_h) * (th - 1.0f) + 0.5f);
    return 1;
}

int GamepadModule::map_norm_to_touch(float nx, float ny, int *tx, int *ty) const {
    const float tw = static_cast<float>(pvz2_touch_space_width());
    const float th = static_cast<float>(pvz2_touch_space_height());
    if (tw <= 0.0f || th <= 0.0f) return 0;

    nx = clamp01(nx);
    ny = clamp01(ny);
    *tx = static_cast<int>(nx * (tw - 1.0f) + 0.5f);
    *ty = static_cast<int>(ny * (th - 1.0f) + 0.5f);
    return 1;
}

void GamepadModule::get_default_menu_pos(MenuId menu, int *wx, int *wy) const {
    if (menu == MenuId::Board) {
        if (const FocusPoint *fp = find_board_cell(1, 1)) {
            norm_to_window(fp->nx, fp->ny, wx, wy);
            return;
        }
        for (const FocusPoint &fp : focus_points_) {
            if (fp.menu == MenuId::Board) {
                norm_to_window(fp.nx, fp.ny, wx, wy);
                return;
            }
        }
    } else if (menu == MenuId::Left) {
        for (const FocusPoint &fp : focus_points_) {
            if (fp.menu == MenuId::Left && fp.name == "plant_1") {
                norm_to_window(fp.nx, fp.ny, wx, wy);
                return;
            }
        }
        for (const FocusPoint &fp : focus_points_) {
            if (fp.menu == MenuId::Left) {
                norm_to_window(fp.nx, fp.ny, wx, wy);
                return;
            }
        }
    } else {
        for (const FocusPoint &fp : focus_points_) {
            if (fp.menu == menu) {
                norm_to_window(fp.nx, fp.ny, wx, wy);
                return;
            }
        }
    }

    norm_to_window(0.5f, 0.5f, wx, wy);
}

void GamepadModule::set_focus_index(int idx) {
    if (idx < 0 || idx >= static_cast<int>(focus_points_.size())) return;

    const int from = static_cast<int>(active_menu_);
    menu_last_x_[from] = cursor_x_;
    menu_last_y_[from] = cursor_y_;
    menu_last_focus_[from] = current_focus_;
    menu_visited_[from] = true;

    current_focus_ = idx;
    snap_nav_ = true;
    const FocusPoint &fp = focus_points_[static_cast<size_t>(idx)];
    active_menu_ = fp.menu;

    int wx = 0;
    int wy = 0;
    norm_to_window(fp.nx, fp.ny, &wx, &wy);
    warp_cursor(wx, wy);

    const int to = static_cast<int>(active_menu_);
    menu_visited_[to] = true;
    menu_last_x_[to] = wx;
    menu_last_y_[to] = wy;
    menu_last_focus_[to] = idx;
}

int GamepadModule::find_focus_by_name(const char *name) const {
    if (!name) return -1;
    for (int i = 0; i < static_cast<int>(focus_points_.size()); ++i) {
        if (focus_points_[static_cast<size_t>(i)].name == name) return i;
    }
    return -1;
}

int GamepadModule::find_nearest_focus(float nx, float ny, MenuId only_menu, bool filter_menu) const {
    int best = -1;
    float best_d = 1.0e9f;
    for (int i = 0; i < static_cast<int>(focus_points_.size()); ++i) {
        const FocusPoint &fp = focus_points_[static_cast<size_t>(i)];
        if (filter_menu && fp.menu != only_menu) continue;
        const float dx = fp.nx - nx;
        const float dy = fp.ny - ny;
        const float d = dx * dx + dy * dy;
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

void GamepadModule::goto_menu(MenuId target) {
    const int from = static_cast<int>(active_menu_);
    menu_last_x_[from] = cursor_x_;
    menu_last_y_[from] = cursor_y_;
    menu_last_focus_[from] = current_focus_;
    menu_visited_[from] = true;

    int idx = -1;
    const int to = static_cast<int>(target);
    if (menu_visited_[to] && menu_last_focus_[to] >= 0 &&
        menu_last_focus_[to] < static_cast<int>(focus_points_.size()) &&
        focus_points_[static_cast<size_t>(menu_last_focus_[to])].menu == target) {
        idx = menu_last_focus_[to];
    } else if (target == MenuId::Board) {
        idx = find_focus_by_name("position_1_1");
        if (idx < 0) idx = find_nearest_focus(0.5f, 0.5f, MenuId::Board, true);
    } else if (target == MenuId::Left) {
        idx = find_focus_by_name("plant_1");
        if (idx < 0) idx = find_nearest_focus(0.05f, 0.16f, MenuId::Left, true);
    } else {
        idx = find_nearest_focus(0.5f, 0.5f, target, true);
    }

    if (idx < 0) {
        /* Fallback: any point tagged with that menu. */
        for (int i = 0; i < static_cast<int>(focus_points_.size()); ++i) {
            if (focus_points_[static_cast<size_t>(i)].menu == target) {
                idx = i;
                break;
            }
        }
    }

    if (idx >= 0) {
        set_focus_index(idx);
    } else {
        active_menu_ = target;
        int wx = 0, wy = 0;
        get_default_menu_pos(target, &wx, &wy);
        warp_cursor(wx, wy);
        menu_visited_[to] = true;
        menu_last_x_[to] = wx;
        menu_last_y_[to] = wy;
    }
}

void GamepadModule::dpad_jump(DpadDir dir) {
    if (dir == DpadDir::None || focus_points_.empty()) return;

    /* Navigate from the focused node (exact coords), not the pixel cursor —
     * warping rounds to integers and euclidean-from-cursor caused stuck loops
     * and jumps into the board from the top bar. */
    float cnx = 0.0f;
    float cny = 0.0f;
    int from_idx = current_focus_;
    if (from_idx < 0 || from_idx >= static_cast<int>(focus_points_.size())) {
        cursor_to_norm(&cnx, &cny);
        from_idx = find_nearest_focus(cnx, cny, MenuId::Top, false);
        if (from_idx >= 0) {
            cnx = focus_points_[static_cast<size_t>(from_idx)].nx;
            cny = focus_points_[static_cast<size_t>(from_idx)].ny;
            current_focus_ = from_idx;
            active_menu_ = focus_points_[static_cast<size_t>(from_idx)].menu;
        } else {
            return;
        }
    } else {
        cnx = focus_points_[static_cast<size_t>(from_idx)].nx;
        cny = focus_points_[static_cast<size_t>(from_idx)].ny;
    }

    /* Must move clearly along the pressed axis; heavy penalty on the cross axis
     * so a vertical plant column / horizontal top row wins over diagonal board hits. */
    static const float kEps = 0.015f;
    static const float kCrossWeight = 5.0f;

    int best = -1;
    float best_score = 1.0e9f;

    for (int i = 0; i < static_cast<int>(focus_points_.size()); ++i) {
        if (i == from_idx) continue;
        const FocusPoint &fp = focus_points_[static_cast<size_t>(i)];
        const float dx = fp.nx - cnx;
        const float dy = fp.ny - cny;

        float primary = 0.0f;
        float cross = 0.0f;
        switch (dir) {
            case DpadDir::Left:
                if (dx >= -kEps) continue;
                primary = -dx;
                cross = std::fabs(dy);
                break;
            case DpadDir::Right:
                if (dx <= kEps) continue;
                primary = dx;
                cross = std::fabs(dy);
                break;
            case DpadDir::Up:
                if (dy >= -kEps) continue;
                primary = -dy;
                cross = std::fabs(dx);
                break;
            case DpadDir::Down:
                if (dy <= kEps) continue;
                primary = dy;
                cross = std::fabs(dx);
                break;
            default:
                continue;
        }

        const float score = primary + kCrossWeight * cross;
        if (score < best_score) {
            best_score = score;
            best = i;
        }
    }

    if (best >= 0) set_focus_index(best);
}

void GamepadModule::inject_touch_down_at_cursor() {
    if (window_) SDL_GetMouseState(&cursor_x_, &cursor_y_);
    int tx = 0;
    int ty = 0;
    if (!map_window_to_touch(cursor_x_, cursor_y_, &tx, &ty)) return;
    pvz2_input_push_touch(PVZ2_TOUCH_DOWN, tx, ty);
}

void GamepadModule::inject_touch_up_at_cursor() {
    if (window_) SDL_GetMouseState(&cursor_x_, &cursor_y_);
    int tx = 0;
    int ty = 0;
    if (!map_window_to_touch(cursor_x_, cursor_y_, &tx, &ty)) return;
    pvz2_input_push_touch(PVZ2_TOUCH_UP, tx, ty);
}

void GamepadModule::inject_ui_mouse_down_at_cursor() {
    if (window_) SDL_GetMouseState(&cursor_x_, &cursor_y_);

    SDL_Event down;
    std::memset(&down, 0, sizeof(down));
    down.type = SDL_MOUSEBUTTONDOWN;
    down.button.timestamp = SDL_GetTicks();
    down.button.windowID = window_ ? SDL_GetWindowID(window_) : 0;
    down.button.which = 0;
    down.button.button = SDL_BUTTON_LEFT;
    down.button.state = SDL_PRESSED;
    down.button.clicks = 1;
    down.button.x = cursor_x_;
    down.button.y = cursor_y_;
    if (pvz2_sandbox_ui_is_open())
        pvz2_sandbox_ui_handle_event(&down, window_);
    else if (jukebox_screen_is_open())
        jukebox_screen_handle_event(&down);
    else if (friends_screen_is_open())
        friends_screen_handle_event(&down);
    else if (achievements_screen_is_open())
        achievements_screen_handle_event(&down);
    else
        config_screen_handle_event(&down);
}

void GamepadModule::inject_ui_mouse_up_at_cursor() {
    if (window_) SDL_GetMouseState(&cursor_x_, &cursor_y_);

    SDL_Event up;
    std::memset(&up, 0, sizeof(up));
    up.type = SDL_MOUSEBUTTONUP;
    up.button.timestamp = SDL_GetTicks();
    up.button.windowID = window_ ? SDL_GetWindowID(window_) : 0;
    up.button.which = 0;
    up.button.button = SDL_BUTTON_LEFT;
    up.button.state = SDL_RELEASED;
    up.button.clicks = 1;
    up.button.x = cursor_x_;
    up.button.y = cursor_y_;
    if (pvz2_sandbox_ui_is_open())
        pvz2_sandbox_ui_handle_event(&up, window_);
    else if (jukebox_screen_is_open())
        jukebox_screen_handle_event(&up);
    else if (friends_screen_is_open())
        friends_screen_handle_event(&up);
    else if (achievements_screen_is_open())
        achievements_screen_handle_event(&up);
    else
        config_screen_handle_event(&up);
}

/* A over one of the port's own buttons on the main menu (Sandbox, Jukebox), which the game knows nothing of. */
bool GamepadModule::port_menu_button(Uint32 type) {
    if (window_) SDL_GetMouseState(&cursor_x_, &cursor_y_);
    SDL_Event e;
    std::memset(&e, 0, sizeof(e));
    e.type = type;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.state = type == SDL_MOUSEBUTTONDOWN ? SDL_PRESSED : SDL_RELEASED;
    e.button.x = cursor_x_;
    e.button.y = cursor_y_;
    return pvz2_sandbox_menu_button_event(&e, window_) != 0;
}

void GamepadModule::on_button_a_press() {
    if (a_held_) return;
    a_held_ = true;
    a_held_was_snap_ = snap_nav_ && active_menu_ != MenuId::Board;

    if (overlay_open()) {
        inject_ui_mouse_down_at_cursor();
        return;
    }
    if (port_menu_button(SDL_MOUSEBUTTONDOWN)) return;
    inject_touch_down_at_cursor();
    a_touch_down_ = true;
}

void GamepadModule::on_button_a_release() {
    if (!a_held_) return;
    a_held_ = false;
    if (a_touch_down_) {
        a_touch_down_ = false;
        inject_touch_up_at_cursor();
    } else if (overlay_open()) {
        inject_ui_mouse_up_at_cursor();
        a_held_was_snap_ = false;
        return;
    } else {
        port_menu_button(SDL_MOUSEBUTTONUP);
        return;
    }

    /* Auto-return to the board only after releasing A, and only when the
     * press started from a fixed D-pad / L-R focus (not free analog aim). */
    if (a_held_was_snap_) {
        a_held_was_snap_ = false;
        const int from = static_cast<int>(active_menu_);
        menu_last_focus_[from] = current_focus_;
        menu_last_x_[from] = cursor_x_;
        menu_last_y_[from] = cursor_y_;
        menu_visited_[from] = true;
        goto_menu(MenuId::Board);
    }
}

void GamepadModule::tap_bind(const char *bind_name) {
    if (!bind_name || !bind_name[0]) return;
    if (SDL_strcasecmp(bind_name, "NULL") == 0) return;

    const char *lookup = bind_name;
    if (std::strncmp(bind_name, "bind_", 5) == 0) lookup = bind_name + 5;

    const pvz2_config_t *cfg = pvz2_config();
    const pvz2_shortcut_binding_t *shortcut = nullptr;
    for (unsigned i = 0; i < cfg->shortcut_count; ++i) {
        if (std::strcmp(cfg->shortcuts[i].name, lookup) == 0) {
            shortcut = &cfg->shortcuts[i];
            break;
        }
    }
    if (!shortcut) return;

    float nx = 0.0f;
    float ny = 0.0f;
    if (use_43_ && shortcut->has_43) {
        nx = shortcut->x43;
        ny = shortcut->y43;
    } else {
        nx = shortcut->x;
        ny = shortcut->y;
    }

    int tx = 0;
    int ty = 0;
    if (!map_norm_to_touch(nx, ny, &tx, &ty)) return;
    pvz2_input_push_touch(PVZ2_TOUCH_DOWN, tx, ty);
    pvz2_input_push_touch(PVZ2_TOUCH_UP, tx, ty);
}

DpadDir GamepadModule::dpad_from_button(Uint8 button) const {
    switch (static_cast<SDL_GameControllerButton>(button)) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
            return DpadDir::Up;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
            return DpadDir::Down;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
            return DpadDir::Left;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
            return DpadDir::Right;
        default:
            return DpadDir::None;
    }
}

void GamepadModule::on_dpad_press(DpadDir dir) {
    if (dir == DpadDir::None) return;
    dpad_held_ = dir;
    dpad_repeat_timer_ = 0.0f;
    dpad_repeat_interval_ = kDpadRepeatInitialSec;
    nav_step(dir);
}

void GamepadModule::on_dpad_release(DpadDir dir) {
    if (dpad_held_ == dir) dpad_held_ = DpadDir::None;
}

int GamepadModule::handle_controller_button(const SDL_Event *e) {
    if (!controller_ready()) return 0;
    if (!is_our_controller_instance(e->cbutton.which)) return 0;

    const bool down = e->type == SDL_CONTROLLERBUTTONDOWN;
    const SDL_GameControllerButton button = static_cast<SDL_GameControllerButton>(e->cbutton.button);

    /* Letting go of A ends what its press began, whatever is on screen by now: a level that starts in between must
     * not find a finger still down (it would ignore every drag as a second finger's). */
    if (!down && button == SDL_CONTROLLER_BUTTON_A && a_held_) {
        on_button_a_release();
        return 1;
    }

    /* Sandbox and Jukebox: every button has its job there. */
    if (port_panel_open()) {
        if (dpad_from_button(e->cbutton.button) != DpadDir::None) panel_pointer_ = false;
        if (button == SDL_CONTROLLER_BUTTON_A && (down ? panel_pointer_ : a_held_)) {
            if (down) on_button_a_press();
            else on_button_a_release();
            return 1;
        }
        if (pvz2_sandbox_ui_is_open()) pvz2_sandbox_ui_pad_button(static_cast<int>(button), down ? 1 : 0);
        else jukebox_screen_pad_button(static_cast<int>(button), down ? 1 : 0);
        return 1;
    }

    /* Settings screen: the D-pad walks its rows, A clicks, B goes back (see config_screen_pad_button). */
    if (overlay_open() && config_screen_is_open()) {
        if (down && config_screen_pad_button(static_cast<int>(button))) return 1;
        if (!down && (button == SDL_CONTROLLER_BUTTON_B || dpad_from_button(e->cbutton.button) != DpadDir::None))
            return 1;
        if (!down && button == SDL_CONTROLLER_BUTTON_A && !a_held_) return 1;
    }

    /* Friends list: the D-pad walks its buttons, A presses, B / Back close (friends_screen_pad_button). */
    if (friends_screen_is_open()) {
        if (down) friends_screen_pad_button(static_cast<int>(button));
        return 1;
    }

    /* Overlay UI: cursor + A hold-click + Back (same as Escape) only. */
    if (overlay_open()) {
        if (button == SDL_CONTROLLER_BUTTON_A) {
            if (down) on_button_a_press();
            else on_button_a_release();
            return 1;
        }
        if (!down) return 1;
        if (friends_screen_is_open() && (button == SDL_CONTROLLER_BUTTON_BACK || button == SDL_CONTROLLER_BUTTON_B)) {
            friends_screen_close();
            return 1;
        }
        if (button == SDL_CONTROLLER_BUTTON_BACK) {
            config_screen_request_escape();
            return 1;
        }
        return 1;
    }

    /* R3 switches lawn mode on and off while in a level (unless [gamepad_binds] gives it another job). */
    if (button == SDL_CONTROLLER_BUTTON_RIGHTSTICK && pvz2_game_board_playable() &&
        bound_action(SDL_CONTROLLER_BUTTON_RIGHTSTICK).empty()) {
        if (down) {
            grid_enabled_ = !grid_enabled_;
            rumble_now(0.15f, 0.25f, 60);
            if (pvz2_config()->verbose) pvz2_log("[gamepad] lawn mode %s", grid_enabled_ ? "on" : "off");
        }
        return 1;
    }
    if (power_active_ && button == SDL_CONTROLLER_BUTTON_B) {
        if (down) {
            if (a_held_) on_button_a_release();
            power_active_ = false; /* back to the selector */
        }
        return 1;
    }
    if (map_active() && handle_map_button(button, down)) return 1;
    if (modal_active() && handle_modal_button(button, down)) return 1;
    if (zen_active() && handle_zen_button(button, down)) return 1;
    if (pause_menu_active()) {
        const DpadDir d = dpad_from_button(e->cbutton.button);
        if (d != DpadDir::None) {
            if (down) on_dpad_press(d);
            else on_dpad_release(d);
            return 1;
        }
        if (!down) return 1;
        float nx = 0.0f, ny = 0.0f;
        if (button == SDL_CONTROLLER_BUTTON_A && pause_row_ == 2) {
            pause_button_center(pause_focus_, &nx, &ny);
            queue_tap(0.0f, nx, ny);
            rumble_now(0.15f, 0.15f, 50);
        } else if (button == SDL_CONTROLLER_BUTTON_B || button == SDL_CONTROLLER_BUTTON_START) {
            pause_button_center(pause_resume(), &nx, &ny);
            queue_tap(0.0f, nx, ny);
            rumble_now(0.10f, 0.15f, 50);
        }
        return 1;
    }
    if (dialog_active()) {
        if (button == SDL_CONTROLLER_BUTTON_A) {
            if (down) {
                queue_tap(0.0f, 0.5f, kDialogContinueY); /* "Continue" */
                rumble_now(0.15f, 0.15f, 50);
            }
            return 1;
        }
        if (button != SDL_CONTROLLER_BUTTON_START && button != SDL_CONTROLLER_BUTTON_BACK) return 1;
    }
    if (grid_active() && handle_grid_button(button, down)) return 1;

    const DpadDir dpad = dpad_from_button(e->cbutton.button);
    if (dpad != DpadDir::None) {
        if (down) {
            on_dpad_press(dpad);
        } else {
            on_dpad_release(dpad);
        }
        return 1;
    }

    if (button == SDL_CONTROLLER_BUTTON_A) {
        if (down) on_button_a_press();
        else on_button_a_release();
        return 1;
    }

    if (!down) return 0;

    switch (button) {
        case SDL_CONTROLLER_BUTTON_BACK:
            config_screen_request_escape();
            return 1;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
            goto_menu(MenuId::Top);
            return 1;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
            goto_menu(MenuId::Bottom);
            return 1;
        default:
            break;
    }

    const auto it = bind_by_button_.find(button);
    if (it != bind_by_button_.end()) {
        tap_bind(it->second.c_str());
        return 1;
    }

    return 0;
}

int GamepadModule::handle_event(const SDL_Event *e) {
    if (!enabled_) return 0;

    switch (e->type) {
        case SDL_CONTROLLERDEVICEADDED:
            /* Rescan: wireless receivers add/remove slots dynamically. */
            if (!controller_) try_open_controller();
            return 0;
        case SDL_CONTROLLERDEVICEREMOVED:
            if (controller_ && is_our_controller_instance(e->cdevice.which)) {
                if (a_held_) on_button_a_release();
                if (pvz2_config()->verbose) pvz2_log("[gamepad] disconnected (port %d)", port_);
                SDL_GameControllerClose(controller_);
                controller_ = nullptr;
            }
            return 0;
        case SDL_CONTROLLERBUTTONDOWN:
            if (controller_ready() && is_our_controller_instance(e->cbutton.which)) note_controller_used();
            return handle_controller_button(e);
        case SDL_CONTROLLERBUTTONUP:
            return handle_controller_button(e);
        /* Mouse or keyboard in use: the controller's lawn mode steps aside (box, prompts and pickup taps
         * all stop) until the controller is touched again. */
        case SDL_MOUSEMOTION:
            if (SDL_GetTicks() < ignore_mouse_until_) return 0;
            if (std::abs(e->motion.xrel) + std::abs(e->motion.yrel) < 3) return 0;
            controller_mode_ = false;
            return 0;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEWHEEL:
        case SDL_KEYDOWN:
            controller_mode_ = false;
            return 0;
        default:
            return 0;
    }
}

void GamepadModule::note_controller_used() {
    controller_mode_ = true;
}

void GamepadModule::tick_left_stick(float dt_sec) {
    Sint16 ax = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTX);
    Sint16 ay = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTY);

    float sx = axis_to_float(ax);
    float sy = axis_to_float(ay);

    if (std::fabs(sx) < stick_deadzone_) sx = 0.0f;
    if (std::fabs(sy) < stick_deadzone_) sy = 0.0f;
    if (sx == 0.0f && sy == 0.0f) return;

    /* Free aim: leave snap/D-pad focus mode so A no longer teleports to board. */
    snap_nav_ = false;
    current_focus_ = -1;
    panel_pointer_ = port_panel_open();

    int ww = 0;
    int wh = 0;
    if (window_) SDL_GetWindowSize(window_, &ww, &wh);
    if (ww <= 0) ww = static_cast<int>(pvz2_surface_width());
    if (wh <= 0) wh = static_cast<int>(pvz2_surface_height());

    const float speed = stick_speed_ * dt_sec;
    cursor_x_ += static_cast<int>(sx * speed * static_cast<float>(ww));
    cursor_y_ += static_cast<int>(sy * speed * static_cast<float>(wh));
    warp_cursor(cursor_x_, cursor_y_);
}

void GamepadModule::apply_border_pad(int touch_w, int touch_h, int *x, int *y) const {
    int min_x = kDragBorderPad;
    int max_x = touch_w - 1 - kDragBorderPad;
    int min_y = kDragBorderPad;
    int max_y = touch_h - 1 - kDragBorderPad;

    if (min_x > max_x) {
        min_x = 0;
        max_x = touch_w - 1;
    }
    if (min_y > max_y) {
        min_y = 0;
        max_y = touch_h - 1;
    }

    if (*x < min_x) *x = min_x;
    if (*x > max_x) *x = max_x;
    if (*y < min_y) *y = min_y;
    if (*y > max_y) *y = max_y;
}

void GamepadModule::start_drag_gesture(int dir_x, int dir_y) {
    if (drag_.active) return;

    const int touch_w = static_cast<int>(pvz2_touch_space_width());
    const int touch_h = static_cast<int>(pvz2_touch_space_height());
    if (touch_w <= 1 || touch_h <= 1) return;

    const int center_x = (touch_w * 50) / 100;
    const int center_y = (touch_h * 50) / 100;
    const int top_y = (touch_h * 20) / 100;
    const int bottom_y = (touch_h * 80) / 100;
    const int left_x = (touch_w * 20) / 100;
    const int right_x = (touch_w * 80) / 100;

    drag_.horizontal = std::abs(dir_x) > std::abs(dir_y);
    if (drag_.horizontal) {
        drag_.start_y = center_y;
        drag_.end_y = center_y;
        drag_.start_x = center_x;
        drag_.end_x = (dir_x > 0) ? left_x : right_x;
        apply_border_pad(touch_w, touch_h, &drag_.start_x, &drag_.start_y);
        apply_border_pad(touch_w, touch_h, &drag_.end_x, &drag_.end_y);
    } else {
        drag_.start_x = center_x;
        drag_.end_x = center_x;
        drag_.start_y = center_y;
        drag_.end_y = (dir_y < 0) ? bottom_y : top_y;
        apply_border_pad(touch_w, touch_h, &drag_.start_x, &drag_.start_y);
        apply_border_pad(touch_w, touch_h, &drag_.end_x, &drag_.end_y);
    }

    if (drag_.start_x == drag_.end_x && drag_.start_y == drag_.end_y) return;

    drag_.active = true;
    drag_.step = 0;
}

void GamepadModule::process_drag_gesture() {
    if (!drag_.active) return;

    if (drag_.step == 0) {
        pvz2_input_push_touch(PVZ2_TOUCH_DOWN, drag_.start_x, drag_.start_y);
    } else if (drag_.step <= kDragRepeats) {
        int cx = drag_.start_x;
        int cy = drag_.start_y;
        if (drag_.horizontal) {
            cx = drag_.start_x +
                 ((drag_.end_x - drag_.start_x) * drag_.step) / kDragRepeats;
        } else {
            cy = drag_.start_y +
                 ((drag_.end_y - drag_.start_y) * drag_.step) / kDragRepeats;
        }
        pvz2_input_push_touch(PVZ2_TOUCH_MOVE, cx, cy);
    } else {
        pvz2_input_push_touch(PVZ2_TOUCH_UP, drag_.end_x, drag_.end_y);
        drag_.active = false;
        drag_.step = 0;
        drag_cooldown_ = kDragCooldownSec;
        return;
    }

    drag_.step++;
}

void GamepadModule::tick_right_stick(float dt_sec) {
    if (pvz2_game_on_main_menu()) {
        /* Right stick left/right: previous/next card of the news carousel (held: one card every 0.7 s). */
        const float sx = axis_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_RIGHTX));
        if (carousel_cooldown_ > 0.0f) carousel_cooldown_ -= dt_sec;
        if (std::fabs(sx) < 0.3f) {
            carousel_cooldown_ = 0.0f;
        } else if (std::fabs(sx) >= 0.6f && carousel_cooldown_ <= 0.0f && pending_taps_.empty()) {
            const float d = kCarouselSwipeH / aspect(); /* of the width */
            if (sx > 0.0f) queue_swipe(0.5f + d, 0.5f - d, kCarouselY); /* next: the finger moves left */
            else queue_swipe(0.5f - d, 0.5f + d, kCarouselY);
            carousel_cooldown_ = 0.7f;
            rumble_now(0.0f, 0.12f, 40);
        }
        return;
    }
    if (drag_cooldown_ > 0.0f) drag_cooldown_ = std::max(0.0f, drag_cooldown_ - dt_sec);

    process_drag_gesture();
    if (drag_.active) return;

    Sint16 ax = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_RIGHTX);
    Sint16 ay = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_RIGHTY);
    float sx = axis_to_float(ax);
    float sy = axis_to_float(ay);

    if (std::fabs(sx) < stick_deadzone_ && std::fabs(sy) < stick_deadzone_) return;
    if (drag_cooldown_ > 0.0f) return;

    /* Hold to repeat: each finished gesture + cooldown starts another while
     * the stick stays deflected (no need to recenter). */
    int dir_x = 0;
    int dir_y = 0;
    if (std::fabs(sy) >= std::fabs(sx)) {
        dir_y = (sy < 0.0f) ? -1 : 1;
    } else {
        dir_x = (sx < 0.0f) ? -1 : 1;
    }

    start_drag_gesture(dir_x, dir_y);
}

void GamepadModule::tick_right_stick_ui(float dt_sec) {
    /* Config list scroll: same effect as mouse wheel (one item per pulse). */
    if (drag_cooldown_ > 0.0f) drag_cooldown_ = std::max(0.0f, drag_cooldown_ - dt_sec);

    Sint16 ay = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_RIGHTY);
    float sy = axis_to_float(ay);
    if (std::fabs(sy) < stick_deadzone_) return;
    if (drag_cooldown_ > 0.0f) return;

    SDL_Event wheel;
    std::memset(&wheel, 0, sizeof(wheel));
    wheel.type = SDL_MOUSEWHEEL;
    wheel.wheel.timestamp = SDL_GetTicks();
    wheel.wheel.windowID = window_ ? SDL_GetWindowID(window_) : 0;
    wheel.wheel.which = 0;
    /* Stick up (negative Y) → wheel +1 → list scrolls toward top (same as mouse). */
    wheel.wheel.y = (sy < 0.0f) ? 1 : -1;
    wheel.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
    if (pvz2_sandbox_ui_is_open())
        pvz2_sandbox_ui_handle_event(&wheel, window_);
    else if (jukebox_screen_is_open())
        jukebox_screen_handle_event(&wheel);
    else if (friends_screen_is_open())
        friends_screen_handle_event(&wheel);
    else if (achievements_screen_is_open())
        achievements_screen_handle_event(&wheel);
    else
        config_screen_handle_event(&wheel);

    drag_cooldown_ = kDragCooldownSec;
}

void GamepadModule::tick_triggers() {
    const Sint16 l2 = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
    const Sint16 r2 = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
    const bool l2_down = trigger_to_float(l2) >= trigger_threshold_;
    const bool r2_down = trigger_to_float(r2) >= trigger_threshold_;

    if (l2_down && !l2_prev_) goto_menu(MenuId::Left);
    if (r2_down && !r2_prev_) goto_menu(MenuId::Board);

    l2_prev_ = l2_down;
    r2_prev_ = r2_down;
}

void GamepadModule::tick_dpad_repeat(float dt_sec) {
    if (dpad_held_ == DpadDir::None) return;

    dpad_repeat_timer_ += dt_sec;
    if (dpad_repeat_timer_ < dpad_repeat_interval_) return;

    dpad_repeat_timer_ -= dpad_repeat_interval_;
    nav_step(dpad_held_);
    dpad_repeat_interval_ = std::max(kDpadRepeatMinSec, dpad_repeat_interval_ - kDpadRepeatAccelSec);
}

void GamepadModule::tick(float dt_sec) {
    if (!controller_ready()) return;

    /* Keep logical cursor synced with the OS cursor (mouse or prior warp). */
    if (window_) SDL_GetMouseState(&cursor_x_, &cursor_y_);

    {
        const float lx = axis_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTX));
        const float ly = axis_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTY));
        const float rx = axis_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_RIGHTX));
        const float ry = axis_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_RIGHTY));
        const float lt = trigger_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERLEFT));
        const float rt = trigger_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
        if (std::max(std::max(std::fabs(lx), std::fabs(ly)), std::max(std::fabs(rx), std::fabs(ry))) > 0.5f ||
            std::max(lt, rt) > trigger_threshold_)
            note_controller_used();
    }

    pvz2_game_mower_in_row(0); /* notes the time the game spends paused */

    /* Overlays still need free cursor aim + right-stick list scroll. */
    const bool panel = port_panel_open();
    if (panel != panel_was_open_) {
        panel_was_open_ = panel;
        panel_pointer_ = false;
        if (panel) a_held_ = false;
    }
    if (overlay_open()) {
        tick_rumble();
        tick_left_stick(dt_sec);
        tick_right_stick_ui(dt_sec);
        return;
    }

    tick_pending_taps(dt_sec);
    tick_rumble();
    tick_mower_learning();

    /* A running power-up: the free cursor aims it until its time is up or B is pressed. */
    if (power_active_) {
        power_timer_ += dt_sec;
        if (power_timer_ > 10.0f || !pvz2_game_board_playable() || !controller_mode_) {
            if (a_held_) on_button_a_release();
            power_active_ = false;
        }
    }

    /* The mouse pointer is hidden while the selector is in use (a level, the seed chooser, a dialog) and
     * shown again for the mouse, the free cursor and power-ups. */
    {
        const bool hide = controller_mode_ && !overlay_open() &&
                          (grid_active() || dialog_active() || pause_menu_active() || zen_active() || modal_active());
        if (static_cast<int>(hide) != pointer_hidden_) {
            pointer_hidden_ = hide ? 1 : 0;
            pvz2_host_set_pointer_hidden(pointer_hidden_);
        }
    }

    /* The wait after a level starts (camera pan, "Ready, set, plant") follows the game's state, so going
     * back to the controller after using the mouse shows the box at once. */
    {
        const int gm = game_mode();
        if (gm != mode_) {
            if (gm == 1 && mode_ != 1) last_stand_started_ = false;
            mode_ = gm;
            /* A level only counts once it is being played (after the camera pan), so the box shows at
             * once, "Ready, set, plant" included; the chooser waits a moment for its panel to settle. */
            intro_wait_ = gm == 2 ? kChooserSettleSec : 0.0f;
            drop_pending_taps();
        }
        if (intro_wait_ > 0.0f) intro_wait_ -= dt_sec;
    }
    if (pause_menu_active()) {
        if (!pause_was_active_) {
            pause_was_active_ = true;
            pause_focus_ = pause_resume();
            pause_row_ = 2;
            dpad_held_ = DpadDir::None;
            stick_dir_ = DpadDir::None;
        }
        tick_stick_steps(dt_sec, &GamepadModule::pause_move);
        tick_dpad_repeat(dt_sec);
        return;
    }
    pause_was_active_ = false;
    if (modal_active()) {
        tick_stick_steps(dt_sec, &GamepadModule::modal_move);
        tick_dpad_repeat(dt_sec);
        tick_right_stick(dt_sec); /* scroll lists (travel log) */
        return;
    }
    if (zen_active()) {
        /* LT: the vases (top bar), like on the world map. */
        const bool lt = trigger_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERLEFT)) >=
                        trigger_threshold_;
        if (lt && !l2_prev_) {
            queue_tap(0.0f, kZenVaseX / aspect(), kZenTopY);
            rumble_now(0.10f, 0.15f, 50);
        }
        l2_prev_ = lt;
        /* RT: the bee, wherever it is flying. */
        const bool rt = trigger_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERRIGHT)) >=
                        trigger_threshold_;
        if (rt && !zen_rt_prev_ && zen_bee_) {
            /* Where the bee is now: the last reading moved on by its speed. */
            const float age = std::min(0.25f, (SDL_GetTicks() - zen_bee_ms_) * 0.001f);
            queue_tap(0.0f, zen_bee_x_ + zen_bee_vx_ * age, zen_bee_y_ + zen_bee_vy_ * age);
            rumble_now(0.10f, 0.15f, 50);
        }
        zen_rt_prev_ = rt;
        tick_stick_steps(dt_sec, &GamepadModule::zen_move);
        tick_dpad_repeat(dt_sec);
        return;
    }
    if (grid_active()) {
        tick_grid(dt_sec);
        tick_dpad_repeat(dt_sec);
        return;
    }
    if (!pvz2_game_in_seed_chooser()) chooser_was_active_ = false;
    if (grid_was_active_) {
        grid_was_active_ = false;
        drop_pending_taps(); /* lifts the finger on a mower or a minecart too */
        aiming_ = false;
        cart_finger_ = cart_rt_ = false;
        mower_held_ = false;
    }

    tick_left_stick(dt_sec);
    tick_right_stick(dt_sec);
    if (map_active()) tick_map_triggers();
    else tick_triggers();
    tick_dpad_repeat(dt_sec);
}


/* --------------------------------------------------------------------------
 * Lawn mode -- in a level, the controller works like the Xbox 360 game: a box moves tile by tile over
 * the lawn (D-pad or left stick), LB/RB pick a seed packet, A plants it on the box, X digs up with the
 * shovel, Y gives plant food, B clears the seed choice. Sun and coins are picked up by moving the box
 * over them. R3 switches back to the free cursor (power-ups need it), and again to return. In the seed
 * chooser the same box walks over the cards and the seed bank: A picks or returns one, Y starts.
 *
 * Everything is done with the touches a finger would make (tap the packet, then the tile), so the game
 * itself decides what happens.
 *
 * Geometry. The game lays its UI out in units of the screen HEIGHT, with the seed bank and the chooser
 * anchored to the left edge and the "let's rock" button to the right one; the numbers below were measured
 * on 1920x1080 screenshots and are fractions of the height. The [board] points in config.ini are tap
 * targets rounded to two decimals, which drifts by ~10 px towards the bottom row; on 16:9 the measured
 * lawn grid is used instead, on 4:3 a straight-line fit of the configured cells.
 * ------------------------------------------------------------------------ */

static const float kTapGapSec = 0.07f;    /* between "pick the packet" and "tap the tile" */
static const float kSweepEverySec = 0.25f;
static const float kStickTileThreshold = 0.55f;

/* Seed bank (fractions of the height; x from the left edge). */
static const float kBankX = 0.0843f;
static const float kPacketW = 0.150f, kPacketH = 0.0926f;
static const float kBankY0 = 0.162f, kBankStep = 0.0983f;        /* regular bank: 8 slots */
/* conveyor belt: packets stack from the top, 105 px apart at 1080 (first centred at 55 px) */
static const float kConveyorY0 = 0.0509f, kConveyorStep = 0.0972f;
static const int kCannonCol = 2; /* Cannons Away: the column the coconut cannons stand in */
static const int kBankSlots = 8, kConveyorSlots = 10;

/* Lawn on a 16:9 screen (fractions of width / height). */
static const float kLawnX0 = 0.3630f, kLawnStepX = 0.07193f;
static const float kLawnY0 = 0.2083f, kLawnStepY = 0.1528f;

/* Seed chooser cards (fractions of the height; x from the left edge), 5 columns, 4 rows on screen. */
static const float kCardX0 = 0.2704f, kCardStepX = 0.1648f;
static const float kCardY0 = 0.5037f, kCardStepY = 0.1074f;
static const float kCardW = 0.148f, kCardH = 0.0944f;
static const int kCardCols = 5, kCardRows = 4;
/* "Let's rock": right edge minus 0.1528 of the height, at 0.94 of the height. */
static const float kRockFromRight = 0.1528f, kRockY = 0.94f;
/* Top-right buttons (level and chooser): pause, and the level's speed-up. */
static const float kPauseFromRight = 0.0602f, kSpeedFromRight = 0.162f, kTopButtonsY = 0.0556f;
/* Seed chooser "pick the same plants again" button, bottom left. */
static const float kReselectX = 0.0833f, kReselectY = 0.944f;
/* Last Stand: the "Let's rock" button sits top centre-right until the battle starts. */
static const float kLastStandFromRight = 0.613f, kLastStandY = 0.0556f;

static const float kConveyorSlideSpeed = 0.9f; /* screen heights per second at full stick */

extern "C" int pvz2_game_in_seed_chooser(void);
extern "C" int pvz2_game_level_has_conveyor(void);
extern "C" int pvz2_game_level_last_stand(void);
extern "C" int pvz2_game_on_world_map(void);
extern "C" int pvz2_game_on_main_menu(void);
extern "C" int pvz2_game_in_zen_garden(void);

/* World map buttons that config.ini has no bind for (fractions of width / height, measured at 1920x1080). */
static const float kMapAlmanacX = 0.1021f, kMapAlmanacY = 0.048f;
static const float kMapJournalX = 0.0469f, kMapJournalY = 0.185f;
static const float kMapShopX = 0.953f, kMapShopY = 0.060f;
static const float kMapEventX = 0.154f, kMapEventY = 0.884f;
/* 4.5.2's world map top bar (back, almanac, friends envelope, vases, Zen Garden), measured at 1920x1080, in units
 * of the height from the left edge: the first button's right edge, the step between buttons, their bottom edge.
 * The prompts are centred a little inside each bottom-right corner. */
static const float kMapBarRight0 = 0.1056f, kMapBarStep = 0.1171f, kMapBarBottom = 0.0880f;
/* 6.6.1's top bar: back, almanac, vases, Zen Garden (no envelope), the buttons a little wider apart and
 * taller; measured the same way. Taps go to each button's centre (half a button left of its right edge). */
static const float kMapBar661Right0 = 0.1056f, kMapBar661Step = 0.1227f, kMapBar661Bottom = 0.0950f;
static const float kMapBarHalfW = 0.044f, kMapBarCentreY = 0.055f;
static bool map_bar_661() { return std::strcmp(pvz2native::sym().version, "6.6.1") == 0; }
/* Seed chooser: "look at the lawn" (below pause, from the right edge, fractions of the height) and the
 * Zen Garden watering can (top left, fractions of the height). */
static const float kViewLawnFromRight = 0.0602f, kViewLawnY = 0.162f;
static const float kChooserZenX = 0.0556f, kChooserZenY = 0.051f;
static const float kChooserZenXLastStand = 0.2685f; /* Last Stand: the sun counter sits where it usually is */
/* Seed chooser info panel: the plant's "upgrade" button (fractions of the height; x from the left edge). */
static const float kUpgradeX = 0.5713f, kUpgradeY = 0.3824f;
/* 6.6.1's panel has two: the purple coin "Mejora" (only once the plant has enough seed packets) and the
 * green gem one; centres measured on 1920x1080 screenshots, same height as 4.5.2's. */
static const float kUpgradeCoin661X = 0.6190f, kUpgradeGem661X = 0.8611f;

bool GamepadModule::level_active() const {
    return grid_enabled_ && controller_mode_ && controller_ready() && !overlay_open() && pvz2_game_board_playable() &&
           !pvz2_game_is_paused() && grid_rows_ > 0 && grid_cols_ > 0 && !dialog_up_ && !pause_up_ && !modal_up_ &&
           !power_active_;
}

bool GamepadModule::chooser_active() const {
    return grid_enabled_ && controller_mode_ && controller_ready() && !overlay_open() &&
           pvz2_game_in_seed_chooser() && !pvz2_game_is_paused() && chooser_panel_ && !dialog_up_ && !pause_up_ &&
           !modal_up_;
}

/* A dialog (level objectives...) over the chooser or a level: the box hides and A presses "Continue". */
bool GamepadModule::dialog_active() const {
    return grid_enabled_ && controller_mode_ && controller_ready() && !overlay_open() && dialog_up_ && !pause_up_ &&
           (pvz2_game_in_level_intro() || pvz2_game_board_playable());
}

/* The pause menu over a level or the chooser: the lawn overlay hides, the D-pad / left stick walks its
 * buttons, A presses the framed one, B and Start resume. */
bool GamepadModule::pause_menu_active() const {
    return grid_enabled_ && controller_mode_ && controller_ready() && !overlay_open() && pause_up_ && !modal_up_ &&
           (pvz2_game_in_seed_chooser() || pvz2_game_board_playable() || pvz2_game_is_paused());
}

void GamepadModule::pause_button_center(int i, float *nx, float *ny) const {
    *nx = pause_btn_cx_[std::max(0, std::min(pause_resume(), i))];
    *ny = pause_layout_ == 1 ? kPauseButtonY452 : kPauseButtonY;
}

void GamepadModule::pause_move(DpadDir dir) {
    /* Up / down: the buttons, the effects slider, the music slider. On a slider, left / right move its knob. */
    if (dir == DpadDir::Up || dir == DpadDir::Down) {
        const int before_row = pause_row_;
        pause_row_ = std::max(0, std::min(2, pause_row_ + (dir == DpadDir::Down ? 1 : -1)));
        if (pause_row_ != before_row) rumble_now(0.0f, 0.10f, 25);
        return;
    }
    if (pause_row_ < 2) {
        pause_slider_step(pause_row_, dir == DpadDir::Right ? 1 : -1);
        return;
    }
    const int before = pause_focus_;
    if (dir == DpadDir::Left) pause_focus_ = std::max(0, pause_focus_ - 1);
    else if (dir == DpadDir::Right) pause_focus_ = std::min(pause_resume(), pause_focus_ + 1);
    if (pause_focus_ != before) rumble_now(0.0f, 0.10f, 25);
}

/* World map: the controller presses its fixed buttons (the cursor still moves with the left stick). */
/* The "are you sure?" windows over the pause menu (quit, restart) share one look: a flat brown panel
 * (171,112,66) with a purple button and, beside it, an orange one that cancels. In a level or the seed chooser the frame is read every 150 ms; if enough
 * of a grid over the middle is that brown, the buttons (and any X or slider) are found as blobs on a coarse
 * grid, and the D-pad walks them, A presses. Windows outside levels are left to the free cursor. */
bool GamepadModule::modal_active() const {
    return controller_mode_ && controller_ready() && !overlay_open() && modal_up_ && modal_board_ &&
           !modal_targets_.empty();
}

void GamepadModule::probe_modal(SDL_Window *window) {
    /* Only in levels (the seed chooser and the pause menu's "are you sure?" windows): everywhere else the
     * menus keep the free cursor and their mapped buttons. */
    const bool on_board = pvz2_game_board_playable() || pvz2_game_in_seed_chooser() || pvz2_game_is_paused();
    if (!window || !controller_ready() || !controller_mode_ || overlay_open() || !on_board) {
        modal_up_ = false;
        modal_targets_.clear();
        dim_ref_ok_ = false; /* start the brightness reference afresh in the next level */
        return;
    }
    const Uint32 now = SDL_GetTicks();
    if (now - modal_probe_ms_ < 150) return;
    modal_probe_ms_ = now;
    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(window, &dw, &dh);
    if (dw <= 0 || dh <= 0) return;
    GLint fbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    modal_buf_.resize(static_cast<size_t>(dw) * dh * 4);
    glReadPixels(0, 0, dw, dh, GL_RGBA, GL_UNSIGNED_BYTE, modal_buf_.data());
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    {
        /* Brightness on a 12 x 8 grid. The reference follows brighter values at once and darker ones
         * slowly (about half in 3.5 s), so a quick dimming shows up as many points well below it. */
        int sig = 0, darker = 0;
        for (int j = 0; j < 8; ++j) {
            for (int i = 0; i < 12; ++i) {
                const int k = j * 12 + i;
                const unsigned char *q = modal_buf_.data() +
                    (static_cast<size_t>(static_cast<int>((j + 0.5f) * dh / 8)) * dw +
                     static_cast<int>((i + 0.5f) * dw / 12)) * 4;
                const float l = 0.299f * q[0] + 0.587f * q[1] + 0.114f * q[2];
                if (!dim_ref_ok_) {
                    dim_ref_[k] = l;
                    continue;
                }
                if (dim_ref_[k] > 40.0f) {
                    ++sig;
                    if (l < dim_ref_[k] * 0.72f) ++darker;
                }
                dim_ref_[k] = std::max(l, dim_ref_[k] * 0.97f);
            }
        }
        screen_dim_ = dim_ref_ok_ && sig >= 20 && darker * 10 >= sig * 4;
        dim_ref_ok_ = true;
    }
    auto px = [&](int x, int y) { /* y from the top */
        return modal_buf_.data() + (static_cast<size_t>(dh - 1 - y) * dw + x) * 4;
    };
    auto brown = [](const unsigned char *q) {
        return std::abs(q[0] - 171) < 18 && std::abs(q[1] - 112) < 18 && std::abs(q[2] - 66) < 18;
    };
    int panel = 0;
    for (int gy = 0; gy < 5; ++gy)
        for (int gx = 0; gx < 9; ++gx)
            if (brown(px(static_cast<int>((0.25f + 0.0625f * gx) * dw), static_cast<int>((0.20f + 0.1625f * gy) * dh))))
                ++panel;
    const bool was = modal_up_;
    /* Blobs on a coarse grid: purple (buttons), red (the round close X), green (slider fills), orange (cancel).
     * Buttons get darker towards the bottom, down to about half: the whole of them has to count, or what is left
     * is too low to pass for a button. Orange is told from the brown panel by its proportions. */
    const int step = std::max(4, dh / 180);
    const int gw = dw / step, gh = dh / step;
    std::vector<signed char> cls(static_cast<size_t>(gw) * gh, -1);
    for (int y = 0; y < gh; ++y)
        for (int x = 0; x < gw; ++x) {
            const unsigned char *q = px(x * step + step / 2, y * step + step / 2);
            signed char c = -1;
            if (q[2] > q[0] + 25 && q[2] > q[1] + 45 && q[2] > 90) c = 0;
            else if (q[0] > 150 && q[1] < 50 && q[2] < 50) c = 1;
            else if (q[1] > 140 && q[1] > q[0] + 50 && q[1] > q[2] + 50) c = 2;
            else if (q[0] > 80 && q[1] * 100 > q[0] * 40 && q[1] * 100 < q[0] * 60 && q[2] * 100 < q[0] * 34) c = 3;
            cls[static_cast<size_t>(y) * gw + x] = c;
        }
    struct Blob { int c, x0, y0, x1, y1; }; /* pixels, y from the top */
    std::vector<Blob> raw;
    std::vector<int> stack;
    for (int i = 0; i < gw * gh; ++i) {
        const signed char c = cls[static_cast<size_t>(i)];
        if (c < 0) continue;
        int x0 = gw, y0 = gh, x1 = -1, y1 = -1;
        stack.assign(1, i);
        cls[static_cast<size_t>(i)] = -1;
        while (!stack.empty()) {
            const int k = stack.back();
            stack.pop_back();
            const int x = k % gw, y = k / gw;
            x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
            const int nb[4] = {k - 1, k + 1, k - gw, k + gw};
            for (int j = 0; j < 4; ++j) {
                const int m = nb[j];
                if (m < 0 || m >= gw * gh || (j < 2 && m / gw != y)) continue;
                if (cls[static_cast<size_t>(m)] != c) continue;
                cls[static_cast<size_t>(m)] = -1;
                stack.push_back(m);
            }
        }
        raw.push_back({c, x0 * step, y0 * step, (x1 + 1) * step, (y1 + 1) * step});
    }
    /* A button's text splits it: join same-colour pieces side by side on the same row. */
    for (bool merged = true; merged;) {
        merged = false;
        for (size_t i = 0; i < raw.size() && !merged; ++i)
            for (size_t j = i + 1; j < raw.size() && !merged; ++j) {
                Blob &a = raw[i], &b = raw[j];
                if (a.c != b.c || a.c == 1) continue;
                const int ov = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
                const int hmin = std::min(a.y1 - a.y0, b.y1 - b.y0);
                const int gap = std::max(a.x0, b.x0) - std::min(a.x1, b.x1);
                if (ov > hmin / 2 && gap < static_cast<int>(0.04f * dh)) {
                    a = {a.c, std::min(a.x0, b.x0), std::min(a.y0, b.y0), std::max(a.x1, b.x1), std::max(a.y1, b.y1)};
                    raw.erase(raw.begin() + static_cast<long>(j));
                    merged = true;
                }
            }
    }
    auto framed = [&](const Blob &b, float radius) {
        /* The real close X sits on the window's brown frame: brownish all round it. */
        const float cx = 0.5f * (b.x0 + b.x1), cy = 0.5f * (b.y0 + b.y1), r = radius * dh;
        int n = 0;
        for (int k = 0; k < 12; ++k) {
            const int x = static_cast<int>(cx + r * std::cos(k * 0.5236f)), y = static_cast<int>(cy + r * std::sin(k * 0.5236f));
            if (x < 0 || y < 0 || x >= dw || y >= dh) continue;
            const unsigned char *q = px(x, y);
            if (q[0] > q[1] + 40 && q[1] > q[2] + 20 && q[0] > 120 && q[0] < 210) ++n;
        }
        return n >= 4;
    };
    std::vector<ModalTarget> found;
    bool has_x = false;
    for (const Blob &b : raw) {
        const float bw = static_cast<float>(b.x1 - b.x0) / dh, bh = static_cast<float>(b.y1 - b.y0) / dh;
        ModalTarget t{b.c, static_cast<float>(b.x0) / dw, static_cast<float>(b.y0) / dh, static_cast<float>(b.x1) / dw,
                      static_cast<float>(b.y1) / dh, 0.0f};
        if (b.c == 0 || b.c == 3) {
            if (bw < 0.08f || bh < 0.035f || bh > 0.20f) continue; /* buttons only, not purple art */
        } else if (b.c == 1) {
            if (bw < 0.03f || bw > 0.12f || bh < 0.03f || bh > 0.12f || bw / bh < 0.6f || bw / bh > 1.6f) continue;
            if (0.5f * (b.y0 + b.y1) > 0.40f * dh) continue; /* the windows' X is up top */
            if (!framed(b, 0.060f) && !framed(b, 0.075f)) continue;
            has_x = true;
        } else {
            if (bw < 0.05f || bh > 0.06f || bw / bh < 1.8f) continue;
            /* A slider's green fill ends at its grey knob. */
            const int kx = std::min(dw - 1, b.x1 + static_cast<int>(0.025f * dh));
            bool knob = false;
            for (int dy : {-5, 0, 5}) {
                const unsigned char *q = px(kx, std::max(0, std::min(dh - 1, (b.y0 + b.y1) / 2 + dy)));
                const int mx = std::max(q[0], std::max(q[1], q[2])), mn = std::min(q[0], std::min(q[1], q[2]));
                if (mx - mn <= 30 && mx >= 40) knob = true;
            }
            if (!knob) continue;
            t.knob = static_cast<float>(kx) / dw;
        }
        found.push_back(t);
    }
    /* A window is up when its close X is there, or when the flat brown panel fills the middle. */
    /* In a level or the seed chooser (a "are you sure?" over the pause menu) the lawn behind can be brown
     * too: there the panel has to fill much of the middle, and the window needs a button. */
    const bool board = pvz2_game_board_playable() || pvz2_game_in_seed_chooser() || pvz2_game_is_paused();
    /* Over the lawn a window only ever comes from the pause menu: one is only looked for right after the
     * pause menu was up (or while one already is), so nothing on the lawn is taken for a window. */
    const bool from_pause = pvz2_game_is_paused() || pause_up_ || (was && modal_board_) ||
                            (pause_seen_ms_ != 0 && now - pause_seen_ms_ < 1500);
    if (board) {
        /* The pause menu's own buttons (y 0.75 or 0.88) are not the window's: an "are you sure?" over it has
         * its buttons higher up (about 0.66). Only those count, so the pause menu itself is never a window. */
        found.erase(std::remove_if(found.begin(), found.end(),
                                   [](const ModalTarget &t) { return (t.y0 + t.y1) * 0.5f > 0.71f; }),
                    found.end());
    }
    /* An orange button is one only beside a purple one: the pause menu's sunflower has that colour too. */
    found.erase(std::remove_if(found.begin(), found.end(),
                               [purple = found](const ModalTarget &t) {
                                   if (t.kind != 3) return false;
                                   for (const ModalTarget &o : purple)
                                       if (o.kind == 0 && std::fabs((o.y0 + o.y1) - (t.y0 + t.y1)) < 0.04f) return false;
                                   return true;
                               }),
                found.end());
    bool has_button = false;
    for (const ModalTarget &t : found)
        if (t.kind == 0) has_button = true;
    /* The question's text covers part of the sampled panel: 6 of the 45 points are enough with a button. */
    modal_up_ = board && from_pause && panel >= 6 && has_button;
    modal_board_ = board;
    if (!modal_up_) {
        modal_targets_.clear();
        return;
    }
    modal_targets_ = found;
    if (modal_targets_.empty()) return;
    /* Keep the focus on whatever is nearest to where it was (a fresh window starts on its first button). */
    if (!was) {
        int best = 0;
        for (size_t i = 0; i < modal_targets_.size(); ++i)
            if (modal_targets_[i].kind == 0) { best = static_cast<int>(i); break; }
        modal_focus_ = best;
    } else {
        float bd = 1e9f;
        for (size_t i = 0; i < modal_targets_.size(); ++i) {
            const ModalTarget &t = modal_targets_[i];
            const float dx = 0.5f * (t.x0 + t.x1) - modal_focus_x_, dy = 0.5f * (t.y0 + t.y1) - modal_focus_y_;
            if (dx * dx + dy * dy < bd) { bd = dx * dx + dy * dy; modal_focus_ = static_cast<int>(i); }
        }
    }
    const ModalTarget &f = modal_targets_[static_cast<size_t>(modal_focus_)];
    modal_focus_x_ = 0.5f * (f.x0 + f.x1);
    modal_focus_y_ = 0.5f * (f.y0 + f.y1);
}

void GamepadModule::modal_move(DpadDir dir) {
    if (modal_targets_.empty()) return;
    const ModalTarget &f = modal_targets_[static_cast<size_t>(modal_focus_)];
    if (f.kind == 2 && (dir == DpadDir::Left || dir == DpadDir::Right)) {
        /* A slider: drag its knob a tenth of the track. */
        if (!pending_taps_.empty()) return;
        const float y = 0.5f * (f.y0 + f.y1), step = 0.040f / aspect();
        const float to = f.knob + (dir == DpadDir::Right ? step : -step);
        queue_touch(0.0f, PVZ2_TOUCH_DOWN, f.knob, y);
        for (int i = 1; i <= 6; ++i) queue_touch(0.02f * i, PVZ2_TOUCH_MOVE, f.knob + (to - f.knob) * i / 6, y);
        queue_touch(0.16f, PVZ2_TOUCH_UP, to, y);
        modal_targets_[static_cast<size_t>(modal_focus_)].knob = to;
        rumble_now(0.0f, 0.08f, 20);
        return;
    }
    const float asp = aspect();
    const float cx = 0.5f * (f.x0 + f.x1) * asp, cy = 0.5f * (f.y0 + f.y1);
    int best = -1;
    float bs = 1e9f;
    for (size_t i = 0; i < modal_targets_.size(); ++i) {
        if (static_cast<int>(i) == modal_focus_) continue;
        const ModalTarget &t = modal_targets_[i];
        const float dx = 0.5f * (t.x0 + t.x1) * asp - cx, dy = 0.5f * (t.y0 + t.y1) - cy;
        float along = 0.0f, across = 0.0f;
        switch (dir) {
            case DpadDir::Up: along = -dy; across = dx; break;
            case DpadDir::Down: along = dy; across = dx; break;
            case DpadDir::Left: along = -dx; across = dy; break;
            case DpadDir::Right: along = dx; across = dy; break;
            default: return;
        }
        if (along <= 0.01f) continue;
        const float score = along + 2.0f * std::fabs(across);
        if (score < bs) { bs = score; best = static_cast<int>(i); }
    }
    if (best < 0) return;
    modal_focus_ = best;
    const ModalTarget &n = modal_targets_[static_cast<size_t>(best)];
    modal_focus_x_ = 0.5f * (n.x0 + n.x1);
    modal_focus_y_ = 0.5f * (n.y0 + n.y1);
    rumble_now(0.0f, 0.08f, 20);
}

/* What B presses: the close X (the topmost one if there are several), else the orange "Cancel". */
const GamepadModule::ModalTarget *GamepadModule::modal_back() const {
    const ModalTarget *x = nullptr;
    for (const ModalTarget &t : modal_targets_)
        if (t.kind == 1 && (!x || t.y0 < x->y0)) x = &t;
    if (x) return x;
    for (const ModalTarget &t : modal_targets_)
        if (t.kind == 3) return &t;
    return nullptr;
}

int GamepadModule::handle_modal_button(SDL_GameControllerButton button, bool down) {
    const DpadDir d = dpad_from_button(static_cast<Uint8>(button));
    if (d != DpadDir::None) {
        if (down) on_dpad_press(d);
        else on_dpad_release(d);
        return 1;
    }
    if (button == SDL_CONTROLLER_BUTTON_A) {
        if (down) {
            const ModalTarget &f = modal_targets_[static_cast<size_t>(modal_focus_)];
            if (f.kind != 2) {
                queue_tap(0.0f, 0.5f * (f.x0 + f.x1), 0.5f * (f.y0 + f.y1));
                rumble_now(0.10f, 0.15f, 50);
            }
        }
        return 1;
    }
    if (button == SDL_CONTROLLER_BUTTON_B) {
        if (down) {
            if (const ModalTarget *x = modal_back()) {
                queue_tap(0.0f, 0.5f * (x->x0 + x->x1), 0.5f * (x->y0 + x->y1));
                rumble_now(0.10f, 0.15f, 50);
            }
        }
        return 1;
    }
    return 0; /* the rest keep their usual jobs */
}

/* Zen Garden: a box walks the 4 x 3 pots (D-pad / left stick), A taps the pot under it (water, fertilise,
 * collect...), X picks the shovel (then A digs the pot up), B goes back, LB the almanac, LT the vases, Y the
 * shop. The gem "speed up" buttons are left to the cursor so no gems are spent by accident. */
bool GamepadModule::zen_active() const {
    return controller_mode_ && controller_ready() && !overlay_open() && pvz2_game_in_zen_garden() && zen_loaded_ &&
           !modal_up_;
}

void GamepadModule::zen_move(DpadDir dir) {
    const int r = zen_row_, c = zen_col_;
    if (dir == DpadDir::Up) zen_row_ = std::max(0, zen_row_ - 1);
    else if (dir == DpadDir::Down) zen_row_ = std::min(2, zen_row_ + 1);
    else if (dir == DpadDir::Left) zen_col_ = std::max(0, zen_col_ - 1);
    else if (dir == DpadDir::Right) zen_col_ = std::min(3, zen_col_ + 1);
    if (r != zen_row_ || c != zen_col_) rumble_now(0.0f, 0.08f, 20);
}

int GamepadModule::handle_zen_button(SDL_GameControllerButton button, bool down) {
    const float asp = aspect();
    const DpadDir d = dpad_from_button(static_cast<Uint8>(button));
    if (d != DpadDir::None) {
        if (down) on_dpad_press(d);
        else on_dpad_release(d);
        return 1;
    }
    float nx = -1.0f, ny = -1.0f;
    switch (button) {
        case SDL_CONTROLLER_BUTTON_A:
            /* The pot, or its boost card when it shows one. */
            nx = 0.5f + (kZenPotDx[zen_col_] + (zen_card_[zen_row_][zen_col_] ? 0.060f : 0.0f)) / asp;
            ny = kZenPotY[zen_row_] + (zen_card_[zen_row_][zen_col_] ? 0.075f : 0.0f);
            break;
        case SDL_CONTROLLER_BUTTON_B: nx = kZenBackX / asp; ny = kZenTopY; break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: nx = kZenAlmanacX / asp; ny = kZenTopY; break;
        case SDL_CONTROLLER_BUTTON_Y: nx = right_edge_nx(kZenShopFromRight); ny = kZenShopY; break;
        case SDL_CONTROLLER_BUTTON_X: nx = right_edge_nx(kZenShovelFromRight); ny = kZenShovelY; break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
            /* RB: the selected pot's gem "speed up" button, only while it shows one. */
            if (!zen_gem_[zen_row_][zen_col_]) return 1;
            nx = 0.5f + (kZenPotDx[zen_col_] + kZenGemDx) / asp;
            ny = kZenPotY[zen_row_] + kZenGemDy;
            break;
        default: return 0;
    }
    if (down) {
        queue_tap(0.0f, nx, ny);
        rumble_now(0.10f, 0.15f, 50);
    }
    return 1;
}

/* Moves a slider's knob a tenth of the way with a short drag from where it is (read from the screen). */
void GamepadModule::pause_slider_step(int slider, int dir) {
    if (!pending_taps_.empty()) return; /* the last drag is still being played */
    const float asp = aspect();
    const float left = 0.5f + (kSliderLeft + 0.010f) / asp, right = 0.5f + kSliderRight / asp;
    float from = pause_knob_x_[slider];
    if (from < 0.0f) from = left;
    const float to = std::max(left, std::min(right, from + dir * kSliderStep / asp));
    if (std::fabs(to - from) < 0.001f) return;
    const float y = (pause_layout_ == 1 ? kSliderY452 : kSliderY661)[slider];
    const int kSteps = 6;
    queue_touch(0.0f, PVZ2_TOUCH_DOWN, from, y);
    for (int i = 1; i <= kSteps; ++i)
        queue_touch(0.02f * i, PVZ2_TOUCH_MOVE, from + (to - from) * i / kSteps, y);
    queue_touch(0.02f * (kSteps + 2), PVZ2_TOUCH_UP, to, y);
    pause_knob_x_[slider] = to; /* until the next read of the screen */
    rumble_now(0.0f, 0.08f, 20);
}

bool GamepadModule::map_active() const {
    return controller_mode_ && controller_ready() && !overlay_open() && pvz2_game_on_world_map() && map_loaded_ &&
           !modal_up_;
}

int GamepadModule::game_mode() const {
    if (pvz2_game_in_seed_chooser() && chooser_panel_) return 2;
    if (pvz2_game_board_playable() && !pvz2_game_is_paused()) return 1;
    return 0;
}

bool GamepadModule::grid_active() const { return level_active() || chooser_active(); }

int GamepadModule::current_mode() const {
    if (chooser_active()) return 2;
    if (level_active()) return 1;
    return 0;
}

bool GamepadModule::grid_ready() const {
    return grid_active() && intro_wait_ <= 0.0f;
}

/* Reads the finished game frame back (before anything of ours is drawn on it), at most every 120 ms:
 * - the chooser's card rows: the gaps between rows are dark across the whole panel, while every row of
 *   cards has something bright in it, so a row of pixels whose bright end (90th percentile) is dark is a
 *   gap. That keeps the box on the cards even when the list ends part-way through a row, and tells
 *   whether the panel is on screen at all (it is not during the camera pan or the objectives dialog);
 * - a dialog: the cream panel of the level objectives box covers six fixed points around the centre. */
void GamepadModule::probe_screen(SDL_Window *window) {
    if (!window || !controller_ready()) return;
    const bool chooser = pvz2_game_in_seed_chooser() != 0;
    const bool level = pvz2_game_board_playable() != 0;
    const bool map = pvz2_game_on_world_map() != 0;
    const bool paused = pvz2_game_is_paused() != 0;
    if (pvz2_game_in_zen_garden()) {
        /* Zen Garden: which pots show a gem button (purple), and where the bee is (the only bright yellow
         * with no blue in it between 0.08 and 0.28 of the height, across the middle of the screen). */
        const Uint32 now_z = SDL_GetTicks();
        if (now_z - probe_ms_ < 120) return;
        probe_ms_ = now_z;
        int zw = 0, zh = 0;
        SDL_GL_GetDrawableSize(window, &zw, &zh);
        if (zw <= 0 || zh <= 0) return;
        GLint zfbo = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &zfbo);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        {
            unsigned char px[4] = {};
            glReadPixels(static_cast<int>(0.055f * zh), zh - 1 - static_cast<int>(0.055f * zh), 1, 1, GL_RGBA,
                         GL_UNSIGNED_BYTE, px);
            zen_loaded_ = px[1] > 120 && px[1] > px[0] + 40 && px[1] > px[2] + 60;
        }
        /* The gem button is a purple gradient (dark at the bottom) with white digits on it: three points along
         * its top band, right of the gem picture, where it is purple whatever number it shows. */
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                int hits = 0;
                for (float ox : {0.040f, 0.068f, 0.105f}) {
                    unsigned char px[4] = {};
                    const int x = static_cast<int>(0.5f * zw + (kZenPotDx[c] + ox) * zh);
                    const int y = static_cast<int>((kZenPotY[r] + 0.063f) * zh);
                    glReadPixels(std::max(0, std::min(zw - 1, x)), zh - 1 - std::max(0, std::min(zh - 1, y)), 1, 1,
                                 GL_RGBA, GL_UNSIGNED_BYTE, px);
                    if (px[2] > px[0] + 40 && px[2] > px[1] + 60) ++hits;
                }
                zen_gem_[r][c] = hits >= 2;
                /* A boost card (yellow-orange) at the pot's bottom right. */
                unsigned char cp[4] = {};
                const int cx = static_cast<int>(0.5f * zw + (kZenPotDx[c] + 0.095f) * zh);
                const int cy = static_cast<int>((kZenPotY[r] + 0.085f) * zh);
                glReadPixels(std::max(0, std::min(zw - 1, cx)), zh - 1 - std::max(0, std::min(zh - 1, cy)), 1, 1, GL_RGBA,
                             GL_UNSIGNED_BYTE, cp);
                zen_card_[r][c] = cp[0] > 200 && cp[1] > 130 && cp[2] < 60;
            }
        }
        {
            /* Below the counters and the shop's sunflower (which are yellow too), out to the right edge. */
            const int bx0 = static_cast<int>(0.12f * zw), bx1 = static_cast<int>(0.97f * zw);
            const int by0 = static_cast<int>(0.12f * zh), by1 = static_cast<int>(0.30f * zh);
            const int bw = bx1 - bx0, bh = by1 - by0;
            probe_buf_.resize(static_cast<size_t>(bw) * bh * 4);
            glReadPixels(bx0, zh - by1, bw, bh, GL_RGBA, GL_UNSIGNED_BYTE, probe_buf_.data());
            long sx = 0, sy = 0, n = 0;
            for (int y = 0; y < bh; y += 2) {
                for (int x = 0; x < bw; x += 2) {
                    const unsigned char *q = probe_buf_.data() + (static_cast<size_t>(y) * bw + x) * 4;
                    if (q[0] > 215 && q[1] > 185 && q[2] < 70) {
                        sx += x;
                        sy += y;
                        ++n;
                    }
                }
            }
            const float k = static_cast<float>(zh) / 1080.0f;
            const bool was = zen_bee_;
            zen_bee_ = n >= static_cast<long>(40 * k * k);
            if (zen_bee_) {
                const float x = (bx0 + static_cast<float>(sx) / n) / zw;
                /* rows were read bottom-up: row y of the buffer is screen row by1 - 1 - y */
                const float y = (by1 - 1 - static_cast<float>(sy) / n) / zh;
                if (was && zen_bee_ms_ != 0 && now_z > zen_bee_ms_ && now_z - zen_bee_ms_ < 400) {
                    const float dt = (now_z - zen_bee_ms_) * 0.001f;
                    zen_bee_vx_ = 0.5f * zen_bee_vx_ + 0.5f * (x - zen_bee_x_) / dt;
                    zen_bee_vy_ = 0.5f * zen_bee_vy_ + 0.5f * (y - zen_bee_y_) / dt;
                } else {
                    zen_bee_vx_ = zen_bee_vy_ = 0.0f;
                    zen_bee_dx_ = x;
                    zen_bee_dy_ = y;
                }
                zen_bee_x_ = x;
                zen_bee_y_ = y;
                zen_bee_ms_ = now_z;
            }
        }
        glBindFramebuffer(GL_FRAMEBUFFER, zfbo);
        return;
    }
    zen_loaded_ = false; /* read again on the next visit, after its loading screen */
    zen_bee_ = false;
    const bool intro = pvz2_game_in_level_intro() != 0; /* the objectives box of the levels without a chooser */
    if (!chooser && !level && !intro && !map && !paused) {
        chooser_panel_ = false;
        dialog_up_ = false;
        pause_up_ = false;
        event_banner_ = false;
        map_loaded_ = false;
        return;
    }
    const Uint32 now = SDL_GetTicks();
    if (now - probe_ms_ < 120) return;
    probe_ms_ = now;
    if (map) {
        /* The event banner is a dark navy strip along the bottom of the map. */
        int mw = 0, mh = 0;
        SDL_GL_GetDrawableSize(window, &mw, &mh);
        if (mw <= 0 || mh <= 0) return;
        GLint fbo = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        /* Loaded: the green "back" arrow is on screen (the loading screen before it is dark blue). */
        {
            unsigned char px[4] = {};
            float bx = 0.04f, by = 0.06f;
            const int bi = find_focus_by_name("back");
            if (bi >= 0) {
                bx = focus_points_[static_cast<size_t>(bi)].nx;
                by = focus_points_[static_cast<size_t>(bi)].ny;
            }
            glReadPixels(static_cast<int>(bx * mw), mh - 1 - static_cast<int>(by * mh), 1, 1, GL_RGBA,
                         GL_UNSIGNED_BYTE, px);
            map_loaded_ = px[1] > 110 && px[1] > px[0] + 30 && px[1] > px[2] + 40;
        }
        /* The event banner: a dark strip between two thin white lines (at 0.829 and 0.938 of the height);
         * other screens can be dark down there too, but have no such lines. */
        {
            const int y0 = static_cast<int>(0.80f * mh), y1 = std::min(mh - 1, static_cast<int>(0.96f * mh));
            const int n = y1 - y0 + 1;
            bool ok = n > 4;
            for (float fx : {0.60f, 0.80f}) {
                if (!ok) break;
                std::vector<unsigned char> col(static_cast<size_t>(n) * 4);
                glReadPixels(static_cast<int>(fx * mw), mh - 1 - y1, 1, n, GL_RGBA, GL_UNSIGNED_BYTE, col.data());
                auto lum_at = [&](float fy) {
                    /* brightest pixel within +-0.008 of the height around fy (rows are bottom-up) */
                    int best = 0;
                    const int c = static_cast<int>(fy * mh);
                    for (int y = c - static_cast<int>(0.008f * mh); y <= c + static_cast<int>(0.008f * mh); ++y) {
                        if (y < y0 || y > y1) continue;
                        const unsigned char *q = col.data() + static_cast<size_t>(y1 - y) * 4;
                        best = std::max(best, (q[0] + q[1] + q[2]) / 3);
                    }
                    return best;
                };
                const unsigned char *mid = col.data() + static_cast<size_t>(y1 - static_cast<int>(0.88f * mh)) * 4;
                ok = lum_at(0.829f) > 180 && lum_at(0.938f) > 180 && (mid[0] + mid[1] + mid[2]) / 3 < 60;
            }
            event_banner_ = ok;
        }
        chooser_panel_ = false;
        dialog_up_ = false;
        pause_up_ = false;
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        return;
    }
    event_banner_ = false;
    map_loaded_ = false;

    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(window, &dw, &dh);
    if (dw <= 0 || dh <= 0) return;
    GLint prev_fbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);

    auto lum = [](const unsigned char *p) { return (p[0] + p[1] + p[2]) / 3; };

    /* Dialog: six points of the cream panel (fractions of width / height). */
    static const float kPts[6][2] = {{0.30f, 0.52f}, {0.40f, 0.66f}, {0.50f, 0.52f},
                                     {0.60f, 0.66f}, {0.70f, 0.52f}, {0.65f, 0.70f}};
    int cream = 0;
    for (const auto &pt : kPts) {
        unsigned char px[4] = {};
        const int x = static_cast<int>(pt[0] * dw), y = dh - 1 - static_cast<int>(pt[1] * dh);
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        if (px[0] > 215 && px[1] > 205 && px[2] > 160 && px[2] < 225 && px[0] - px[2] > 15) ++cream;
    }
    dialog_up_ = cream >= 5;

    /* Pause menu: a cream objective box (0.36..0.60 of the height) on a flat brown panel that goes on below
     * it; points above and below the objective text, centred, in units of the height. */
    {
        auto read_at = [&](float dx_h, float fy, unsigned char *px) {
            const int x = static_cast<int>(0.5f * dw + dx_h * dh), y = dh - 1 - static_cast<int>(fy * dh);
            glReadPixels(std::max(0, std::min(dw - 1, x)), std::max(0, std::min(dh - 1, y)), 1, 1, GL_RGBA,
                         GL_UNSIGNED_BYTE, px);
        };
        int box = 0, panel = 0;
        for (float fy : {0.38f, 0.58f}) {
            for (float dx : {-0.40f, -0.20f, 0.20f, 0.40f}) {
                unsigned char px[4] = {};
                read_at(dx, fy, px);
                if (px[0] > 215 && px[1] > 205 && px[2] > 160 && px[2] < 225 && px[0] - px[2] > 15) ++box;
            }
        }
        for (float fy : {0.655f, 0.80f}) {
            for (float dx : {-0.42f, 0.42f}) {
                unsigned char px[4] = {};
                read_at(dx, fy, px);
                if (std::abs(px[0] - 171) < 16 && std::abs(px[1] - 112) < 16 && std::abs(px[2] - 66) < 16) ++panel;
            }
        }
        /* 4.5.2: brown above and below where 6.6.1 has the cream box. */
        int plain = 0;
        for (float fy : {0.47f, 0.67f}) {
            for (float dx : {-0.42f, -0.20f, 0.20f, 0.42f}) {
                unsigned char px[4] = {};
                read_at(dx, fy, px);
                if (std::abs(px[0] - 171) < 16 && std::abs(px[1] - 112) < 16 && std::abs(px[2] - 66) < 16) ++plain;
            }
        }
        const bool up661 = box >= 7 && panel >= 3, up452 = !up661 && plain >= 7;
        const bool was_up = pause_up_;
        const int was_n = pause_btn_n_;
        pause_up_ = up661 || up452;
        pause_btn_n_ = 0;
        if (pause_up_) {
            pause_layout_ = up452 ? 1 : 0;
            pause_seen_ms_ = SDL_GetTicks();
            /* The buttons: a row just above their text, where each is one stretch that is neither the brown
             * panel nor the dark gaps between them. */
            const float by = (pause_layout_ == 1 ? kPauseButtonY452 : kPauseButtonY) - 0.028f;
            const int x0 = std::max(0, static_cast<int>(0.5f * dw - 0.56f * dh));
            const int x1 = std::min(dw - 1, static_cast<int>(0.5f * dw + 0.56f * dh));
            const int n = x1 - x0 + 1;
            std::vector<unsigned char> row(static_cast<size_t>(n) * 4);
            glReadPixels(x0, dh - 1 - static_cast<int>(by * dh), n, 1, GL_RGBA, GL_UNSIGNED_BYTE, row.data());
            auto is_btn = [&](int i) {
                const unsigned char *q = row.data() + static_cast<size_t>(i) * 4;
                const bool brown = std::abs(q[0] - 171) < 16 && std::abs(q[1] - 112) < 16 && std::abs(q[2] - 66) < 16;
                return !brown && std::max(q[0], std::max(q[1], q[2])) >= 70;
            };
            float cx[8], w[8];
            int found = 0, start = -1;
            for (int i = 0; i <= n; ++i) {
                const bool b = i < n && is_btn(i);
                if (b && start < 0) start = i;
                if (!b && start >= 0) {
                    if (i - start >= static_cast<int>(0.15f * dh) && found < 8) {
                        cx[found] = (x0 + 0.5f * (start + i - 1)) / dw;
                        w[found] = static_cast<float>(i - start) / dh;
                        ++found;
                    }
                    start = -1;
                }
            }
            /* Two buttons alone could be those of an "are you sure?" window (brown too), so the menu's two
             * sliders have to be there as well: neither track lets the panel show anywhere along it. */
            auto slider_there = [&](int k) {
                const float sy = (pause_layout_ == 1 ? kSliderY452 : kSliderY661)[k];
                for (int i = 0; i <= 8; ++i) {
                    unsigned char px[4] = {};
                    read_at(kSliderLeft + 0.015f + (kSliderRight - kSliderLeft - 0.030f) * i / 8, sy, px);
                    if (std::abs(px[0] - 171) < 16 && std::abs(px[1] - 112) < 16 && std::abs(px[2] - 66) < 16)
                        return false;
                }
                return true;
            };
            if (found == 3 || (found == 2 && slider_there(0) && slider_there(1))) {
                for (int k = 0; k < found; ++k) {
                    pause_btn_cx_[k] = cx[k];
                    pause_btn_w_[k] = w[k];
                }
                pause_btn_n_ = found;
                /* Another number of buttons: the focus stays on resume if it was there. */
                if (was_n > 0 && was_n != found)
                    pause_focus_ = pause_focus_ >= was_n - 1 ? found - 1 : std::min(pause_focus_, found - 1);
            }
            /* Anything else (an "are you sure?" window over the menu) is left to the game-window navigator. */
            if (pause_btn_n_ == 0) pause_up_ = false;
            /* The sliders' knobs: just past where the green fill ends. */
            for (int k = 0; k < 2; ++k) {
                const float sy = (pause_layout_ == 1 ? kSliderY452 : kSliderY661)[k];
                const int sx0 = std::max(0, static_cast<int>(0.5f * dw + kSliderLeft * dh));
                const int sx1 = std::min(dw - 1, static_cast<int>(0.5f * dw + (kSliderRight + 0.01f) * dh));
                const int sn = sx1 - sx0 + 1;
                std::vector<unsigned char> srow(static_cast<size_t>(sn) * 4);
                glReadPixels(sx0, dh - 1 - static_cast<int>(sy * dh), sn, 1, GL_RGBA, GL_UNSIGNED_BYTE, srow.data());
                int last = -1;
                for (int i = 0; i < sn; ++i) {
                    const unsigned char *q = srow.data() + static_cast<size_t>(i) * 4;
                    if (q[1] > 140 && q[1] > q[0] + 50 && q[1] > q[2] + 50) last = i;
                }
                pause_knob_x_[k] = last < 0 ? 0.5f + (kSliderLeft + 0.010f) / (static_cast<float>(dw) / dh)
                                            : (sx0 + last + kKnobPastFill * dh) / dw;
            }
        }
        if (pause_up_ != was_up && pvz2_config()->verbose)
            pvz2_log("[gamepad] pause menu %s (box %d/8, panel %d/4, plain %d/8, buttons %d)",
                     pause_up_ ? "shown" : "gone", box, panel, plain, pause_btn_n_);
    }

    chooser_coin_up_ = chooser_gem_up_ = false;
    if (chooser && map_bar_661()) {
        /* Which upgrade buttons are there: the coin one's purple and the gem one's green, along a line
         * through the buttons' middle (either can be missing). */
        const int sx0 = static_cast<int>(0.50f * dh), sx1 = std::min(dw - 1, static_cast<int>(0.93f * dh));
        const int sn = sx1 - sx0 + 1;
        if (sn > 40) {
            std::vector<unsigned char> line(static_cast<size_t>(sn) * 4);
            glReadPixels(sx0, dh - 1 - static_cast<int>(kUpgradeY * dh), sn, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                         line.data());
            int purple = 0, green = 0;
            for (int i = 0; i < 40; ++i) {
                const int xi = i * (sn - 1) / 39;
                const unsigned char *q = line.data() + static_cast<size_t>(xi) * 4;
                const float xh = static_cast<float>(sx0 + xi) / dh;
                if (xh < 0.74f && q[2] > 100 && q[2] > q[1] + 40 && q[2] > q[0] + 30) ++purple;
                if (xh > 0.79f && q[1] > 100 && q[1] > q[0] + 40 && q[1] > q[2] + 40) ++green;
            }
            chooser_coin_up_ = purple >= 3;
            chooser_gem_up_ = green >= 2;
        }
    }
    if (chooser) {
        /* The card panel: x from 0.204H to 1.0H, y from 0.44H to 0.975H. */
        const float H = static_cast<float>(dh);
        const int x0 = static_cast<int>(0.204f * H), x1 = std::min(dw - 1, static_cast<int>(1.0f * H));
        const int ytop = static_cast<int>(0.44f * H), ybot = std::min(dh - 1, static_cast<int>(0.975f * H));
        const int w = x1 - x0 + 1, h = ybot - ytop + 1;
        std::vector<float> rows;
        if (w > 8 && h > 8) {
            probe_buf_.resize(static_cast<size_t>(w) * h * 4);
            glReadPixels(x0, dh - 1 - ybot, w, h, GL_RGBA, GL_UNSIGNED_BYTE, probe_buf_.data());
            const int step = std::max(1, w / 72);
            std::vector<int> v;
            std::vector<float> prof(static_cast<size_t>(h));
            for (int r = 0; r < h; ++r) {
                /* buffer row 0 is the bottom of the rectangle */
                const unsigned char *line = probe_buf_.data() + static_cast<size_t>(h - 1 - r) * w * 4;
                v.clear();
                for (int x = 0; x < w; x += step) v.push_back(lum(line + x * 4));
                std::sort(v.begin(), v.end());
                prof[static_cast<size_t>(r)] = static_cast<float>(v[v.size() * 9 / 10]);
            }
            /* The cards are always kCardStepY apart; only the scroll position changes. Find it as the offset
             * whose gap lines (one per step) are darkest, instead of reading each row on its own: the thin
             * gaps between 6.6.1's cards were missed now and then and the box jumped between rows. */
            const float pitch = kCardStepY * H;
            const int np = std::max(1, static_cast<int>(pitch));
            auto band = [&](float y) { /* mean of 3 pixel rows around y, -1 outside */
                const int c = static_cast<int>(y + 0.5f);
                if (c < 1 || c >= h - 1) return -1.0f;
                return (prof[static_cast<size_t>(c - 1)] + prof[static_cast<size_t>(c)] +
                        prof[static_cast<size_t>(c + 1)]) / 3.0f;
            };
            auto mean_at = [&](float first) {
                float sum = 0.0f;
                int n = 0;
                for (float y = first; y < h; y += pitch) {
                    const float b = band(y);
                    if (b >= 0.0f) { sum += b; ++n; }
                }
                return n >= 3 ? sum / n : 1e9f;
            };
            /* The whole gap counts, not its darkest line: that one is the shadow right below the card on 4.5.2
             * (the box sat 5 px too high) and either side of the level bar on 6.6.1 (it jumped between them). */
            std::vector<float> gap(static_cast<size_t>(np));
            for (int ph = 0; ph < np; ++ph) gap[static_cast<size_t>(ph)] = mean_at(static_cast<float>(ph));
            const int half = static_cast<int>(0.0065f * H);
            int best = -1;
            float best_sum = 1e12f, best_gap = 1e9f;
            for (int ph = 0; ph < np; ++ph) {
                float sum = 0.0f, low = 1e9f;
                for (int k = -half; k <= half; ++k) {
                    const float g = gap[static_cast<size_t>(((ph + k) % np + np) % np)];
                    sum += g;
                    low = std::min(low, g);
                }
                if (sum < best_sum) { best_sum = sum; best_gap = low; best = ph; }
            }
            if (best >= 0) {
                const float card = mean_at(best + pitch * 0.5f) < 1e8f ? mean_at(best + pitch * 0.5f) : 0.0f;
                /* a real panel: dark gaps, bright cards between them */
                if (best_gap < 170.0f && card - best_gap > 60.0f) {
                    for (float g = static_cast<float>(best) - pitch; g < h; g += pitch) {
                        const float c = (ytop + g + pitch * 0.5f) / H;
                        if (c >= 0.48f && c <= 0.945f) rows.push_back(c);
                    }
                }
            }
        }
        auto same_rows = [](const std::vector<float> &a, const std::vector<float> &b) {
            if (a.size() != b.size()) return false;
            for (size_t i = 0; i < a.size(); ++i)
                if (std::fabs(a[i] - b[i]) > 0.004f) return false;
            return true;
        };
        if (same_rows(rows, chooser_cand_)) {
            ++chooser_cand_n_;
        } else {
            chooser_cand_ = rows;
            chooser_cand_n_ = 1;
        }
        if (rows.size() >= 2) {
            chooser_miss_ = 0;
            if (chooser_cand_n_ >= 2 && !same_rows(rows, chooser_rows_)) {
                /* Keep the box where it was on screen: the nearest of the new rows. */
                if (chooser_col_ >= 1 && chooser_row_ >= 1 && chooser_row_ <= static_cast<int>(chooser_rows_.size())) {
                    const float y = chooser_rows_[static_cast<size_t>(chooser_row_ - 1)];
                    int best = 1;
                    for (int r = 1; r <= static_cast<int>(rows.size()); ++r)
                        if (std::fabs(rows[r - 1] - y) < std::fabs(rows[best - 1] - y)) best = r;
                    chooser_row_ = best;
                }
                chooser_rows_ = rows;
            }
        } else if (++chooser_miss_ >= 4) {
            chooser_rows_.clear();
        }
        chooser_panel_ = chooser_rows_.size() >= 2;
        if (chooser_col_ >= 1 && !chooser_rows_.empty() && chooser_row_ > static_cast<int>(chooser_rows_.size()))
            chooser_row_ = static_cast<int>(chooser_rows_.size());
    } else {
        chooser_panel_ = false;
        chooser_rows_.clear();
        chooser_cand_.clear();
        chooser_cand_n_ = chooser_miss_ = 0;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, prev_fbo);
}

float GamepadModule::right_edge_nx(float from_right_h) const { return 1.0f - from_right_h / aspect(); }

float GamepadModule::chooser_upgrade_x() const {
    if (!map_bar_661()) return kUpgradeX;
    if (chooser_coin_up_) return kUpgradeCoin661X;
    return chooser_gem_up_ ? kUpgradeGem661X : -1.0f; /* -1: no upgrade button */
}

float GamepadModule::chooser_zen_x() const {
    return pvz2_game_level_last_stand() ? kChooserZenXLastStand : kChooserZenX;
}

float GamepadModule::aspect() const {
    int ww = 0, wh = 0;
    if (window_) SDL_GetWindowSize(window_, &ww, &wh);
    if (ww <= 0 || wh <= 0) return 16.0f / 9.0f;
    return static_cast<float>(ww) / static_cast<float>(wh);
}

int GamepadModule::bank_slots() const {
    if (chooser_active()) return kBankSlots;
    if (pvz2_game_level_minigame() == PVZ2_MINIGAME_VASEBREAKER) return 1; /* the endless one's cherry bomb */
    return pvz2_game_level_has_conveyor() ? kConveyorSlots : kBankSlots;
}

void GamepadModule::bank_slot_center(int slot, bool conveyor, float *nx, float *ny) const {
    *nx = kBankX / aspect();
    *ny = conveyor ? kConveyorY0 + kConveyorStep * static_cast<float>(slot - 1)
                   : kBankY0 + kBankStep * static_cast<float>(slot - 1);
}

void GamepadModule::bank_packet_size_px(float H, float *pw, float *ph) const {
    *pw = kPacketW * H;
    *ph = kPacketH * H;
}

void GamepadModule::grid_cell_norm(float *nx, float *ny) const {
    if (!use_43_) {
        *nx = kLawnX0 + kLawnStepX * static_cast<float>(grid_col_ - 1);
        *ny = kLawnY0 + kLawnStepY * static_cast<float>(grid_row_ - 1);
    } else {
        *nx = grid_ax_ + grid_bx_ * static_cast<float>(grid_col_);
        *ny = grid_ay_ + grid_by_ * static_cast<float>(grid_row_);
    }
    if (pvz2_game_level_minigame() == PVZ2_MINIGAME_CAMELS) {
        /* Mummy Memory: the zombies hold their tablets above the tile they walk on. */
        float tw = 0.0f, th = 0.0f;
        grid_tile_size_norm(&tw, &th);
        *ny -= 0.35f * th;
    }
}

void GamepadModule::grid_tile_size_norm(float *tw, float *th) const {
    if (!use_43_) {
        *tw = kLawnStepX;
        *th = kLawnStepY;
        return;
    }
    *tw = std::fabs(grid_bx_);
    *th = std::fabs(grid_by_);
}

void GamepadModule::chooser_cell_center(float *nx, float *ny) const {
    if (chooser_col_ == 0) {
        bank_slot_center(chooser_row_, false, nx, ny);
        return;
    }
    *nx = (kCardX0 + kCardStepX * static_cast<float>(chooser_col_ - 1)) / aspect();
    if (chooser_row_ >= 1 && chooser_row_ <= static_cast<int>(chooser_rows_.size()))
        *ny = chooser_rows_[static_cast<size_t>(chooser_row_ - 1)];
    else
        *ny = kCardY0 + kCardStepY * static_cast<float>(chooser_row_ - 1);
}

void GamepadModule::queue_tap(float delay_sec, float nx, float ny) {
    pending_taps_.push_back({delay_sec, -1, nx, ny});
}

void GamepadModule::queue_touch(float delay_sec, int type, float nx, float ny) {
    pending_taps_.push_back({delay_sec, type, nx, ny});
}

void GamepadModule::queue_tap_bind(float delay_sec, const char *name) {
    const int idx = find_focus_by_name(name);
    if (idx < 0) return;
    const FocusPoint &fp = focus_points_[static_cast<size_t>(idx)];
    queue_tap(delay_sec, fp.nx, fp.ny);
}

/* A slow drag with a pause before letting go, so the list moves by the distance dragged and does not
 * fling on. */
void GamepadModule::queue_scroll_drag(float from_ny, float to_ny, float nx) {
    const int kSteps = 8;
    const float kStepSec = 0.02f;
    queue_touch(0.0f, PVZ2_TOUCH_DOWN, nx, from_ny);
    for (int i = 1; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps;
        queue_touch(kStepSec * i, PVZ2_TOUCH_MOVE, nx, from_ny + (to_ny - from_ny) * t);
    }
    for (int i = 1; i <= 6; ++i) queue_touch(kStepSec * (kSteps + i), PVZ2_TOUCH_MOVE, nx, to_ny);
    queue_touch(kStepSec * (kSteps + 7), PVZ2_TOUCH_UP, nx, to_ny);
}

/* A quick horizontal swipe (the main menu carousel): no pause before letting go, so it flicks. */
void GamepadModule::queue_swipe(float from_nx, float to_nx, float ny) {
    const int kSteps = 8;
    const float kStepSec = 0.02f;
    queue_touch(0.0f, PVZ2_TOUCH_DOWN, from_nx, ny);
    for (int i = 1; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps;
        queue_touch(kStepSec * i, PVZ2_TOUCH_MOVE, from_nx + (to_nx - from_nx) * t, ny);
    }
    queue_touch(kStepSec * (kSteps + 1), PVZ2_TOUCH_UP, to_nx, ny);
}

/* The main menu with the controller in use: the right stick turns the news carousel. */
bool GamepadModule::menu_active() const {
    return controller_mode_ && controller_ready() && !overlay_open() && pvz2_game_on_main_menu() && !modal_up_;
}

void GamepadModule::tick_pending_taps(float dt_sec) {
    /* Each entry's delay counts from when it was queued; all of them tick together. */
    for (PendingTap &t : pending_taps_) t.delay -= dt_sec;
    while (!pending_taps_.empty() && pending_taps_.front().delay <= 0.0f) {
        const PendingTap t = pending_taps_.front();
        pending_taps_.erase(pending_taps_.begin());
        int tx = 0, ty = 0;
        if (!map_norm_to_touch(t.nx, t.ny, &tx, &ty)) continue;
        if (t.type < 0) {
            if (t.pickup) {
                pvz2_input_push_pickup_tap(tx, ty);
            } else {
                pvz2_input_push_touch(PVZ2_TOUCH_DOWN, tx, ty);
                pvz2_input_push_touch(PVZ2_TOUCH_UP, tx, ty);
            }
        } else {
            pvz2_input_push_touch(t.type, tx, ty);
            tap_finger_down_ = t.type != PVZ2_TOUCH_UP;
            tap_finger_x_ = tx;
            tap_finger_y_ = ty;
        }
    }
}

/* Forgets what is queued. A finger already down is lifted: left there, the game would take every later drag for a
 * second finger and ignore it. */
void GamepadModule::drop_pending_taps() {
    pending_taps_.clear();
    if (tap_finger_down_) pvz2_input_push_touch(PVZ2_TOUCH_UP, tap_finger_x_, tap_finger_y_);
    tap_finger_down_ = false;
}

/* Minigames. The box, D-pad and A (tap the tile) serve them all; what changes is told by the level's modules:
 *  - Beghouled: plants change places instead of being planted. A takes the box's plant and the next direction
 *    swaps it (a finger's drag to the next tile); B or A again lets go. LB / RB pick an upgrade from the bank and
 *    the shovel's button buys it, there being nothing to feed. Its own shovel (a power-up) digs on the next A.
 *  - Vasebreaker, Mummy Memory and Cannons Away have no seed bank, so none is framed and A only taps (the endless
 *    Vasebreaker has one packet, which LB / RB take for the next A).
 *  - Minecarts (Wild West): holding RT on one, a direction drags it. */
bool GamepadModule::bank_shown() const {
    const int kind = pvz2_game_level_minigame();
    return pvz2_game_is_in_level() && !pvz2_game_is_paused() && pvz2_game_level_has_seed_bank() &&
           kind != PVZ2_MINIGAME_CAMELS && kind != PVZ2_MINIGAME_CANNONS;
}

bool GamepadModule::swap_mode() const { return pvz2_game_level_minigame() == PVZ2_MINIGAME_BEGHOULED; }

/* Only the lawn and the top right buttons on screen: no shovel, plant food or power-ups. So are the minigames'
 * tutorials, whatever comes after. */
bool GamepadModule::bare_board() const {
    const int kind = pvz2_game_level_minigame();
    return kind == PVZ2_MINIGAME_CAMELS || kind == PVZ2_MINIGAME_CANNONS || !pvz2_game_is_in_level();
}

/* Beghouled is played on the first eight columns. */
int GamepadModule::max_grid_col() const { return swap_mode() ? std::min(8, grid_cols_) : grid_cols_; }

/* The first column the box may go to in a row: 0, the lawn mowers' (left of the first tile, where holding A
 * launches the mower), only while that row has one ready and for players who own the store's mower upgrade
 * ([gamepad] manual_mowers = 1). Not while a plant or a power-up is being aimed. */
int GamepadModule::min_grid_col(int row) {
    if (aiming_ || power_active_ || swap_grab_ || tile_power_) return 1;
    return pvz2_game_mower_in_row(row) && mower_column_allowed() ? 0 : 1;
}

/* A finger dragged from a tile to the next one. */
void GamepadModule::queue_tile_drag(int row, int col, DpadDir dir) {
    const int r = grid_row_, c = grid_col_;
    float x = 0.0f, y = 0.0f, tw = 0.0f, th = 0.0f;
    grid_row_ = row;
    grid_col_ = col;
    grid_cell_norm(&x, &y);
    grid_row_ = r;
    grid_col_ = c;
    grid_tile_size_norm(&tw, &th);
    const float dx = dir == DpadDir::Left ? -tw : dir == DpadDir::Right ? tw : 0.0f;
    const float dy = dir == DpadDir::Up ? -th : dir == DpadDir::Down ? th : 0.0f;
    const int kSteps = 5;
    const float kStepSec = 0.02f;
    queue_touch(0.0f, PVZ2_TOUCH_DOWN, x, y);
    for (int i = 1; i <= kSteps; ++i) {
        const float t = static_cast<float>(i) / kSteps;
        queue_touch(kStepSec * i, PVZ2_TOUCH_MOVE, x + dx * t, y + dy * t);
    }
    queue_touch(kStepSec * (kSteps + 1), PVZ2_TOUCH_UP, x + dx, y + dy);
}

/* The finger on a minecart glides after the box (12 tiles a second) and is lifted once RT is let go and it has
 * got there. */
void GamepadModule::tick_cart_finger(float dt_sec) {
    if (!cart_finger_) return;
    float x = 0.0f, y = 0.0f, tw = 0.0f, th = 0.0f;
    grid_cell_norm(&x, &y);
    grid_tile_size_norm(&tw, &th);
    const float mx = 12.0f * tw * dt_sec, my = 12.0f * th * dt_sec;
    const float nx = cart_x_ + std::max(-mx, std::min(mx, x - cart_x_));
    const float ny = cart_y_ + std::max(-my, std::min(my, y - cart_y_));
    if (nx != cart_x_ || ny != cart_y_) {
        cart_x_ = nx;
        cart_y_ = ny;
        queue_touch(0.0f, PVZ2_TOUCH_MOVE, nx, ny);
    } else if (!cart_rt_) {
        queue_touch(0.0f, PVZ2_TOUCH_UP, nx, ny);
        cart_finger_ = false;
    }
}

/* Beghouled: buys the upgrade framed in the seed bank. */
void GamepadModule::buy_upgrade() {
    if (seed_slot_ <= 0 || !bank_shown()) return;
    float px = 0.0f, py = 0.0f;
    bank_slot_center(seed_slot_, false, &px, &py);
    swap_grab_ = false;
    queue_tap(0.0f, px, py);
    rumble_now(0.25f, 0.25f, 90);
}

/* Taps the tile under the box at its centre and four points around it: a sun or coin lying anywhere
 * on the tile is picked up, and a tap on bare lawn or on a plant does nothing when no packet, shovel
 * or plant food is armed (and none is: those are only armed for the instant of an A / X / Y press). */
void GamepadModule::sweep_tile_for_pickups() {
    /* Nothing to pick up in Mummy Memory, Cannons Away and the tutorials, where a tap plays. */
    if (bare_board()) return;
    float cx = 0.0f, cy = 0.0f, tw = 0.0f, th = 0.0f;
    grid_cell_norm(&cx, &cy);
    grid_tile_size_norm(&tw, &th);
    static const float kOff[5][2] = {{0, 0}, {-0.3f, -0.3f}, {0.3f, -0.3f}, {-0.3f, 0.3f}, {0.3f, 0.3f}};
    for (const auto &o : kOff) pending_taps_.push_back({0.0f, -1, cx + o[0] * tw, cy + o[1] * th, true});
}

void GamepadModule::grid_move(DpadDir dir) {
    int r = grid_row_, c = grid_col_;
    switch (dir) {
        case DpadDir::Up: --r; break;
        case DpadDir::Down: ++r; break;
        case DpadDir::Left: --c; break;
        case DpadDir::Right: ++c; break;
        default: return;
    }
    if (pvz2_game_level_minigame() == PVZ2_MINIGAME_CANNONS) c = grid_col_; /* only the cannons, see tick_grid */
    /* Beghouled: with a plant held, the direction swaps it with its neighbour and the box goes along. */
    if (swap_grab_) {
        if (r < 1 || r > grid_rows_ || c < 1 || c > max_grid_col()) return;
        queue_tile_drag(grid_row_, grid_col_, dir);
        swap_grab_ = false;
        grid_row_ = r;
        grid_col_ = c;
        rumble_now(0.25f, 0.20f, 70);
        return;
    }
    /* RT held on a minecart: the direction drags it along its rails. */
    if (cart_rt_) {
        if (r < 1 || r > grid_rows_ || c < 1 || c > max_grid_col()) return;
        if (!cart_finger_) {
            grid_cell_norm(&cart_x_, &cart_y_);
            queue_touch(0.0f, PVZ2_TOUCH_DOWN, cart_x_, cart_y_);
            cart_finger_ = true;
        }
        cart_moved_ = true; /* the finger follows the box, see tick_cart_finger */
        grid_row_ = r;
        grid_col_ = c;
        rumble_now(0.20f, 0.15f, 60);
        return;
    }
    if (cart_finger_) return; /* RT just let go: the box waits for the cart */
    if (r < 1 || r > grid_rows_ || c > max_grid_col()) return;
    /* Up or down along the mowers to a row without one: back onto the lawn. */
    if (c == 0 && grid_col_ == 0 && min_grid_col(r) == 1) c = 1;
    if (c < min_grid_col(r)) return;
    grid_row_ = r;
    grid_col_ = c;
    sweep_timer_ = 0.0f;
    if (!aiming_ && !power_active_ && !tile_power_) sweep_tile_for_pickups();
}

void GamepadModule::chooser_move(DpadDir dir) {
    if (chooser_col_ == 0) {
        /* In the seed bank: up/down along the 8 slots, right back into the cards at the nearest row. */
        if (dir == DpadDir::Up && chooser_row_ > 1) --chooser_row_;
        else if (dir == DpadDir::Down && chooser_row_ < kBankSlots) ++chooser_row_;
        else if (dir == DpadDir::Right) {
            const float y = kBankY0 + kBankStep * static_cast<float>(chooser_row_ - 1);
            int best = 1;
            for (int r = 1; r <= static_cast<int>(chooser_rows_.size()); ++r)
                if (std::fabs(chooser_rows_[r - 1] - y) < std::fabs(chooser_rows_[best - 1] - y)) best = r;
            chooser_col_ = 1;
            chooser_row_ = best;
        }
        return;
    }
    const float list_x = (kCardX0 + kCardStepX * 2.0f) / aspect(); /* drag in the middle column */
    switch (dir) {
        case DpadDir::Left:
            if (chooser_col_ > 1) {
                --chooser_col_;
            } else {
                /* Into the seed bank, at the slot nearest this row. */
                float y = 0.0f, unused = 0.0f;
                chooser_cell_center(&unused, &y);
                int best = 1;
                for (int k = 1; k <= kBankSlots; ++k)
                    if (std::fabs(kBankY0 + kBankStep * (k - 1) - y) < std::fabs(kBankY0 + kBankStep * (best - 1) - y))
                        best = k;
                chooser_col_ = 0;
                chooser_row_ = best;
            }
            break;
        case DpadDir::Right:
            if (chooser_col_ < kCardCols) ++chooser_col_;
            break;
        case DpadDir::Up:
            if (chooser_row_ > 1) {
                --chooser_row_;
            } else {
                /* Scroll the list down one row; the box stays on the top row. */
                const float y = kCardY0 + kCardStepY * 0.5f;
                queue_scroll_drag(y, y + kCardStepY, list_x);
            }
            break;
        case DpadDir::Down:
            if (chooser_row_ < std::max(1, static_cast<int>(chooser_rows_.size()))) {
                ++chooser_row_;
            } else {
                const float y = kCardY0 + kCardStepY * 2.5f;
                queue_scroll_drag(y, y - kCardStepY, list_x);
            }
            break;
        default:
            break;
    }
}

void GamepadModule::nav_step(DpadDir dir) {
    if (pause_menu_active()) pause_move(dir);
    else if (modal_active()) modal_move(dir);
    else if (zen_active()) zen_move(dir);
    else if (chooser_active()) chooser_move(dir);
    else if (level_active()) grid_move(dir);
    else dpad_jump(dir);
}

int GamepadModule::handle_grid_button(SDL_GameControllerButton button, bool down) {
    /* Start pauses in a level and in the chooser, even during the intro wait. */
    if (button == SDL_CONTROLLER_BUTTON_START) {
        const std::string act = bound_action(button);
        if (down) {
            if (level_active() && grid_ready() && !act.empty() && act != "pause") {
                lawn_action(act);
            } else {
                queue_tap(0.0f, right_edge_nx(kPauseFromRight), kTopButtonsY);
                rumble_now(0.10f, 0.15f, 50);
            }
        }
        return 1;
    }
    if (!grid_ready()) return 1; /* swallowed while the camera pans in */
    if (chooser_active()) return handle_chooser_button(button, down);
    float cx = 0.0f, cy = 0.0f;
    grid_cell_norm(&cx, &cy);
    const bool packets = bank_shown();
    const bool conveyor = pvz2_game_level_has_conveyor() != 0;
    /* B, X, Y, L3 and R3 do what Settings -> Controller assigns them, on the box's tile; unassigned ones
     * keep their lawn-mode job below. */
    if (button == SDL_CONTROLLER_BUTTON_B || button == SDL_CONTROLLER_BUTTON_X || button == SDL_CONTROLLER_BUTTON_Y ||
        button == SDL_CONTROLLER_BUTTON_LEFTSTICK || button == SDL_CONTROLLER_BUTTON_RIGHTSTICK) {
        const std::string act = bound_action(button);
        if (!act.empty()) {
            if (down) lawn_action(act);
            return 1;
        }
    }
    switch (button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: {
            const DpadDir d = dpad_from_button(static_cast<Uint8>(button));
            if (down) on_dpad_press(d);
            else on_dpad_release(d);
            return 1;
        }
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
            if (down && packets) bank_step(button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER ? 1 : -1);
            return 1;
        case SDL_CONTROLLER_BUTTON_BACK:
            /* Back: pick a power-up (each press moves to the next one); A uses it. */
            if (down && !bare_board()) {
                power_sel_ = power_sel_ % 3 + 1;
                rumble_now(0.0f, 0.12f, 30);
            }
            return 1;
        case SDL_CONTROLLER_BUTTON_A:
            /* The mower column: a mower launches when it is pressed and held (with the mower upgrade), so A puts
             * a finger on it and letting go of A lifts it. */
            if (!down && mower_held_) {
                queue_touch(0.0f, PVZ2_TOUCH_UP, mower_hold_x_, mower_hold_y_);
                mower_held_ = false;
                return 1;
            }
            if (down && grid_col_ == 0 && power_sel_ == 0 && !power_active_ && !aiming_) {
                queue_touch(0.0f, PVZ2_TOUCH_DOWN, cx, cy);
                mower_held_ = true;
                mower_hold_x_ = cx;
                mower_hold_y_ = cy;
                mower_hold_ms_ = SDL_GetTicks();
                rumble_now(0.30f, 0.20f, 120);
                return 1;
            }
            if (down && !cart_finger_) {
                if (power_sel_ > 0) {
                    activate_power(power_sel_);
                } else if (tile_power_) {
                    queue_tap(0.0f, cx, cy);
                    tile_power_ = false;
                    rumble_now(0.35f, 0.30f, 80);
                } else if (swap_mode()) {
                    swap_grab_ = !swap_grab_;
                    rumble_now(0.10f, 0.15f, 40);
                } else if (power_active_) {
                    /* A power-up is running: A uses it on whatever is on the box's tile. */
                    queue_tap(0.0f, cx, cy);
                    rumble_now(0.35f, 0.30f, 80);
                } else if (aiming_) {
                    /* A also fires an aimed plant at the box. */
                    queue_tap(0.0f, cx, cy);
                    aiming_ = false;
                    rumble_now(0.40f, 0.30f, 120);
                } else if (seed_slot_ > 0 && packets) {
                    float px = 0.0f, py = 0.0f;
                    bank_slot_center(seed_slot_, conveyor, &px, &py);
                    if (conveyor) py = conveyor_y_;
                    queue_tap(0.0f, px, py);
                    queue_tap(kTapGapSec, cx, cy);
                    rumble_now(0.25f, 0.20f, 70);
                    if (pvz2_game_level_minigame() == PVZ2_MINIGAME_VASEBREAKER) seed_slot_ = 0;
                } else {
                    queue_tap(0.0f, cx, cy); /* no packet chosen: just tap the tile */
                    rumble_now(0.15f, 0.10f, 50);
                }
            }
            return 1;
        case SDL_CONTROLLER_BUTTON_X:
        case SDL_CONTROLLER_BUTTON_Y:
            return 1; /* unassigned in Settings -> Controller */
        case SDL_CONTROLLER_BUTTON_LEFTSTICK:
            /* Last Stand: L3 starts the battle once the lawn is ready. */
            if (!pvz2_game_level_last_stand()) return 0;
            if (down && !last_stand_started_) {
                queue_tap(0.0f, right_edge_nx(kLastStandFromRight), kLastStandY);
                last_stand_started_ = true;
                rumble_now(0.40f, 0.40f, 200);
            }
            return 1;
        case SDL_CONTROLLER_BUTTON_B:
            if (down) {
                if (power_sel_ > 0 || power_active_) {
                    power_sel_ = 0;
                    power_active_ = false;
                } else if (tile_power_) {
                    tile_power_ = false;
                } else if (swap_mode()) {
                    swap_grab_ = false;
                } else if (aiming_) {
                    /* Tapping the picked plant again puts it down without firing. */
                    const int r = grid_row_, c = grid_col_;
                    grid_row_ = aim_row_;
                    grid_col_ = aim_col_;
                    float ax = 0.0f, ay = 0.0f;
                    grid_cell_norm(&ax, &ay);
                    grid_row_ = r;
                    grid_col_ = c;
                    queue_tap(0.0f, ax, ay);
                    aiming_ = false;
                } else {
                    seed_slot_ = 0;
                }
            }
            return 1;
        default:
            return 0;
    }
}

/* What Settings -> Controller ([gamepad_binds]) assigns to a button: a [shortcuts] name without its
 * "bind_" prefix ("shovel", "power_2", ...), or empty when the button is unassigned. */
std::string GamepadModule::bound_action(SDL_GameControllerButton button) const {
    const auto it = bind_by_button_.find(button);
    if (it == bind_by_button_.end()) return std::string();
    const char *n = it->second.c_str();
    if (SDL_strncasecmp(n, "bind_", 5) == 0) n += 5;
    if (!n[0] || SDL_strcasecmp(n, "NULL") == 0) return std::string();
    return n;
}

/* An assigned action, done on the box's tile the way a finger would: shovel and Plant Food are tapped and
 * then the tile; a power-up is switched on and then aimed with A; anything else is just pressed. */
void GamepadModule::lawn_action(const std::string &action) {
    if (bare_board() && action != "pause" && action != "speed") return;
    float cx = 0.0f, cy = 0.0f;
    grid_cell_norm(&cx, &cy);
    if (swap_mode() && (action == "shovel" || action == "plant_food")) {
        if (action == "shovel") buy_upgrade();
        return;
    }
    if (action == "shovel" || action == "plant_food") {
        if (aiming_ || grid_col_ == 0) return; /* nothing to dig up or feed in the mower column */
        queue_tap_bind(0.0f, action.c_str());
        queue_tap(kTapGapSec, cx, cy);
        if (action == "shovel") rumble_now(0.30f, 0.15f, 90);
        else rumble_now(0.45f, 0.45f, 180);
    } else if (action.compare(0, 6, "power_") == 0 && action.size() == 7 && action[6] >= '1' && action[6] <= '3') {
        activate_power(action[6] - '0');
    } else {
        queue_tap_bind(0.0f, action.c_str());
        rumble_now(0.10f, 0.15f, 50);
    }
}

void GamepadModule::activate_power(int n) {
    char name[16];
    std::snprintf(name, sizeof(name), "power_%d", n);
    queue_tap_bind(0.0f, name);
    power_sel_ = 0;
    aiming_ = false;
    rumble_now(0.40f, 0.40f, 160);
    swap_grab_ = false;
    if (swap_mode() && n != 3) { /* Beghouled's shuffle needs no target and its shovel takes the box's tile */
        tile_power_ = n == 2;
        return;
    }
    tile_power_ = false;
    power_active_ = true;
    power_timer_ = 0.0f;
    /* Power-ups are aimed at zombies, tapped or dragged where they stand, so the selector steps aside and
     * the cursor takes over from the box's tile: left stick moves it, A is the finger (hold and move to
     * drag), B goes back to the selector. It ends by itself after the power-up's time. */
    float cx = 0.0f, cy = 0.0f;
    grid_cell_norm(&cx, &cy);
    int wx = 0, wy = 0;
    norm_to_window(cx, cy, &wx, &wy);
    warp_cursor(wx, wy);
    snap_nav_ = false;
}

int GamepadModule::handle_chooser_button(SDL_GameControllerButton button, bool down) {
    switch (button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: {
            const DpadDir d = dpad_from_button(static_cast<Uint8>(button));
            if (down) on_dpad_press(d);
            else on_dpad_release(d);
            return 1;
        }
        case SDL_CONTROLLER_BUTTON_A:
            if (down) {
                /* A card goes into the seed bank; a packet in the bank goes back. */
                float nx = 0.0f, ny = 0.0f;
                chooser_cell_center(&nx, &ny);
                queue_tap(0.0f, nx, ny);
                rumble_now(0.20f, 0.15f, 60);
            }
            return 1;
        case SDL_CONTROLLER_BUTTON_Y:
            if (down) {
                queue_tap(0.0f, right_edge_nx(kRockFromRight), kRockY); /* "Let's rock!" */
                rumble_now(0.35f, 0.35f, 150);
            }
            return 1;
        case SDL_CONTROLLER_BUTTON_X:
            if (down) {
                queue_tap(0.0f, kReselectX / aspect(), kReselectY); /* pick the same plants again */
                rumble_now(0.20f, 0.15f, 60);
            }
            return 1;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
            if (down) chooser_col_ = 0; /* jump to the seed bank */
            return 1;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
            /* The "upgrade" button of the plant shown in the info panel (6.6.1: the coin one when it is
             * showing, else the gem one). */
            if (down && chooser_upgrade_x() > 0.0f) {
                queue_tap(0.0f, chooser_upgrade_x() / aspect(), kUpgradeY);
                rumble_now(0.10f, 0.15f, 50);
            }
            return 1;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK:
            /* 6.6.1: the gem upgrade, next to the coin one (RB) once the plant is ready. */
            if (!map_bar_661()) return 0;
            if (down && chooser_gem_up_) {
                queue_tap(0.0f, kUpgradeGem661X / aspect(), kUpgradeY);
                rumble_now(0.10f, 0.15f, 50);
            }
            return 1;
        case SDL_CONTROLLER_BUTTON_B:
            return 1; /* nothing to cancel here; swallowed so it does not tap a stray bind */
        default:
            return 0;
    }
}

/* LB / RB (and the right stick): the next or previous seed packet. On a conveyor belt the frame snaps to
 * the next packet position along the belt from wherever it slid to. */
bool GamepadModule::nearest_belt_packet(float y, float max_dist, float *out) const {
    float best = max_dist;
    bool found = false;
    for (float p : belt_packets_) {
        if (std::fabs(p - y) <= best) {
            best = std::fabs(p - y);
            *out = p;
            found = true;
        }
    }
    return found;
}

void GamepadModule::bank_step(int step) {
    if (pvz2_game_level_has_conveyor() && !belt_packets_.empty()) {
        /* The next packet down the belt (RB) or up (LB), wrapping round; the first press takes the top one. */
        const float cur = seed_slot_ == 0 ? (step > 0 ? -1.0f : 2.0f) : conveyor_y_;
        float pick = -1.0f;
        if (step > 0) {
            for (float p : belt_packets_)
                if (p > cur + 0.02f) { pick = p; break; }
            if (pick < 0.0f) pick = belt_packets_.front();
        } else {
            for (auto it = belt_packets_.rbegin(); it != belt_packets_.rend(); ++it)
                if (*it < cur - 0.02f) { pick = *it; break; }
            if (pick < 0.0f) pick = belt_packets_.back();
        }
        seed_slot_ = 1;
        conveyor_y_ = pick;
        belt_lost_frames_ = 0;
    } else if (pvz2_game_level_has_conveyor()) {
        const float top = kConveyorY0, bottom = kConveyorY0 + kConveyorStep * (kConveyorSlots - 1);
        if (seed_slot_ == 0) {
            seed_slot_ = 1;
            conveyor_y_ = step > 0 ? top : bottom;
        } else {
            const float k = (conveyor_y_ - kConveyorY0) / kConveyorStep;
            float next = step > 0 ? std::floor(k + 0.01f) + 1.0f : std::ceil(k - 0.01f) - 1.0f;
            if (next < 0.0f) next = kConveyorSlots - 1;
            if (next > kConveyorSlots - 1) next = 0.0f;
            conveyor_y_ = kConveyorY0 + kConveyorStep * next;
        }
        conveyor_y_ = std::max(top, std::min(bottom, conveyor_y_));
    } else {
        const int n = bank_slots();
        int slot = seed_slot_ == 0 ? (step > 0 ? 1 : n) : seed_slot_ + step;
        if (slot < 1) slot = n;
        if (slot > n) slot = 1;
        seed_slot_ = slot;
    }
    rumble_now(0.0f, 0.12f, 30);
}

/* Right stick up/down: on a conveyor it slides the frame along the belt (to catch a packet still on its
 * way up); with a regular seed bank it steps packet by packet like LB / RB. */
void GamepadModule::tick_bank_right_stick(float dt_sec) {
    if (!bank_shown()) return;
    const float ry = axis_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_RIGHTY));
    if (pvz2_game_level_has_conveyor()) {
        if (std::fabs(ry) < stick_deadzone_) {
            /* Let go: settle on the nearest packet position, where the packets stop. */
            if (conveyor_sliding_) {
                conveyor_sliding_ = false;
                float y = 0.0f;
                if (nearest_belt_packet(conveyor_y_, 1.0f, &y)) {
                    conveyor_y_ = y; /* the packet nearest to where the stick left the frame */
                } else {
                    const float k = std::round((conveyor_y_ - kConveyorY0) / kConveyorStep);
                    conveyor_y_ = kConveyorY0 + kConveyorStep * std::max(0.0f, std::min(float(kConveyorSlots - 1), k));
                }
            }
            return;
        }
        conveyor_sliding_ = true;
        belt_lost_frames_ = 0;
        if (seed_slot_ == 0) seed_slot_ = 1;
        const float top = kConveyorY0, bottom = kConveyorY0 + kConveyorStep * (kConveyorSlots - 1);
        conveyor_y_ = std::max(top, std::min(bottom, conveyor_y_ + ry * kConveyorSlideSpeed * dt_sec));
        return;
    }
    DpadDir d = DpadDir::None;
    if (ry <= -kStickTileThreshold) d = DpadDir::Up;
    else if (ry >= kStickTileThreshold) d = DpadDir::Down;
    if (d != rstick_dir_) {
        rstick_dir_ = d;
        rstick_timer_ = 0.0f;
        rstick_interval_ = kDpadRepeatInitialSec;
        if (d != DpadDir::None) bank_step(d == DpadDir::Down ? 1 : -1);
    } else if (d != DpadDir::None) {
        rstick_timer_ += dt_sec;
        if (rstick_timer_ >= rstick_interval_) {
            rstick_timer_ -= rstick_interval_;
            rstick_interval_ = std::max(kDpadRepeatMinSec, rstick_interval_ - kDpadRepeatAccelSec);
            bank_step(d == DpadDir::Down ? 1 : -1);
        }
    }
}

/* RT: plants you tap and then point somewhere (Banana Launcher, Strawburst-style plants...). The first
 * press taps the plant under the box and starts aiming; the box turns red and stops collecting (a pickup
 * tap would fire it); the next RT or A fires at the box, B puts it down. */
void GamepadModule::tick_aim_trigger(float dt_sec) {
    const bool rt = trigger_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERRIGHT)) >=
                    trigger_threshold_;
    bool fire = rt && !rt_prev_;
    if (swap_mode()) {
        fire = false; /* plants cannot be aimed there: a tap is the start of a swap */
    } else if (pvz2_game_level_has_railcarts() && !aiming_) {
        /* On rails RT may be about to drag the cart, so it only aims when it is let go without having moved. */
        if (fire && grid_col_ > 0) {
            cart_rt_ = true;
            cart_moved_ = cart_finger_; /* still on its way from the last drag: go on with it */
        }
        fire = !rt && cart_rt_ && !cart_moved_;
        if (!rt) cart_rt_ = false;
    }
    tick_cart_finger(dt_sec);
    if (fire && !(grid_col_ == 0 && !aiming_)) { /* no plant to aim with in the mower column */
        float cx = 0.0f, cy = 0.0f;
        grid_cell_norm(&cx, &cy);
        queue_tap(0.0f, cx, cy);
        if (!aiming_) {
            aiming_ = true;
            aim_row_ = grid_row_;
            aim_col_ = grid_col_;
            aim_timer_ = 0.0f;
            rumble_now(0.20f, 0.30f, 80);
        } else {
            aiming_ = false;
            rumble_now(0.40f, 0.30f, 120);
        }
    }
    rt_prev_ = rt;
    /* A plant that fired by itself on the first tap (nothing to aim) must not keep the box red forever. */
    if (aiming_) {
        aim_timer_ += dt_sec;
        if (aim_timer_ > 8.0f) aiming_ = false;
    }
}

/* Left stick steps one cell at a time, like a held D-pad. */
void GamepadModule::tick_stick_steps(float dt_sec, void (GamepadModule::*step)(DpadDir)) {
    const float sx = axis_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTX));
    const float sy = axis_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTY));
    DpadDir d = DpadDir::None;
    if (std::fabs(sx) >= kStickTileThreshold || std::fabs(sy) >= kStickTileThreshold) {
        if (std::fabs(sx) > std::fabs(sy)) d = sx > 0 ? DpadDir::Right : DpadDir::Left;
        else d = sy > 0 ? DpadDir::Down : DpadDir::Up;
    }
    if (d != stick_dir_) {
        stick_dir_ = d;
        stick_repeat_timer_ = 0.0f;
        stick_repeat_interval_ = kDpadRepeatInitialSec;
        if (d != DpadDir::None) (this->*step)(d);
    } else if (d != DpadDir::None) {
        stick_repeat_timer_ += dt_sec;
        if (stick_repeat_timer_ >= stick_repeat_interval_) {
            stick_repeat_timer_ -= stick_repeat_interval_;
            stick_repeat_interval_ = std::max(kDpadRepeatMinSec, stick_repeat_interval_ - kDpadRepeatAccelSec);
            (this->*step)(d);
        }
    }
}

void GamepadModule::tick_chooser(float dt_sec) {
    if (!chooser_was_active_) {
        chooser_was_active_ = true;
        chooser_col_ = 1;
        chooser_row_ = 1;
        drop_pending_taps();
    }
    tick_stick_steps(dt_sec, &GamepadModule::chooser_move);

    /* LT: the Zen Garden watering can; RT: "look at the lawn" (below pause). */
    const bool lt = trigger_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERLEFT)) >=
                    trigger_threshold_;
    const bool rt = trigger_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERRIGHT)) >=
                    trigger_threshold_;
    if (lt && !chooser_lt_prev_) {
        queue_tap(0.0f, chooser_zen_x() / aspect(), kChooserZenY);
        rumble_now(0.10f, 0.15f, 50);
    }
    if (rt && !chooser_rt_prev_) {
        queue_tap(0.0f, right_edge_nx(kViewLawnFromRight), kViewLawnY);
        rumble_now(0.10f, 0.15f, 50);
    }
    chooser_lt_prev_ = lt;
    chooser_rt_prev_ = rt;
}

void GamepadModule::tick_grid(float dt_sec) {
    if (intro_wait_ > 0.0f) return;
    if (chooser_active()) {
        grid_was_active_ = false;
        tick_chooser(dt_sec);
        return;
    }
    if (!pvz2_game_in_seed_chooser()) chooser_was_active_ = false;
    if (!grid_was_active_) {
        /* Entering a level: start on the middle row, first column, first packet. */
        grid_was_active_ = true;
        grid_row_ = (grid_rows_ + 1) / 2;
        grid_col_ = 1;
        seed_slot_ = pvz2_game_level_minigame() == PVZ2_MINIGAME_VASEBREAKER ? 0 : 1; /* A breaks the vases */
        conveyor_y_ = kConveyorY0;
        belt_lost_frames_ = 0;
        belt_last_ms_ = 0;
        drop_pending_taps();
        aiming_ = false;
        power_sel_ = 0;
        power_active_ = false;
        swap_grab_ = false;
        tile_power_ = false;
        cart_rt_ = false;
    }
    /* The row's mower is gone (launched, or the level has none): the box goes back onto the lawn. */
    if (grid_col_ == 0 && !mower_held_ && min_grid_col(grid_row_) == 1) grid_col_ = 1;
    grid_col_ = std::min(grid_col_, max_grid_col());
    if (pvz2_game_level_minigame() == PVZ2_MINIGAME_CANNONS) grid_col_ = kCannonCol;
    tick_aim_trigger(dt_sec);
    tick_stick_steps(dt_sec, &GamepadModule::grid_move);
    tick_bank_right_stick(dt_sec);

    /* LT: the game's speed-up button (top right). */
    const bool lt = trigger_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERLEFT)) >=
                    trigger_threshold_;
    if (lt && !lt_prev_) {
        queue_tap(0.0f, right_edge_nx(kSpeedFromRight), kTopButtonsY);
        rumble_now(0.10f, 0.20f, 60);
    }
    lt_prev_ = lt;

    /* Keep collecting what lands on the tile while the box rests there (not while a power-up is aimed:
     * every pickup tap would spend it). */
    sweep_timer_ += dt_sec;
    bool dragging = false; /* a pickup tap in the middle of a drag would be a second finger */
    for (const PendingTap &t : pending_taps_) dragging = dragging || t.type >= 0;
    if (sweep_timer_ >= kSweepEverySec && !aiming_ && !power_active_ && !tile_power_ && !cart_rt_ && !cart_finger_ && !dragging) {
        sweep_timer_ = 0.0f;
        sweep_tile_for_pickups();
    }
}

/* World map: B back, LB Almanac, RB Zen Garden, X Travel Log, Y Shop, LT Vasebreaker, RT the event
 * banner when it shows. A and the left stick keep driving the cursor for the level nodes. */
int GamepadModule::handle_map_button(SDL_GameControllerButton button, bool down) {
    const char *bind = nullptr;
    float nx = -1.0f, ny = -1.0f;
    switch (button) {
        case SDL_CONTROLLER_BUTTON_B: bind = "back"; break;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
            if (map_bar_661()) { /* 6.6.1: the Zen Garden is the fourth button */
                nx = (kMapBar661Right0 + 3 * kMapBar661Step - kMapBarHalfW) / aspect();
                ny = kMapBarCentreY;
            } else {
                bind = "zen_garden";
            }
            break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: nx = kMapAlmanacX; ny = kMapAlmanacY; break;
        case SDL_CONTROLLER_BUTTON_X: nx = kMapJournalX; ny = kMapJournalY; break;
        case SDL_CONTROLLER_BUTTON_Y: nx = kMapShopX; ny = kMapShopY; break;
        case SDL_CONTROLLER_BUTTON_START:
            /* Start: the port's Friends list (6.6.1's HUD button, 4.5.2's envelope button). */
            if (down) {
                friends_screen_request_open();
                rumble_now(0.10f, 0.15f, 50);
            }
            return 1;
        default: return 0;
    }
    if (down) {
        if (bind) queue_tap_bind(0.0f, bind);
        else queue_tap(0.0f, nx, ny);
        rumble_now(0.10f, 0.15f, 50);
    }
    return 1;
}

void GamepadModule::tick_map_triggers() {
    const bool lt = trigger_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERLEFT)) >=
                    trigger_threshold_;
    const bool rt = trigger_to_float(SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERRIGHT)) >=
                    trigger_threshold_;
    if (lt && !l2_prev_) {
        if (map_bar_661()) /* 6.6.1: the vases are the third button */
            queue_tap(0.0f, (kMapBar661Right0 + 2 * kMapBar661Step - kMapBarHalfW) / aspect(), kMapBarCentreY);
        else
            queue_tap_bind(0.0f, "vasebreaker");
        rumble_now(0.10f, 0.15f, 50);
    }
    if (rt && !r2_prev_ && event_banner_) {
        queue_tap(0.0f, kMapEventX, kMapEventY);
        rumble_now(0.10f, 0.15f, 50);
    }
    l2_prev_ = lt;
    r2_prev_ = rt;
}

/* ---- rumble ---- */

void GamepadModule::rumble_now(float low, float high, unsigned ms) {
    request_rumble(low, high, ms);
}

void GamepadModule::request_rumble(float low, float high, unsigned ms) {
    std::lock_guard<std::mutex> lk(rumble_mu_);
    /* Keep the strongest of what was asked for since the last tick. */
    if (std::max(low, high) >= std::max(rumble_low_, rumble_high_)) {
        rumble_low_ = low;
        rumble_high_ = high;
        rumble_ms_ = ms;
    }
}

void GamepadModule::tick_rumble() {
    float low, high;
    unsigned ms;
    {
        std::lock_guard<std::mutex> lk(rumble_mu_);
        low = rumble_low_;
        high = rumble_high_;
        ms = rumble_ms_;
        rumble_low_ = rumble_high_ = 0.0f;
        rumble_ms_ = 0;
    }
    if (ms == 0 || !controller_ready()) return;
    if (!pvz2_config()->gamepad_rumble) return; /* [gamepad] rumble = 0: never vibrate */
    const float level = clamp01(static_cast<float>(pvz2_config()->gamepad_rumble_strength) / 100.0f);
    if (level <= 0.0f) return;
    low *= level;
    high *= level;
    const Uint32 now = SDL_GetTicks();
    const float strength = std::max(low, high);
    /* A weaker buzz does not cut a stronger one short. */
    if (now < rumble_until_ && strength < rumble_playing_) return;
    rumble_until_ = now + ms;
    rumble_playing_ = strength;
    SDL_GameControllerRumble(controller_, static_cast<Uint16>(clamp01(low) * 65535.0f),
                             static_cast<Uint16>(clamp01(high) * 65535.0f), ms);
}

/* ---- the box, the chosen packet and the button prompts, drawn over the game frame ---- */

bool GamepadModule::ensure_icon_texture() {
    if (icon_tex_ != 0) return true;
    GLuint id = 0;
    glGenTextures(1, &id);
    if (id == 0) return false;
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, pvz2native::gamepad_icons::kAtlasW, pvz2native::gamepad_icons::kAtlasH,
                 0, GL_RGBA, GL_UNSIGNED_BYTE, pvz2native::gamepad_icons::kAtlasRGBA);
    icon_tex_ = id;
    return true;
}

/* One button prompt, `h` pixels tall, centred on (cx, cy). Needs GL_TEXTURE_2D on and the atlas bound. */
void GamepadModule::probe_conveyor(SDL_Window *window) {
    if (!window || !controller_ready() || !pvz2_game_board_playable() || !pvz2_game_level_has_conveyor()) {
        belt_packets_.clear();
        belt_lost_frames_ = 0;
        belt_last_ms_ = 0;
        return;
    }
    if (pause_menu_active() || dialog_active() || overlay_open() || chooser_active()) {
        belt_last_ms_ = SDL_GetTicks();
        return;
    }
    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(window, &dw, &dh);
    if (dw <= 32 || dh <= 32) return;

    /* Read two narrow strips along the left & right silver-cream borders of the seed packets before any
     * controller overlay is drawn. Bare belt ribs have luminance <= ~105; every seed packet's silver border
     * has luminance >= ~200 on both sides simultaneously, with a dark 3-8 px seam between stacked packets. */
    const int xL = std::max(0, std::min(dw - 8, static_cast<int>(0.008f * dh)));
    const int wL = std::max(4, std::min(dw - xL, static_cast<int>(0.009f * dh)));
    const int xR = std::max(0, std::min(dw - 8, static_cast<int>(0.148f * dh)));
    const int wR = std::max(4, std::min(dw - xR, static_cast<int>(0.009f * dh)));

    belt_buf_l_.resize(static_cast<size_t>(wL) * dh * 4);
    belt_buf_r_.resize(static_cast<size_t>(wR) * dh * 4);

    GLint prev_fbo = 0, prev_align = 4, prev_row_len = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    glGetIntegerv(GL_PACK_ALIGNMENT, &prev_align);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &prev_row_len);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glReadPixels(xL, 0, wL, dh, GL_RGBA, GL_UNSIGNED_BYTE, belt_buf_l_.data());
    glReadPixels(xR, 0, wR, dh, GL_RGBA, GL_UNSIGNED_BYTE, belt_buf_r_.data());
    glPixelStorei(GL_PACK_ALIGNMENT, prev_align);
    glPixelStorei(GL_PACK_ROW_LENGTH, prev_row_len);
    glBindFramebuffer(GL_FRAMEBUFFER, prev_fbo);

    std::vector<unsigned char> raw_hit(static_cast<size_t>(dh), 0);
    for (int y = 0; y < dh; ++y) {
        const int gl_y = dh - 1 - y;
        int mL = 0, mR = 0;
        const unsigned char *pL = belt_buf_l_.data() + static_cast<size_t>(gl_y) * wL * 4;
        for (int i = 0; i < wL; ++i, pL += 4) {
            const int val = std::max(pL[0], std::max(pL[1], pL[2]));
            if (val > mL) mL = val;
        }
        const unsigned char *pR = belt_buf_r_.data() + static_cast<size_t>(gl_y) * wR * 4;
        for (int i = 0; i < wR; ++i, pR += 4) {
            const int val = std::max(pR[0], std::max(pR[1], pR[2]));
            if (val > mR) mR = val;
        }
        if (mL >= 138 && mR >= 138) raw_hit[static_cast<size_t>(y)] = 1;
    }

    belt_packets_.clear();
    const float pkt_h = kPacketH * dh;
    const float pitch = kConveyorStep * dh;
    int y = 0;
    while (y < dh) {
        auto is_on = [&](int r) -> bool {
            if (r < 0 || r >= dh) return false;
            if (raw_hit[static_cast<size_t>(r)]) return true;
            return r > 0 && r + 1 < dh && raw_hit[static_cast<size_t>(r - 1)] && raw_hit[static_cast<size_t>(r + 1)];
        };
        if (!is_on(y)) {
            ++y;
            continue;
        }
        const int y0 = y;
        while (y < dh && is_on(y)) ++y;
        const int y1 = y - 1;
        const float len = static_cast<float>(y1 - y0 + 1);
        if (len < 0.22f * pkt_h) continue;

        if (y1 >= dh - 2 && len < 0.92f * pkt_h) {
            /* Packet still emerging from the bottom edge: anchor to its unclipped top border. */
            const float cy = (static_cast<float>(y0) + 0.5f * pkt_h) / static_cast<float>(dh);
            if (cy < 1.02f) belt_packets_.push_back(cy);
        } else if (y0 <= 1 && len < 0.92f * pkt_h) {
            const float cy = (static_cast<float>(y1) - 0.5f * pkt_h) / static_cast<float>(dh);
            if (cy > 0.0f) belt_packets_.push_back(cy);
        } else if (len < 1.45f * pkt_h) {
            belt_packets_.push_back(0.5f * static_cast<float>(y0 + y1) / static_cast<float>(dh));
        } else {
            const int count = std::max(2, static_cast<int>(std::lround((len + (pitch - pkt_h)) / pitch)));
            for (int i = 0; i < count; ++i) {
                const float cy = (static_cast<float>(y0) + 0.5f * pkt_h + static_cast<float>(i) * pitch) / static_cast<float>(dh);
                if (cy < 1.02f) belt_packets_.push_back(cy);
            }
        }
    }

    const Uint32 now = SDL_GetTicks();
    const float dt = (belt_last_ms_ != 0 && now > belt_last_ms_)
                         ? std::min(0.1f, static_cast<float>(now - belt_last_ms_) * 0.001f)
                         : (1.0f / 60.0f);
    belt_last_ms_ = now;

    if (seed_slot_ != 0 && !conveyor_sliding_ && !belt_packets_.empty()) {
        float match_y = 0.0f;
        if (nearest_belt_packet(conveyor_y_, 0.048f, &match_y)) {
            belt_lost_frames_ = 0;
            const float diff = match_y - conveyor_y_;
            /* 1.35-pixel deadband keeps stationary packets 100% still while moving packets glide smoothly. */
            if (std::fabs(diff) * static_cast<float>(dh) >= 1.35f) {
                if (std::fabs(diff) > 0.036f) {
                    conveyor_y_ = match_y;
                } else {
                    conveyor_y_ += diff * (1.0f - std::exp(-dt * 30.0f));
                }
            }
        } else if (++belt_lost_frames_ >= 3) {
            /* Selected packet was planted/consumed: settle onto the nearest remaining packet. */
            if (nearest_belt_packet(conveyor_y_, 2.0f, &match_y)) {
                conveyor_y_ = match_y;
            }
            belt_lost_frames_ = 0;
        }
    }
}

void GamepadModule::draw_icon(int icon, float cx, float cy, float h) const {
    using namespace pvz2native::gamepad_icons;
    const Rect &r = kRects[icon];
    const float w = h * static_cast<float>(r.w) / static_cast<float>(r.h);
    const float u0 = static_cast<float>(r.x) / kAtlasW, u1 = static_cast<float>(r.x + r.w) / kAtlasW;
    const float v0 = static_cast<float>(r.y) / kAtlasH, v1 = static_cast<float>(r.y + r.h) / kAtlasH;
    const float x = cx - w * 0.5f, y = cy - h * 0.5f;
    glColor4f(1, 1, 1, draw_alpha_);
    glBegin(GL_QUADS);
    glTexCoord2f(u0, v0); glVertex2f(x, y);
    glTexCoord2f(u1, v0); glVertex2f(x + w, y);
    glTexCoord2f(u1, v1); glVertex2f(x + w, y + h);
    glTexCoord2f(u0, v1); glVertex2f(x, y + h);
    glEnd();
}

void GamepadModule::draw_corner_box(float x, float y, float w, float h, int style, float pulse, float H) const {
    using namespace pvz2native::gamepad_icons;
    const int top_icon = (style == 1) ? CORNER_RED_T : (style == 2 ? CORNER_BLUE_T : CORNER_GOLD_T);
    const int bot_icon = (style == 1) ? CORNER_RED_B : (style == 2 ? CORNER_BLUE_B : CORNER_GOLD_B);
    const Rect &rt = kRects[top_icon];
    const Rect &rb = kRects[bot_icon];
    const float min_side = std::min(w, h);
    const float csz = std::min(min_side * (w > h * 1.8f ? 0.58f : 0.44f), H * 0.068f);
    const float breathe = (pulse - 0.80f) * H * 0.006f;
    const float out_pad = csz * 0.08f + breathe;
    const float x0 = x - out_pad, y0 = y - out_pad;
    const float x1 = x + w + out_pad, y1 = y + h + out_pad;

    const float ut0 = static_cast<float>(rt.x) / kAtlasW, ut1 = static_cast<float>(rt.x + rt.w) / kAtlasW;
    const float vt0 = static_cast<float>(rt.y) / kAtlasH, vt1 = static_cast<float>(rt.y + rt.h) / kAtlasH;
    const float ub0 = static_cast<float>(rb.x) / kAtlasW, ub1 = static_cast<float>(rb.x + rb.w) / kAtlasW;
    const float vb0 = static_cast<float>(rb.y) / kAtlasH, vb1 = static_cast<float>(rb.y + rb.h) / kAtlasH;

    const float br = 0.92f + 0.08f * pulse;
    glColor4f(br, br, br, draw_alpha_);
    glBegin(GL_QUADS);
    /* Top-left */
    glTexCoord2f(ut0, vt0); glVertex2f(x0, y0);
    glTexCoord2f(ut1, vt0); glVertex2f(x0 + csz, y0);
    glTexCoord2f(ut1, vt1); glVertex2f(x0 + csz, y0 + csz);
    glTexCoord2f(ut0, vt1); glVertex2f(x0, y0 + csz);
    /* Top-right (horizontally mirrored) */
    glTexCoord2f(ut1, vt0); glVertex2f(x1 - csz, y0);
    glTexCoord2f(ut0, vt0); glVertex2f(x1, y0);
    glTexCoord2f(ut0, vt1); glVertex2f(x1, y0 + csz);
    glTexCoord2f(ut1, vt1); glVertex2f(x1 - csz, y0 + csz);
    /* Bottom-left */
    glTexCoord2f(ub0, vb0); glVertex2f(x0, y1 - csz);
    glTexCoord2f(ub1, vb0); glVertex2f(x0 + csz, y1 - csz);
    glTexCoord2f(ub1, vb1); glVertex2f(x0 + csz, y1);
    glTexCoord2f(ub0, vb1); glVertex2f(x0, y1);
    /* Bottom-right (horizontally mirrored) */
    glTexCoord2f(ub1, vb0); glVertex2f(x1 - csz, y1 - csz);
    glTexCoord2f(ub0, vb0); glVertex2f(x1, y1 - csz);
    glTexCoord2f(ub0, vb1); glVertex2f(x1, y1);
    glTexCoord2f(ub1, vb1); glVertex2f(x1 - csz, y1);
    glEnd();
}

void GamepadModule::draw_seed_frame(float x, float y, float w, float h, float pulse, float H) const {
    using namespace pvz2native::gamepad_icons;
    const Rect &r = kRects[SEED_FRAME];
    const float cap_src = 20.0f;
    const float cap_px = std::min(std::min(w, h) * 0.42f, H * 0.028f);
    const float exp_px = cap_px * 0.42f;
    const float bx = x - exp_px, by = y - exp_px;
    const float bw = w + 2.0f * exp_px, bh = h + 2.0f * exp_px;

    const float u0 = static_cast<float>(r.x) / kAtlasW;
    const float u1 = static_cast<float>(r.x + cap_src) / kAtlasW;
    const float u2 = static_cast<float>(r.x + r.w - cap_src) / kAtlasW;
    const float u3 = static_cast<float>(r.x + r.w) / kAtlasW;
    const float v0 = static_cast<float>(r.y) / kAtlasH;
    const float v1 = static_cast<float>(r.y + cap_src) / kAtlasH;
    const float v2 = static_cast<float>(r.y + r.h - cap_src) / kAtlasH;
    const float v3 = static_cast<float>(r.y + r.h) / kAtlasH;

    const float xs[4] = {bx, bx + cap_px, bx + bw - cap_px, bx + bw};
    const float ys[4] = {by, by + cap_px, by + bh - cap_px, by + bh};
    const float us[4] = {u0, u1, u2, u3};
    const float vs[4] = {v0, v1, v2, v3};

    const float br = 0.94f + 0.06f * pulse;
    glColor4f(br, br, br, draw_alpha_);
    glBegin(GL_QUADS);
    for (int iy = 0; iy < 3; ++iy) {
        for (int ix = 0; ix < 3; ++ix) {
            glTexCoord2f(us[ix], vs[iy]);         glVertex2f(xs[ix], ys[iy]);
            glTexCoord2f(us[ix + 1], vs[iy]);     glVertex2f(xs[ix + 1], ys[iy]);
            glTexCoord2f(us[ix + 1], vs[iy + 1]); glVertex2f(xs[ix + 1], ys[iy + 1]);
            glTexCoord2f(us[ix], vs[iy + 1]);     glVertex2f(xs[ix], ys[iy + 1]);
        }
    }
    glEnd();
}

/* The gold arrow centred on a point and turned towards a direction. */
void GamepadModule::draw_dir_arrow(DpadDir dir, float cx, float cy, float sz) const {
    using namespace pvz2native::gamepad_icons;
    const Rect &r = kRects[ARROW_LEFT];
    const float u0 = static_cast<float>(r.x) / kAtlasW, u1 = static_cast<float>(r.x + r.w) / kAtlasW;
    const float v0 = static_cast<float>(r.y) / kAtlasH, v1 = static_cast<float>(r.y + r.h) / kAtlasH;
    /* where the picture's left goes on screen; its top follows, so the light stays on the upper side */
    const float lx = dir == DpadDir::Left ? -1.0f : dir == DpadDir::Right ? 1.0f : 0.0f;
    const float ly = dir == DpadDir::Up ? -1.0f : dir == DpadDir::Down ? 1.0f : 0.0f;
    const float tx = lx == 0.0f ? -1.0f : 0.0f, ty = lx == 0.0f ? 0.0f : -1.0f;
    const float h = sz * 0.5f;
    const auto corner = [&](float u, float v, float l, float t) {
        glTexCoord2f(u, v);
        glVertex2f(cx + (lx * l + tx * t) * h, cy + (ly * l + ty * t) * h);
    };
    glColor4f(1, 1, 1, draw_alpha_);
    glBegin(GL_QUADS);
    corner(u0, v0, 1.0f, 1.0f);
    corner(u1, v0, -1.0f, 1.0f);
    corner(u1, v1, -1.0f, -1.0f);
    corner(u0, v1, 1.0f, -1.0f);
    glEnd();
}

void GamepadModule::draw_arrow(int icon, float tip_x, float tip_y, float sz, bool left) const {
    using namespace pvz2native::gamepad_icons;
    const Rect &r = kRects[icon];
    const float u0 = static_cast<float>(r.x) / kAtlasW, u1 = static_cast<float>(r.x + r.w) / kAtlasW;
    const float v0 = static_cast<float>(r.y) / kAtlasH, v1 = static_cast<float>(r.y + r.h) / kAtlasH;
    const float x = left ? (tip_x - sz * 0.10f) : (tip_x - sz * 0.50f);
    const float y = left ? (tip_y - sz * 0.50f) : (tip_y - sz * 0.88f);
    glColor4f(1, 1, 1, draw_alpha_);
    glBegin(GL_QUADS);
    glTexCoord2f(u0, v0); glVertex2f(x, y);
    glTexCoord2f(u1, v0); glVertex2f(x + sz, y);
    glTexCoord2f(u1, v1); glVertex2f(x + sz, y + sz);
    glTexCoord2f(u0, v1); glVertex2f(x, y + sz);
    glEnd();
}

void GamepadModule::draw(SDL_Window *window) {
    /* The focus points are first built before the version is picked; build them again once it is known
     * (6.6.1 moves some buttons, see rebuild_focus_points). */
    if (pvz2native::sym().version != focus_version_) {
        focus_version_ = pvz2native::sym().version;
        rebuild_focus_points();
    }
    probe_modal(window);
    probe_screen(window);
    probe_conveyor(window);
    const bool pause = pause_menu_active();
    const bool dialog = !pause && dialog_active();
    const bool map = !pause && !dialog && !grid_ready() && map_active();
    const bool power_cursor =
        !pause && power_active_ && controller_mode_ && !overlay_open() && pvz2_game_board_playable();
    const bool menu = !pause && !dialog && !map && !power_cursor && !grid_ready() && menu_active();
    const bool zen = !pause && !dialog && !map && !menu && zen_active();
    const bool modal = !pause && !dialog && modal_active();
    const bool none = !window || (!grid_ready() && !dialog && !map && !power_cursor && !pause && !menu && !zen && !modal);
    {
        int scene = none ? 0
                    : modal ? 1 : zen ? 2 : map ? 3 : menu ? 4 : pause ? 5 : dialog ? 6 : power_cursor ? 7
                    : chooser_active() ? 8 : 9;
        /* Seed chooser / lawn with the screen just dimmed: a window is on its way in, hide until it is
         * recognised (or the screen brightens again). */
        if ((scene == 8 || scene == 9) && screen_dim_) scene = 0;
        const Uint32 now = SDL_GetTicks();
        if (scene != draw_scene_) {
            draw_scene_ = scene;
            draw_scene_ms_ = now;
        }
        /* wait out the game's own transition (~0.25 s), then fade in over 0.2 s */
        const float since = static_cast<float>(now - draw_scene_ms_) / 1000.0f;
        draw_alpha_ = std::min(1.0f, std::max(0.0f, (since - 0.25f) / 0.20f));
    }
    if (none || draw_scene_ == 0) return;
    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(window, &dw, &dh);
    if (dw <= 0 || dh <= 0) return;
    const float W = static_cast<float>(dw), H = static_cast<float>(dh);

    GLint prev_program = 0, prev_fbo = 0, prev_viewport[4] = {};
    glGetIntegerv(GL_CURRENT_PROGRAM, &prev_program);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    glGetIntegerv(GL_VIEWPORT, prev_viewport);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUseProgram(0);
    glViewport(0, 0, dw, dh);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, W, H, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_TEXTURE);
    glPushMatrix();
    glLoadIdentity();

    const float pulse = 0.80f + 0.20f * std::sin(static_cast<float>(SDL_GetTicks()) * 0.008f);
    const float t = std::max(3.0f, H * 0.0055f);
    const float icon_h = H * 0.045f;
    const float asp = W / H;

    if (modal) {
        /* A game window: the box on the focused button / slider, A on it, B on the close X or "Cancel". */
        if (ensure_icon_texture() && !modal_targets_.empty()) {
            using namespace pvz2native::gamepad_icons;
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, icon_tex_);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            const ModalTarget &f = modal_targets_[static_cast<size_t>(modal_focus_)];
            const float pad = 0.010f * H;
            draw_corner_box(f.x0 * W - pad, f.y0 * H - pad, (f.x1 - f.x0) * W + 2 * pad, (f.y1 - f.y0) * H + 2 * pad, 0,
                            pulse, H);
            if (f.kind == 2) draw_icon(DPAD_H, f.x1 * W + 0.060f * H, 0.5f * (f.y0 + f.y1) * H, icon_h * 0.9f);
            else draw_icon(A, f.x1 * W + pad, f.y0 * H - pad, icon_h * 0.8f);
            if (const ModalTarget *b = modal_back(); b && b != &f)
                draw_icon(B, b->x1 * W + (b->kind == 3 ? pad : 0.0f), b->kind == 3 ? b->y0 * H - pad : b->y1 * H,
                          icon_h * 0.75f);
            glDisable(GL_TEXTURE_2D);
        }
    } else if (zen) {
        /* Zen Garden: the box on the pot and the prompts on the greenhouse's buttons. */
        const float px = 0.5f * W + kZenPotDx[zen_col_] * H, py = kZenPotY[zen_row_] * H, ps = kZenPotSize * H;
        const float bh = kZenBoxH * H, by = py + kZenBoxDy * H - bh * 0.5f;
        if (ensure_icon_texture()) {
            using namespace pvz2native::gamepad_icons;
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, icon_tex_);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            draw_corner_box(px - ps * 0.5f, by, ps, bh, 0, pulse, H);
            draw_icon(A, px + ps * 0.5f, by, icon_h * 0.8f);
            const float c = 0.040f * H;
            draw_icon(B, kZenBackX * H + c, kZenTopY * H + c, icon_h * 0.85f);
            draw_icon(LB, kZenAlmanacX * H + c, kZenTopY * H + c, icon_h * 0.85f);
            draw_icon(LT, kZenVaseX * H + c, kZenTopY * H + c, icon_h * 0.85f);
            draw_icon(Y, W - kZenShopFromRight * H - c * 1.2f, kZenShopY * H + c * 1.2f, icon_h * 0.85f);
            draw_icon(X, W - kZenShovelFromRight * H - c, kZenShovelY * H - c, icon_h * 0.85f);
            /* RB on the top-right corner of the gem button, off the next pot's timer. */
            if (zen_gem_[zen_row_][zen_col_])
                draw_icon(RB, px + (kZenGemDx + 0.050f) * H, py + (kZenGemDy - 0.030f) * H, icon_h * 0.75f);
            if (zen_bee_) {
                /* The bee's prompt glides after it: the last reading moved on by the bee's speed, eased. */
                const Uint32 now_d = SDL_GetTicks();
                const float dt = zen_bee_draw_ms_ ? std::min(0.1f, (now_d - zen_bee_draw_ms_) * 0.001f) : 0.0f;
                zen_bee_draw_ms_ = now_d;
                const float age = std::min(0.25f, (now_d - zen_bee_ms_) * 0.001f);
                const float tx = zen_bee_x_ + zen_bee_vx_ * age, ty = zen_bee_y_ + zen_bee_vy_ * age;
                if (zen_bee_dx_ < 0.0f) { zen_bee_dx_ = tx; zen_bee_dy_ = ty; }
                const float k = std::min(1.0f, dt / 0.06f);
                zen_bee_dx_ += (tx - zen_bee_dx_) * k;
                zen_bee_dy_ += (ty - zen_bee_dy_) * k;
                const float ix = std::min(W - 0.030f * H, zen_bee_dx_ * W + 0.055f * H);
                draw_icon(RT, ix, zen_bee_dy_ * H + 0.045f * H, icon_h * 0.85f);
            }
            glDisable(GL_TEXTURE_2D);
        }
    } else if (menu) {
        /* Main menu: the right stick prompt under the carousel's bottom-right corner. */
        if (ensure_icon_texture()) {
            using namespace pvz2native::gamepad_icons;
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, icon_tex_);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            draw_icon(RS_H, 0.5f * W + (kCarouselHalfW - 0.045f) * H, (kCarouselBottom + 0.040f) * H, icon_h);
            glDisable(GL_TEXTURE_2D);
        }
    } else if (pause) {
        /* Pause menu: PvZ2 gold corners on the framed button with A beside it, B on "resume". */
        float nx = 0.0f, ny = 0.0f;
        pause_button_center(pause_focus_, &nx, &ny);
        const int resume = pause_resume();
        const float bw = pause_btn_w_[pause_focus_] * H, bh = kPauseButtonH * H;
        if (ensure_icon_texture()) {
            using namespace pvz2native::gamepad_icons;
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, icon_tex_);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            if (pause_row_ < 2) {
                /* A slider: the frame round its track, the D-pad left / right prompt at its end. */
                const float sy = (pause_layout_ == 1 ? kSliderY452 : kSliderY661)[pause_row_] * H;
                const float sx0 = 0.5f * W + (kSliderLeft - 0.012f) * H, sx1 = 0.5f * W + (kSliderRight + 0.020f) * H;
                const float sh = 0.062f * H;
                draw_corner_box(sx0, sy - sh * 0.5f, sx1 - sx0, sh, 0, pulse, H);
                draw_icon(DPAD_H, sx1 + 0.040f * H, sy, icon_h * 0.9f);
            } else {
                draw_corner_box(nx * W - bw * 0.5f - t, ny * H - bh * 0.5f - t, bw + 2 * t, bh + 2 * t, 0, pulse, H);
                draw_icon(A, nx * W + bw * 0.5f, ny * H - bh * 0.5f, icon_h * 0.8f);
            }
            if (pause_focus_ != resume || pause_row_ < 2) {
                float rx = 0.0f, ry = 0.0f;
                pause_button_center(resume, &rx, &ry);
                draw_icon(B, rx * W + pause_btn_w_[resume] * H * 0.5f, ry * H - bh * 0.5f, icon_h * 0.8f);
            }
            glDisable(GL_TEXTURE_2D);
        }
    } else if (power_cursor) {
        /* Aiming a power-up with the cursor: A (tap / hold to drag) and B (back to the selector) beside it. */
        if (ensure_icon_texture()) {
            using namespace pvz2native::gamepad_icons;
            int ww = 0, wh = 0;
            SDL_GetWindowSize(window, &ww, &wh);
            const float sx = ww > 0 ? W / static_cast<float>(ww) : 1.0f, sy = wh > 0 ? H / static_cast<float>(wh) : 1.0f;
            const float mx = cursor_x_ * sx, my = cursor_y_ * sy;
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, icon_tex_);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            draw_icon(A, mx + 0.050f * H, my + 0.045f * H, icon_h * 0.75f);
            draw_icon(B, mx + 0.088f * H, my + 0.045f * H, icon_h * 0.75f);
            glDisable(GL_TEXTURE_2D);
        }
    } else if (map) {
        /* World map: a prompt on each button the controller presses. */
        if (ensure_icon_texture()) {
            using namespace pvz2native::gamepad_icons;
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, icon_tex_);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            const float off = 0.040f * H;
            auto at_bind = [&](const char *name, int icon) {
                const int idx = find_focus_by_name(name);
                if (idx < 0) return;
                const FocusPoint &f = focus_points_[static_cast<size_t>(idx)];
                draw_icon(icon, f.nx * W + off, f.ny * H + off, icon_h * 0.85f);
            };
            if (map_bar_661()) {
                /* 6.6.1's top bar: back, almanac, vases, Zen Garden. */
                const int slot_icon[4] = {B, LB, LT, RB};
                for (int k = 0; k < 4; ++k)
                    draw_icon(slot_icon[k], (kMapBar661Right0 + kMapBar661Step * k) * H, kMapBar661Bottom * H,
                              icon_h * 0.85f);
            } else if (pvz2native::sym().patch.social_button_click_fn != 0) {
                /* 4.5.2's top bar: back, almanac, friends, vases, Zen Garden. Every prompt on its button's
                 * bottom-right corner, the same way. */
                const int slot_icon[5] = {B, LB, START, LT, RB};
                for (int k = 0; k < 5; ++k)
                    draw_icon(slot_icon[k], (kMapBarRight0 + kMapBarStep * k) * H, kMapBarBottom * H, icon_h * 0.85f);
            } else {
                at_bind("back", B);
                at_bind("zen_garden", RB);
                at_bind("vasebreaker", LT);
                draw_icon(LB, kMapAlmanacX * W + off, kMapAlmanacY * H + off, icon_h * 0.85f);
            }
            draw_icon(X, kMapJournalX * W + off * 1.4f, kMapJournalY * H + off * 1.4f, icon_h * 0.85f);
            draw_icon(Y, kMapShopX * W - off * 1.2f, kMapShopY * H + off * 1.2f, icon_h * 0.85f);
            if (event_banner_) draw_icon(RT, kMapEventX * W + 0.075f * W, kMapEventY * H - off, icon_h * 0.85f);
            float fx = 0.0f, fy = 0.0f;
            if (friends_screen_hud_button_prompt(&fx, &fy)) draw_icon(START, fx * H, fy * H, icon_h * 0.85f);
            glDisable(GL_TEXTURE_2D);
        }
    } else if (dialog) {
        /* Only the A prompt on the dialog's "Continue" button. */
        if (ensure_icon_texture()) {
            using namespace pvz2native::gamepad_icons;
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, icon_tex_);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            draw_icon(A, 0.5f * W + 0.115f * H, kDialogContinueY * H - 0.035f * H, icon_h);
            glDisable(GL_TEXTURE_2D);
        }
    } else if (chooser_active()) {
        /* Seed chooser: PvZ2 gold corners on the card or bank packet under the box, Y on "Let's rock". */
        float nx = 0.0f, ny = 0.0f;
        chooser_cell_center(&nx, &ny);
        const float cw = (chooser_col_ == 0 ? kPacketW : kCardW) * H;
        const float ch = (chooser_col_ == 0 ? kPacketH : kCardH) * H;
        if (ensure_icon_texture()) {
            using namespace pvz2native::gamepad_icons;
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, icon_tex_);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
            draw_corner_box(nx * W - cw * 0.5f, ny * H - ch * 0.5f, cw, ch, 0, pulse, H);
            const float rx = (1.0f - kRockFromRight / asp) * W;
            draw_icon(Y, rx - 0.135f * H, kRockY * H - 0.045f * H, icon_h);
            draw_icon(A, nx * W + cw * 0.5f, ny * H - ch * 0.5f, icon_h * 0.8f);
            draw_icon(X, kReselectX * H + 0.065f * H, kReselectY * H - 0.040f * H, icon_h);
            if (map_bar_661()) { /* on the buttons' top-right corners, clear of their prices */
                if (chooser_upgrade_x() > 0.0f)
                    draw_icon(RB, (chooser_upgrade_x() + (chooser_coin_up_ ? 0.133f : 0.087f)) * H,
                              (kUpgradeY - 0.024f) * H, icon_h * 0.8f);
                if (chooser_coin_up_ && chooser_gem_up_)
                    draw_icon(L3, (kUpgradeGem661X + 0.087f) * H, (kUpgradeY - 0.024f) * H, icon_h * 0.8f);
            } else
                draw_icon(RB, kUpgradeX * H + 0.125f * H, kUpgradeY * H, icon_h);
            draw_icon(LT, chooser_zen_x() * H + 0.045f * H, kChooserZenY * H + 0.040f * H, icon_h * 0.9f);
            draw_icon(RT, (1.0f - kViewLawnFromRight / asp) * W - 0.040f * H, kViewLawnY * H + 0.040f * H,
                      icon_h * 0.9f);
            draw_icon(START, (1.0f - kPauseFromRight / asp) * W - 0.035f * H, kTopButtonsY * H + 0.045f * H,
                      icon_h * 0.75f);
            glDisable(GL_TEXTURE_2D);
        }
    } else {
        /* Lawn level: PvZ2 sculpted tile corners, 9-slice gold seed packet frame, 3D arrows, and prompts. */
        float cx = 0.0f, cy = 0.0f, tw = 0.0f, th = 0.0f;
        grid_cell_norm(&cx, &cy);
        grid_tile_size_norm(&tw, &th);
        const float inset = 0.028f;
        const float bx = (cx - tw * (0.5f - inset)) * W, by = (cy - th * (0.5f - inset)) * H;
        const float bw = tw * (1.0f - 2 * inset) * W, bh = th * (1.0f - 2 * inset) * H;
        const int box_style = aiming_ ? 1 : (power_active_ || tile_power_ || swap_grab_ || cart_rt_ ? 2 : 0);

        if (ensure_icon_texture()) {
            using namespace pvz2native::gamepad_icons;
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, icon_tex_);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

            if (grid_col_ == 0) {
                /* The mower column: an arrow just right of the mower, pointing at it, instead of the box. */
                const float ah = icon_h * 1.1f;
                draw_icon(ARROW_LEFT, cx * W + tw * 0.62f * W, cy * H, ah);
                draw_icon(A, cx * W + tw * 0.62f * W + ah * 0.55f, cy * H - ah * 0.55f, icon_h * 0.7f);
            } else {
                draw_corner_box(bx, by, bw, bh, box_style, pulse, H);
                /* Beghouled: A takes the plant; then (as with a minecart on RT) arrows where it can go. */
                const bool carts = pvz2_game_level_has_railcarts() && cart_rt_;
                if (swap_grab_ || carts) {
                    const float sz = 0.050f * H;
                    const float out = 0.004f * H * (0.5f + 0.5f * std::sin(static_cast<float>(SDL_GetTicks()) * 0.009f));
                    const float mx = bx + bw * 0.5f, my = by + bh * 0.5f;
                    if (grid_row_ > 1) draw_dir_arrow(DpadDir::Up, mx, by - out, sz);
                    if (grid_row_ < grid_rows_) draw_dir_arrow(DpadDir::Down, mx, by + bh + out, sz);
                    if (swap_grab_ && grid_col_ > 1) draw_dir_arrow(DpadDir::Left, bx - out, my, sz);
                    if (swap_grab_ && grid_col_ < max_grid_col()) draw_dir_arrow(DpadDir::Right, bx + bw + out, my, sz);
                } else if (swap_mode() || tile_power_) {
                    draw_icon(A, bx + bw, by, icon_h * 0.8f);
                } else if (pvz2_game_level_has_railcarts() && !pvz2_game_is_in_level()) {
                    draw_icon(RT, bx + bw, by, icon_h); /* "Drag the minecart" */
                }
            }

            /* The power-up Back has picked: a 3D gold arrow centred above its button, pointing down at it. */
            float power_arrow_x = -1.0f, power_arrow_y = 0.0f;
            if (power_sel_ > 0) {
                char pname[16];
                std::snprintf(pname, sizeof(pname), "power_%d", power_sel_);
                const int pi = find_focus_by_name(pname);
                if (pi >= 0) {
                    const FocusPoint &f = focus_points_[static_cast<size_t>(pi)];
                    static const float kPowerFromRight[3] = {0.5421f, 0.4148f, 0.2866f};
                    const float ax = use_43_ ? f.nx * W : W - kPowerFromRight[power_sel_ - 1] * H;
                    const float arr_sz = 0.052f * H;
                    const float bob = 0.007f * H * (0.5f + 0.5f * std::sin(static_cast<float>(SDL_GetTicks()) * 0.009f));
                    const float tip = 0.94f * H - 0.048f * H - bob;
                    draw_arrow(ARROW_DOWN, ax, tip, arr_sz, false);
                    power_arrow_x = ax;
                    power_arrow_y = tip - arr_sz * 0.48f;
                }
            }

            /* The chosen seed packet: a 9-slice PvZ2 gold frame and a bobbing 3D arrow pointing at it. */
            const bool packets = bank_shown();
            const bool conveyor = pvz2_game_level_has_conveyor() != 0;
            float pw = 0.0f, ph = 0.0f;
            bank_packet_size_px(H, &pw, &ph);
            const int n = bank_slots();
            float seed_frame_y = -1.0f, seed_frame_right = 0.0f;
            const float arr_sz = ph * 0.56f;
            if (packets && seed_slot_ > 0 && seed_slot_ <= n && !aiming_ && !power_active_ && power_sel_ == 0) {
                float snx = 0.0f, sny = 0.0f;
                bank_slot_center(seed_slot_, conveyor, &snx, &sny);
                if (conveyor) sny = conveyor_y_;
                const float px = snx * W - pw * 0.5f, py = sny * H - ph * 0.5f;
                draw_seed_frame(px, py, pw, ph, pulse, H);
                const float abob = 0.004f * H * (0.5f + 0.5f * std::sin(static_cast<float>(SDL_GetTicks()) * 0.009f));
                draw_arrow(ARROW_LEFT, px + pw + 0.005f * H + abob, sny * H, arr_sz, true);
                seed_frame_y = sny * H;
                seed_frame_right = px + pw;
            }

            if (packets) {
                float fx = 0.0f, fy = 0.0f, lx = 0.0f, ly = 0.0f;
                bank_slot_center(1, conveyor, &fx, &fy);
                bank_slot_center(n, conveyor, &lx, &ly);
                const float ix = fx * W + pw * 0.5f + icon_h * 0.85f;
                if (conveyor && seed_frame_y >= 0.0f) {
                    /* Conveyor: clean [LB / RS_V / RB] column in the margin to the right of the arrow, never
                     * covering any plant portrait on the belt and clamped inside the screen vertically. */
                    const float sx = seed_frame_right + arr_sz * 0.96f + icon_h * 0.52f;
                    const float cy_grp = std::max(icon_h * 1.42f, std::min(H - icon_h * 1.42f, seed_frame_y));
                    draw_icon(LB, sx, cy_grp - icon_h * 0.88f, icon_h * 0.78f);
                    draw_icon(RS_V, sx, cy_grp, icon_h * 0.88f);
                    draw_icon(RB, sx, cy_grp + icon_h * 0.88f, icon_h * 0.78f);
                } else {
                    draw_icon(LB, ix, fy * H - ph * 0.5f + (conveyor ? icon_h * 0.5f : 0.0f), icon_h);
                    draw_icon(RB, ix, std::min(ly * H + ph * 0.5f, H - icon_h * 0.6f), icon_h);
                }
            }
            /* Each assigned button on the thing it presses (Settings -> Controller). */
            struct Assigned {
                SDL_GameControllerButton button;
                int icon;
            };
            static const Assigned kAssigned[] = {
                {SDL_CONTROLLER_BUTTON_B, B},          {SDL_CONTROLLER_BUTTON_X, X},
                {SDL_CONTROLLER_BUTTON_Y, Y},          {SDL_CONTROLLER_BUTTON_LEFTSTICK, L3},
                {SDL_CONTROLLER_BUTTON_RIGHTSTICK, R3}, {SDL_CONTROLLER_BUTTON_START, START},
            };
            std::vector<int> drawn_at;
            bool start_custom = false;
            for (const Assigned &a : kAssigned) {
                const std::string act = bound_action(a.button);
                if (act.empty() || (bare_board() && act != "pause" && act != "speed")) continue;
                if (a.button == SDL_CONTROLLER_BUTTON_START) {
                    if (act == "pause") continue; /* drawn on the pause button below */
                    start_custom = true;
                }
                if (swap_mode() && (act == "shovel" || act == "plant_food")) {
                    /* Beghouled has neither: the shovel's button buys the framed upgrade. */
                    if (act == "shovel" && seed_frame_y >= 0.0f)
                        draw_icon(a.icon, seed_frame_right + arr_sz * 0.96f + icon_h * 0.52f, seed_frame_y, icon_h);
                    continue;
                }
                const int idx = find_focus_by_name(act.c_str());
                if (idx < 0) continue;
                const int stack = static_cast<int>(std::count(drawn_at.begin(), drawn_at.end(), idx));
                drawn_at.push_back(idx);
                const FocusPoint &f = focus_points_[static_cast<size_t>(idx)];
                draw_icon(a.icon, f.nx * W - icon_h * (0.9f + 0.9f * stack), f.ny * H - icon_h * 0.7f, icon_h);
            }
            /* Back on the power-ups. */
            const int p1 = find_focus_by_name("power_1");
            if (p1 >= 0 && !bare_board()) {
                const FocusPoint &f = focus_points_[static_cast<size_t>(p1)];
                draw_icon(BACK, f.nx * W - 0.080f * H, f.ny * H - 0.045f * H, icon_h * 0.75f);
            }
            /* While aiming: RT on the box's corner, as the "fire" prompt. */
            if (aiming_) draw_icon(RT, bx + bw, by, icon_h);
            /* Picking a power-up: A to use it, B to put it back, beside the arrow. */
            if (power_arrow_x >= 0.0f) {
                draw_icon(A, power_arrow_x + 0.046f * H, power_arrow_y, icon_h * 0.72f);
                draw_icon(B, power_arrow_x + 0.084f * H, power_arrow_y, icon_h * 0.72f);
            }
            /* Start on the pause button (unless assigned elsewhere), LT on the speed-up button (top right). */
            if (!start_custom)
                draw_icon(START, (1.0f - kPauseFromRight / asp) * W - 0.035f * H, kTopButtonsY * H + 0.045f * H,
                          icon_h * 0.75f);
            if (pvz2_game_is_in_level())
                draw_icon(LT, (1.0f - kSpeedFromRight / asp) * W - 0.045f * H, kTopButtonsY * H + 0.040f * H,
                          icon_h * 0.9f);
            /* Last Stand, before the battle: L3 on the "Let's rock" button. */
            if (pvz2_game_level_last_stand() && !last_stand_started_ &&
                bound_action(SDL_CONTROLLER_BUTTON_LEFTSTICK).empty())
                draw_icon(L3, (1.0f - kLastStandFromRight / asp) * W - 0.165f * H, kLastStandY * H, icon_h);
            glDisable(GL_TEXTURE_2D);
        }
    }

    glMatrixMode(GL_TEXTURE);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
    glBindFramebuffer(GL_FRAMEBUFFER, prev_fbo);
    glUseProgram(prev_program);
    glViewport(prev_viewport[0], prev_viewport[1], prev_viewport[2], prev_viewport[3]);
}

bool GamepadModule::draw_prompt(int icon, float cx, float cy, float h) {
    if (!controller_mode_ || !controller_ready() || !ensure_icon_texture()) return false;
    GLint prev_tex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, icon_tex_);
    const float alpha = draw_alpha_;
    draw_alpha_ = 1.0f; /* the game's own prompts may be fading */
    draw_icon(icon, cx, cy, h);
    draw_alpha_ = alpha;
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev_tex));
    return true;
}

void GamepadModule::draw_focus_overlay(float x, float y, float w, float h, float ref_h) {
    if (!ensure_icon_texture()) return;
    const GLboolean was_tex = glIsEnabled(GL_TEXTURE_2D);
    GLint prev_tex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, icon_tex_);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    const float pulse = 0.80f + 0.20f * std::sin(static_cast<float>(SDL_GetTicks()) * 0.008f);
    draw_corner_box(x, y, w, h, 0, pulse, ref_h);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(prev_tex));
    if (!was_tex) glDisable(GL_TEXTURE_2D);
}

}  // namespace

extern "C" {

void pvz2_gamepad_init(SDL_Window *window, int use_43) { g_gamepad.init(window, use_43); }

void pvz2_gamepad_shutdown(void) { g_gamepad.shutdown(); }

void pvz2_gamepad_reload(void) { g_gamepad.reload(); }

int pvz2_gamepad_handle_event(const SDL_Event *e) { return g_gamepad.handle_event(e); }

void pvz2_gamepad_tick(float dt_sec) { g_gamepad.tick(dt_sec); }

void pvz2_gamepad_draw(SDL_Window *window) { g_gamepad.draw(window); }

void pvz2_gamepad_rumble(float low, float high, unsigned ms) { g_gamepad.request_rumble(low, high, ms); }

void pvz2_gamepad_note_mower_sound(void) { g_mower_sound_ms.store(SDL_GetTicks() | 1u); }

int pvz2_gamepad_draw_prompt(int icon, float cx, float cy, float h) {
    return g_gamepad.draw_prompt(icon, cx, cy, h) ? 1 : 0;
}

int pvz2_gamepad_in_use(void) { return g_gamepad.in_use() ? 1 : 0; }

int pvz2_gamepad_pointing(void) { return g_gamepad.pointing() ? 1 : 0; }

void pvz2_gamepad_draw_focus_box(float x, float y, float w, float h, float ref_h) {
    g_gamepad.draw_focus_overlay(x, y, w, h, ref_h);
}

}  // extern "C"
