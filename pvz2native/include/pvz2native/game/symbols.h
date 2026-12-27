#ifndef PVZ2NATIVE_GAME_SYMBOLS_H
#define PVZ2NATIVE_GAME_SYMBOLS_H

#include <cstdint>

#include <pvz2native/elf32/elf32_loader.h>

namespace pvz2native {

/* Per-version offsets and metadata for libPVZ2.so.
 *
 * The runtime and shims are version-agnostic; only addresses inside libPVZ2.so
 * change between releases, so adding a new build means adding an entry to
 * kVersions. Raw offsets are unavoidable for lifecycle natives because
 * JNI_OnLoad registers them via RegisterNatives instead of exporting Java_*
 * symbols.
 *
 * 0 means "not mapped for this version". Missing required `native` offsets are
 * fatal; missing diagnostic/optional offsets simply disable that feature.
 *
 * Always populate kVersions with designated initializers (.native = {...}) so
 * omitted fields stay 0 and adding new fields cannot silently shift offsets. */
struct GameSymbols {
    const char *version;

    /* Registered natives -- offsets into the .so, called by run_at_offset. */
    struct {
        std::uint32_t game_app_initialize;
        std::uint32_t application_will_finish_launching;
        std::uint32_t application_did_finish_launching;
        std::uint32_t application_will_become_foreground;
        std::uint32_t application_did_become_active;
        std::uint32_t on_surface_created;
        std::uint32_t on_surface_changed;
        std::uint32_t on_draw_frame;

        /* PumpMessageQueue: drains and dispatches the lifecycle event queue.
         * 0 on 1.6 (its onDrawFrame drains the queue directly). 4.5.2+ split it
         * out, so skipping this leaves applicationDidBecomeActive stuck in the
         * queue and the driver paused forever (black screen, constant ticks, 0 imports). */
        std::uint32_t pump_message_queue;

        /* Native_createNativeApplicationLifecycleObserver: 9.6.1+ only (0 on
         * 1.6/4.5.2). Registered in its own JNINativeMethod table and called
         * right after GameAppInitialize, taking over work that 4.5.2 did in
         * Native_applicationDidFinishLaunching (now a bare BX LR). Note: call
         * order was inferred from the name and surrounding natives, not traced. */
        std::uint32_t create_lifecycle_observer;

        /* Native_NotifySurfaceChange / NotifyAppRunning / NotifyFocusChange,
         * each `(Z)V` (9.6.1+ only; 0 on 1.6/4.5.2). Each sets a byte on the
         * app driver (surface +326, running +325, focus +324).
         *
         * HandleApplicationDidBecomeActive returns early if surface == 0 or
         * (running == 0 && focus == 0), never clearing the skip-frame byte at
         * +316. Skipping these leaves the engine running empty frames forever
         * (0 imports, 0 jni, ~1052 ticks, black window; log shows
         * HandleApplicationWillBecomeForeground but not DidBecomeActive). */
        std::uint32_t notify_surface_change;
        std::uint32_t notify_app_running;
        std::uint32_t notify_focus_change;
    } native;

    /* Number of dummy register args before (width, height) in onSurfaceChanged
     * (varies by build; 4.5.2 reads r2/r3). Getting this wrong silently corrupts
     * the projection matrix rather than crashing. */
    std::uint32_t surface_changed_pad;

    /* Engine globals (offsets into .so):
     *   app        - LawnApp* stored by SexyAppFramework ctor (dword_D55650 in 1.6)
     *   app_driver - AndroidAppDriver* used by surface/frame natives (dword_DC8FD4);
     *                separate object from `app`. */
    struct {
        std::uint32_t app;
        std::uint32_t app_driver;

        /* GOT slots / globals the Rich Presence, credits and pause readers walk.
         * 0 = not mapped: every reader then reports "unknown".
         *   lawn_app_got   -- GOT slot holding &LawnApp (deref twice for the app).
         *   gsm_got        -- GOT slot holding &GameStateManager.
         *   world_map_slot -- global holding the world-map manager (node id at +0x84). */
        std::uint32_t lawn_app_got;
        std::uint32_t gsm_got;
        std::uint32_t world_map_slot;

