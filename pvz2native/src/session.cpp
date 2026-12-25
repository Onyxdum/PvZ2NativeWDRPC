/* Guest session orchestration.
 *
 * The host (SDL) drives the frame loop so it can pump OS events and swap
 * buffers around each Native_onDrawFrame. Work is split across four layers:
 *   runtime/     - ARM JIT & memory/ABI machinery (version-agnostic)
 *   game/        - per-version libPVZ2.so offsets and patches
 *   engine/      - Android lifecycle call sequence
 *   diagnostics/ - guest state inspection
 */

#include <atomic>
#include <pvz2native/log.h>
#include <pvz2native/cloud_save.h>
#include <cstdio>
#include <cstdlib>

#include <pvz2native/audio/audio_output.h>
#include <pvz2native/config.h>
#include <pvz2native/dependencies/dependency.h>
#include <pvz2native/dex/dex.h>
#include <pvz2native/diagnostics/diagnostics.h>
#include <pvz2native/diagnostics/verbose.h>
#include <pvz2native/engine/engine.h>
#include <pvz2native/gfx/joust_avatars.h>
#include <pvz2native/gfx/menu_banner.h>
#include <pvz2native/gfx/feastivus_art.h>
#include <pvz2native/quest_fix.h>
#include <pvz2native/game/patches.h>
#include <pvz2native/game/symbols.h>
#include <pvz2native/pvz2_session.h>
#include <pvz2native/runtime/dynarmic_config.h>
#include <pvz2native/runtime/guest_runtime.h>
#include <pvz2native/surface.h>
#include <pvz2native/updater.h>
#include <pvz2native/friends_screen.h>
#include <pvz2native/game/sandbox.h>

extern "C" {
#include <pvz2native/elf32/elf32_loader.h>
}

namespace {

namespace rt_ = pvz2native::runtime;
namespace engine = pvz2native::engine;
namespace diag = pvz2native::diagnostics;
namespace dex = pvz2native::dex;

/* Frame index for steady-state tracing, well past initial boot setup. */
constexpr int kSteadyStateSampleFrame = 300;

/* Instruction-level sampling window for [log] pc_sample. Using a tiny slice
 * forces run_jit_sliced() to log PCs every few instructions, useful for
 * diagnosing frames that burn a fixed tick count with zero imports/JNI calls. */
constexpr int kPcSampleFrames = 2;
constexpr std::uint32_t kPcSampleSliceTicks = 24;

}  // namespace

struct pvz2_session {
    pvz2_elf_image_t img{};
    pvz2native::GuestRuntime rt;
    int frames_run = 0;
    int trace_frames_left = 0;  /* frames still to trace call-by-call */
    int sample_frames_left = 0; /* frames still to trace instruction-by-instruction */
};

extern "C" void pvz2_session_set_host_pump(pvz2_host_pump_fn fn) { rt_::set_host_pump(fn); }

/* Deferred resize flag. SDL updates the actual dimensions immediately via
 * pvz2_surface_set(), and the frame thread runs onSurfaceChanged once before
 * the next frame (naturally coalescing rapid drag resizes). */
namespace {
std::atomic<bool> g_resize_pending{false};
}  // namespace

extern "C" void pvz2_session_request_resize(void) {
    g_resize_pending.store(true, std::memory_order_release);
}

extern "C" void pvz2_session_status(char *out, size_t n) { rt_::copy_status(out, n); }

