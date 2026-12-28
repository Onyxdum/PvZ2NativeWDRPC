/* The per-version address tables, and the detection that picks one.
 *
 * Adding a release means adding one entry to kVersions below and nothing else:
 * no file outside this one holds an address into libPVZ2.so. To fill an entry,
 * decompile JNI_OnLoad and read its JNINativeMethod tables for the `native`
 * offsets, then take the two fingerprints with any hex viewer.
 *
 * Name every field you set (.native = {...}) and leave the rest out rather than
 * writing a 0 placeholder -- see GameSymbols for why a positional entry here is
 * a silent hazard. What an entry does NOT mention is unmapped, which is exactly
 * what 0 means to every reader of the table.
 */

#include <pvz2native/game/symbols.h>
#include <pvz2native/log.h>

#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace pvz2native {

const char *const kGameAppClass = "com/popcap/SexyAppFramework/AndroidGameApp";

namespace {

/* Every other field value-initialises to 0/nullptr, which is exactly what
 * "nothing is mapped" means -- and stays true when a field is added. */
const GameSymbols kUnknown{.version = "unknown"};

/* Element count of a class-name array, so no entry below has to spell out the
 * sizeof/sizeof and risk dividing by the wrong array. */
template <std::size_t N>
constexpr std::uint32_t kCount(const char *const (&)[N]) {
    return (std::uint32_t)N;
}

/* Native_GameAppInitialize's declared objects for 4.5.2: an eight-object signature -- the third being an AndroidFacebookDriver
 * that 9.6.1 no longer has. */
const char *const kGameAppInitArgsLegacy[] = {
    "com/popcap/SexyAppFramework/AndroidSurfaceView",
    "com/popcap/SexyAppFramework/AndroidHttpProxy",
    "com/popcap/SexyAppFramework/AndroidFacebookDriver",
    "com/popcap/SexyAppFramework/cloud/Cloud",
    "com/popcap/SexyAppFramework/GooglePlay/GooglePlayConnect",
    "com/popcap/SexyAppFramework/GooglePlay/GooglePlayAchievements",
    "com/popcap/SexyAppFramework/GooglePlay/GooglePlayLeaderboard",
    "com/popcap/SexyAppFramework/AndroidNotification",
};

/* Native_GameAppInitialize's declared objects for PvZ2 9.6.1, read off the JNI
 * signature in its JNINativeMethod entry:
 *   (Lcom/popcap/SexyAppFramework/AndroidSurfaceView;
 *    Lcom/popcap/SexyAppFramework/AndroidHttpProxy;
 *    Lcom/popcap/SexyAppFramework/cloud/Cloud;
 *    Lcom/popcap/SexyAppFramework/GooglePlay/GooglePlayConnect;
 *    Lcom/popcap/SexyAppFramework/GooglePlay/GooglePlayAchievements;
 *    Lcom/popcap/SexyAppFramework/GooglePlay/GooglePlayLeaderboard;
 *    Lcom/popcap/SexyAppFramework/AndroidNotification;)Z
 * Seven, not the eight of 4.5.2 -- AndroidFacebookDriver is gone. */
const char *const kGameAppInitArgs961[] = {
    "com/popcap/SexyAppFramework/AndroidSurfaceView",
    "com/popcap/SexyAppFramework/AndroidHttpProxy",
    "com/popcap/SexyAppFramework/cloud/Cloud",
    "com/popcap/SexyAppFramework/GooglePlay/GooglePlayConnect",
    "com/popcap/SexyAppFramework/GooglePlay/GooglePlayAchievements",
    "com/popcap/SexyAppFramework/GooglePlay/GooglePlayLeaderboard",
    "com/popcap/SexyAppFramework/AndroidNotification",
};

const GameSymbols kVersions[] = {
    /* --- 4.5.2 (2016, armeabi-v7a, 18MB) ---------------------------------
     *
     * Only three natives are registered from JNI_OnLoad here (GameAppInitialize,
     * GameAppTeardown, getGooglePlayAPIKey); the rest live in two more
     * JNINativeMethod arrays at 0x10A6054 (lifecycle, 11 entries) and 0x10A610C
     * (surface, 3 entries), reached by following a data xref from each method
     * NAME string. That is the reliable way to find them in a stripped build --
     * do not try to recognise the functions themselves.
     *
     * Globals and the diagnostic field offsets are NOT mapped yet: they drive
     * only diagnostics/, which checks for 0 and stays quiet, so the boot does
     * not depend on them. */
    {
        .version = "4.5.2",
        .native = {
            .game_app_initialize                = 0xcc033c,
            .application_will_finish_launching  = 0xcc131c,
            .application_did_finish_launching   = 0xcc1420,
            .application_will_become_foreground = 0xcc142c,
            .application_did_become_active      = 0xcc1430,
            .on_surface_created                 = 0xcc7cf0,
            .on_surface_changed                 = 0xcc7d8c,
            .on_draw_frame                      = 0xcc7e60,
            .pump_message_queue                 = 0xcc7cd0,
        },
        .surface_changed_pad = 1, /* body reads r2/r3 -- plain static native */
        .global = {
            /* LawnApp is not located yet; the driver is the pointer
             * onSurfaceCreated and onDrawFrame dereference. */
            .app_driver = 0x117a734,
            .lawn_app_got   = 0x110c734,
            .gsm_got        = 0x110c7a0,
            .world_map_slot = 0x115bc00,
            .lawn_app_board = 1668,
            .board_state    = 156,
            .board_pause_sources = 1084,
            .board_level_num     = 184,
        },
        .jni_native = {
            /* 5-entry HTTP array at 0x10a5978 -- previous map pointed Error at
             * Complete (index 2); the real Error is index 3. */
            .http_received_response     = 0xcdeb28,
            .http_received_data         = 0xcdebcc,
            .http_transaction_complete  = 0xcded8c,
            .http_transaction_error     = 0xcdee30,
        },
        .patch = {
            /* purchase_online_gate -- the four `BL sub_247084` inside the
             * PurchaseBroker (sub_247084 is "GetNetworkStatus() is 1 or 2").
             * Every one of them gates a purchase step on connectivity and shows
             * [PURCHASE_ERROR_SERVICE_UNAVAILABLE_HEADER] when it fails; the
             * first is the one a player hits by pressing Buy.
             * The SAME helper is called from a dozen non-store places, which is
             * exactly why the call sites are patched and not the helper. */
            .purchase_online_gate = {
                0x72d320, /* in sub_72D264 -- start a single purchase       */
                0x72dc14, /* in sub_72DB98 -- "is the store offline?"        */
                0x72e0d8, /* in sub_72E0C0 -- restore purchases              */
                0x72e38c, /* in sub_72E384 -- any purchase still in flight?  */
            },
            /* LoD / CDN apply: every BL to sub_247084 on that path. Omits
             * boot/snapshot sites (0x47434c, 0x248ccc) that hang the loading
             * screen when forced online.
             * 0x323058/174/1d4 -- sub_322F84 (CDN package apply)
             * 0x2f373c         -- sub_2F3240 (CDN companion)
             * 0x2f10b0/1e8c    -- nearby CDN helpers (same module)
             * 0x32c240/3f7748  -- same "online then touch singleton" pattern;
             *                     without these, schedule can evaluate once
             *                     offline, stash NextScheduleTime, and never
             *                     pick up halloween/LoD until that timestamp. */
            .lod_cdn_online_gate = {
                0x323058,
                0x323174,
                0x3231d4,
                0x2f373c,
                0x2f10b0,
                0x2f1e8c,
                0x32c240,
                0x3f7748,
            },
            /* LoD apply never reached Active-UID writer: stub BX LR + tick gate
             * + property-gate BNEs that exit before schedule matching.
             * 0x3487ac: real apply (sub_3487AC).
             * 0x3469f8: BNE skips stub_call when toggle gate != 1 -> NOP.
             * 0x346a00: BL sub_40F440 -> BL sub_3487AC (real apply).
             * 0x3485f0: BLEQ sub_3487AC -> BL (unconditional).
             * 0x3487bc: BNE (ready!=1) -> NOP.
             * 0x40f4e0: BNE (match-gate!=1) -> NOP.
             * 0x40f44c: schedule match (sub_40F44C); BL sub_69F8DC at 0x40f664.
             * 0x40f58c: BNE when +0x178 < +0x184 -> NOP.
             * 0x40f640: BLS when schedule_uid <= +0x178 -> NOP.
             * 0x81e978: BEQ into float clock -> NOP (use time()). */
            .lod_apply_fn = 0x3487ac,
            .clock_synced_fn = 0x81e948,
            .lod_apply_stub_call = 0x346a00,
            .lod_apply_stub_skip_bne = 0x3469f8,
            .lod_apply_tick_gate = 0x3485f0, /* observed only; not rewritten */
            .lod_apply_ready_bne = 0x3487bc,
            .lod_apply_match_bne = 0x40f4e0,
            .lod_match_fn = 0x40f44c,
            .lod_match_progress_bne = 0x40f58c,
            .lod_match_uid_bls = 0x40f640,
            .lod_uid_writer_fn = 0x69f8dc,
            .scr_create = 0x4a396c,
            .scr_destroy = 0x4a3a00,
            .scr_global = 0x1163ef0,
            .scr_vtable = 0x10c0a58,
            .quest_pick_fn = 0x75834c,
            .quest_slot_pick_fn = 0x758f04,
            .quest_candidate_fn = 0x7599ec,
            .quest_add_fn = 0x75975c,
            .engine_clock_fn = 0x81e960,
            .quest_shuffle_fn = 0x7598e8,
            .rs_default_state = 0x11d2bc0,
            /* The `MOV R1,#1` in sub_737DB8, whose only caller is
             * PurchaseBroker::OnPaymentComplete (sub_72EE30). R1=1 means "POST
             * this receipt to the validation server and wait for $.validation";
             * R1=0 takes sub_737DC0's finish-now branch. */
            .purchase_local_receipt = 0x737db8,
            /* The `MOV R0,#0` at the head of that finish-now branch
             * (loc_737EA4), whose STRB writes the record's "validated" byte
             * before it sets the state to 4=finished. 0 there is what makes the
             * broker (sub_7305D8) show "Unable to contact store" instead of
             * delivering; 1 is what sub_738F3C writes when a real server replies
             * "passed". */
            .purchase_receipt_verdict = 0x737ea4,
            .purchase_delivery_gate   = 0x7305f0,
            .zomboss_setup_stage       = 0xa56f60,
            .zomboss_stage_init_call   = 0xa520d4,
            .zomboss_stage_change_call = 0xa57444,
            .company_link_allowed_fn   = 0x3e9390,
            .company_button_skip_branch = 0x451c80,
            .news_button_branch        = 0x451bec, /* the switch is already off here */
            .dynamic_difficulty_fn     = 0x8888d8,
            .wave_spawn_fn             = 0,
            .show_lawn_mowers_fn       = 0x403424,
            .rton_open_memory_fn       = 0xb9edd8,
            .wwise_id_from_string_fn   = 0xec6408,
            .joust_avatar_name_fn      = 0,
            .social_button_click_fn    = 0x8dcca4, /* vtable 0x10e3ed0 slot 46 */
            .social_button_switch_branch = 0x8dcc74,
            .social_button_agegate_call  = 0x8dcc7c,
            .welcome_box_update_fn   = 0x32b7b0, /* vtable 0x10b61b8 slot 40 */
            .welcome_box_click_at    = 0x32c244,
            .welcome_box_disable_at  = 0x2f85cc,
            .player_info_vtable  = 0x10d8e18, /* PlayerInfo (coins at +0xa4, gems at +0xac) */
            .player_info_vtable2 = 0x10a48a8, /* its second base, at +0x58 */
            .start_level_fn      = 0x345a2c, /* looks for a saved board, else does what 0x345620 does */
            .start_level_obj_got = 0x110c7a0, /* the GameStateManager slot */
            .level_info_manager_fn = 0x425138,
            .level_info_get_fn     = 0x4251c4,
            .credits_text_at       = 0x4ae148,
            .credits_text_word     = 0xe28d0f66, /* add r0, sp, #0x198 */
            .text_exists_fn        = 0xabc3fc,
            .text_exists_push      = 0xe92d48f0, /* push {r4-r7, fp, lr} */
            .text_translate_fn     = 0xabbb3c,
            .text_translate_push   = 0xe92d41f0, /* push {r4-r8, lr} */
            .text_translate_cstr_fn = 0xabbc9c,
            .mold_place_cmp        = 0x7dc6c8,
            .mold_place_skip       = 0x7dc8ac,
            .mold_place_cover      = 0x7dc6d0,
            .mold_plant_cmp        = 0x7dd8bc,
            .mold_plant_refuse     = 0x7dd8d0,
            .mold_plant_allow      = 0x7dd90c,
            .turf_draw_at = 0x484658, .turf_draw_word = 0xea1a7c63, /* b Graphics::DrawImage */
            .turf_draw_fn = 0xb237ec, .turf_draw_next = 0, .image_part_fn = 0xb239b4,
            .image_by_ref_fn = 0x164be0,
            .turf_app_got = 0x110c734, .board_row_kind_at = 0xfc, .board_tile_locked_at = 0x228, .board_row_mower_at = 0x255,
            .sod_roll_class_fn = 0x30fad8, .sod_roll_new_fn = 0x1c47f8, .sod_roll_place_fn = 0x7d2ba8,
            .sod_roll_anim_fn = 0x2e854c, .sod_roll_use_fn = 0x311444, .sod_roll_play_fn = 0x3116d8,
            .sod_roll_ref = 0x116cea8, .game_time_ptr = 0x115bca0,
            .nightshade_init_fn  = 0x61fa30, /* PlantNightshade::Init (push {r4, lr}) */
            .zomboss_node_init_reveal = { 0x8b3120, 0x8b31cc }, /* SetupZombossNodeState: ldr r1,[r0,#0x88] -> #0x8c */
            .unlock_seq_child_check   = 0x8c62a4, /* ActionUnlockNodesSequence: cmp r7,#1 before SetLocked */
            .touch_dispatch_blx       = 0x33cc0c, /* TouchManager::DispatchTouch: blx r2 */
            .lawn_mower_update_fn = 0x400080,
            .lawn_mower_row_at = 0x60, .lawn_mower_state_at = 0x64,
        },
        /* probe: the frame-gate field offsets are 9.6.1's; reading a 4.5.2 driver
         * at them printed plausible garbage, which is worse than printing
         * nothing. input: not mapped either. */
        .fingerprint_draw_frame    = 0xE59F1010E59F0010ull, /* LDR R0,[PC,#0x10]; LDR R1,[PC,#0x10] */
        .fingerprint_game_app_init = 0xE24DD084E92D4FF0ull, /* PUSH {R4-R11,LR}; SUB SP,SP,#0x84    */
        .game_app_init_args      = kGameAppInitArgsLegacy,
        .game_app_init_arg_count = kCount(kGameAppInitArgsLegacy),
    },

    /* --- 6.6.1 (2017, the Battlez / Arena update, armeabi-v7a, 20MB) -------
     *
     * versionCode 316, pairs with main.316.com.ea.game.pvz2_row.obb.
     *
     * Structurally this is already the 9.6.1 engine, not the 4.5.2 one: the
     * natives carry the Native_ prefix, GameAppInitialize declares the same
     * seven objects (no AndroidFacebookDriver -- the JNI signature string is
     * byte-identical to 9.6.1's), the lifecycle array has the same 15 entries
     * including the three (Z)V Notify* setters, and libNimble.so is a
     * DT_NEEDED dependency (the only one that is not shimmed; it is 13 KB of
     * JNI glue and must sit beside libPVZ2.so). No libc++_shared.so yet -- it
     * still links the system libstdc++. And unlike 9.6.1 there is no
     * Native_createNativeApplicationLifecycleObserver.
     *
     * JNINativeMethod arrays, all {name, sig, fn}, located by decoding them
     * whole (scratch dump_jni_tables.py):
     *   0x12d6f10 (3)  GameAppInitialize, GameAppTeardown, getGooglePlayAPIKey
     *   0x12d6f38 (15) the lifecycle family
     *   0x12d7020 (6)  the surface family + PumpMessageQueue + Cloud*Loaded
     *   0x12d76f0 (3)  GooglePlayPurchaseDriver: FireDidRefresh/PaymentComplete/Incomplete
     *   0x12d79a8 (5)  the HTTP callbacks
     *
     * patch/probe/input: not mapped yet. The 4.5.2 store, LoD and credits
     * rewrites mean nothing here, so the engine runs its own offline paths. */
    {
        .version = "6.6.1",
        .native = {
            .game_app_initialize                = 0xd6fe90,
            .application_will_finish_launching  = 0xd709b0,
            .application_did_finish_launching   = 0xd70a6c, /* a bare BX LR */
            .application_will_become_foreground = 0xd70a78,
            .application_did_become_active      = 0xd70a7c,
            .on_surface_created                 = 0xd75688,
            .on_surface_changed                 = 0xd7571c,
            .on_draw_frame                      = 0xd757dc,
            .pump_message_queue                 = 0xd75678,
            .notify_surface_change              = 0xd70bfc,
            .notify_app_running                 = 0xd70be8,
            .notify_focus_change                = 0xd70bd4,
        },
        .surface_changed_pad = 1, /* body does MOV R5,R2 / MOV R4,R3, as in 9.6.1 */
        .global = {
            /* onDrawFrame: LDR r0,=0x5e833c; LDR r0,[pc,r0] at 0xd757e0 -> 0x135db24,
             * past the end of the file-backed data, i.e. the .bss global itself. */
            .app_driver     = 0x135db24,
            .lawn_app_got   = 0x12e86a8,
            .gsm_got        = 0x12e87b0, /* the GameStateManager slot, as start_level_obj_got */
            .world_map_slot = 0,
            .lawn_app_board = 1724,
            .board_state    = 152,
            .board_pause_sources = 1104,
            .board_level_num     = 180,
        },
        .jni_native = {
            .http_received_response    = 0xd88e20,
            .http_received_data        = 0xd88eb4,
            .http_transaction_complete = 0xd89000,
            .http_transaction_error    = 0xd89094,
        },
        .patch = {
            .purchase_online_gate   = { 0x93f704, 0x93fbf8, 0x93fdf8 },
            .purchase_local_receipt = 0x94b810,
            .purchase_receipt_verdict = 0x94b8a8,
            .purchase_delivery_gate = 0x941d38,
            .zomboss_setup_stage    = 0xa57c50,
            .zomboss_stage_init_call = 0xa566dc,
            .zomboss_stage_change_call = 0xa5681c,
            /* MainMenu button builder (sub_74FD..): news if DraperFeaturePlacement, else the company button
             * if sub_6C320C (locale check) && LinkToPopcapWebsite. */
            .company_link_allowed_fn = 0x6c320c,
            .company_button_skip_branch = 0x750294,
            .news_button_branch     = 0x750220,
            /* BL sub_1F33C8 (AgeGate) at the build, re-check and remove sites of the Google Play button. */
            .play_button_gate_calls = { 0x75096c, 0x74f56c, 0x74f72c, 0x74f98c },
            .dynamic_difficulty_fn  = 0xaa9c20,
            .wave_spawn_fn          = 0,
            .show_lawn_mowers_fn    = 0x6e84cc,
            .rton_open_memory_fn    = 0xc67038,
            .wwise_id_from_string_fn = 0xed5100,
            .joust_avatar_name_fn   = 0x6b155c,
            .worldmap_news_draw_vslot = 0x12cded4, /* UIWorldMapNewsButton vtable 0x12cde70 slot 25 (Update) */
            .worldmap_news_draw_fn    = 0xafa220,  /* UIWorldMapBaseSettingsButton::Update() */
            .joust_hud_set_left_score_fn  = 0x1d63b0, /* AdaptorJoustPlayMeterHUD::SetLeftScore(hud, score) */
            .joust_hud_set_right_score_fn = 0x1d6534, /* AdaptorJoustPlayMeterHUD::SetRightScore(hud, score) */
            .joust_hud_set_timer_fn       = 0x1d695c, /* AdaptorJoustPlayMeterHUD::SetTimer(hud, seconds) */
            .joust_results_set_data_fn    = 0x1d84b8, /* AdaptorJoustResultsScreen: copy results data */
            .joust_finish_match_fn        = 0x6a0644, /* JoustGameModule::FinishMatch() */
            .joust_matchmaking_enter_fn   = 0x1d1584, /* AdaptorJoustMatchmakingScreen::OnEnter() */
            .joust_matchmaking_dtor_fn    = 0x1d2418, /* AdaptorJoustMatchmakingScreen::~Adaptor() */
            .joust_matchmaking_cancel_fn  = 0x1d13e4, /* AdaptorJoustMatchmakingScreen::OnBackButton (CancelMatchmakingButton) */
            .joust_module_update_fn       = 0x6a0104, /* JoustGameModule::Update(this) */
            .joust_end_match_now_fn       = 0x6a06d4, /* JoustGameModule: timer to 0, then FinishMatch */
            .player_info_vtable  = 0x12bf05c, /* PlayerInfo (coins at +0xa4, gems at +0xac) */
            .player_info_vtable2 = 0x12cf56c, /* its second base, at +0x58 */
            .start_level_fn      = 0x604de8, /* called by CheatGameStartLevelCommand::startLevel (0x7e0afc) */
            .start_level_obj_got = 0x12e87b0,
            .credits_text_at     = 0x7a8bb8,
            .credits_text_word   = 0xe24b0c01, /* sub r0, fp, #0x100 */
            .text_exists_fn      = 0xbab8ec,
            .text_exists_push    = 0xe92d4830, /* push {r4, r5, fp, lr} */
            .text_translate_fn   = 0xbab1fc,
            .text_translate_push = 0xe92d4830, /* push {r4, r5, fp, lr} */
            .turf_draw_at = 0x785614, .turf_draw_word = 0xeb11cab5, /* bl Graphics::DrawImage */
            .turf_draw_fn = 0xbf80f0, .turf_draw_next = 0x785618, .image_part_fn = 0xbf8280,
            .image_by_ref_fn = 0x241804,
            .turf_app_got = 0x12e86a8, .board_row_kind_at = 0xf8, .board_tile_locked_at = 0x224, .board_row_mower_at = 0x251,
            .sod_roll_class_fn = 0x5df678, .sod_roll_new_fn = 0x262294, .sod_roll_place_fn = 0x9fe704,
            .sod_roll_anim_fn = 0x32bb14, .sod_roll_use_fn = 0x5e0c78, .sod_roll_play_fn = 0x5e0f4c,
            .sod_roll_ref = 0x1355f80, .game_time_ptr = 0x134414c,
            .touch_dispatch_blx  = 0x5fbffc, /* TouchManager::DispatchTouch: blx r2 */
            .lawn_mower_update_fn = 0x6de7ac,
            .lawn_mower_row_at = 0x70, .lawn_mower_state_at = 0x74,
        },
        .fingerprint_draw_frame    = 0xE79F0000E59F0004ull, /* LDR R0,[PC,#4]; LDR R0,[PC,R0]     */
        .fingerprint_game_app_init = 0xE28DB01CE92D4FF0ull, /* PUSH {R4-R11,LR}; ADD R11,SP,#0x1C */
        .game_app_init_args      = kGameAppInitArgs961,
        .game_app_init_arg_count = kCount(kGameAppInitArgs961),
    },

    /* --- 9.6.1 (PvZ2 Reflourished 1.3.1, armeabi-v7a, 30MB) ---------------
     *
     * The last Reflourished release that ships an armeabi-v7a build at all --
     * 1.4.2 is arm64-only, which this emulator cannot run. Both APKs are
     * versionCode 675, so main.675.com.ea.game.pvz2_rfl.obb pairs with either.
     *
     * First build with real DT_NEEDED dependencies: libc++_shared.so and
     * libNimble.so supply 119 of its 514 imports, so the loader maps them beside
     * libPVZ2.so rather than shimming them (see pvz2_elf_load).
     *
     * The natives were located by decoding the JNINativeMethod arrays whole. A
     * 12-byte table of pointers is self-similar under a 4-byte shift, so a
     * pattern scan reports every array three times with three different
     * apparent field orders and three different sets of function addresses --
     * the correct one is the one whose START ADDRESS is referenced by the code
     * that passes it to RegisterNatives. Three arrays, all {name, sig, fn},
     * separated by NULL words:
     *   0x1d0e960 (3) GameAppInitialize, GameAppTeardown, getGooglePlayAPIKey
     *   0x1d0e988 (1) createNativeApplicationLifecycleObserver
     *   0x1d0e998 (15) the lifecycle family
     *   0x1d0ea80 (6) the surface family + PumpMessageQueue
     *   0x1d10138 (5) the HTTP callbacks
     * Several lifecycle natives are one-instruction thunks -- 0x1277934 and
     * 0x1277938 are a bare `BX LR` -- which is why they sit 4 bytes apart and
     * looks like a misread but is not. */
    {
        .version = "9.6.1",
        .native = {
            .game_app_initialize                = 0x12768c4,
            .application_will_finish_launching  = 0x1277854,
            .application_did_finish_launching   = 0x1277938, /* a bare BX LR */
            .application_will_become_foreground = 0x1277944,
            .application_did_become_active      = 0x1277948,
            .on_surface_created                 = 0x127cc34,
            .on_surface_changed                 = 0x127ccd0,
            .on_draw_frame                      = 0x127cdcc,
            .pump_message_queue                 = 0x127cc24,
            .create_lifecycle_observer          = 0x1277000,
            .notify_surface_change              = 0x1277ad4, /* -> driver+326 */
            .notify_app_running                 = 0x1277ac0, /* -> driver+325 */
            .notify_focus_change                = 0x1277aac, /* -> driver+324 */
        },
        .surface_changed_pad = 1, /* body does MOV R5,R2 / MOV R4,R3 -- plain
                                   * static native, confirmed by disassembly,
                                   * as does Native_onOrientationChanged which
                                   * forwards r2/r3 straight into r0/r1 */
        .global = {
            /* LawnApp: the pointer sub_FC2A74 (the body of
             * Native_applicationWillFinishLaunching) `operator new`s and stores
             * before running the framework. Worth having beyond diagnostics:
             * the AndroidAppDriver lives at *(app + 8) -- SexyAppBase's
             * constructor puts it there (0x10d144c: BL ctor; STR r0,[r4,#8]) --
             * so this global reaches the driver even while the driver's OWN
             * global is still unpublished. */
            .app = 0x1d92a94,
            /* AndroidAppDriver: onDrawFrame and all three Native_Notify* natives
             * reach it through this one GOT slot (LDR r0,=off; LDR r0,[pc,r0]). */
            .app_driver = 0x1d9ce44,
        },
        .jni_native = {
            /* HttpTransactionError, 4th of the 5-entry HTTP array. */
            .http_transaction_error = 0x129eb68,
        },
        /* patch: not mapped -- the purchase-broker rewrites are 4.5.2 addresses
         * and mean nothing here. The store simply behaves as the engine's own
         * offline path dictates until they are found for this build. */
        .probe = {
            /* Byte flags read off onDrawFrame's body (0x12853e0) and
             * HandleApplicationDidBecomeActive (0x1281914). */
            .gate_skip_frame = 316,
            .gate_focus      = 324,
            .gate_running    = 325,
            .gate_surface    = 326,
            /* SexyAppBase's ctor: BL <driver ctor>; STR r0,[r4,#8] at 0x10d144c. */
            .app_driver_field = 8,
            /* From the {offset_to_top, typeinfo} header preceding it, typeinfo
             * RTTI name "N4Sexy16AndroidAppDriverE". */
            .driver_vtable = 0x1d0eb90,
            .publish_slot  = 0x1d0ecdc,
            .publish_thunk = 0x128277c, /* stores `this` into the driver global */
            /* Sexy::AndroidAsyncIOFileDriver, created and stored by SexyAppBase's
             * constructor ~20 lines before it builds the app driver. Named from
             * the RTTI its vtable (0x1d0fddc) points at. */
            .file_driver = 0x1d96db0,
        },
        /* input: not mapped for this build. */
        .fingerprint_draw_frame    = 0xE79F0000E59F0004ull, /* LDR R0,[PC,#4]; LDR R0,[PC,R0]     */
        .fingerprint_game_app_init = 0xE28DB01CE92D4FF0ull, /* PUSH {R4-R11,LR}; ADD R11,SP,#0x1C */
        .game_app_init_args      = kGameAppInitArgs961,
        .game_app_init_arg_count = kCount(kGameAppInitArgs961),
    },
};

const GameSymbols *g_active = &kUnknown;

/* Reads the 8 bytes at a .so offset as a little-endian u64, or 0 if the offset
 * lies outside the loaded image. */
std::uint64_t fingerprint_at(const pvz2_elf_image_t *img, std::uint32_t offset) {
    const std::uint64_t addr = (std::uint64_t)img->so_base + offset;
    if (offset == 0 || addr + 8 > img->mem_size) return 0;
    std::uint64_t v = 0;
    std::memcpy(&v, &img->mem[addr], 8);
    return v;
}

bool matches(const pvz2_elf_image_t *img, const GameSymbols &v) {
    return fingerprint_at(img, v.native.on_draw_frame) == v.fingerprint_draw_frame &&
           fingerprint_at(img, v.native.game_app_initialize) == v.fingerprint_game_app_init;
}

}  // namespace

