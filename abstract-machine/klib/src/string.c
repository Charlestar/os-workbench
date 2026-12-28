#include <klib-macros.h>
#include <klib.h>
#include <stdint.h>

#if !defined(__ISA_NATIVE__) || defined(__NATIVE_USE_KLIB__)

size_t strlen(const char *s)
{
    if (s == NULL) {
        return 0;
    }
    size_t num = 0;
    while (s[num] != '\0') {
        num++;
    }
    return num;
}

char *strcpy(char *dst, const char *src)
{
    size_t i;
    for (i = 0; src[i] != '\0'; i++) dst[i] = src[i];
    dst[i] = '\0';
    return dst;
}

char *strncpy(char *dst, const char *src, size_t n)
{
    size_t i;
    for (i = 0; i < n && src[i] != '\0'; i++) dst[i] = src[i];
    for (; i < n; i++) dst[i] = '\0';
    return dst;
}

char *strcat(char *dst, const char *src)
{
    if (dst == NULL) return NULL;
    if (src == NULL) return dst;
    size_t dst_len = strlen(dst);
    size_t i;

    for (i = 0; src[i] != '\0'; i++) dst[dst_len + i] = src[i];
    dst[dst_len + i] = '\0';
    return dst;
}

int strcmp(const char *s1, const char *s2)
{
    const unsigned char *p1 = (const unsigned char *)s1;
    const unsigned char *p2 = (const unsigned char *)s2;
    while (*p1 == *p2) {
        if (*p1 == '\0') return 0;
        p1++;
        p2++;
    }
    return (*p1 > *p2) ? 1 : -1;
}

int strncmp(const char *s1, const char *s2, size_t n)
{
    const unsigned char *p1 = (const unsigned char *)s1;
    const unsigned char *p2 = (const unsigned char *)s2;
    for (size_t i = 0; i < n; i++) {
        if (p1[i] != p2[i]) {
            return (p1[i] > p2[i]) ? 1 : -1;
        }
        if (p1[i] == '\0') return 0;
    }
    return 0;
}

void *memset(void *s, int c, size_t n)
{
    unsigned char *_s = (unsigned char *)s;
    for (size_t i = 0; i < n; i++) _s[i] = (unsigned char)c;
    return s;
}

void *memmove(void *dst, const void *src, size_t n)
{
    unsigned char *c_dst = (unsigned char *)dst;
    const unsigned char *c_src = (const unsigned char *)src;

    if (c_dst == c_src || n == 0) return dst;
    if (c_dst < c_src || c_dst >= c_src + n) {
        for (size_t i = 0; i < n; i++) c_dst[i] = c_src[i];
    } else {
        for (size_t i = n; i > 0; i--) c_dst[i - 1] = c_src[i - 1];
    }
    return dst;
}

void *memcpy(void *out, const void *in, size_t n)
{
    unsigned char *c_out = (unsigned char *)out;
    const unsigned char *c_in = (const unsigned char *)in;
    for (size_t i = 0; i < n; i++) c_out[i] = c_in[i];
    return out;
}

int memcmp(const void *s1, const void *s2, size_t n)
{
    const unsigned char *c_s1 = (const unsigned char *)s1;
    const unsigned char *c_s2 = (const unsigned char *)s2;
    for (size_t i = 0; i < n; i++) {
        if (c_s1[i] != c_s2[i]) {
            return (c_s1[i] > c_s2[i]) ? 1 : -1;
        }
    }
    return 0;
}

#endif