extern "C" pvz2_session_t *pvz2_session_start(const char *so_path) {
    auto *s = new pvz2_session();
    if (pvz2_elf_load(so_path, rt_::kAddressSpaceSize, &s->img) != 0) {
        pvz2_log("[session] failed to load '%s'", so_path);
        delete s;
        return nullptr;
    }

    /* Match the binary against known builds before running anything; using the
     * wrong symbol table jumps into random code. */
    if (!pvz2native::game_symbols_detect(&s->img)) {
        pvz2_elf_free(&s->img);
        delete s;
        return nullptr;
    }

    /* Apply static code patches before dynarmic translates any blocks. */
    pvz2native::game_apply_patches(&s->img);

    /* Must precede the first Jit: UserConfig captures the page table pointer at
     * construction, and the Jits are long-lived now. */
    rt_::build_page_table(&s->img);

    /* Imported STT_OBJECT symbols got real guest memory from the loader; fill
     * them in before any guest code runs (the ctype tables in particular). */
    rt_::build_import_handler_cache(&s->img);
    rt_::install_guest_fastpaths(&s->img);
    pvz2native::initialize_data_imports(&s->img, &s->rt);

    dex::install(&s->img);

    s->rt.img = &s->img;
    const rt_::HeapLayout heap = rt_::heap_layout_for(&s->img);
    if (heap.size == 0) {
        pvz2_elf_free(&s->img);
        delete s;
        return nullptr;
    }
    s->rt.heap.init(heap.base, heap.size);
    /* Lets make_guest_callback() and call_guest_between_frames() reach this
     * session -- the OpenSL layer mints trampolines through both. */
    rt_::set_session_image(&s->img, &s->rt);
    pvz2native::game_apply_late_patches(&s->img);

    /* Needs the session image (make_guest_callback). Before any guest code so
     * the SVC at sub_3487AC is visible to the first JIT translation. */
    pvz2native::game_install_lod_apply_probe(&s->img);
    pvz2native::game_install_reward_screen_fix(&s->img);
    pvz2native::game_install_quest_trace(&s->img);
    pvz2native::game_install_quest_shuffle_seed(&s->img);
    pvz2native::game_install_engine_clock(&s->img);

    /* Load-time bring-up, then the registered-native lifecycle, in the exact
     * order the real Android runtime uses -- see engine/. */
    /* The engine reads pp.dat late in the boot; fix the completed-quests list before that. */
    pvz2native::fix_completed_repeatables(&s->rt);

    engine::boot_native_library(&s->img, &s->rt);
    engine::run_eaframework_startup(&s->img, &s->rt);
    pvz2native::menu_banner::start(); /* banner text must be known before the strings files load */
    engine::run_game_app_initialize(&s->img, &s->rt);
    engine::run_application_launch(&s->img, &s->rt);
    engine::run_surface_lifecycle(&s->img, &s->rt);

    return s;
}