        /* Board and pause offsets within LawnApp / Board for Rich Presence & pause check:
         *   lawn_app_board      -- offset of LawnApp::mBoard inside LawnApp (1668 in 4.5.2, 1724 in 6.6.1).
         *   board_state         -- offset of Board::mBoardState (156 in 4.5.2, 152 in 6.6.1).
         *   board_pause_sources -- offset of Board::mPauseSources (1084 in 4.5.2, 1104 in 6.6.1).
         *   board_level_num     -- offset of Board::mLevelNumber (184 in 4.5.2, 180 in 6.6.1). */
        std::uint32_t lawn_app_board;
        std::uint32_t board_state;
        std::uint32_t board_pause_sources;
        std::uint32_t board_level_num;
    } global;

    /* Guest functions the harness calls directly rather than through a native. */
    struct {
        /* libstdc++ `string(const char*, const allocator&)`, for handing the
         * engine a real std::string argument. */
        std::uint32_t string_ctor;
    } fn;

    /* Native callbacks invoked by our Java shims (dex/hooks/).
     *
     * AndroidHttpTransaction's JNINativeMethod order:
     *   HttpReceivedResponse / HttpReceivedData / HttpTransactionComplete /
     *   HttpTransactionError / HttpTransactionCleanup.
     * Response/Complete/Error take (JNIEnv*, jobject, jlong nativeTransaction)
     * and only enqueue onto PumpMessageQueue's ring buffer, so they are safe to
     * call nested from Start(). Data also takes (jbyteArray, jint len).
     * Calling Error (or a full response sequence) is required or requests hang
     * forever. 0 = not mapped. */
    struct {
        std::uint32_t http_received_response;
        std::uint32_t http_received_data;
        std::uint32_t http_transaction_complete;
        std::uint32_t http_transaction_error;
    } jni_native;

    /* Instructions the port rewrites in the loaded image -- see game/patches.h,
     * which explains why one exists at all. Addresses only; the rewriting and
     * its verification live there. */
    struct {
        /* Every call to the engine's "is the device online?" helper made from
         * INSIDE the purchase broker, as offsets into the .so. Each is a 4-byte
         * ARM `BL` that is rewritten to `MOV R0, #1`, which is what makes an
         * emulated store usable on a port with no network. 0 ends the list, and
         * an all-zero list simply patches nothing. */
        std::uint32_t purchase_online_gate[8];

        /* Same helper (sub_247084), but call sites on the LoD / CDN-apply path.
         * Global GetNetworkStatus=wifi during onSurfaceCreated hangs the loading
         * screen; these sites alone get "online" so schedule apply can run while
         * boot stays offline. 0 ends the list. */
        std::uint32_t lod_cdn_online_gate[8];

