#include <game.h>

#define KEYNAME(key) \
  [AM_KEY_##key] = #key,
static const char *key_names[] = {
  AM_KEYS(KEYNAME)
};

void print_key() {
  AM_INPUT_KEYBRD_T event = { .keycode = AM_KEY_NONE };
  ioe_read(AM_INPUT_KEYBRD, &event);
  if (event.keycode != AM_KEY_NONE && event.keydown) {
    if (event.keycode >= 0 && event.keycode < (int)LENGTH(key_names) && key_names[event.keycode]) {
      puts("Key pressed: ");
      puts(key_names[event.keycode]);
      puts("\n");
    }
  }
}
