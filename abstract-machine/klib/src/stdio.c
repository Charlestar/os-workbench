#include <am.h>
#include <klib-macros.h>
#include <klib.h>
#include <stdarg.h>

#if !defined(__ISA_NATIVE__) || defined(__NATIVE_USE_KLIB__)

typedef struct {
    char *buf;
    size_t cap;
    size_t len;
    bool to_console;
} fmt_sink_t;

static void sink_putc(fmt_sink_t *sink, char ch)
{
    if (sink->to_console) {
        putch(ch);
    } else if (sink->buf != NULL && sink->cap > 0 && sink->len + 1 < sink->cap) {
        sink->buf[sink->len] = ch;
    }
    sink->len++;
}

static void sink_puts(fmt_sink_t *sink, const char *s)
{
    if (s == NULL) s = "(null)";
    while (*s != '\0') {
        sink_putc(sink, *s++);
    }
}

static void format_uint(fmt_sink_t *sink, unsigned long long val, unsigned base,
                        bool uppercase, bool negative, bool prefix_hex,
                        int minwidth, char pad_char)
{
    const char *digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
    char tmp[32];
    int n = 0;

    if (val == 0) {
        tmp[n++] = '0';
    } else {
        while (val != 0) {
            tmp[n++] = digits[val % base];
            val /= base;
        }
    }

    int prefix_len = 0;
    if (negative) {
        prefix_len = 1;
    } else if (prefix_hex) {
        prefix_len = 2;
    }

    int pad = minwidth - (n + prefix_len);
    if (pad_char == ' ') {
        for (int i = 0; i < pad; i++) sink_putc(sink, ' ');
    }
    if (negative) {
        sink_putc(sink, '-');
    } else if (prefix_hex) {
        sink_putc(sink, '0');
        sink_putc(sink, uppercase ? 'X' : 'x');
    }
    if (pad_char == '0') {
        for (int i = 0; i < pad; i++) sink_putc(sink, '0');
    }
    while (n > 0) {
        sink_putc(sink, tmp[--n]);
    }
}

static int vformat(fmt_sink_t *sink, const char *fmt, va_list ap)
{
    while (*fmt != '\0') {
        if (*fmt != '%') {
            sink_putc(sink, *fmt++);
            continue;
        }
        fmt++;

        char pad_char = ' ';
        bool alt_form = false;
        while (*fmt == '0' || *fmt == '#' || *fmt == ' ') {
            if (*fmt == '0') pad_char = '0';
            else if (*fmt == '#') alt_form = true;
            fmt++;
        }

        int minwidth = 0;
        while (*fmt >= '0' && *fmt <= '9') {
            minwidth = minwidth * 10 + (*fmt - '0');
            fmt++;
        }

        int long_cnt = 0;
        bool is_size = false;
        if (*fmt == 'z') {
            is_size = true;
            fmt++;
        } else {
            while (*fmt == 'l') {
                long_cnt++;
                fmt++;
            }
        }

        switch (*fmt) {
        case '%':
            sink_putc(sink, '%');
            break;
        case 'c': {
            char c = (char)va_arg(ap, int);
            sink_putc(sink, c);
            break;
        }
        case 's': {
            const char *s = va_arg(ap, const char *);
            if (s == NULL) s = "(null)";
            int slen = (int)strlen(s);
            for (int i = slen; i < minwidth; i++) sink_putc(sink, ' ');
            sink_puts(sink, s);
            break;
        }
        case 'd':
        case 'i': {
            long long sval;
            if (is_size) sval = (long long)va_arg(ap, ptrdiff_t);
            else if (long_cnt >= 2) sval = va_arg(ap, long long);
            else if (long_cnt == 1) sval = va_arg(ap, long);
            else sval = va_arg(ap, int);

            bool neg = sval < 0;
            unsigned long long uval = neg ? (0ULL - (unsigned long long)sval) : (unsigned long long)sval;
            format_uint(sink, uval, 10, false, neg, false, minwidth, pad_char);
            break;
        }
        case 'u': {
            unsigned long long uval;
            if (is_size) uval = (unsigned long long)va_arg(ap, size_t);
            else if (long_cnt >= 2) uval = va_arg(ap, unsigned long long);
            else if (long_cnt == 1) uval = va_arg(ap, unsigned long);
            else uval = va_arg(ap, unsigned int);

            format_uint(sink, uval, 10, false, false, false, minwidth, pad_char);
            break;
        }
        case 'x':
        case 'X': {
            unsigned long long uval;
            if (is_size) uval = (unsigned long long)va_arg(ap, size_t);
            else if (long_cnt >= 2) uval = va_arg(ap, unsigned long long);
            else if (long_cnt == 1) uval = va_arg(ap, unsigned long);
            else uval = va_arg(ap, unsigned int);

            format_uint(sink, uval, 16, (*fmt == 'X'), false, alt_form && uval != 0, minwidth, pad_char);
            break;
        }
        case 'p': {
            uintptr_t pval = (uintptr_t)va_arg(ap, void *);
            int ptr_width = (int)(sizeof(uintptr_t) * 2) + 2;
            if (minwidth > ptr_width) ptr_width = minwidth;
            format_uint(sink, (unsigned long long)pval, 16, false, false, true, ptr_width, '0');
            break;
        }
        case '\0':
            goto done;
        default:
            sink_putc(sink, '%');
            sink_putc(sink, *fmt);
            break;
        }
        fmt++;
    }

done:
    if (!sink->to_console && sink->buf != NULL && sink->cap > 0) {
        size_t nul_pos = (sink->len < sink->cap) ? sink->len : (sink->cap - 1);
        sink->buf[nul_pos] = '\0';
    }
    return (int)sink->len;
}

int printf(const char *fmt, ...)
{
    va_list arg;
    fmt_sink_t sink = {.buf = NULL, .cap = 0, .len = 0, .to_console = true};
    va_start(arg, fmt);
    int ret = vformat(&sink, fmt, arg);
    va_end(arg);
    return ret;
}

int vsnprintf(char *out, size_t n, const char *fmt, va_list ap)
{
    fmt_sink_t sink = {.buf = out, .cap = n, .len = 0, .to_console = false};
    return vformat(&sink, fmt, ap);
}

int vsprintf(char *out, const char *fmt, va_list ap)
{
    return vsnprintf(out, (size_t)-1, fmt, ap);
}

int sprintf(char *out, const char *fmt, ...)
{
    va_list arg;
    va_start(arg, fmt);
    int ret = vsprintf(out, fmt, arg);
    va_end(arg);
    return ret;
}

int snprintf(char *out, size_t n, const char *fmt, ...)
{
    va_list arg;
    va_start(arg, fmt);
    int ret = vsnprintf(out, n, fmt, arg);
    va_end(arg);
    return ret;
}

#endif
