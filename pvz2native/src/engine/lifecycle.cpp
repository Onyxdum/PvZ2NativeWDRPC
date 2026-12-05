/* RegisterNatives-only lifecycle callbacks, invoked in AndroidGameApp.java
 * order. Because JNI_OnLoad registers them dynamically instead of exporting
 * symbols, they are called by offset. */

#include <pvz2native/engine/engine.h>

#include <cstring>
#include <vector>

#include <pvz2native/diagnostics/diagnostics.h>
#include <pvz2native/dex/dex.h>
#include <pvz2native/game/symbols.h>
#include <pvz2native/log.h>
#include <pvz2native/runtime/dynarmic_config.h>
#include <pvz2native/surface.h>

namespace pvz2native {
namespace engine {

namespace rt_ = pvz2native::runtime;

/* Native_GameAppInitialize.
 *
 * Declared as an instance native in AndroidGameApp.java, so JNI passes
 * (JNIEnv*, jobject thiz, arg0..argN). `thiz` must go first; omitting it shifts
 * every argument down one register and makes Graphics_GetScreenSizeInPixels hit
 * the wrong object, leaving LawnApp::mOrigScreenWidth/Height uninitialized.
 *
 * Class names match AndroidGameApp.java and are tagged via tag_object_class()
 * so GetObjectClass/GetMethodID/Call*Method resolve properly. */
void run_game_app_initialize(pvz2_elf_image_t *img, GuestRuntime *rt) {
    /* Per-version argument list from GameSymbols. */
    const char *const *arg_classes = sym().game_app_init_args;
    const std::uint32_t arg_count = sym().game_app_init_arg_count;

    /* Refuse to guess a signature: a wrong argument count shifts registers and
     * silently corrupts the screen size instead of failing cleanly. */
    if (arg_classes == nullptr || arg_count == 0) {
        pvz2_log("[engine] %s has no game_app_init_args -- refusing to call "
                 "Native_GameAppInitialize with a guessed signature",
                 sym().version);
        return;
    }
    if (arg_count + 1 > rt_::memmap::kFakeObjMax) {
        pvz2_log("[engine] %s declares %u objects, more than the %u the memory map "
                 "reserves -- raise kFakeObjMax in runtime/guest_memmap.h",
                 sym().version, arg_count, rt_::memmap::kFakeObjMax);
        return;
    }

    /* thiz first, then the declared objects. Each gets its own scratch block and
     * is tagged with the class it stands for, so GetObjectClass/GetMethodID on it
     * resolve to a real (class, method) pair instead of an opaque handle. */
    std::vector<std::uint32_t> args;
    args.reserve(arg_count + 1);
    for (std::uint32_t i = 0; i <= arg_count; ++i) {
        const std::uint32_t addr = rt_::memmap::kFakeObjBase + i * rt_::memmap::kFakeObjStride;
        const char *cls = (i == 0) ? kGameAppClass : arg_classes[i - 1];
        /* The label is only for logging; the last path component reads well. */
        const char *slash = std::strrchr(cls, '/');
        rt_::make_fake_jstring(img, addr, slash ? slash + 1 : cls);
        rt->tag_object_class(addr, cls);
        args.push_back(addr);
    }
    rt_::run_at_offset(img, rt, "Native_GameAppInitialize", sym().native.game_app_initialize, args);

    /* Returns jboolean (AndroidGameApp.java aborts on false). On failure, it
     * short-circuited partway through caching ~50 jmethodIDs (Config_*,
     * Device_*, UI_*, Resources_*, Info_Sys*, Play_*), leaving the rest zeroed
     * so later Java calls (e.g. Resources_GetUserDataFolder during
     * AndroidAsyncIOFileDriver::Init) fail far from here.
     *
     * Logged as a warning rather than fatal since required methods vary by build. */
    if (rt_::last_call_stats().result == 0) {
        pvz2_log("[engine] Native_GameAppInitialize returned FALSE -- it abandoned its "
                 "jmethodID cache part-way, so some Java calls the engine makes later will go "
                 "through a zeroed id. Booting anyway; expect a failure far from here");
    }
}

/* Native_applicationWillFinishLaunching builds argv[] and runs the whole
 * SexyAppFramework constructor, which `operator new`s the LawnApp into the
 * global at sym().global.app. Its r1 (thiz) is never dereferenced, so 0 is
 * safe; a null startUrl in r2 is handled gracefully (argv becomes
 * {"Game", NULL}).
 *
 * Then, in real Java call order: onActivityStart ->
 * Native_applicationDidFinishLaunching (a nullsub, kept for fidelity),
 * onActivityResume -> Native_applicationWillBecomeForeground. The latter does
 * NOT do the work itself: it allocates an AndroidAppEvent and appends it to a
 * global std::list, which is drained and dispatched at the top of every
 * onDrawFrame. */
void run_application_launch(pvz2_elf_image_t *img, GuestRuntime *rt) {
    diagnostics::dump_frame_gate(img, "before WillFinishLaunching");
    rt_::run_at_offset(img, rt, "Native_applicationWillFinishLaunching",
                       sym().native.application_will_finish_launching, {0, 0});
    diagnostics::dump_frame_gate(img, "after WillFinishLaunching");

    /* 9.6.1+ only (0 elsewhere). Runs after WillFinishLaunching because
     * AndroidAppDriver doesn't exist until the framework constructor creates it. */
    if (sym().native.create_lifecycle_observer != 0) {
        rt_::run_at_offset(img, rt, "Native_createNativeApplicationLifecycleObserver",
                           sym().native.create_lifecycle_observer, {0});
        diagnostics::dump_frame_gate(img, "after LifecycleObserver");
    }

    rt_::run_at_offset(img, rt, "Native_applicationDidFinishLaunching",
                       sym().native.application_did_finish_launching, {0});
    rt_::run_at_offset(img, rt, "Native_applicationWillBecomeForeground",
                       sym().native.application_will_become_foreground, {0});
    diagnostics::dump_frame_gate(img, "after WillBecomeForeground");
}

/* onWindowFocusChanged(true) -> Native_applicationDidBecomeActive bookends the
 * surface setup.
 *
 * onSurfaceChanged reads its size from its THIRD and FOURTH arguments, because
 * as a JNI static method the first two are (JNIEnv*, jclass). Passing
 * {width, height} put them in r0/r1, so the engine read r2/r3 and got stack
 * garbage -- hence the "mOrigScreenWidth = 17533344" and "Resize: 334x1536" in
 * the logs. The size also feeds the projection matrix, so a bogus width poisons
 * rendering as well. */
void run_surface_changed(pvz2_elf_image_t *img, GuestRuntime *rt, std::uint32_t width,
                         std::uint32_t height) {
    /* The dummy words the JNI preamble eats before (width, height) differ per
     * build -- see GameSymbols::surface_changed_pad. per_frame=true keeps it
     * from logging a banner, which matters because a window drag fires this
     * every frame. */
    std::vector<std::uint32_t> size_args(sym().surface_changed_pad, 0u);
    size_args.push_back(width);
    size_args.push_back(height);
    rt_::run_at_offset(img, rt, "Native_onSurfaceChanged", sym().native.on_surface_changed,
                       size_args, true);
}

/* The three `(Z)V` state natives 9.6.1 added -- see GameSymbols::native for what
 * goes silently wrong without them. Static natives, so run_at_offset's implicit
 * JNIEnv* lands in r0, the jclass placeholder in r1, and the jboolean in r2:
 * that is the shape the bodies confirm, each doing `MOV R1, R2` before tailing
 * into its one-line setter.
 *
 * They must precede applicationDidBecomeActive, because it is the handler for
 * THAT message which reads all three and decides whether to start drawing. */
void notify_app_state(pvz2_elf_image_t *img, GuestRuntime *rt) {
    struct { std::uint32_t offset; const char *name; } kNotifies[] = {
        {sym().native.notify_surface_change, "Native_NotifySurfaceChange"},
        {sym().native.notify_app_running,    "Native_NotifyAppRunning"},
        {sym().native.notify_focus_change,   "Native_NotifyFocusChange"},
    };
    for (const auto &n : kNotifies) {
        if (n.offset == 0) continue; /* 1.6 and 4.5.2 have no such native */
        rt_::run_at_offset(img, rt, n.name, n.offset, {0 /* jclass */, 1 /* JNI_TRUE */});
    }
}

void run_surface_lifecycle(pvz2_elf_image_t *img, GuestRuntime *rt) {
    rt_::run_at_offset(img, rt, "Native_onSurfaceCreated", sym().native.on_surface_created, {});
    run_surface_changed(img, rt, pvz2_surface_width(), pvz2_surface_height());
    /* Surface is live, the app is running and the window has focus -- assert all
     * three BEFORE the message that consults them is enqueued. */
    diagnostics::dump_frame_gate(img, "before Notify*");
    notify_app_state(img, rt);
    diagnostics::dump_frame_gate(img, "after Notify*");
    rt_::run_at_offset(img, rt, "Native_applicationDidBecomeActive",
                       sym().native.application_did_become_active, {0});
    diagnostics::dump_frame_gate(img, "after DidBecomeActive");
    /* Stay offline through onSurfaceCreated: wifi there reopens the loading-screen
     * hang (PvZ2Web / content waits). Promote after the menu path is live so
     * LoD/map online gates can open against OBB-served CDN bodies. */
    dex::net_mark_boot_finished();
}

}  // namespace engine
}  // namespace pvz2native