const GameSymbols &sym() { return *g_active; }

const char *game_symbols_identify_file(const char *so_path) {
    if (so_path == nullptr || !so_path[0]) return nullptr;
    const std::string utf8(so_path);
    std::ifstream f(std::filesystem::path(std::u8string(utf8.begin(), utf8.end())), std::ios::binary);
    if (!f) return nullptr;
    /* 32-bit little-endian ELF: a .so offset is a virtual address; the PT_LOAD segment holding it says
     * where those bytes are in the file. */
    unsigned char eh[52] = {};
    if (!f.read(reinterpret_cast<char *>(eh), sizeof(eh)) || std::memcmp(eh, "\x7f" "ELF", 4) != 0 || eh[4] != 1 ||
        eh[5] != 1)
        return nullptr;
    const auto u32 = [](const unsigned char *p) { return (std::uint32_t)p[0] | (std::uint32_t)p[1] << 8 |
                                                         (std::uint32_t)p[2] << 16 | (std::uint32_t)p[3] << 24; };
    const std::uint32_t phoff = u32(eh + 28);
    const unsigned phentsize = (unsigned)(eh[42] | eh[43] << 8), phnum = (unsigned)(eh[44] | eh[45] << 8);
    if (phentsize < 32 || phnum == 0 || phnum > 64) return nullptr;
    std::vector<unsigned char> ph((std::size_t)phentsize * phnum);
    f.seekg(phoff);
    if (!f.read(reinterpret_cast<char *>(ph.data()), (std::streamsize)ph.size())) return nullptr;
    const auto at = [&](std::uint32_t offset) -> std::uint64_t {
        for (unsigned i = 0; i < phnum; ++i) {
            const unsigned char *p = &ph[(std::size_t)i * phentsize];
            if (u32(p) != 1 /* PT_LOAD */) continue;
            const std::uint32_t file_off = u32(p + 4), vaddr = u32(p + 8), filesz = u32(p + 16);
            if (offset < vaddr || (std::uint64_t)offset + 8 > (std::uint64_t)vaddr + filesz) continue;
            unsigned char b[8] = {};
            f.clear();
            f.seekg((std::streamoff)file_off + (offset - vaddr));
            if (!f.read(reinterpret_cast<char *>(b), 8)) return 0;
            std::uint64_t v = 0;
            std::memcpy(&v, b, 8);
            return v;
        }
        return 0;
    };
    for (const GameSymbols &v : kVersions)
        if (v.native.on_draw_frame != 0 && at(v.native.on_draw_frame) == v.fingerprint_draw_frame &&
            at(v.native.game_app_initialize) == v.fingerprint_game_app_init)
            return v.version;
    return nullptr;
}

bool game_symbols_detect(const pvz2_elf_image_t *img) {
    if (img == nullptr) return false;

    for (const GameSymbols &v : kVersions) {
        if (!matches(img, v)) continue;
        g_active = &v;
        pvz2_log("[version] libPVZ2.so identified as %s (onDrawFrame at 0x%x, verified)",
                 v.version, v.native.on_draw_frame);
        return true;
    }

    /* Not a version we know. Say exactly what was expected and what is
     * actually there, because that difference is the whole of the work needed
     * to add the build -- and booting on a guess would call whatever function
     * happens to live at another release's offsets. */
    pvz2_log("[version] this libPVZ2.so matches no known build (%u MB image, %u imports)",
             (unsigned)(img->so_span >> 20), img->trampoline_count);
    for (const GameSymbols &v : kVersions) {
        pvz2_log("[version]   tried %-8s: onDrawFrame 0x%x expected %016llx, found %016llx",
                 v.version, v.native.on_draw_frame,
                 (unsigned long long)v.fingerprint_draw_frame,
                 (unsigned long long)fingerprint_at(img, v.native.on_draw_frame));
    }
    pvz2_log("[version] add an entry to kVersions in src/game/symbols.cpp to support it");
    return false;
}

}  // namespace pvz2native
