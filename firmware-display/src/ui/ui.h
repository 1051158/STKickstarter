#pragma once
/*
 * UI entry point + navigation for the Figma page "High fi display"
 * (the rectangular "Recthoekig scherm" frames).
 *
 *   first boot:  Naam ("Geef je device een naam") <-> Kleur ("Kies een kleur")
 *   swipe:       Kompas  <->  Contacten  <->  Berichten
 *   lost:        Kwijt, until the owner's phone unlocks it
 *   Contacten:   tap "Groep" -> Groep (group, your name, phone) -> Koppel
 */
#include <lvgl.h>

enum class Screen : uint8_t { Naam, Kleur, Kompas, Contacten, Berichten, Groep, Koppel, Kwijt };

void   ui_init();                 // after display_init() and settings_load()
void   ui_show(Screen s);         // build and show a screen
void   ui_back();                 // to the last of Kompas / Contacten / Berichten
Screen ui_current();
void   ui_refresh();              // rebuild the current screen (data changed)

/* The person picked on Contacten or the compass (board ID, "" = nobody). */
void        ui_select(const char *id);
const char *ui_selected();

/* On-screen keyboard (full screen, closes itself). */
enum class KbMode : uint8_t { Text, Pin };   // Pin: "ABC-DEF", capitals only
typedef void (*KbDone)(const char *text, void *user_data);
void ui_keyboard(const char *title, const char *initial, int max_len, KbMode mode, KbDone done,
                 void *user_data);

/* Screen builders (files in screens/). Each draws on the full 128 x 160 area. */
void screen_naam(lv_obj_t *c);
void screen_kleur(lv_obj_t *c);
void screen_kompas(lv_obj_t *c);
void screen_contacten(lv_obj_t *c);
void screen_berichten(lv_obj_t *c);
void screen_groep(lv_obj_t *c);
void screen_koppel(lv_obj_t *c);
void screen_kwijt(lv_obj_t *c);

/* Live screens: update in place; return true when the screen must be rebuilt. */
bool screen_kompas_update();
bool screen_koppel_update();

#include "app/people.h"