        /* LoD Active-UID writer is only reached via sub_3487AC -> sub_40F44C ->
         * sub_69F8DC. Dead ends leave alod=0 / wm=[] even with a valid
         * lod_config day:
         *   lod_apply_fn -- sub_3487AC itself (entry used by the runtime probe).
         *   lod_apply_stub_call -- in sub_3469E0, after LevelOfTheDay toggle +
         *     schedule-singleton init, a BL to sub_40F440 (three BX LR stubs).
         *     Rewritten to BL sub_3487AC so the real apply runs.
         *   lod_apply_stub_skip_bne -- in sub_3469E0, BNE that skips the
         *     stub_call entirely when sub_40D31C != 1. NOP'd so init always
         *     reaches the (rewritten) apply BL.
         *   lod_apply_tick_gate -- in sub_3484AC, BLEQ sub_3487AC (left alone;
         *     forcing it unconditional called apply with r0=predicate).
         *   lod_apply_ready_bne -- in sub_3487AC, BNE out if sub_40D31C != 1
         *     (property/toggle gate that stays false offline on this port).
         *     Rewritten to NOP so schedule matching still runs.
         *   lod_apply_match_bne -- in sub_40F44C, BNE out if a second
         *     property gate != 1. Same NOP treatment.
         *   lod_match_fn -- sub_40F44C itself (schedule match + BL sub_69F8DC).
         *     Runtime probe entry; apply calls this at 0x348814.
         *   lod_match_progress_bne -- in sub_40F44C, BNE out when
         *     (+0x178 < +0x184). That invariant breaks after a UID write that
         *     does not also refresh +0x178, leaving Active LoD sticky forever.
         *   lod_match_uid_bls -- in sub_40F44C, BLS that skips the UID writer
         *     when schedule_uid <= +0x178 (assumes UIDs rise with time; our
         *     mid-insert days and future holiday UIDs violate that).
         *   lod_uid_writer_fn -- sub_69F8DC: STR UID/state at obj+0x184/+0x190.
         * 0 = not mapped. */
        std::uint32_t lod_apply_fn;
        /* sub_81E948: "engine clock synced with the server?" (clock+0x48 != 0); the port has no server, so it is
         * rewritten to always say yes -- see force_clock_synced in patches.cpp. 0 = not mapped. */
        std::uint32_t clock_synced_fn;
        std::uint32_t lod_apply_stub_call;
        std::uint32_t lod_apply_stub_skip_bne;
        std::uint32_t lod_apply_tick_gate;
        std::uint32_t lod_apply_ready_bne;
        std::uint32_t lod_apply_match_bne;
        std::uint32_t lod_match_fn;
        std::uint32_t lod_match_progress_bne;
        std::uint32_t lod_match_uid_bls;
        std::uint32_t lod_uid_writer_fn;

        /* Create / destroy of the 0x104-byte reward-screen singleton (vtable at
         * .so+0x10C0A58) that the award, quest, prize and coin flows each spawn; see
         * game_install_reward_screen_fix. Both are `PUSH {...,lr}` at the function entry. */
        std::uint32_t scr_create;
        std::uint32_t scr_destroy;
        /* The global holding the live instance (.bss; 0 when none). Create overwrites
         * it without looking, so a second create while one is alive orphans the first,
         * and the first's own destroy call then finds 0 and does nothing. */
        std::uint32_t scr_global;
        /* Value of its vptr (an offset into the .so), used to check that a remembered
         * instance is still a live object of that class before it is destroyed. */
        std::uint32_t scr_vtable;

        /* Quest manager entry points, only read by the [log] verbose=1 quest trace
         * (game_install_quest_trace). All are `PUSH {...,lr}` at the entry; 0 = not mapped.
         *   quest_pick_fn      -- QuestMgr::Pick(this): runs the pending pick, appends the
         *                         human-readable "Pick Time / Limiters / + Add N quests from
         *                         slot X" text to a std::string at this+0x94.
         *   quest_slot_pick_fn -- (this, slotInfo, count): picks up to `count` quests of one
         *                         slot; returns how many are still missing.
         *   quest_candidate_fn -- (out, this, const std::string &id): looks an eligible
         *                         candidate up in the active list; one call per candidate.
         *   quest_add_fn       -- (out, this, questDataHandle): instantiates the quest and
         *                         appends it to the active list. */
        std::uint32_t quest_pick_fn;
        std::uint32_t quest_slot_pick_fn;
        std::uint32_t quest_candidate_fn;
        std::uint32_t quest_add_fn;

        /* The engine's "what time is it" (sub_81E960: `PUSH {r4,lr}`, r0 = the clock object), used by the Level
         * of the Day schedule, the quest limiter and the active-event countdown. Its own clock (a float
         * counter plus a server-set offset) reads ~2030 on this port, which stuck the schedule on far-future
         * events, so game_install_engine_clock replaces it. 0 = not mapped. */
        std::uint32_t engine_clock_fn;
        /* The shuffle the pick runs over a slot's candidates (std::random_shuffle over 8-byte
         * handles, called from the slot pick and from one wrapper). 0 = not mapped. */
        std::uint32_t quest_shuffle_fn;
        /* libc++'s default shuffle generator std::__rs_default, a function-local static
         * std::mt19937 inside the .so: guard byte at +4, 624 state words at +8, index at
         * +0x9c8. Built lazily on first use from the fixed default seed 5489, so every process
         * starts the same sequence. Offset of the object itself; 0 = not mapped. */
        std::uint32_t rs_default_state;

