/*
 * Groep (not drawn in Figma; tap "Groep" on Contacten). Same pills and
 * colours as the design.
 *
 *   in a group:  name, PIN to share (or "via de app"), "Groep verlaten"
 *   no group:    Groepsnaam + PIN -> "Deelnemen", or "Nieuwe groep" (PIN is made)
 *   always:      "Mijn device" (-> Naam), "Koppel telefoon" (-> Koppel), "< Terug"
 *
 * Everyone who types the same group name + PIN is in the same encrypted group.
 */
#include <stdio.h>
#include <string.h>
#include "ui/ui.h"
#include "ui/theme.h"
#include "app/settings.h"

#define W 104

static char in_name[GROUP_NAME_MAX + 1];
static char in_pin[GROUP_PIN_LEN + 1];

static void name_done(const char *t, void *) {
  strncpy(in_name, t, sizeof(in_name) - 1);
  ui_refresh();
}
static void pin_done(const char *t, void *) {
  strncpy(in_pin, t, sizeof(in_pin) - 1);
  ui_refresh();
}
static void name_tap(lv_event_t *) { ui_keyboard("Groepsnaam", in_name, GROUP_NAME_MAX, KbMode::Text, name_done, nullptr); }
static void pin_tap(lv_event_t *) { ui_keyboard("PIN", in_pin, GROUP_PIN_LEN, KbMode::Pin, pin_done, nullptr); }

static void join(lv_event_t *) {
  if (!in_name[0]) { ui_toast("Typ de groepsnaam"); return; }
  if (strlen(in_pin) != GROUP_PIN_LEN) { ui_toast("Typ de PIN (zoals RVV-MVG)"); return; }
  group_join(in_name, in_pin);
  in_name[0] = in_pin[0] = 0;
  ui_toast("Je zit in de groep");
  ui_refresh();
}

static void create(lv_event_t *) {
  if (!in_name[0]) { ui_toast("Typ eerst een groepsnaam"); return; }
  group_create(in_name);
  in_name[0] = in_pin[0] = 0;
  ui_toast("Groep gemaakt: deel de naam en PIN");
  ui_refresh();
}

static void leave(lv_event_t *) {
  group_leave();
  ui_toast("Je hebt de groep verlaten");
  ui_refresh();
}

static void go(lv_event_t *e) { ui_show((Screen)(intptr_t)lv_event_get_user_data(e)); }

static lv_obj_t *small(lv_obj_t *c, const char *t) {
  lv_obj_t *l = ui_label(c, t, F_SMALL, lv_color_hex(th::TEXT_DIM));
  lv_obj_set_width(l, W);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  return l;
}

void screen_groep(lv_obj_t *c) {
  lv_obj_t *col = ui_plain(c);
  lv_obj_set_size(col, UI_W, UI_H);
  lv_obj_add_flag(col, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(col, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(col, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_row(col, 5, 0);
  lv_obj_set_style_pad_ver(col, 9, 0);

  if (group_joined()) {
    small(col, "Je groep");
    lv_obj_t *n = ui_label(col, group_name(), F_BODY);
    lv_obj_set_width(n, W);
    lv_obj_set_style_text_align(n, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(n, LV_LABEL_LONG_DOT);
    if (group_pin()[0]) {
      char buf[24];
      snprintf(buf, sizeof(buf), "PIN  %s", group_pin());
      th_field(col, 0, 0, W, buf, "", nullptr, nullptr);
      small(col, "Deel naam + PIN met je vrienden");
    } else {
      small(col, "Ingesteld via de telefoon-app");
    }
    th_button(col, 0, 0, W, "Groep verlaten", leave, nullptr);
  } else {
    // the built-in demo group (serial "GROUP demo", ID DE300001): chat and location
    // work, but its key is public, so anyone with a board can read along
    small(col, "Nu: demo-groep. Iedereen met een board kan meelezen.");
    small(col, "Met de app: kies Koppel telefoon. Zonder app:");
    th_field(col, 0, 0, W, in_name, "Groepsnaam", name_tap, nullptr);
    th_field(col, 0, 0, W, in_pin, "PIN", pin_tap, nullptr);
    th_button(col, 0, 0, W, "Deelnemen", join, nullptr);
    th_button(col, 0, 0, W, "Nieuwe groep", create, nullptr);
  }

  ui_box(col, 0, 0, W, 1, th::FIELD_EDGE, 0);   // divider
  char me[40];
  snprintf(me, sizeof(me), "Mijn device: %s", userName.c_str());
  th_field(col, 0, 0, W, me, "Mijn device", go, (void *)(intptr_t)Screen::Naam);
  th_field(col, 0, 0, W, "Koppel telefoon", "", go, (void *)(intptr_t)Screen::Koppel);
  th_field(col, 0, 0, W, LV_SYMBOL_LEFT " Terug", "", go, (void *)(intptr_t)Screen::Contacten);
}
