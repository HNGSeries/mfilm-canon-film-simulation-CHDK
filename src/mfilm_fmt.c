#include "mfilm_fmt.h"

typedef struct {
    char *dst;
    size_t cap;
    size_t len;
} out_t;

static void put_ch(out_t *o, char c) {
    if (o->cap > 0 && o->len + 1 < o->cap) o->dst[o->len] = c;
    o->len++;
}

static void put_field(out_t *o, const char *s, int n, int width, int left, char pad) {
    int fill = (width > n) ? width - n : 0;
    if (!left)
        for (int i = 0; i < fill; ++i) put_ch(o, pad);
    for (int i = 0; i < n; ++i) put_ch(o, s[i]);
    if (left)
        for (int i = 0; i < fill; ++i) put_ch(o, ' ');
}

/* sign: '-', '+' or 0 */
static void put_num(out_t *o, unsigned v, char sign, unsigned base, int width, int left, int zero) {
    char tmp[12];
    int n = 0;
    do {
        unsigned d = v % base;
        tmp[n++] = (char)(d < 10u ? '0' + d : 'a' + (d - 10u));
        v /= base;
    } while (v);
    char buf[13];
    int k = 0;
    if (sign) buf[k++] = sign;
    if (sign && zero && !left) {
        /* "-007": the sign comes before the zero padding */
        put_ch(o, sign);
        k = 0;
        width = width > 0 ? width - 1 : 0;
    }
    while (n > 0) buf[k++] = tmp[--n];
    put_field(o, buf, k, width, left, (zero && !left) ? '0' : ' ');
}

int mf_vsnprintf(char *dst, size_t cap, const char *fmt, va_list ap) {
    out_t o = { dst, cap, 0 };
    for (const char *p = fmt; p && *p; ++p) {
        if (*p != '%') {
            put_ch(&o, *p);
            continue;
        }
        ++p;
        int left = 0, zero = 0, plus = 0, width = 0, prec = -1;
        for (;; ++p) {
            if (*p == '-') left = 1;
            else if (*p == '0') zero = 1;
            else if (*p == '+') plus = 1;
            else break;
        }
        if (*p == '*') {
            width = va_arg(ap, int);
            if (width < 0) {
                left = 1;
                width = -width;
            }
            ++p;
        }
        while (*p >= '0' && *p <= '9') width = width * 10 + (*p++ - '0');
        if (*p == '.') {
            ++p;
            prec = 0;
            if (*p == '*') {
                prec = va_arg(ap, int);
                ++p;
            }
            while (*p >= '0' && *p <= '9') prec = prec * 10 + (*p++ - '0');
        }
        while (*p == 'l') ++p;
        switch (*p) {
            case 'd': {
                int v = va_arg(ap, int);
                unsigned mag = (v < 0) ? 0u - (unsigned)v : (unsigned)v;
                put_num(&o, mag, v < 0 ? '-' : plus ? '+' : 0, 10u, width, left, zero);
                break;
            }
            case 'u':
                put_num(&o, va_arg(ap, unsigned), 0, 10u, width, left, zero);
                break;
            case 'x':
                put_num(&o, va_arg(ap, unsigned), 0, 16u, width, left, zero);
                break;
            case 'c': {
                char c = (char)va_arg(ap, int);
                put_field(&o, &c, 1, width, left, ' ');
                break;
            }
            case 's': {
                const char *s = va_arg(ap, const char *);
                if (!s) s = "";
                int n = 0;
                while ((prec < 0 || n < prec) && s[n]) ++n;
                put_field(&o, s, n, width, left, ' ');
                break;
            }
            case '%':
                put_ch(&o, '%');
                break;
            case '\0':
                --p; /* lone '%' at the end: stop */
                break;
            default:
                put_ch(&o, '%');
                put_ch(&o, *p);
                break;
        }
    }
    if (cap > 0) dst[(o.len < cap) ? o.len : cap - 1] = '\0';
    return (int)o.len;
}

int mf_snprintf(char *dst, size_t cap, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = mf_vsnprintf(dst, cap, fmt, ap);
    va_end(ap);
    return n;
}