extern "C" int pvz2_session_frame(pvz2_session_t *s) {
    if (s == nullptr) return 0;

    /* Apply any pending window resize on the frame thread before drawing so
     * this frame renders at the new resolution (dimensions are already updated
     * in pvz2_surface_set). */
    if (g_resize_pending.exchange(false, std::memory_order_acquire)) {
        engine::run_surface_changed(&s->img, &s->rt, pvz2_surface_width(),
                                    pvz2_surface_height());
    }

    /* Arm small JIT slices for [log] pc_sample on steady-state frames. */
    if (pvz2_config()->pc_sample && s->frames_run == kSteadyStateSampleFrame) {
        s->sample_frames_left = kPcSampleFrames;
        pvz2_log("[trace] ==== tracing frames %d..%d instruction-by-instruction ====",
                    s->frames_run, s->frames_run + kPcSampleFrames - 1);
    }
    if (s->sample_frames_left > 0) {
        rt_::set_slice_override(kPcSampleSliceTicks);
    }

    if (pvz2_config()->trace && s->frames_run == kSteadyStateSampleFrame) {
        s->trace_frames_left = 2;
        pvz2native::trace::set(true);
        pvz2_log("[trace] ==== steady-state sample: tracing frames %d..%d ====", s->frames_run,
                    s->frames_run + s->trace_frames_left - 1);
    }
    if (s->trace_frames_left > 0 && --s->trace_frames_left == 0) {
        pvz2native::trace::set(false);
        pvz2_log("[trace] ==== end steady-state sample ====");
        std::fflush(stdout);
    }

    /* Grant any purchase the emulated store owes the engine, here between
     * top-level guest calls rather than reentrantly from inside RequestPayment
     * -- see dex::iap_deliver_pending. */
    if (pvz2_config()->emulate_iap) {
        dex::iap_deliver_pending(&s->img, &s->rt);
    }
    /* Battlez answers from the server, likewise between top-level guest calls. */
    dex::joust_deliver_pending(&s->img, &s->rt);
    /* A sandbox level asked for from the map, likewise started between top-level guest calls. */
    pvz2native::sandbox_tick(&s->img, &s->rt);
    /* Friends' gifts that arrived while playing go into the live coins and gems. */
    friends_tick_live_gifts(&s->img);
    /* Discord pictures that finished downloading go into the Battlez avatar atlas (GL thread). */
    pvz2native::joust_avatars::tick_gl();
    pvz2native::menu_banner::tick_gl();
    pvz2native::feastivus_art::tick_gl();

    engine::draw_frame(&s->img, &s->rt, s->frames_run);
    ++s->frames_run;
    diag::after_frame(&s->img, &s->rt, s->frames_run);

    /* The lifecycle only ENQUEUES applicationDidBecomeActive; the handler that
     * consults the gate bytes runs inside the first PumpMessageQueue. So the
     * state that matters is the one AFTER a frame, not after the lifecycle. */
    if (s->frames_run == 2) {
        diag::dump_frame_gate(&s->img, "after first frames");
    }

    if (s->sample_frames_left > 0 && --s->sample_frames_left == 0) {
        rt_::set_slice_override(0);
        pvz2_log("[trace] ==== end instruction trace ====");
        std::fflush(stdout);
    }

    /* Fallback audio pump (normally handled by bq_pump_thread in libopensles.cpp
     * so AK::SoundEngine::UnloadBank doesn't deadlock waiting on onDrawFrame). */
    pvz2native::audio_pump_callbacks();

    /* Periodic [log] input=1 heartbeat: distinguishes an engine hang inside
     * onDrawFrame (heartbeat stops) from ignored input, early bailout (near-zero
     * imports/ticks), heap exhaustion, or audio underruns. */
    if (diag::input_trace() && s->frames_run % 600 == 0) {
        const rt_::CallStats &f = rt_::last_call_stats();
        pvz2_log("[input] heartbeat -- frame %d  (last frame: %u imports, %u jni, "
                    "%llu ticks, %.2f ms)",
                    s->frames_run, f.import_calls, f.jni_calls, (unsigned long long)f.ticks, f.ms);

        std::uint64_t heap_in_use = 0, heap_peak = 0, heap_total = 0;
        s->rt.heap.usage(heap_in_use, heap_peak, heap_total);
        std::uint64_t underruns = 0, enqueue_fails = 0;
        pvz2native::audio::diag(underruns, enqueue_fails);
        pvz2_log("[health] heap %llu/%llu MB (peak %llu) | audio queued %u underruns %llu "
                    "enqueue-fails %llu",
                    (unsigned long long)(heap_in_use >> 20), (unsigned long long)(heap_total >> 20),
                    (unsigned long long)(heap_peak >> 20), pvz2native::audio::queued_count(),
                    (unsigned long long)underruns, (unsigned long long)enqueue_fails);

        diag::dump_touch_scaler(&s->img);
        /* Throttled summary of which Java methods the engine is calling. */
        dex::report_call_census();
    }
    return 1;
}

extern "C" void pvz2_session_end(pvz2_session_t *s) {
    if (s == nullptr) return;
    /* Stop the audio device first: its callback reads host buffers owned by the
     * audio layer, and this is also what releases the guest thread parked in
     * wait_for_completion() so it can unwind before its Jit goes away. */
    pvz2native::audio::shutdown();
    /* Any guest thread that outlived the call that spawned it holds raw
     * pointers to both img and rt, so it must be joined before either dies.
     * If a worker stays forever in sem_wait, join times out -- freeing the
     * session then races the still-running Jit (SIGSEGV). Hard-exit instead. */
    if (!rt_::join_leftover_guest_threads(&s->rt)) {
        /* The same goes for main's cleanup: the cloud upload on exit. */
        pvz2_cloud_on_quit();
        /* main never gets back to its own pvz2_updater_on_exit from here: install a downloaded update
         * (Linux) now, or it would sit in .pvz2_update forever. */
        pvz2_updater_on_exit();
        std::fflush(stdout);
        std::_Exit(0);
    }
    /* The shared main-thread Jit points at rt->monitor and its Env points at
     * img, so it has to go before either -- see GuestThreadCtx. */
    rt_::release_main_ctx();
    pvz2_elf_free(&s->img);
    rt_::set_session_image(nullptr, nullptr);
    delete s;
}
