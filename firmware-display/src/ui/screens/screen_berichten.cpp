/*
 * Berichten (Figma "Recthoekig scherm" 137:614, picker: 137:667)
 *
 *   Header: group avatar + group name. Chat bubbles: received in green on
 *   the left (with the sender's name when it changes), yours in purple on
 *   the right with a small state mark (... sending, check delivered, ! not
 *   delivered). Bottom: "Kies bericht" -> "Kies een bericht" panel with your
 *   preset messages and the red "Ik heb hulp nodig".
 *
 * Messages go to the whole group over LoRa (the radio has no 1-to-1 chat).
 * In the panel: tap = send, hold = edit that preset, "+ Eigen bericht" =
 * type one. "Ik heb hulp nodig" also makes your friends' lights flash.
 */
#include <string.h>
#include "ui/ui.h"
#include "ui/theme.h"
#include "app/settings.h"
#include "app/chat.h"

static lv_obj_t *picker;

/* ---------------- bubbles ---------------- */

static lv_obj_t *bubble(lv_obj_t *row, const char *text, bool mine) {
  lv_obj_t *b = ui_plain(row);
  lv_obj_set_size(b, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_radius(b, 8, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(mine ? th::BUBBLE_OUT : th::BUBBLE_IN), 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_hor(b, 6, 0);
  lv_obj_set_style_pad_ver(b, 4, 0);
  lv_obj_t *l = ui_label(b, text, F_SMALL);
  lv_obj_set_style_max_width(l, 88, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  // the sharp corner where the bubble "comes from" (Figma: 1 px radius)
  lv_obj_t *tail = ui_plain(b);
  lv_obj_add_flag(tail, LV_OBJ_FLAG_FLOATING);   // not part of the layout or the bubble size
  lv_obj_set_size(tail, 6, 6);
  lv_obj_set_style_bg_color(tail, lv_color_hex(mine ? th::BUBBLE_OUT : th::BUBBLE_IN), 0);
  lv_obj_set_style_bg_opa(tail, LV_OPA_COVER, 0);
  lv_obj_align(tail, mine ? LV_ALIGN_BOTTOM_RIGHT : LV_ALIGN_BOTTOM_LEFT, mine ? 6 : -6, 4);
  return b;
}

static void messages(lv_obj_t *c) {
  lv_obj_t *list = ui_plain(c);
  lv_obj_set_pos(list, 0, 28);
  lv_obj_set_size(list, UI_W, 108);
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(list, LV_OBJ_FLAG_EVENT_BUBBLE);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
  lv_obj_set_style_pad_row(list, 6, 0);
  lv_obj_set_style_pad_bottom(list, 2, 0);

  if (!chat_count()) {
    lv_obj_t *l = ui_label(c, "Nog geen berichten", F_SMALL, lv_color_hex(th::TEXT_DIM));
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 75);
    return;
  }
  const char *prev_from = "";
  for (int i = 0; i < chat_count(); i++) {
    const ChatMsg *m = chat_get(i);
    if (!m->mine && strcmp(m->from, prev_from) != 0) {
      lv_obj_t *who = ui_label(list, m->from, F_SMALL, lv_color_hex(th::TEXT_DIM));
      lv_obj_set_style_pad_left(who, 9, 0);
    }
    prev_from = m->mine ? "" : m->from;

    lv_obj_t *row = ui_plain(list);
    lv_obj_add_flag(row, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_set_size(row, UI_W, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(row, 7, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, m->mine ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END,
                          LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(row, 3, 0);
    if (m->mine) {
      const char *mark = m->state == SendState::Delivered ? LV_SYMBOL_OK
                         : m->state == SendState::Failed ? "!" : "...";
      ui_label(row, mark, F_SMALL, lv_color_hex(m->state == SendState::Failed ? 0xff6b6b : th::TEXT_DIM));
    }
    bubble(row, m->text, m->mine);
  }
  // newest at the bottom, just above the bar: a short chat is pushed down,
  // a long one is scrolled to its end
  lv_obj_update_layout(list);
  lv_obj_t *last = lv_obj_get_child(list, -1);
  const int32_t used = lv_obj_get_y2(last) + 2;
  const int32_t room = lv_obj_get_height(list);
  if (used < room) {
    lv_obj_set_style_pad_top(list, room - used, 0);
  } else {
    lv_obj_scroll_by(list, 0, -lv_obj_get_scroll_bottom(list), LV_ANIM_OFF);
  }
}

/* ---------------- "Kies een bericht" ---------------- */

static void close_picker() {
  if (!picker) return;
  lv_obj_delete_async(picker);
  picker = nullptr;
}

static void send(const char *text) {
  close_picker();
  if (!chat_send(text)) ui_toast("Even wachten: je vorige bericht wordt nog verstuurd");
  ui_refresh();
}

static void row_send(lv_event_t *e) { send(preset_get((int)(intptr_t)lv_event_get_user_data(e))); }
static void help_send(lv_event_t *) { send(HELP_TEXT); }
static void close_tap(lv_event_t *) { close_picker(); }

static void edit_done(const char *text, void *ud) {
  if (text[0]) preset_set((int)(intptr_t)ud, text);
}
static void row_edit(lv_event_t *e) {
  const int i = (int)(intptr_t)lv_event_get_user_data(e);
  close_picker();
  ui_keyboard("Bericht aanpassen", preset_get(i), PRESET_MAX, KbMode::Text, edit_done, (void *)(intptr_t)i);
}

static void own_done(const char *text, void *) { send(text); }
static void own_tap(lv_event_t *) {
  close_picker();
  ui_keyboard("Eigen bericht", "", 60, KbMode::Text, own_done, nullptr);
}

static lv_obj_t *picker_row(lv_obj_t *parent, const char *text, uint32_t bg, int32_t h) {
  lv_obj_t *r = ui_plain(parent);
  lv_obj_set_size(r, 103, h);
  lv_obj_set_style_radius(r, 12, 0);
  lv_obj_set_style_bg_color(r, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
  lv_obj_t *l = ui_label(r, text, F_SMALL, lv_color_hex(bg == th::HELP ? 0xffffff : th::TEXT_DIM));
  lv_obj_set_width(l, 95);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
  lv_obj_center(l);
  lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(r, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
  lv_obj_set_style_bg_color(r, lv_color_hex(th::BUTTON), LV_STATE_PRESSED);
  return r;
}

static void open_picker(lv_event_t *) {
  if (picker) return;
  picker = ui_plain(lv_layer_top());   // blocks the screen behind it
  lv_obj_set_size(picker, UI_W, UI_H);
  lv_obj_add_flag(picker, LV_OBJ_FLAG_CLICKABLE);

  lv_obj_t *panel = ui_box(picker, 7, 5, 117, 148, th::PANEL, 10, th::FIELD_EDGE, true);   // "Rectangle 6"
  lv_obj_t *t = ui_label(panel, "Kies een bericht", F_SMALL, lv_color_hex(th::TEXT_DIM));
  lv_obj_set_pos(t, 6, 5);
  lv_obj_t *x = ui_box(panel, 97, 3, 14, 14, th::CLOSE, LV_RADIUS_CIRCLE);   // "Rectangle 13"
  lv_obj_center(ui_label(x, "x", F_SMALL, lv_color_hex(th::TEXT_DIM)));
  ui_clickable(x, close_tap, nullptr);
  lv_obj_set_ext_click_area(x, 5);

  lv_obj_t *list = ui_plain(panel);   // rows at 14/27, 103 wide, 3 px apart
  lv_obj_set_pos(list, 6, 21);
  lv_obj_set_size(list, 103, 105);
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(list, 3, 0);
  for (int i = 0; i < preset_used(); i++) {
    lv_obj_t *r = picker_row(list, preset_get(i), th::ROW, 14);
    lv_obj_add_event_cb(r, row_send, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    lv_obj_add_event_cb(r, row_edit, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)i);
  }
  lv_obj_t *own = picker_row(list, "+ Eigen bericht", th::ROW, 14);
  lv_obj_add_event_cb(own, own_tap, LV_EVENT_SHORT_CLICKED, nullptr);

  lv_obj_t *help = picker_row(panel, "Ik heb hulp nodig", th::HELP, 16);   // "Rectangle 12"
  lv_obj_set_pos(help, 6, 128);
  lv_obj_add_event_cb(help, help_send, LV_EVENT_SHORT_CLICKED, nullptr);
}

/* ---------------- screen ---------------- */

void screen_berichten(lv_obj_t *c) {
  // header: "Ellipse 24" 14 px at 14/10 + name at 32/14
  lv_obj_t *av = th_avatar(c, 14, 10, 14, 0x929984, nullptr);
  lv_obj_t *ic = th_icon(av, Icon::People, 8, 7);
  lv_obj_center(ic);
  lv_obj_t *n = ui_label(c, group_joined() ? group_name() : "Demo groep", F_SMALL);
  lv_obj_set_width(n, 88);
  lv_label_set_long_mode(n, LV_LABEL_LONG_DOT);
  lv_obj_set_pos(n, 32, 13);

  messages(c);

  // "Rectangle 1": 119 x 14 at 5/139, "Kies bericht" + chat icon
  lv_obj_t *bar = ui_box(c, 5, 139, 119, 14, th::BAR, LV_RADIUS_CIRCLE, th::BAR_EDGE, true);
  lv_obj_t *l = ui_label(bar, "Kies bericht", F_SMALL, lv_color_hex(th::TEXT_DIM));
  lv_obj_align(l, LV_ALIGN_LEFT_MID, 5, 0);
  lv_obj_t *icon = th_icon(bar, Icon::Chat, 8, 7);
  lv_obj_align(icon, LV_ALIGN_RIGHT_MID, -5, 0);
  ui_clickable(bar, open_picker, nullptr);
  lv_obj_set_ext_click_area(bar, 4);
}
