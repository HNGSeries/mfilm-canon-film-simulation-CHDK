#ifndef MFILM_FMT_H
#define MFILM_FMT_H

#include "mfilm_config.h"

/* Small bounded formatter used on PC and camera alike (CHDK exports sprintf to modules, but
 * not snprintf or vsnprintf). Supports %d %u %x %s %c %% with the '-' and '0' flags and a
 * decimal width; an 'l' length is accepted and ignored (int and long are both 32-bit on ARM).
 * Always NUL-terminates when cap > 0. Returns the full length that the output needs, like
 * snprintf, so (ret >= cap) means it was truncated. */
int mf_snprintf(char *dst, size_t cap, const char *fmt, ...);

#endif /* MFILM_FMT_H */
