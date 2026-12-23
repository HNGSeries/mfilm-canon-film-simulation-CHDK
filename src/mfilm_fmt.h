#ifndef MFILM_FMT_H
#define MFILM_FMT_H

#include "mfilm_config.h"

#include <stdarg.h>

/* Small bounded formatter used on PC and camera alike (CHDK exports sprintf to modules, but
 * not snprintf or vsnprintf). Supports %d %u %x %s %c %% with the '-', '0' and '+' flags, a width, and
 * a precision for %s; both can be '*'. An 'l' length is accepted and ignored (int and long are both
 * 32-bit on ARM).
 * Always NUL-terminates when cap > 0. Returns the full length that the output needs, like
 * snprintf, so (ret >= cap) means it was truncated. */
int mf_snprintf(char *dst, size_t cap, const char *fmt, ...);
int mf_vsnprintf(char *dst, size_t cap, const char *fmt, va_list ap);

#endif /* MFILM_FMT_H */
