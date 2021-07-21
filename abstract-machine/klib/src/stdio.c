#include <am.h>
#include <klib-macros.h>
#include <klib.h>
#include <stdarg.h>

#if !defined(__ISA_NATIVE__) || defined(__NATIVE_USE_KLIB__)

void addout(char *out, int *cnum, char *s)
{
    while (*s != '\0') out[(*cnum)++] = *s++;
}

// 符号需要在外面进行处理，这里只传递进绝对值
char *num2str(int val, int base, char *out, int *cnum, int minwidth, int addition)
{
    char buf[32];
    int i = 0;
    while (val != 0) {
        int temp = val % base;
        if (temp > 9)
            buf[++i] = 'a' + temp % 10;
        else
            buf[++i] = '0' + temp;
        val /= base;
    }
    if (i == 0) buf[++i] = '0';
    for (int j = i; j < minwidth; j++) {
        if (addition == 0)
            out[(*cnum)++] = ' ';
        else if (addition == 1)
            out[(*cnum)++] = '0';
        else
            assert(0);
    }
    while (i > 0) out[(*cnum)++] = buf[i--];
    return out;
}

int printf(const char *fmt, ...)
{
    va_list arg;
    static char buf[32];  // may be overflow
    va_start(arg, fmt);

    int cnum = vsprintf(buf, fmt, arg);
    for (int i = 0; buf[i] != '\0'; i++) putch(buf[i]);

    va_end(arg);
    return cnum;
}

int vsprintf(char *out, const char *fmt, va_list ap)
{
    int val, cnum = 0;
    unsigned uval;
    char *s = NULL, c;
    void *p = NULL;

    int more = 0;  // 为0表示这不是标准格式控制，否则要进行识别
    int minwidth = 0;
    int addition = 0, prefix = 0;  // some flags
    enum { SPACE = 0, ZERO };      // 默认添加空格

    while (*fmt != '\0') {
        if (more == 0) {
            if (*fmt != '%')
                out[cnum++] = *fmt;
            else
                more = 1;
        } else {
            switch (*fmt) {
            case ' ':
                addition = SPACE;
                break;
            case '0':
                if (addition == 1)
                    minwidth *= 10;
                else
                    addition = ZERO;
                break;
            case '#':
                prefix = 1;
                break;
            // change the more to 0
            case '%':
                out[cnum++] = '%';
                more = 0;
                break;
            // type
            case 'c':
                c = va_arg(ap, int);
                out[cnum++] = c;
                more = 0;
                break;
            case 's':
                s = va_arg(ap, char *);
                addout(out, &cnum, s);
                more = 0;
                break;
            case 'd':
                val = va_arg(ap, int);
                num2str(val, 10, out, &cnum, minwidth, addition);
                minwidth = addition = more = 0;
                break;
            case 'x':
                val = va_arg(ap, int);
                if (prefix == 1) addout(out, &cnum, "0x");
                num2str(val, 16, out, &cnum, minwidth, addition);
                prefix = 0;
                minwidth = addition = more = 0;
                break;
            case 'p':
                p = va_arg(ap, void *);
                addout(out, &cnum, "0x");
                val = (intptr_t)p;
                num2str(val, 16, out, &cnum, 8, ZERO);
                prefix = 0;
                minwidth = addition = more = 0;
                break;
            case 'u':
                uval = va_arg(ap, unsigned);
                num2str(uval, 10, out, &cnum, minwidth, addition);
                minwidth = addition = more = 0;
                break;
            default:
                if (*fmt >= '1' && *fmt <= '9') {
                    minwidth = minwidth * 10 + *fmt - '0';
                    break;
                }
                // still something left, cause mario will not run if assert here
            }
        }
        fmt++;
    }
    out[cnum] = '\0';
    va_end(ap);
    return cnum;
}

int sprintf(char *out, const char *fmt, ...)
{
    va_list arg;
    va_start(arg, fmt);
    int cnum = vsprintf(out, fmt, arg);
    va_end(arg);
    return cnum;
}

int snprintf(char *out, size_t n, const char *fmt, ...)
{
    va_list arg;
    va_start(arg, fmt);
    int cnum = vsnprintf(out, n, fmt, arg);
    va_end(arg);
    return cnum;
}

int vsnprintf(char *out, size_t n, const char *fmt, va_list ap)
{
    int cnum = vsprintf(out, fmt, ap);
    if (cnum > n - 1) {
        cnum = n - 1;
        out[cnum] = '\0';
    }
    return cnum;
}

#endif
