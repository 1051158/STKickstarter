#include <ctype.h>
#include <string.h>
#include "theme.h"

lv_obj_t *ui_plain(lv_obj_t *parent) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  return o;
}

lv_obj_t *ui_label(lv_obj_t *parent, const char *txt, const lv_font_t *font, lv_color_t color,
                   lv_opa_t opa) {
  lv_obj_t *l = lv_label_create(parent);
  lv_label_set_text(l, txt);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_obj_set_style_text_opa(l, opa, 0);
  return l;
}

lv_obj_t *ui_centred(lv_obj_t *parent, const char *txt, const lv_font_t *font, uint32_t color, int32_t y) {
  lv_obj_t *l = ui_label(parent, txt, font, lv_color_hex(color));
  lv_obj_set_width(l, 112);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_pos(l, 8, y);
  return l;
}

void ui_clickable(lv_obj_t *o, lv_event_cb_t cb, void *user_data) {
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(o, LV_OBJ_FLAG_EVENT_BUBBLE);        // the screen still sees swipes
  lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
  lv_obj_set_ext_click_area(o, 6);   // generous resistive hit target (screens may set more after this)
  if (cb) lv_obj_add_event_cb(o, cb, LV_EVENT_CLICKED, user_data);
  lv_obj_set_style_border_color(o, lv_color_white(), LV_STATE_PRESSED);   // pressed: white edge
  lv_obj_set_style_border_width(o, 1, LV_STATE_PRESSED);
}

lv_obj_t *ui_box(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t bg,
                 int32_t radius, uint32_t edge, bool has_edge) {
  lv_obj_t *b = ui_plain(parent);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_radius(b, radius, 0);
  lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  if (has_edge) {
    lv_obj_set_style_border_color(b, lv_color_hex(edge), 0);
    lv_obj_set_style_border_width(b, 1, 0);
  }
  return b;
}

lv_obj_t *th_title(lv_obj_t *parent, const char *text, int32_t y) {
  lv_obj_t *t = ui_label(parent, text, F_SMALL, lv_color_hex(th::TEXT_DIM));
  lv_obj_set_width(t, 100);
  lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
  lv_obj_set_pos(t, (UI_W - 100) / 2, y);
  return t;
}

static lv_obj_t *pill_with_text(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, uint32_t bg,
                                uint32_t edge, const char *text, lv_color_t color) {
  lv_obj_t *b = ui_box(parent, x, y, w, 14, bg, LV_RADIUS_CIRCLE, edge, true);
  lv_obj_t *l = ui_label(b, text, F_SMALL, color);
  lv_obj_set_width(l, w - 10);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
  lv_obj_center(l);
  return b;
}

lv_obj_t *th_button(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, const char *text,
                    lv_event_cb_t cb, void *ud) {
  lv_obj_t *b = pill_with_text(parent, x, y, w, th::BUTTON, th::BUTTON_EDGE, text, lv_color_white());
  ui_clickable(b, cb, ud);
  return b;
}

lv_obj_t *th_field(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, const char *value,
                   const char *placeholder, lv_event_cb_t cb, void *ud) {
  const bool empty = !value || !value[0];
  lv_obj_t *b = pill_with_text(parent, x, y, w, th::FIELD, th::FIELD_EDGE, empty ? placeholder : value,
                               lv_color_hex(empty ? th::TEXT_FAINT : 0xffffff));
  if (cb) ui_clickable(b, cb, ud);
  return b;
}

void th_initials(const char *name, char out[3]) {
  out[0] = out[1] = out[2] = 0;
  const char *p = name ? name : "";
  while (*p == ' ') p++;
  if (!*p) { out[0] = '?'; return; }
  out[0] = (char)toupper((unsigned char)*p);
  const char *sp = strchr(p, ' ');
  while (sp && *sp == ' ') sp++;
  if (sp && *sp) out[1] = (char)toupper((unsigned char)*sp);
  else if (p[1]) out[1] = (char)toupper((unsigned char)p[1]);
}

lv_obj_t *th_avatar(lv_obj_t *parent, int32_t x, int32_t y, int32_t d, uint32_t color, const char *name) {
  // Figma: thin ring in the person's colour, the same colour faintly inside, white initials
  lv_obj_t *a = ui_box(parent, x, y, d, d, color, LV_RADIUS_CIRCLE, color, true);
  lv_obj_set_style_bg_opa(a, 50, 0);
  if (name) {
    char ini[3];
    th_initials(name, ini);
    lv_obj_t *l = ui_label(a, ini, d >= 20 ? F_BODY : F_SMALL);
    lv_obj_center(l);
  }
  return a;
}

lv_obj_t *th_pill(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, uint32_t color, const char *name,
                  const char *right) {
  // Figma "Rectangle 7": 95 x 19, radius 12, avatar 13 px at 3/3, name at 21
  lv_obj_t *p = ui_box(parent, x, y, w, 19, th::PILL, 12, th::PILL_EDGE, true);
  th_avatar(p, 2, 2, 13, color, name);
  lv_obj_t *n = ui_label(p, name, F_SMALL);
  lv_obj_set_width(n, w - 24 - (right ? 22 : 0));
  lv_label_set_long_mode(n, LV_LABEL_LONG_DOT);
  lv_obj_align(n, LV_ALIGN_LEFT_MID, 20, 0);
  if (right) {
    lv_obj_t *r = ui_label(p, right, F_SMALL, lv_color_hex(th::TEXT_FAINT));
    lv_obj_align(r, LV_ALIGN_RIGHT_MID, -5, 0);
  }
  return p;
}

