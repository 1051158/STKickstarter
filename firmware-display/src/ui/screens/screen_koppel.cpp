/*
 * Koppel telefoon (not drawn in Figma; Groep -> "Koppel telefoon", or hold
 * the USER button 3 s). Pairs with the phone app (frontend/,
 * ConnectDeviceScreen), exactly as before:
 *
 *   closed:  "Start koppelen"
 *   open:    "Buddy-0E58", the 6-digit code to type in the app, time left
 *   phone:   "Verbonden" while the app writes group, name, friends, presets
 */
#include <stdio.h>
#include "ui/ui.h"
#include "ui/theme.h"
#include "core/core.h"

static lv_obj_t *left_label;
static int shown_state = -1;   // 0 closed, 1 open, 2 phone connected
static uint32_t shown_secs = UINT32_MAX;

static int state_now() { return !core_setup_open() ? 0 : core_setup_client() ? 2 : 1; }

static void start(lv_event_t *) { core_setup_start(); ui_refresh(); }
static void stop(lv_event_t *) { core_setup_stop(); ui_refresh(); }
static void back(lv_event_t *) { ui_show(Screen::Groep); }

static void set_left() {
  if (!left_label) return;
  const uint32_t s = core_setup_seconds_left();
  if (s == shown_secs) return;
  shown_secs = s;
  char buf[24];
  snprintf(buf, sizeof(buf), "Nog %lu:%02lu open", (unsigned long)(s / 60), (unsigned long)(s % 60));
  lv_label_set_text(left_label, buf);
}

static lv_obj_t *centred(lv_obj_t *c, const char *t, const lv_font_t *f, uint32_t color, int32_t y) {
  lv_obj_t *l = ui_label(c, t, f, lv_color_hex(color));
  lv_obj_set_width(l, 112);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_pos(l, 8, y);
  return l;
}

void screen_koppel(lv_obj_t *c) {
  shown_state = state_now();
  shown_secs = UINT32_MAX;
  left_label = nullptr;
  th_title(c, "Koppel telefoon", 12);

  if (shown_state == 0) {
    centred(c, "Stel je groep, naam en vrienden in met de telefoon-app.", F_SMALL, th::TEXT_DIM, 40);
    th_button(c, 23, 96, 81, "Start koppelen", start, nullptr);
  } else if (shown_state == 1) {
    centred(c, core_ble_name(), F_BODY, 0xffffff, 30);
    centred(c, "Kies dit device in de app en typ:", F_SMALL, th::TEXT_DIM, 46);
    lv_obj_t *box = ui_box(c, 14, 66, 100, 26, th::FIELD, 13, th::FIELD_EDGE, true);
    char code[8];
    snprintf(code, sizeof(code), "%03lu %03lu", (unsigned long)(core_setup_code() / 1000),
             (unsigned long)(core_setup_code() % 1000));
    lv_obj_center(ui_label(box, code, F_BIG));
    left_label = centred(c, "", F_SMALL, th::TEXT_DIM, 97);
    set_left();
    th_button(c, 23, 115, 81, "Annuleer", stop, nullptr);
  } else {
    lv_obj_t *ok = ui_box(c, 49, 32, 30, 30, th::BUTTON, LV_RADIUS_CIRCLE, th::BUTTON_EDGE, true);
    lv_obj_center(ui_label(ok, LV_SYMBOL_OK, F_BODY));
    centred(c, "Verbonden", F_BODY, 0xffffff, 70);
    centred(c, "Rond af in de app", F_SMALL, th::TEXT_DIM, 86);
    th_button(c, 23, 115, 81, "Verbreek", stop, nullptr);
  }
  th_field(c, 23, 134, 81, LV_SYMBOL_LEFT " Terug", "", back, nullptr);
}

bool screen_koppel_update() {
  if (state_now() != shown_state) return true;
  set_left();
  return false;
}
