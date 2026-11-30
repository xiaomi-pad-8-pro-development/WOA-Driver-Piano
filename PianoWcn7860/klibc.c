#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

size_t strlen(const char *s) {
    size_t n = 0;
    while (s && s[n]) ++n;
    return n;
}

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    while (n && *a && *a == *b) { ++a; ++b; --n; }
    return n ? (unsigned char)*a - (unsigned char)*b : 0;
}

char *strchr(const char *s, int c) {
    while (*s) {
        if (*s == (char)c) return (char *)s;
        ++s;
    }
    return c == 0 ? (char *)s : (char *)0;
}

char *strncpy(char *dst, const char *src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; ++i) dst[i] = src[i];
    for (; i < n; ++i) dst[i] = '\0';
    return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d < s) {
        for (size_t i = 0; i < n; ++i) d[i] = s[i];
    } else if (d > s) {
        for (size_t i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
    return dst;
}

unsigned long strtoul(const char *nptr, char **endptr, int base) {
    const char *s = nptr;
    while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') ++s;
    int neg = 0;
    if (*s == '-') { neg = 1; ++s; }
    else if (*s == '+') { ++s; }
    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16; s += 2;
    } else if (base == 0 && s[0] == '0') {
        base = 8; ++s;
    } else if (base == 0) {
        base = 10;
    }
    unsigned long acc = 0;
    while (*s) {
        int d = -1;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
        if (d < 0 || d >= base) break;
        acc = acc * (unsigned long)base + (unsigned long)d;
        ++s;
    }
    if (endptr) *endptr = (char *)s;
    return neg ? (unsigned long)(-(long)acc) : acc;
}

int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap) {
    size_t pos = 0;
    for (; *fmt; ++fmt) {
        if (*fmt != '%') {
            if (pos + 1 < size) buf[pos] = *fmt;
            ++pos;
            continue;
        }
        ++fmt;
        int zpad = 0, width = 0, prec = -1, lng = 0;
        while (*fmt == '-' || *fmt == '+' || *fmt == ' ' || *fmt == '#' || *fmt == '0') {
            if (*fmt == '0') zpad = 1;
            ++fmt;
        }
        if (*fmt == '*') {
            width = va_arg(ap, int);
            if (width < 0) width = -width;
            ++fmt;
        } else {
            while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); ++fmt; }
        }
        if (*fmt == '.') {
            ++fmt;
            if (*fmt == '*') {
                prec = va_arg(ap, int);
                ++fmt;
            } else {
                prec = 0;
                while (*fmt >= '0' && *fmt <= '9') { prec = prec * 10 + (*fmt - '0'); ++fmt; }
            }
        }
        while (*fmt == 'l' || *fmt == 'z' || *fmt == 'h') {
            if (*fmt == 'l') ++lng;
            else if (*fmt == 'z') lng = 2;
            ++fmt;
        }
        char spec = *fmt;
        if (!spec) break;
        if (spec == '%') {
            if (pos + 1 < size) buf[pos] = '%';
            ++pos;
        } else if (spec == 'c') {
            char c = (char)va_arg(ap, int);
            if (pos + 1 < size) buf[pos] = c;
            ++pos;
        } else if (spec == 's') {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            int n = 0;
            while (*s && (prec < 0 || n < prec)) {
                if (pos + 1 < size) buf[pos] = *s;
                ++pos; ++s; ++n;
            }
        } else if (spec == 'd' || spec == 'i' || spec == 'u' || spec == 'x' || spec == 'X' || spec == 'p') {
            uint64_t val = 0;
            int neg = 0, base = 10;
            if (spec == 'p') {
                val = (uintptr_t)va_arg(ap, void *);
                base = 16;
            } else if (spec == 'd' || spec == 'i') {
                int64_t sv = (lng >= 2) ? va_arg(ap, int64_t) : (lng == 1) ? (int64_t)va_arg(ap, long) : (int64_t)va_arg(ap, int);
                if (sv < 0) { neg = 1; val = (uint64_t)(-sv); }
                else val = (uint64_t)sv;
            } else {
                val = (lng >= 2) ? va_arg(ap, uint64_t) : (lng == 1) ? (uint64_t)va_arg(ap, unsigned long) : (uint64_t)va_arg(ap, unsigned int);
                if (spec == 'x' || spec == 'X') base = 16;
            }
            char tmp[24];
            int n = 0;
            const char *digits = (spec == 'X') ? "0123456789ABCDEF" : "0123456789abcdef";
            do { tmp[n++] = digits[val % (uint64_t)base]; val /= (uint64_t)base; } while (val && n < 24);
            int pad = width - n - neg;
            while (pad-- > 0) {
                char pc = zpad ? '0' : ' ';
                if (pos + 1 < size) buf[pos] = pc;
                ++pos;
            }
            if (neg) {
                if (pos + 1 < size) buf[pos] = '-';
                ++pos;
            }
            while (n > 0) {
                char ch = tmp[--n];
                if (pos + 1 < size) buf[pos] = ch;
                ++pos;
            }
        }
    }
    if (size > 0) buf[pos < size ? pos : size - 1] = '\0';
    return (int)pos;
}

int snprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return r;
}
