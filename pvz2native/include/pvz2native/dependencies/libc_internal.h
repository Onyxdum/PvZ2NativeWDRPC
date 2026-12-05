#ifndef PVZ2NATIVE_DEPENDENCIES_LIBC_INTERNAL_H
#define PVZ2NATIVE_DEPENDENCIES_LIBC_INTERNAL_H

#include <cstdint>
#include <string>

#include <pvz2native/dependencies/dependency.h>

/* Internal helpers shared across libc_* modules (printf/scanf formatting,
 * __android_log_print, and string/memory comparisons). */

namespace pvz2native {
namespace libc {

/* Source of variadic arguments for printf/scanf shims:
 *  - Direct variadic calls (printf, sprintf): AAPCS layout (r0..r3, then stack).
 *  - va_list calls (vsnprintf, __android_log_vprint): on ARM EABI, va_list is a
 *    pointer to a contiguous argument block in guest memory.
 * Using the wrong mode silently prints garbage, so callers pick explicitly. */
class VaSource {
public:
    /* first_arg is the AAPCS argument index the varargs start at: 1 for
     * printf(fmt, ...), 2 for sprintf(dst, fmt, ...), 3 for snprintf. */
    static VaSource from_registers(GuestCall &c, int first_arg);
    static VaSource from_va_list(GuestCall &c, std::uint32_t va_addr);

    std::uint32_t next_u32();
    std::uint64_t next_u64();  /* 8-byte aligned, per AAPCS */
    double next_double();      /* softfp: raw 64-bit IEEE-754 bits */

private:
    GuestCall *c_ = nullptr;
    bool from_regs_ = false;
    int arg_index_ = 0;        /* register/stack mode */
    std::uint32_t va_addr_ = 0; /* va_list mode */
};

/* Formats a guest printf string using `args`. Each validated conversion
 * specifier is delegated to host snprintf() so width, precision, and flags
 * match native behavior. */
std::string format(GuestCall &c, std::uint32_t fmt_addr, VaSource &args);

/* Parses `input` using a guest scanf format string and writes results through
 * pointers from `args`. Returns the number of converted fields, or -1 (EOF) if
 * input ends before the first conversion. */
int scan(GuestCall &c, const std::string &input, std::uint32_t fmt_addr, VaSource &args);

/* --- lexicographic comparison over guest memory -------------------------- *
 *
 * Shared loops for byte and wide-char comparisons (including strcoll/wcscoll,
 * since C-locale collation is plain byte order). Both read (a, b) from r0/r1
 * and write the result to r0.
 *
 * `limit`: max elements to compare (kUnbounded for unbounded forms).
 * `stop_at_nul`: true for string functions (strcmp/wcscmp), false for memcmp/wmemcmp.
 * `fold_case`: lowercase both sides before comparing (strcasecmp). */
constexpr std::uint32_t kUnbounded = 0xFFFFFFFFu;

void compare_bytes(GuestCall &c, std::uint32_t limit, bool stop_at_nul, bool fold_case);
void compare_wide(GuestCall &c, std::uint32_t limit, bool stop_at_nul);

}  // namespace libc
}  // namespace pvz2native

#endif
