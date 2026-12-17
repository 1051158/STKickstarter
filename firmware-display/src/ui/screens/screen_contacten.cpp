/*
 * Contacten (Figma "Recthoekig scherm" 137:546)
 *
 *   "Groep" in the middle (tap: group, your name, phone pairing), up to ten
 *   friends around it in the Figma positions (bigger at the bottom), each
 *   with its own colour and initials. Tap a friend: their name in the pill
 *   at the bottom. Tap the pill: the compass with that friend picked.
 */
#include <string.h>
#include "ui/ui.h"
#include "ui/theme.h"
#include "app/settings.h"
#include "app/people.h"

// Figma ellipses 14, 15, 20, 21, 18, 19, 22, 23, 24, 25: x, y, size
static const int16_t SLOTS[][3] = {{52, 103, 23}, {84, 92, 22}, {23, 92, 22}, {98, 68, 20}, {11, 68, 20},
                                   {95, 41, 18},  {15, 41, 18}, {80, 25, 16}, {34, 25, 16}, {59, 19, 14}};
#define SLOT_N (int)(sizeof(SLOTS) / sizeof(SLOTS[0]))

static Person people[PEOPLE_MAX];
static int people_n = 0;
static lv_obj_t *pill_box;

static void show_pill() {
  lv_obj_clean(pill_box);
  for (int i = 0; i < people_n; i++)
    if (strcmp(people[i].id, ui_selected()) == 0) {
      lv_obj_t *p = th_pill(pill_box, 0, 0, 95, people[i].color, people[i].name,
                            people[i].lost ? "kwijt" : LV_SYMBOL_RIGHT);
      lv_obj_remove_flag(p, LV_OBJ_FLAG_CLICKABLE);
      return;
    }
  lv_obj_t *p = ui_box(pill_box, 0, 0, 95, 19, th::PILL, 12, th::PILL_EDGE, true);
  lv_obj_center(ui_label(p, people_n ? "Tik op een vriend" : "Nog niemand in je groep", F_SMALL,
                         lv_color_hex(th::TEXT_DIM)));
}

static void pick(lv_event_t *e) {
  ui_select(people[(int)(intptr_t)lv_event_get_user_data(e)].id);
  show_pill();
}

static void pill_tap(lv_event_t *) {
  Person p;
  if (!ui_selected()[0] || !people_find(ui_selected(), &p)) return;
  if (!p.located) {
    ui_toast("Nog geen locatie van deze vriend");
    return;
  }
  ui_show(Screen::Kompas);
}

static void group_tap(lv_event_t *) { ui_show(Screen::Groep); }

void screen_contacten(lv_obj_t *c) {
  people_n = people_list(people, PEOPLE_MAX);

  // "Ellipse 16": the ring the friends sit on
  lv_obj_t *ring = ui_box(c, 20, 27, 88, 88, 0, LV_RADIUS_CIRCLE, 0x3e5566, true);
  lv_obj_set_style_bg_opa(ring, LV_OPA_TRANSP, 0);

  // "Ellipse 13" + people icon + "Groep"
  lv_obj_t *g = ui_box(c, 46, 53, 36, 36, 0x7164b1, LV_RADIUS_CIRCLE, 0x7164b1, true);
  lv_obj_set_style_bg_opa(g, 50, 0);
  lv_obj_t *ic = th_icon(g, Icon::People, 13, 11);
  lv_obj_set_pos(ic, 10, 6);
  lv_obj_t *t = ui_label(g, "Groep", F_SMALL);
  lv_obj_align(t, LV_ALIGN_BOTTOM_MID, 0, -6);
  ui_clickable(g, group_tap, nullptr);
  lv_obj_set_ext_click_area(g, 4);

  for (int i = 0; i < people_n && i < SLOT_N; i++) {
    lv_obj_t *a = th_avatar(c, SLOTS[i][0], SLOTS[i][1], SLOTS[i][2], people[i].color, people[i].name);
    if (people[i].lost) lv_obj_set_style_border_color(a, lv_color_hex(th::HELP), 0);
    ui_clickable(a, pick, (void *)(intptr_t)i);
  }

  pill_box = ui_plain(c);   // "Rectangle 7" 95 x 19 at 16/132
  lv_obj_set_pos(pill_box, 16, 132);
  lv_obj_set_size(pill_box, 95, 19);
  ui_clickable(pill_box, pill_tap, nullptr);
  show_pill();
}
