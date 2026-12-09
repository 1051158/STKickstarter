/*
 * Naam (Figma "Recthoekig scherm" 137:417, keyboard: "Start" 88:544)
 *
 *   "Geef je device een naam", round avatar in your colour with a pencil
 *   (-> Kleur), field "Mijn device" (-> keyboard), "Klaar >".
 * First screen on a new board; later reached from Groep -> "Mijn device".
 */
#include <string.h>
#include "ui/ui.h"
#include "ui/theme.h"
#include "app/settings.h"

static char typed[USER_NAME_MAX + 1];
static bool loaded = false;

static void name_done(const char *t, void *) {
  strncpy(typed, t, sizeof(typed) - 1);
  typed[sizeof(typed) - 1] = 0;
  ui_refresh();
}

static void name_tap(lv_event_t *) {
  ui_keyboard("Mijn device", typed, USER_NAME_MAX, KbMode::Text, name_done, nullptr);
}

static void colour_tap(lv_event_t *) { ui_show(Screen::Kleur); }

static void done(lv_event_t *e) {
  if (!typed[0]) {
    ui_toast("Typ eerst een naam");
    name_tap(e);
    return;
  }
  settings_set_name(typed);   // also what the phone app and the Mac app see
  const bool first = !onboarded;
  onboarded = true;
  settings_save();
  loaded = false;
  ui_show(first ? Screen::Kompas : Screen::Groep);
}

void screen_naam(lv_obj_t *c) {
  if (!loaded) {   // start from the stored name; kept while you visit Kleur
    strncpy(typed, userName.c_str(), sizeof(typed) - 1);
    typed[sizeof(typed) - 1] = 0;
    loaded = true;
  }
  th_title(c, "Geef je device een naam", 12);

  // avatar: Figma "Ellipse 13" 56 px at 35/32, your colour, lighter ring
  lv_obj_t *av = ui_box(c, 35, 32, 56, 56, userColor, LV_RADIUS_CIRCLE,
                        lv_color_to_u32(lv_color_mix(lv_color_white(), lv_color_hex(userColor), 110)) & 0xffffff,
                        true);
  lv_obj_set_style_bg_opa(av, 150, 0);
  if (typed[0]) {
    char ini[3];
    th_initials(typed, ini);
    lv_obj_center(ui_label(av, ini, F_BIG));
  }
  ui_clickable(av, colour_tap, nullptr);

  // pencil: "Ellipse 14" 12 px at 73/78
  lv_obj_t *pen = ui_box(c, 73, 78, 12, 12, th::BADGE, LV_RADIUS_CIRCLE, 0xcacdd9, true);
  lv_obj_t *ic = th_icon(pen, Icon::Pencil, 6, 6);
  lv_obj_center(ic);
  ui_clickable(pen, colour_tap, nullptr);
  lv_obj_set_ext_click_area(pen, 6);

  th_field(c, 23, 96, 81, typed, "Mijn device", name_tap, nullptr);   // "Rectangle 1"
  th_button(c, 23, 115, 81, "Klaar >", done, nullptr);                // "Rectangle 2"
}
