/*
 * Kleur (Figma "Recthoekig scherm" 137:436)
 *
 *   "Kies een kleur", the colour wheel (110 px at 8/18), "Bevestig".
 * Tap or drag on the wheel: the colour is read from the wheel's own pixels,
 * so you get exactly the colour under your finger.
 */
#include "ui/ui.h"
#include "ui/theme.h"
#include "app/settings.h"

extern "C" {
LV_IMAGE_DECLARE(ui_hue);   // tools/gen_assets.py, 110 x 110 RGB565A8
}

#define WHEEL_X 8
#define WHEEL_Y 18
#define WHEEL_D 110

static uint32_t pend = 0;
static bool have_pend = false;
static lv_obj_t *marker;

static bool wheel_color(int x, int y, uint32_t *out) {
  if (x < 0 || y < 0 || x >= WHEEL_D || y >= WHEEL_D) return false;
  const uint8_t *d = ui_hue.data;
  const int i = y * WHEEL_D + x;
  if (d[WHEEL_D * WHEEL_D * 2 + i] < 128) return false;   // outside the circle
  const uint16_t v = d[2 * i] | (d[2 * i + 1] << 8);
  const uint32_t r = ((v >> 11) & 0x1f) * 255 / 31, g = ((v >> 5) & 0x3f) * 255 / 63, b = (v & 0x1f) * 255 / 31;
  *out = (r << 16) | (g << 8) | b;
  return true;
}

static void place_marker(int x, int y) {
  lv_obj_set_pos(marker, WHEEL_X + x - 4, WHEEL_Y + y - 4);
  lv_obj_set_style_bg_color(marker, lv_color_hex(pend), 0);
  lv_obj_remove_flag(marker, LV_OBJ_FLAG_HIDDEN);
}

static void wheel_touch(lv_event_t *) {
  lv_indev_t *indev = lv_indev_active();
  if (!indev) return;
  lv_point_t p;
  lv_indev_get_point(indev, &p);
  uint32_t c;
  if (wheel_color(p.x - WHEEL_X, p.y - WHEEL_Y, &c)) {
    pend = c;
    have_pend = true;
    place_marker(p.x - WHEEL_X, p.y - WHEEL_Y);
  }
}

static void confirm(lv_event_t *) {
  if (have_pend) {
    userColor = pend;
    settings_save();
  }
  have_pend = false;
  ui_show(Screen::Naam);
}

void screen_kleur(lv_obj_t *c) {
  th_title(c, "Kies een kleur", 8);

  lv_obj_t *wheel = lv_image_create(c);
  lv_image_set_src(wheel, &ui_hue);
  lv_obj_set_pos(wheel, WHEEL_X, WHEEL_Y);
  lv_obj_add_flag(wheel, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(wheel, wheel_touch, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(wheel, wheel_touch, LV_EVENT_PRESSING, nullptr);

  marker = ui_box(c, 0, 0, 9, 9, userColor, LV_RADIUS_CIRCLE, 0xffffff, true);
  lv_obj_set_style_border_width(marker, 2, 0);
  lv_obj_add_flag(marker, LV_OBJ_FLAG_HIDDEN);

  th_button(c, 23, 131, 81, "Bevestig", confirm, nullptr);   // "Rectangle 2"
}
