/*
 * Kwijt (not drawn in Figma): the only screen of a board its owner marked as lost. Shows no name, no friends and
 * no messages. The owner unlocks it with their phone: "Van mij" opens the same Bluetooth setup as Koppel telefoon.
 */
#include "ui/ui.h"
#include "ui/theme.h"
#include "core/core.h"

static void mine(lv_event_t *) {
  core_setup_start();
  ui_show(Screen::Koppel);
}

void screen_kwijt(lv_obj_t *c) {
  lv_obj_t *ring = ui_box(c, 44, 18, 40, 40, th::HELP, LV_RADIUS_CIRCLE, 0xffffff, true);
  lv_obj_center(ui_label(ring, LV_SYMBOL_GPS, F_BIG));
  ui_centred(c, "Deze Vindje is kwijt", F_BODY, 0xffffff, 66);
  ui_centred(c, "Gevonden? Geef hem af bij de infostand. De eigenaar ziet waar hij is.", F_SMALL, th::TEXT_DIM, 82);
  th_button(c, 23, 128, 81, "Van mij", mine, nullptr);
}
