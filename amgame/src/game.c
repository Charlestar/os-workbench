#include <game.h>

#define DEBUG 0
#define MAX_LINE_PIXELS 1024
#define BALL_RADIUS 10

enum { DRAW_BALL = 0, DRAW_LINE };

static int FPS = 25;
static Ball ball;
static int v_x = 0, v_y = 0;
static int width = 0, height = 0;
static int mode = DRAW_BALL;
static uint32_t line_pixels[MAX_LINE_PIXELS];
static uint32_t ball_pixels[BALL_RADIUS * BALL_RADIUS];

// Operating system is a C program!

void game_init(void)
{
    AM_GPU_CONFIG_T cfg = io_read(AM_GPU_CONFIG);
    width = cfg.width;
    height = cfg.height;
    ball.r = BALL_RADIUS;
    if (width > 0 && ball.r > width) ball.r = width;
    if (height > 0 && ball.r > height) ball.r = height;
    ball.x = (width - ball.r) / 2;
    ball.y = (height - ball.r) / 2;
    if (ball.x < 0) ball.x = 0;
    if (ball.y < 0) ball.y = 0;
}

void kbd_event(int key)
{
    if (AM_KEY_LEFT == key || AM_KEY_HOME == key) {
        if (v_x > -10) v_x -= 1;
    } else if (AM_KEY_RIGHT == key || AM_KEY_END == key) {
        if (v_x < 10) v_x += 1;
    } else if (AM_KEY_UP == key || AM_KEY_INSERT == key) {
        if (v_y > -10) v_y -= 1;
    } else if (AM_KEY_DOWN == key || AM_KEY_DELETE == key) {
        if (v_y < 10) v_y += 1;
    } else if (AM_KEY_C == key) {
        mode = (mode + 1) % 2;
    }
}

void game_progress(void)
{
    ball.x += v_x;
    ball.y += v_y;
    if (ball.x + ball.r > width) {
        ball.x = width - ball.r;
        v_x = -v_x;
    }
    if (ball.x < 0) {
        ball.x = 0;
        v_x = -v_x;
    }
    if (ball.y + ball.r > height) {
        ball.y = height - ball.r;
        v_y = -v_y;
    }
    if (ball.y < 0) {
        ball.y = 0;
        v_y = -v_y;
    }
}

void screen_update(void)
{
    if (width <= 0 || height <= 0 || ball.r <= 0) return;

    if (mode == DRAW_LINE) {
        int draw_w = ball.r;
        int draw_h = ball.r;
        if (ball.x + draw_w > width) draw_w = width - ball.x;
        if (ball.y + draw_h > height) draw_h = height - ball.y;
        if (draw_w <= 0 || draw_h <= 0) return;

        for (int i = 0; i < draw_w * draw_h; i++) {
            ball_pixels[i] = 0xff0000;
        }
        AM_GPU_FBDRAW_T event = {
            .x = ball.x,
            .y = ball.y,
            .w = draw_w,
            .h = draw_h,
            .sync = 1,
            .pixels = ball_pixels,
        };
        ioe_write(AM_GPU_FBDRAW, &event);
    } else {
        for (int i = 0; i < height; i++) {
            for (int x0 = 0; x0 < width; x0 += MAX_LINE_PIXELS) {
                int chunk = width - x0;
                if (chunk > MAX_LINE_PIXELS) chunk = MAX_LINE_PIXELS;
                for (int j = 0; j < chunk; j++) {
                    int px = x0 + j;
                    if (i >= ball.y && i < ball.y + ball.r && px >= ball.x && px < ball.x + ball.r) {
                        line_pixels[j] = 0xff0000;
                    } else {
                        line_pixels[j] = 0x0;
                    }
                }
                AM_GPU_FBDRAW_T event = {
                    .x = x0,
                    .y = i,
                    .w = chunk,
                    .h = 1,
                    .sync = (i == height - 1 && x0 + chunk >= width) ? 1 : 0,
                    .pixels = line_pixels,
                };
                ioe_write(AM_GPU_FBDRAW, &event);
            }
        }
    }
}

int main(const char *args)
{
    (void)args;
    ioe_init();
    if (DEBUG) puts("ioe init ready!\n");
    game_init();
    if (DEBUG) puts("game init ready!\n");
    screen_update();
    if (DEBUG) puts("screen update ready!\n");

    uint64_t current = 0, rendered = 0;
    uint64_t frame_us = 1000000ULL / (uint64_t)FPS;
    while (1) {
        uint64_t frames = io_read(AM_TIMER_UPTIME).us / frame_us;
        for (; current < frames; current++) {
            if (DEBUG) {
                puts("deal game progress\n");
                printf("ball x: %d, ball y: %d\n", ball.x, ball.y);
                printf("vx: %d, vy: %d\n", v_x, v_y);
            }
            game_progress();
        }

        while (1) {
            AM_INPUT_KEYBRD_T ev = io_read(AM_INPUT_KEYBRD);
            if (ev.keycode == AM_KEY_NONE) break;
            if (ev.keydown && ev.keycode == AM_KEY_ESCAPE) halt(0);
            if (ev.keydown) {
                kbd_event(ev.keycode);
                if (DEBUG) printf("deal kbd_event success: %d\n", ev.keycode);
            }
        }

        if (current > rendered) {
            screen_update();
            if (DEBUG) puts("screen update success\n");
            rendered = current;
        }
    }
    return 0;
}
