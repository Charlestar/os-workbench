#include <klib-macros.h>
#include <klib.h>
#include <stdint.h>

#if !defined(__ISA_NATIVE__) || defined(__NATIVE_USE_KLIB__)

size_t strlen(const char *s)
{
    if (s == NULL) {
        return -1;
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
    while (*s1 == *s2) {
        if (*s1 == '\0') return 0;
        s1++;
        s2++;
    }
    if (*s1 > *s2)
        return 1;
    else
        return -1;
}

int strncmp(const char *s1, const char *s2, size_t n)
{
    size_t i;
    for (i = 0; i < n && s1[i] == s2[i]; i++) {
        if (s1[i] == '\0') return 0;
    }
    if (s1[i] > s2[i])
        return 1;
    else
        return -1;
}

void *memset(void *s, int c, size_t n)
{
    char *_s = (char *)s;
    // ! 存在强制类型转换
    for (; n > 0; n--) *_s++ = c;
    return s;
}

void *memmove(void *dst, const void *src, size_t n)
{
    char *c_dst = (char *)dst;
    char *c_src = (char *)src;

    size_t i;
    if ((c_dst <= c_src) || (c_dst >= c_src + n))
        for (i = 0; i < n; i++) c_dst[i] = c_src[i];
    else
        for (i = n - 1; i >= 0; i--) c_dst[i] = c_src[i];
    return dst;
}

void *memcpy(void *out, const void *in, size_t n)
{
    char *c_out = (char *)out;
    char *c_in = (char *)in;
    size_t i;
    for (i = 0; i < n; i++) c_out[i] = c_in[i];
    return out;
}

int memcmp(const void *s1, const void *s2, size_t n)
{
    char *c_s1 = (char *)s1;
    char *c_s2 = (char *)s2;
    size_t i;
    for (i = 0; i < n && c_s1[i] == c_s2[i]; i++) {
        if (c_s1[i] == '\0') return 0;
    }
    if (c_s1[i] > c_s2[i])
        return 1;
    else
        return -1;
}

#endif
