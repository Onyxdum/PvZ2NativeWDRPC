/* Guest global inspection and std::string helpers (see diagnostics.h). */

#include <pvz2native/diagnostics/diagnostics.h>
#include <pvz2native/log.h>

#include <cstdio>
#include <cstring>

#include <pvz2native/game/symbols.h>
#include <pvz2native/runtime/dynarmic_config.h>

namespace pvz2native {
namespace diagnostics {

void dump_dword(pvz2_elf_image_t *img, const char *label, std::uint32_t offset) {
    std::uint32_t value = 0;
    std::memcpy(&value, &img->mem[img->so_base + offset], 4);
    pvz2_log("[dbg] %s (offset 0x%x) = 0x%08x", label, offset, value);
}

namespace {

std::uint32_t rd32(pvz2_elf_image_t *img, std::uint32_t addr) {
    std::uint32_t v = 0;
    if (addr != 0 && (std::uint64_t)addr + 4 <= img->mem_size) std::memcpy(&v, &img->mem[addr], 4);
    return v;
}

std::uint8_t rd8(pvz2_elf_image_t *img, std::uint32_t addr) {
    return (addr != 0 && addr < img->mem_size) ? img->mem[addr] : 0;
}

/* Build-specific offsets come from sym().probe (see GameSymbols). */

}  // namespace

void dump_frame_gate(pvz2_elf_image_t *img, const char *when) {
    const std::uint32_t driver_global = sym().global.app_driver;
    if (img == nullptr || driver_global == 0) return; /* not mapped for this build */

    const std::uint32_t driver = rd32(img, img->so_base + driver_global);

    /* Warn explicitly when driver == 0: otherwise `driver + offset` reads
     * zeroed low memory. The engine itself hits the same trap on NULL (walking
     * a zeroed vtable and branching to 0, where zeros decode as ANDEQ r0,r0,r0
     * until reaching the trampoline table at 0x1000 — ~1052 ticks, 0 imports). */
    if (driver == 0) {
        pvz2_log("[gate] %-22s driver=[0x%08x] is NULL -- nothing has published the "
                    "AndroidAppDriver; the byte columns below read absolute low memory, NOT the "
                    "object", when, img->so_base + driver_global);
    }
    /* The byte columns only when this build's offsets are actually known. An
     * unmapped build would read driver+0 and print four bytes of the vptr as if
     * they were the gate flags. */
    const auto &p = sym().probe;
    if (p.gate_skip_frame != 0) {
        pvz2_log("[gate] %-22s driver=[0x%08x]=0x%08x  skip_frame(+%u)=%u  "
                    "surface(+%u)=%u running(+%u)=%u focus(+%u)=%u",
                    when, img->so_base + driver_global, driver,
                    p.gate_skip_frame, rd8(img, driver + p.gate_skip_frame),
                    p.gate_surface, rd8(img, driver + p.gate_surface),
                    p.gate_running, rd8(img, driver + p.gate_running),
                    p.gate_focus, rd8(img, driver + p.gate_focus));
    } else {
        pvz2_log("[gate] %-22s driver=[0x%08x]=0x%08x  (gate offsets not mapped for %s)",
                    when, img->so_base + driver_global, driver, sym().version);
    }

    /* Print file_driver first (see GameSymbols::probe::file_driver) to bisect
     * how far SexyAppBase's ctor got before printing app/driver:
     *   app == 0            -> framework ctor never finished
     *   app != 0, drv == 0  -> SexyAppBase ctor died before creating driver
     *   both != 0, global 0 -> driver exists but AndroidAppDriver::SexyAppRun
     *                          never published it */
    if (p.file_driver != 0) {
        const std::uint32_t fdrv = rd32(img, img->so_base + p.file_driver);
        pvz2_log("[gate] %-22s file_driver=[0x%08x]=0x%08x  (%s)", when,
                    img->so_base + p.file_driver, fdrv,
                    fdrv != 0 ? "SexyAppBase's ctor reached its file-driver line"
                              : "NOT created -- the ctor died at or above it, and the "
                                "resources.xml probe that runs next will deref this NULL");
    }

    const std::uint32_t app_global = sym().global.app;
    if (app_global == 0 || p.app_driver_field == 0) return;
    const std::uint32_t app = rd32(img, img->so_base + app_global);
    const std::uint32_t dispatch_obj = rd32(img, app + p.app_driver_field);
    pvz2_log("[gate] %-22s app=[0x%08x]=0x%08x  *(app+%u)=0x%08x  (%s the driver global)",
                when, img->so_base + app_global, app, p.app_driver_field, dispatch_obj,
                dispatch_obj == driver ? "SAME as" : "DIFFERENT from");

    if (dispatch_obj == 0 || p.driver_vtable == 0) return;

    /* Is that object really an AndroidAppDriver, and is the vtable base right?
     * Checked against the live vptr, because the base was derived by reading
     * .data.rel.ro by hand and a plausible-but-wrong base would silently
     * misidentify every slot. */
    const std::uint32_t vptr = rd32(img, dispatch_obj);
    const std::uint32_t expected_vtable = img->so_base + p.driver_vtable;
    const std::uint32_t slot_off = p.publish_slot - p.driver_vtable;
    const std::uint32_t slot_value = rd32(img, vptr + slot_off);
    const std::uint32_t expected_thunk = img->so_base + p.publish_thunk;
    pvz2_log("[gate] %-22s vptr=0x%08x (expected AndroidAppDriver vtable 0x%08x, %s); "
                "slot +%u = 0x%08x (publish thunk 0x%08x, %s)\n",
                when, vptr, expected_vtable, vptr == expected_vtable ? "MATCH" : "mismatch",
                slot_off, slot_value, expected_thunk,
                slot_value == expected_thunk ? "MATCH" : "mismatch");
}

std::uint32_t make_guest_string(pvz2_elf_image_t *img, GuestRuntime *rt, const char *text) {
    const std::uint32_t ctor = sym().fn.string_ctor;
    if (ctor == 0) return 0;

    const std::uint32_t len = (std::uint32_t)std::strlen(text) + 1;
    const std::uint32_t cstr = rt->heap.alloc(len);
    const std::uint32_t dest = rt->heap.alloc(8);  /* the string object itself */
    const std::uint32_t alloc = rt->heap.alloc(8); /* dummy allocator argument */
    if (cstr == 0 || dest == 0 || alloc == 0) return 0;
    std::memcpy(&img->mem[cstr], text, len);
    runtime::call_guest_quiet(img, rt, ctor, dest, cstr, alloc);
    return dest;
}

std::string guess_callers(GuestCall &c, int max_frames) {
    pvz2_elf_image_t *img = c.rt->img;
    if (img == nullptr) return "";
    const std::uint32_t lo = img->so_base + img->text_vaddr, hi = lo + img->text_size;
    std::string out;
    int found = 0;
    const std::uint32_t sp = c.regs[13];
    for (std::uint32_t a = sp; a < sp + 4096 && found < max_frames; a += 4) {
        if (!c.in_bounds(a, 4)) break;
        const std::uint32_t w = c.read32(a);
        if (w < lo + 4 || w >= hi || (w & 1) || !c.in_bounds(w - 4, 4)) continue;
        const std::uint32_t prev = c.read32(w - 4);
        if ((prev & 0x0F000000) != 0x0B000000 && (prev & 0x0FFFFFF0) != 0x012FFF30) continue;
        char buf[24];
        std::snprintf(buf, sizeof(buf), " 0x%x", w - img->so_base);
        out += buf;
        ++found;
    }
    return out;
}

}  // namespace diagnostics
}  // namespace pvz2native