        /* Two `MOV Rd, #imm` patches for offline receipt validation (0 = not mapped).
         * Normally the purchase broker waits for the server's HTTP reply
         * ("$.validation": "passed") before delivering items, which hangs on
         * "Purchasing Stuff..." offline.
         *   local_receipt  - `MOV R1, #1` in the OnPaymentComplete thunk ("POST
         *                    and wait"); patched to `MOV R1, #0` (finish locally).
         *   receipt_verdict- `MOV R0, #0` in the finish-locally branch ("not
         *                    validated"); patched to `MOV R0, #1` ("passed").
         * Patching only local_receipt hits "Unable to contact store". */
        std::uint32_t purchase_local_receipt;
        std::uint32_t purchase_receipt_verdict;
        std::uint32_t purchase_delivery_gate;

        /* Zomboss stage transitions.
         * setup_stage is ZombieZombossMech::SetupStage.
         * stage_init_call is the BL call site inside the constructor.
         * stage_change_call is the BL call site inside ChangeStage. */
        std::uint32_t zomboss_setup_stage;
        std::uint32_t zomboss_stage_init_call;
        std::uint32_t zomboss_stage_change_call;
        std::uint32_t company_link_allowed_fn;
        std::uint32_t company_button_skip_branch;
        /* Main menu: the BNE that skips the news ("Draper") button when the DraperFeaturePlacement switch is
         * off. Made a plain B, so the company ("P", shown as the cloud) button always takes that slot. */
        std::uint32_t news_button_branch;
        /* Main menu: the BL calls to the "Google Play allowed" check (AgeGate switch + age passed) that decide
         * whether the Google Play (controller) button is built or removed. Replaced by MOV R0,#1. */
        std::uint32_t play_button_gate_calls[4];
        std::uint32_t dynamic_difficulty_fn;
        std::uint32_t wave_spawn_fn;
        std::uint32_t show_lawn_mowers_fn;
        /* RtonReader open-from-memory (stream, data, size): every RTON the engine reads, levels included,
         * passes through it as one buffer. */
        std::uint32_t rton_open_memory_fn;
        /* Wwise AK::SoundEngine::GetIDFromString(const char *): every sound event the game plays by
         * name ("Play_CherryBomb") is hashed here first. */
        std::uint32_t wwise_id_from_string_fn;
        /* Battlez: (32-bit wide string *out, int nameId) -> the text key of a player name ("[JOUST_AVATAR_NAME...]",
         * from JoustConfig AvatarNamePattern). Every Battlez name on screen comes through it. 6.6.1 only. */
        std::uint32_t joust_avatar_name_fn;
        /* World map social button (WorldMap_SocialButton, the envelope with a "+"): its click handler
         * (this) -> the Facebook friends dialog. Replaced by the Discord invite (social_invite.h). 4.5.2 only:
         * 6.6.1 has no such button. */
        std::uint32_t social_button_click_fn;
        /* Its visibility check (vtable slot 21, 0x8dcc28 in 4.5.2): the BNE taken when the "Social" switch is
         * off (made a NOP) and the BL to the AgeGate check (made MOV R0,#1), so the button is always there. */
        std::uint32_t social_button_switch_branch;
        std::uint32_t social_button_agegate_call;
        /* 4.5.2 only: the Facebook box of the "Welcome!" window, turned into a Discord sign-in (discord_welcome.h).
         * `_update_fn`(this) builds the box again when the byte at this+0x8c (signed in?) is not what the Facebook
         * driver says; `_click_at` is, in its button handler, the CMP R0,#0 after the "online?" check that comes
         * before the driver's login; `_disable_at` is the MOV R1,#1 that greys the box until the profile has a name. */
        std::uint32_t welcome_box_update_fn;
        std::uint32_t welcome_box_click_at;
        std::uint32_t welcome_box_disable_at;
        /* 6.6.1 only: UIWorldMapNewsButton::Draw vtable slot (slot 26) and its original UIWidget::Draw target.
         * Hooked so the port knows every frame when the WorldMap / PlayModes top HUD bar is visible and draws
         * a native Friends button next to the News button. */
        std::uint32_t worldmap_news_draw_vslot;
        std::uint32_t worldmap_news_draw_fn;
        /* 6.6.1 only: Live Battlez hooks (score sync, start sync, final opponent score). */
        std::uint32_t joust_hud_set_left_score_fn;
        std::uint32_t joust_hud_set_right_score_fn;
        std::uint32_t joust_hud_set_timer_fn;
        /* AdaptorJoustResultsScreen: (screen, data) copies the results data (built by the caller) into
         * screen+0xa0; data+0x64 is the opponent's score shown on it. (0x6b105c, once hooked here as
         * "GetOpponentScore", returns the opponent's PLANT LIST -- returning a score from it broke the list.) */
        std::uint32_t joust_results_set_data_fn;
        std::uint32_t joust_finish_match_fn;
        std::uint32_t joust_matchmaking_enter_fn;
        std::uint32_t joust_matchmaking_dtor_fn;
        std::uint32_t joust_matchmaking_cancel_fn;
        /* JoustGameModule::Update(this), every frame of a Battlez level (push {r4-r6, sl, fp, lr}), and the
         * game's own "end the match now" (this): clears the level timer, then FinishMatch picks win/lose by
         * score. Used to end a live match when the rival gives up. 6.6.1 only. */
        std::uint32_t joust_module_update_fn;
        std::uint32_t joust_end_match_now_fn;
        /* The live PlayerInfo object (the profile that pp.dat is saved from), found on the guest heap by its
         * two vtables so a friend's gift can be added to the coins and gems while the game runs. Layout,
         * same in 4.5.2 and 6.6.1: vtable at +0, second vtable at +0x58, coins ("c") at +0xa4, gems ("g")
         * at +0xac. The game saves this object on its own a little later. 0 = not known for this build. */
        std::uint32_t player_info_vtable;
        std::uint32_t player_info_vtable2;
        /* Start a level by its name, or go on with it when the player has a saved board of it ("Save and exit"),
         * as the world map does (used by the sandbox): fn(obj, const std::string &name, int source = 1).
         * `start_level_obj_got` is the GOT slot of the object it is called on (deref twice, like lawn_app_got).
         * 0 = not mapped. */
        std::uint32_t start_level_fn;
        std::uint32_t start_level_obj_got;
        /* 4.5.2 only: the game keeps a summary of each level (title, objectives shown at its start), read from
         * the level file once. `level_info_manager_fn` returns its owner, `level_info_get_fn` is
         * fn(owner, const std::string &level, bool load) -> summary; the byte at +0x18 says it was loaded.
         * The sandbox clears it so the level it starts is read again. 0 = not mapped. */
        std::uint32_t level_info_manager_fn;
        std::uint32_t level_info_get_fn;
        /* In the credits screen's constructor, the instruction after PROPERTIES/CREDITS.TXT has been read into a
         * Buffer on its stack; the instruction puts that Buffer's address in r0. `credits_text_word` is the
         * instruction itself. Hooked to add the sponsors' section. 0 = not mapped. */
        std::uint32_t credits_text_at;
        std::uint32_t credits_text_word;
        /* The game's text table: exists(const wstring &key) -> bool, and translate(wstring *out, const wstring &key).
         * Both take "[KEY]" (anything else is not a key: exists says no, translate copies it). Dialogue lines are
         * looked up as "[NARRATIVE_<narrative><n>]" -- checked with exists, then translated -- so the sandbox
         * answers its own levels' lines here. `*_push` is each function's first instruction. 0 = not mapped. */
        std::uint32_t text_exists_fn, text_exists_push;
        std::uint32_t text_translate_fn, text_translate_push;
        /* 4.5.2 only: the same translate taking the key as a wchar_t * (same first instruction). */
        std::uint32_t text_translate_cstr_fn;
        /* 4.5.2 only: StarChallengePlantBeforeLine, so the sandbox can choose its tiles. In the loop that puts the
         * mold down: `cmp r0, #5` with r5 = 0x174 + 4 * (column * 5 + row), where a tile is skipped and where it
         * is covered. In the "can this be planted" check: `cmp r1, r7` with r5 -> {column, row}, where it is
         * refused and where it is allowed. 0 = not mapped. */
        std::uint32_t mold_place_cmp, mold_place_skip, mold_place_cover;
        std::uint32_t mold_plant_cmp, mold_plant_refuse, mold_plant_allow;
        /* The sandbox's bare rows in Modern Day. ModernStage draws the turf of the five rows as one picture:
         * `turf_draw_at` is where it calls Graphics::DrawImage(g, image, x, y) (`turf_draw_word`; it goes on at
         * `turf_draw_next`, 0 = the call is the function's last step) and `image_part_fn` is DrawImage(g, image, x, y,
         * const Rect &source). `image_by_ref_fn` gives the image of a resource reference: the resource's name at +0xc and
         * the id it is found by at +0x10 (8 bytes, 0 = not looked up yet). The board keeps the kind of each row (int, 0 = bare earth: no zombies come and no mower
         * waits there), whether each tile is locked (bytes, column * 5 + row) and whether a row may have a mower (bytes).
         * `turf_app_got` is the GOT slot these functions of the game take the LawnApp from (deref twice). */
        std::uint32_t turf_draw_at, turf_draw_word, turf_draw_fn, turf_draw_next, image_part_fn, image_by_ref_fn;
        std::uint32_t turf_app_got, board_row_kind_at, board_tile_locked_at, board_row_mower_at;
        /* The roll of turf of the tutorial, made as its levels make it (TutorialLevel2::setupSodRollout): the class of
         * the animated effects, the board's "new object" (board, class), its place (object, const Vector3 *, layer or
         * -1), the animation of a resource reference, "use this animation" (object, animation, 0) and "play"
         * (object, const std::string *label, 0). `sod_roll_ref` is the game's reference to POPANIM_EFFECTS_SODROLL and
         * `game_time_ptr` points to the object with the level's time at +0x24 (float, seconds). */
        std::uint32_t sod_roll_class_fn, sod_roll_new_fn, sod_roll_place_fn, sod_roll_anim_fn, sod_roll_use_fn;
        std::uint32_t sod_roll_play_fn, sod_roll_ref, game_time_ptr;
        /* 4.5.2 only: PlantNightshade::Init (0x61fa30) calls SetNumPetals before clearing +0x10
         * (m_pfPetals), so uninitialized heap bytes make newly planted Nightshades show blue PF petals. */
        std::uint32_t nightshade_init_fn;
        /* 4.5.2 only: WorldMap Zomboss node unlock animation plays twice (early on map load, then again
         * when the light beam arrives). SetupZombossNodeState calls vtable[+0x88] (PlayRevealAnim) instead
         * of vtable[+0x8c] (SetUnlocked), and ActionUnlockNodesSequence only checks IsPlayingLabel("active")
         * without the variant suffix ("active2" on Modern Day 32-34), skipping SetLocked() before the beam. */
        std::uint32_t zomboss_node_init_reveal[2];
        std::uint32_t unlock_seq_child_check;
        /* TouchManager::DispatchTouch's `BLX r2` (0xE12FFF32) that invokes each registered board touch
         * delegate (r0 = delegate entry with priority at +0x30, r1 = Sexy::Touch*). Hooked so gamepad
         * auto-pickup sweeps (Touch.id 0x504Bxxxx) skip interactive plants/grid items (priorities 1, 2, 3, 6)
         * while still collecting sun, coins, and plant food. */
        std::uint32_t touch_dispatch_blx;
        /* LawnMower::Update(this), called every frame for each mower on the lawn (push {r4-sl, fp, lr}), and where
         * the mower keeps its row (from 0) and m_mowerState (1 driving in, 2 ready, 3 and up launched). */
        std::uint32_t lawn_mower_update_fn;
        std::uint32_t lawn_mower_row_at, lawn_mower_state_at;
    } patch;

