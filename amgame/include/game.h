#ifndef GAME_H__
#define GAME_H__

#include <am.h>
#include <amdev.h>
#include <klib-macros.h>
#include <klib.h>

typedef struct Ball_ {
    int x, y;
    int r;
} Ball;

void splash();
void print_key();
static inline void puts(const char *s)
{
    for (; *s; s++) putch(*s);
}

#endif
