/* What the film OS wants of a C library that neither the camera's firmware nor CHDK has. The rest of
 * string.h is Canon's (platform/generic/wrappers.c), the float functions are newlib's libm. */

#include "stdlib.h"
#include "string.h"

#include "mfilm_config.h"

/* libm says "out of range" here; nobody asks */
int *__errno(void) {
    static int e;
    return &e;
}

/* libgcc's 64-bit division has tables for unwinding the stack, which nothing here does */
void __aeabi_unwind_cpp_pr0(void) {}
void __aeabi_unwind_cpp_pr1(void) {}
void __aeabi_unwind_cpp_pr2(void) {}

void *memmove(void *dst, const void *src, size_t n) {
    unsigned char *d = dst;
    const unsigned char *s = src;
    if (d == s || !n) return dst;
    if (d + n <= s || s + n <= d) return memcpy(dst, src, (long)n);
    if (d < s) while (n--) *d++ = *s++;
    else while (n--) d[n] = s[n];
    return dst;
}

#undef atoi
int atoi(const char *s) { return (int)strtol(s, NULL, 10); }
