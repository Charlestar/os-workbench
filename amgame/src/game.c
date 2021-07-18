#include <game.h>

#define DEBUG 0

enum { DRAW_BALL = 0, DRAW_LINE };

int FPS = 25;
Ball ball;
int v_x = 0, v_y = 0;
int width, height;
int mode = 0;

// Operating system is a C program!

void game_init()
{
    width = io_read(AM_GPU_CONFIG).width;
    height = io_read(AM_GPU_CONFIG).height;
    ball.x = width / 2;
    ball.y = height / 2;
    ball.r = 10;
}

void kbd_event(int key)
{
    if (AM_KEY_LEFT == key || AM_KEY_HOME == key) {
        if (v_x >= -10) v_x -= 1;
    } else if (AM_KEY_RIGHT == key || AM_KEY_END == key) {
        if (v_x <= 10) v_x += 1;
    } else if (AM_KEY_UP == key || AM_KEY_INSERT == key) {
        if (v_y >= -10) v_y -= 1;
    } else if (AM_KEY_DOWN == key || AM_KEY_DELETE == key) {
        if (v_y <= 10) v_y += 1;
    } else if (AM_KEY_C == key) {
        mode = (mode + 1) % 2;
    }
}

void game_progress()
{
    ball.x += v_x;
    ball.y += v_y;
    if (ball.x + ball.r > width) {
        ball.x = width - ball.r;
        v_x = -v_x;
    }
    if (ball.x < 0) {
        ball.x = ball.r;
        v_x = -v_x;
    }
    if (ball.y + ball.r > height) {
        ball.y = height - ball.r;
        v_y = -v_y;
    }
    if (ball.y < 0) {
        ball.y = ball.r;
        v_y = -v_y;
    }
}

void screen_update()
{
    if (mode == DRAW_LINE) {
        uint32_t pixels[ball.r * ball.r];  // WARNING: large stack-allocated memory
        AM_GPU_FBDRAW_T event = {
            .x = ball.x,
            .y = ball.y,
            .w = ball.r,
            .h = ball.r,
            .sync = 1,
            .pixels = pixels,
        };
        for (int i = 0; i < ball.r * ball.r; i++) {
            pixels[i] = 0xff0000;
        }
        ioe_write(AM_GPU_FBDRAW, &event);
    } else {
        for (int i = 0; i < height; i++) {
            uint32_t pixels[width];
            AM_GPU_FBDRAW_T event = {
                .x = 0,
                .y = i,
                .w = width,
                .h = 1,
                .sync = 1,
                .pixels = pixels,
            };
            for (int j = 0; j < width; j++) {
                if (i > ball.y && i < ball.y + ball.r && j > ball.x && j < ball.x + ball.r) {
                    pixels[j] = 0xff0000;
                } else {
                    pixels[j] = 0x0;
                }
            }
            ioe_write(AM_GPU_FBDRAW, &event);
        }
    }
}

int main(const char *args)
{
    ioe_init();
    if (DEBUG) puts("ioe init ready!\n");
    game_init();
    if (DEBUG) puts("game init ready!\n");
    screen_update();
    if (DEBUG) puts("screen update ready!\n");

    int current = 0, rendered = 0;
    while (1) {
        int frames = io_read(AM_TIMER_UPTIME).us / (1000000 / FPS);
        for (; current < frames; current++) {  // 等待一帧的到来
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
        };

        if (current > rendered) {
            screen_update();
            if (DEBUG) puts("screen update success\n");
            rendered = current;
        }
    }
    return 0;
    // ioe_init();

    // puts("mainargs = \"");
    // puts(args);  // make run mainargs=xxx
    // puts("\"\n");

    // splash();

    // puts("Press any key to see its key code...\n");
    // while (1) {
    //     print_key();
    // }
    // return 0;
}
