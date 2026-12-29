#include <game.h>

#define SIDE 16
static int w, h;

static void init() {
  AM_GPU_CONFIG_T info = {0};
  ioe_read(AM_GPU_CONFIG, &info);
  w = info.width;
  h = info.height;
}

static void draw_tile(int x, int y, int tw, int th, uint32_t color) {
  static uint32_t pixels[SIDE * SIDE];
  if (tw <= 0 || th <= 0) return;
  if (tw > SIDE) tw = SIDE;
  if (th > SIDE) th = SIDE;
  AM_GPU_FBDRAW_T event = {
    .x = x, .y = y, .w = tw, .h = th, .sync = 1,
    .pixels = pixels,
  };
  for (int i = 0; i < tw * th; i++) {
    pixels[i] = color;
  }
  ioe_write(AM_GPU_FBDRAW, &event);
}

void splash() {
  init();
  for (int x = 0; x * SIDE < w; x++) {
    for (int y = 0; y * SIDE < h; y++) {
      if ((x & 1) ^ (y & 1)) {
        int tw = (x * SIDE + SIDE <= w) ? SIDE : (w - x * SIDE);
        int th = (y * SIDE + SIDE <= h) ? SIDE : (h - y * SIDE);
        draw_tile(x * SIDE, y * SIDE, tw, th, 0xffffff); // white
      }
    }
  }
}
