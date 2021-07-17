#include <game.h>

#define DEBUG 1

int FPS = 25;
Ball ball;
int v_x = 0, v_y = 0;
int width, height;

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
    if (AM_KEY_LEFT == key) {
        if (v_x >= -10) v_x -= 1;
    } else if (AM_KEY_RIGHT == key) {
        if (v_x <= 10) v_x += 1;
    } else if (AM_KEY_UP == key) {
        if (v_y >= -10) v_y -= 1;
    } else if (AM_KEY_DOWN == key) {
        if (v_y <= 10) v_y += 1;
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
    int w = 2 * v_x;
    int h = 2 * v_y;
    int x, y;
    if (ball.x - v_x < 0) {
        x = 0;
    } else if (ball.x + v_x > width) {
        x = width - 2 * v_x;
    } else {
        x = ball.x - v_x;
    }
    if (ball.y - v_y < 0) {
        y = 0;
    } else if (ball.y + v_y > height) {
        y = height - 2 * v_y;
    } else {
        y = ball.y - v_y;
    }
    uint32_t pixels[w * h];
    AM_GPU_FBDRAW_T event = {
        .x = x,
        .y = y,
        .w = w,
        .h = h,
        .sync = 1,
        .pixels = pixels,
    };
    for (int i = 0; i < w * h; i++) {
        int ix = i % w + x;
        int iy = i / width + y;
        if (ix > ball.x && ix < ball.x + ball.r && iy > ball.y && iy < ball.y + ball.r) {
            pixels[i] = 0xff0000;
        } else {
            pixels[i] = 0x0;
        }
    }
    ioe_write(AM_GPU_FBDRAW, &event);

    // uint32_t pixels[width * height];  // WARNING: large stack-allocated memory
    // AM_GPU_FBDRAW_T event = {
    //     .x = 0,
    //     .y = 0,
    //     .w = width,
    //     .h = height,
    //     .sync = 1,
    //     .pixels = pixels,
    // };
    // for (int i = 0; i < width * height; i++) {
    //     int x = i % width;
    //     int y = i / width;

    //     if (x > ball.x && x < ball.x + ball.r && y > ball.y && y < ball.y + ball.r) {
    //         pixels[i] = 0xff0000;
    //     } else {
    //         pixels[i] = 0x0;
    //     }
    // }
    // ioe_write(AM_GPU_FBDRAW, &event);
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
            game_progress();
        }

        while (1) {
            AM_INPUT_KEYBRD_T ev = io_read(AM_INPUT_KEYBRD);
            if (ev.keycode == AM_KEY_NONE) break;
            if (ev.keydown && ev.keycode == AM_KEY_ESCAPE) halt(0);
            if (ev.keydown) {
                kbd_event(ev.keycode);
            }
        };

        if (current > rendered) {
            screen_update();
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