/* ---------------- drawn icons ---------------- */

static void icon_draw(lv_event_t *e) {
  lv_obj_t *obj = (lv_obj_t *)lv_event_get_current_target(e);
  const Icon kind = (Icon)(intptr_t)lv_event_get_user_data(e);
  lv_layer_t *layer = lv_event_get_layer(e);
  lv_area_t a;
  lv_obj_get_coords(obj, &a);
  const float w = lv_area_get_width(&a), h = lv_area_get_height(&a);
  auto X = [&](float f) { return (int32_t)lroundf(a.x1 + f * (w - 1)); };
  auto Y = [&](float f) { return (int32_t)lroundf(a.y1 + f * (h - 1)); };

  lv_draw_line_dsc_t l;
  lv_draw_line_dsc_init(&l);
  l.color = lv_color_white();
  l.width = 1;
  auto line = [&](float x1, float y1, float x2, float y2) {
    l.p1.x = X(x1); l.p1.y = Y(y1); l.p2.x = X(x2); l.p2.y = Y(y2);
    lv_draw_line(layer, &l);
  };
  lv_draw_arc_dsc_t arc;
  lv_draw_arc_dsc_init(&arc);
  arc.color = lv_color_white();
  arc.width = 1;

  if (kind == Icon::People) {
    // Figma "Vector" in the Groep circle: two heads and shoulders
    arc.start_angle = 0; arc.end_angle = 360;
    arc.radius = (uint16_t)LV_MAX(2, lroundf(h * 0.2f));
    arc.center.x = X(0.38f); arc.center.y = Y(0.28f); lv_draw_arc(layer, &arc);
    arc.center.x = X(0.66f); arc.center.y = Y(0.28f); lv_draw_arc(layer, &arc);
    arc.start_angle = 180; arc.end_angle = 360;
    arc.radius = (uint16_t)LV_MAX(3, lroundf(w * 0.3f));
    arc.center.x = X(0.38f); arc.center.y = Y(1.0f); lv_draw_arc(layer, &arc);
    arc.center.x = X(0.66f); arc.center.y = Y(1.0f); lv_draw_arc(layer, &arc);
  } else if (kind == Icon::Chat) {
    // speech bubble with two lines (Figma "Vector" in the message bar)
    line(0, 0, 1, 0); line(1, 0, 1, 0.7f); line(1, 0.7f, 0.35f, 0.7f);
    line(0.35f, 0.7f, 0.1f, 1); line(0.1f, 1, 0.1f, 0.7f); line(0.1f, 0.7f, 0, 0.7f); line(0, 0.7f, 0, 0);
    line(0.25f, 0.28f, 0.75f, 0.28f); line(0.25f, 0.48f, 0.6f, 0.48f);
  } else {
    // pencil
    line(0.15f, 0.85f, 0.75f, 0.25f); line(0.3f, 1.0f, 0.9f, 0.4f);
    line(0.75f, 0.25f, 0.9f, 0.4f); line(0.15f, 0.85f, 0.05f, 1.0f); line(0.05f, 1.0f, 0.3f, 1.0f);
  }
}

lv_obj_t *th_icon(lv_obj_t *parent, Icon icon, int32_t w, int32_t h) {
  lv_obj_t *o = ui_plain(parent);
  lv_obj_set_size(o, w, h);
  lv_obj_add_event_cb(o, icon_draw, LV_EVENT_DRAW_MAIN, (void *)(intptr_t)icon);
  return o;
}

/* ---------------- toast ---------------- */

static lv_obj_t *toast;
static lv_timer_t *toast_timer;

static void toast_end(lv_timer_t *t) {
  if (t) toast_timer = nullptr;   // one-shot timer deletes itself
  if (toast_timer) {
    lv_timer_delete(toast_timer);
    toast_timer = nullptr;
  }
  if (toast) {
    lv_obj_delete(toast);
    toast = nullptr;
  }
}

void ui_toast(const char *text, uint32_t ms) {
  toast_end(nullptr);
  toast = ui_plain(lv_layer_top());
  lv_obj_set_size(toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_max_width(toast, UI_W - 10, 0);
  lv_obj_set_style_pad_hor(toast, 7, 0);
  lv_obj_set_style_pad_ver(toast, 4, 0);
  lv_obj_set_style_radius(toast, 9, 0);
  lv_obj_set_style_bg_color(toast, lv_color_hex(th::PANEL), 0);
  lv_obj_set_style_bg_opa(toast, 245, 0);
  lv_obj_set_style_border_color(toast, lv_color_hex(th::FIELD_EDGE), 0);
  lv_obj_set_style_border_width(toast, 1, 0);
  lv_obj_t *l = ui_label(toast, text, F_SMALL);
  lv_obj_set_style_max_width(l, UI_W - 24, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_align(toast, LV_ALIGN_TOP_MID, 0, 4);
  toast_timer = lv_timer_create(toast_end, ms, nullptr);
  lv_timer_set_repeat_count(toast_timer, 1);
}
