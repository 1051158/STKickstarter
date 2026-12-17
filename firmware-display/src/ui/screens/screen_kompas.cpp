/*
 * Kompas (Figma "Recthoekig scherm" 137:459, with a friend picked: 137:517)
 *
 *   White outer circle, three rings, N/E/S/W, you in the middle (your colour),
 *   every friend with a position as a coloured dot. Tap a dot: the pill at
 *   the bottom shows who it is and how far ("Jan  52m"). Hold anywhere:
 *   "find me", your friends' boards flash their light.
 *
 * Distance -> radius (the rings are steps of x4):
 *   inner ring 25 m, middle ring 100 m, outer ring 400 m, edge 1.6 km and more.
 * Which way is up:
 *   1. magnetometer (hal/heading, once it is added): the compass turns with you
 *   2. walking (> 2 km/h, GPS course is reliable): top = where you walk
 *   3. otherwise north-up: hold the top of the screen to the north
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ui/ui.h"
#include "ui/theme.h"
#include "app/settings.h"
#include "app/people.h"
#include "hal/heading.h"

#define CX 64
#define CY 77
#define R_OUTER 60
#define R_LABEL 53

static Person people[PEOPLE_MAX];
static int people_n = 0;
static CoreGps gps;
static lv_obj_t *canvas, *pill_box;
static char pill_sig[48];
static uint32_t canvas_sig = 0;
static bool canvas_drawn = false;
static float shown_rot = 0.0f;
static bool have_shown_rot = false;

// ESP32-S3 has hardware single-precision FPU (float), not double: float logf + precomputed 1/ln(4) is ~10x faster.
static constexpr float INV_LN4 = 0.72134752f;
static constexpr float DEG2RAD_F = 0.0174532925f;

static float distance_radius(double m) {
  const float mf = (float)m;
  if (mf < 25.0f) {
    const float r = 0.76f * mf;
    return r < 6.0f ? 6.0f : r;
  }
  const float r = 19.0f + 13.5f * (logf(mf * 0.04f) * INV_LN4);   // 19 / 33 / 46 per x4
  return r > 57.0f ? 57.0f : r;
}

static float raw_rotation() {
  float h;
  if (heading_get(&h)) return h;   // magnetometer
  return gps.walking ? (float)gps.course_deg : 0.0f;
}

// Quantise compass rotation to 3 deg with +-2 deg hysteresis so magnetometer jitter
// doesn't force full-screen LVGL redraws 4 times a second.
static float rotation() {
  const float r = raw_rotation();
  if (!have_shown_rot) {
    shown_rot = roundf(r / 3.0f) * 3.0f;
    have_shown_rot = true;
    return shown_rot;
  }
  float diff = r - shown_rot;
  while (diff > 180.0f) diff -= 360.0f;
  while (diff < -180.0f) diff += 360.0f;
  if (fabsf(diff) >= 2.0f) {
    shown_rot = fmodf(roundf(r / 3.0f) * 3.0f + 360.0f, 360.0f);
  }
  return shown_rot;
}

static bool dot_pos(const Person &p, float rot, float *x, float *y) {
  if (!p.located || !p.peer.has_distance) return false;
  const float a = ((float)p.peer.bearing_deg - rot) * DEG2RAD_F;
  const float r = distance_radius(p.peer.distance_m);
  *x = CX + r * sinf(a);
  *y = CY - r * cosf(a);
  return true;
}

static uint32_t compute_canvas_sig() {
  const float rot = rotation();
  const char *sel = ui_selected();
  uint32_t h = 2166136261u;
  auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
  mix((uint32_t)(int32_t)lroundf(rot));
  mix((uint32_t)userColor);
  mix((uint32_t)people_n);
  for (int i = 0; i < people_n; i++) {
    float x, y;
    if (!dot_pos(people[i], rot, &x, &y)) continue;
    const bool stale = people[i].peer.age_s < 0 || people[i].peer.age_s > 120;
    const bool is_sel = strcmp(people[i].id, sel) == 0;
    mix((uint32_t)(int32_t)lroundf(x));
    mix((uint32_t)(int32_t)lroundf(y));
    mix((uint32_t)people[i].color);
    mix((uint32_t)((stale ? 1u : 0u) | (is_sel ? 2u : 0u) | (people[i].lost ? 4u : 0u)));
  }
  return h;
}

static void circle(lv_layer_t *layer, float x, float y, float r, lv_color_t c, lv_opa_t opa, int width) {
  lv_draw_arc_dsc_t d;
  lv_draw_arc_dsc_init(&d);
  d.color = c;
  d.opa = opa;
  d.width = width;   // width >= radius: a filled dot
  d.start_angle = 0;
  d.end_angle = 360;
  d.radius = (uint16_t)lroundf(r);
  d.center.x = (int32_t)lroundf(x);
  d.center.y = (int32_t)lroundf(y);
  lv_draw_arc(layer, &d);
}

static void letter(lv_layer_t *layer, const char *txt, float deg) {
  const float a = deg * (float)M_PI / 180.0f;
  const int32_t x = (int32_t)lroundf(CX + R_LABEL * sinf(a)), y = (int32_t)lroundf(CY - R_LABEL * cosf(a));
  // Figma "Frame 1-4": 10 px circle, 0.5 px #5f7288 ring, bold 6 px letter
  lv_draw_rect_dsc_t bg;
  lv_draw_rect_dsc_init(&bg);
  bg.radius = LV_RADIUS_CIRCLE;
  bg.bg_color = lv_color_hex(0x0a2440);
  bg.bg_opa = LV_OPA_COVER;
  bg.border_color = lv_color_hex(th::COMPASS);
  bg.border_width = 1;
  lv_area_t box = {x - 5, y - 5, x + 5, y + 5};
  lv_draw_rect(layer, &bg, &box);
  lv_draw_label_dsc_t t;
  lv_draw_label_dsc_init(&t);
  t.color = lv_color_hex(0x8ea2b8);
  t.font = F_SMALL;
  t.align = LV_TEXT_ALIGN_CENTER;
  t.text = txt;
  lv_area_t ta = {x - 5, y - 4, x + 5, y + 5};
  lv_draw_label(layer, &t, &ta);
}

static void draw(lv_event_t *e) {
  lv_layer_t *layer = lv_event_get_layer(e);
  const lv_color_t ring = lv_color_hex(th::RING);
  circle(layer, CX, CY, 46, ring, LV_OPA_COVER, 1);   // "Ellipse 1"
  circle(layer, CX, CY, 33, ring, LV_OPA_COVER, 1);   // "Ellipse 2"
  circle(layer, CX, CY, 19, ring, LV_OPA_COVER, 1);   // "Ellipse 3"
  circle(layer, CX, CY, R_OUTER, lv_color_white(), LV_OPA_COVER, 1);   // "Ellipse 11"

  const float rot = rotation();
  letter(layer, "N", -rot);
  letter(layer, "E", 90 - rot);
  letter(layer, "S", 180 - rot);
  letter(layer, "W", 270 - rot);

  // you: "Ellipse 5" 7 px with a soft glow
  const lv_color_t me = lv_color_hex(userColor);
  circle(layer, CX, CY, 7, me, 50, 7);
  circle(layer, CX, CY, 3.5f, me, LV_OPA_COVER, 4);

  const char *sel = ui_selected();
  for (int i = 0; i < people_n; i++) {
    float x, y;
    if (!dot_pos(people[i], rot, &x, &y)) continue;
    const lv_color_t c = lv_color_hex(people[i].color);
    const bool stale = people[i].peer.age_s < 0 || people[i].peer.age_s > 120;
    circle(layer, x, y, 4.5f, c, stale ? 25 : 70, 5);
    circle(layer, x, y, 2, c, stale ? 110 : LV_OPA_COVER, 2);
    if (people[i].lost) circle(layer, x, y, 8, lv_color_hex(th::HELP), LV_OPA_COVER, 2);   // kwijt
    if (strcmp(people[i].id, sel) == 0) circle(layer, x, y, 6, lv_color_white(), 200, 1);
  }
}

static void format_distance(const Person &p, char *out, size_t n) {
  if (!p.located) snprintf(out, n, "?");
  else if (!p.peer.has_distance) snprintf(out, n, "GPS..");
  else if (p.peer.distance_m < 1000) snprintf(out, n, "%.0fm", p.peer.distance_m);
  else snprintf(out, n, "%.1fkm", p.peer.distance_m / 1000);
}

static void update_pill() {
  Person sel;
  bool found = false;
  for (int i = 0; i < people_n && !found; i++)
    if (strcmp(people[i].id, ui_selected()) == 0) {
      sel = people[i];
      found = true;
    }
  char sig[48], dist[12] = "", name[CORE_NAME_LEN + 5];
  if (found) {
    format_distance(sel, dist, sizeof(dist));
    snprintf(name, sizeof(name), "%s%s", sel.lost ? LV_SYMBOL_WARNING " " : "", sel.name);
    snprintf(sig, sizeof(sig), "%s|%s|%s", sel.id, name, dist);
  } else {
    snprintf(sig, sizeof(sig), "-%d%d", gps.fix, people_n);
  }
  if (strcmp(sig, pill_sig) == 0) return;
  strcpy(pill_sig, sig);
  lv_obj_clean(pill_box);
  if (found) {
    th_pill(pill_box, 0, 0, 95, sel.color, name, dist);   // "Rectangle 7" 95 x 19
    return;
  }
  const char *hint = !gps.fix ? "Wachten op GPS..." : people_n ? "Tik op een stip" : "Nog niemand gezien";
  lv_obj_t *p = ui_box(pill_box, 0, 0, 95, 19, th::PILL, 12, th::PILL_EDGE, true);
  lv_obj_center(ui_label(p, hint, F_SMALL, lv_color_hex(th::TEXT_DIM)));
}

static void refresh_data() {
  people_n = people_list(people, PEOPLE_MAX);
  core_gps(&gps);
}

static void tap(lv_event_t *) {
  lv_indev_t *indev = lv_indev_active();
  if (!indev) return;
  lv_point_t p;
  lv_indev_get_point(indev, &p);
  int best = -1;
  float best_d = 12 * 12;   // finger-sized: within 12 px of a dot
  const float rot = rotation();
  for (int i = 0; i < people_n; i++) {
    float x, y;
    if (!dot_pos(people[i], rot, &x, &y)) continue;
    const float d = (x - p.x) * (x - p.x) + (y - p.y) * (y - p.y);
    if (d < best_d) {
      best_d = d;
      best = i;
    }
  }
  ui_select(best >= 0 ? people[best].id : "");
  update_pill();
  canvas_sig = compute_canvas_sig();
  canvas_drawn = true;
  lv_obj_invalidate(canvas);
}

static void hold(lv_event_t *) {
  core_find_me();
  ui_toast("Je vrienden zien je lampje knipperen");
}

void screen_kompas(lv_obj_t *c) {
  refresh_data();
  pill_sig[0] = 0;
  have_shown_rot = false;
  canvas_sig = compute_canvas_sig();
  canvas_drawn = true;

  canvas = ui_plain(c);
  lv_obj_set_size(canvas, UI_W, UI_H);
  lv_obj_add_event_cb(canvas, draw, LV_EVENT_DRAW_MAIN, nullptr);
  lv_obj_add_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(canvas, LV_OBJ_FLAG_EVENT_BUBBLE);   // swipes still reach the screen
  lv_obj_add_event_cb(canvas, tap, LV_EVENT_SHORT_CLICKED, nullptr);
  lv_obj_add_event_cb(canvas, hold, LV_EVENT_LONG_PRESSED, nullptr);

  pill_box = ui_plain(c);
  lv_obj_set_pos(pill_box, 17, 133);
  lv_obj_set_size(pill_box, 95, 19);
  update_pill();
}

bool screen_kompas_update() {
  refresh_data();
  update_pill();
  const uint32_t sig = compute_canvas_sig();
  if (!canvas_drawn || sig != canvas_sig) {
    canvas_sig = sig;
    canvas_drawn = true;
    lv_obj_invalidate(canvas);
  }
  return false;
}