    /* Optional offsets used by diagnostics/guest_probe to diagnose blank frames
     * (0 = skip that field). */
    struct {
        /* Byte flags in AndroidAppDriver gating whether onDrawFrame draws. */
        std::uint32_t gate_skip_frame;
        std::uint32_t gate_focus;
        std::uint32_t gate_running;
        std::uint32_t gate_surface;

        /* Offset of AndroidAppDriver* inside LawnApp, so the probe can find the
         * driver before its global is published. */
        std::uint32_t app_driver_field;

        /* AndroidAppDriver vtable, the slot holding the thunk that publishes
         * `this` to app_driver, and the thunk address. Checked against the live
         * object's vptr to catch wrong manual vtable base math. */
        std::uint32_t driver_vtable;
        std::uint32_t publish_slot;
        std::uint32_t publish_thunk;

        /* Sexy::AndroidAsyncIOFileDriver global. Created in SexyAppBase's ctor
         * right before AndroidAppDriver (app + app_driver_field), so comparing
         * the two bisects boot crashes:
         *   file_driver == 0, driver == 0 -> died before either (base ctor)
         *   file_driver != 0, driver == 0 -> died between the two (~20 lines)
         *   both != 0                     -> ctor finished; failure is later
         * Note: the post-ctor resources.xml probe dereferences this without a
         * null check, so an early ctor failure surfaces as a null vtable call. */
        std::uint32_t file_driver;
    } probe;

