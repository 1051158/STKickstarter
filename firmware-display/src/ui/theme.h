#pragma once
/*
 * Design tokens + building blocks from the Figma page "High fi display",
 * frames "Recthoekig scherm". Those frames are exactly 128 x 160, so every
 * Figma coordinate is a screen pixel. Colours below are the design's
 * semi-transparent fills already blended over the background, so they draw
 * the same and cost nothing extra on the ESP32.
 *
 * The design uses 4-7 px text; the smallest readable font here is
 * Montserrat 8, so text is 8 px (10 px in the bigger avatars).
 */
#include <math.h>
#include <lvgl.h>
#include "hal/display.h"

#define UI_W DISPLAY_W   // 128
#define UI_H DISPLAY_H   // 160

namespace th {
constexpr uint32_t TEXT_DIM   = 0x9ea3a9;  // rgba(255,255,255,0.62) on the background
constexpr uint32_t TEXT_FAINT = 0x6d7a88;  // rgba(255,255,255,0.42) placeholder
constexpr uint32_t BUTTON     = 0x554096;  // "Klaar >", "Bevestig"
constexpr uint32_t BUTTON_EDGE= 0x6a55ac;
constexpr uint32_t FIELD      = 0x31455b;  // "Mijn device"
constexpr uint32_t FIELD_EDGE = 0x4b6580;
constexpr uint32_t BAR        = 0x303d4c;  // "Kies bericht"
constexpr uint32_t BAR_EDGE   = 0x46515d;
constexpr uint32_t PILL       = 0x111f2e;  // rgba(25,38,53,0.63): name pill under compass/contacts
constexpr uint32_t PILL_EDGE  = 0x26384a;
constexpr uint32_t PANEL      = 0x133253;  // rgba(23,54,87,0.85): "Kies een bericht"
constexpr uint32_t ROW        = 0x0b2139;  // rgba(7,24,44,0.63)
constexpr uint32_t CLOSE      = 0x07182c;
constexpr uint32_t HELP       = 0xa12530;  // rgba(240,27,27,0.63): "Ik heb hulp nodig"
constexpr uint32_t BUBBLE_IN  = 0x475b46;  // rgba(119,134,75,0.58)
constexpr uint32_t BUBBLE_OUT = 0x403560;  // rgba(106,75,134,0.58)
constexpr uint32_t COMPASS    = 0x5f7288;  // N/E/S/W
constexpr uint32_t RING       = 0x33506c;  // compass rings
constexpr uint32_t OVERLAY    = 0x0b2139;  // keyboard background
constexpr uint32_t BADGE      = 0x5d588e;  // pencil circle
}  // namespace th

#define F_SMALL (&lv_font_montserrat_8)
#define F_BODY  (&lv_font_montserrat_10)
#define F_BIG   (&lv_font_montserrat_16)

enum class Icon : uint8_t { People, Chat, Pencil };

lv_obj_t *ui_plain(lv_obj_t *parent);  // style-less, not clickable, not scrollable
lv_obj_t *ui_label(lv_obj_t *parent, const char *txt, const lv_font_t *font,
                   lv_color_t color = lv_color_white(), lv_opa_t opa = LV_OPA_COVER);
lv_obj_t *ui_centred(lv_obj_t *parent, const char *txt, const lv_font_t *font, uint32_t color,
                     int32_t y);       // wrapped, 112 px wide, centred on the screen
void      ui_clickable(lv_obj_t *obj, lv_event_cb_t cb, void *user_data);
lv_obj_t *ui_box(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t bg,
                 int32_t radius, uint32_t edge = 0, bool has_edge = false);

/* Building blocks from the design */
lv_obj_t *th_title(lv_obj_t *parent, const char *text, int32_t y);      // centred grey title
lv_obj_t *th_button(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, const char *text,
                    lv_event_cb_t cb, void *ud);                        // purple, 14 px high
lv_obj_t *th_field(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, const char *value,
                   const char *placeholder, lv_event_cb_t cb, void *ud); // glass, 14 px high
lv_obj_t *th_avatar(lv_obj_t *parent, int32_t x, int32_t y, int32_t d, uint32_t color,
                    const char *name);                                  // ring + initials
lv_obj_t *th_icon(lv_obj_t *parent, Icon icon, int32_t w, int32_t h);   // drawn line icon
lv_obj_t *th_pill(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, uint32_t color,
                  const char *name, const char *right);                 // avatar + name pill

void      ui_toast(const char *text, uint32_t ms = 1800);

/* "Jan Rechter" -> "JR", "alen" -> "AL" */
void      th_initials(const char *name, char out[3]);