    /* Optional offsets for diagnostics/input_probe (0 = disabled). */
    struct {
        std::uint32_t driver;        /* app_driver value -> driver          */
        std::uint32_t scaler;        /* driver -> coordinate scaler         */
        std::uint32_t touch_begin;   /* active-touch vector begin           */
        std::uint32_t touch_end;     /* active-touch vector end             */
        std::uint32_t touch_stride;  /* bytes per entry in that vector      */
        std::uint32_t multitouch;    /* byte flag: multitouch enabled       */
        std::uint32_t touch_active;  /* byte flag: touch dispatch active    */
        std::uint32_t scaler_fields; /* first of 8 int32s in the scaler     */
        std::uint32_t vt_touch_down; /* driver vtable slots, for naming the */
        std::uint32_t vt_touch_up;   /* concrete handlers in the log        */
        std::uint32_t vt_touch_move;
    } input;

    /* First 8 bytes at native.on_draw_frame and native.game_app_initialize,
     * used to identify the binary safely instead of relying on file size. */
    std::uint64_t fingerprint_draw_frame;
    std::uint64_t fingerprint_game_app_init;

    /* Object arguments to Native_GameAppInitialize in order, excluding the
     * leading (JNIEnv*, jobject thiz). Must match the JNI signature in the
     * JNINativeMethod table (1.6/4.5.2 take 8 with AndroidFacebookDriver third;
     * 9.6.1 takes 7 with no Facebook driver). A mismatch shifts arguments by one
     * register and silently breaks JNI calls like Graphics_GetScreenSizeInPixels. */
    const char *const *game_app_init_args;
    std::uint32_t game_app_init_arg_count;
};

/* Leading `thiz` jobject class for Native_GameAppInitialize (omitted from the
 * per-version lists above). */
extern const char *const kGameAppClass;

/* Matches the loaded .so against kVersions. Returns false (after logging the
 * mismatch) if unrecognized; callers must abort rather than boot with wrong offsets. */
bool game_symbols_detect(const pvz2_elf_image_t *img);

/* The same check on a libPVZ2.so file that is not loaded (the setup wizard): the version it is ("4.5.2",
 * "6.6.1", ...), or nullptr when it is no build in kVersions. Reads the two fingerprints from the file. */
const char *game_symbols_identify_file(const char *so_path);

/* Active symbol table (all zeroes / version "unknown" before detect succeeds). */
const GameSymbols &sym();

}  // namespace pvz2native

#endif
