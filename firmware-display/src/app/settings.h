#pragma once
/*
 * What the screens read and change. Name, colour, presets and group live in the core
 * (core/core.h, NVS namespace "lora") so the phone app, the Mac app and the
 * touch screen all see the same values. Only whether onboarding is done is
 * stored here, in namespace "kickstarter".
 */
#include <Arduino.h>
#include "core/core.h"

#define USER_NAME_MAX     CORE_NAME_LEN      // 12, same limit as the phone app
#define PRESET_COUNT      CORE_MAX_PRESETS   // 8
#define PRESET_MAX        CORE_PRESET_LEN    // 26
#define GROUP_NAME_MAX    20
#define GROUP_PIN_LEN     CORE_PIN_LEN       // "RVV-MVG"
#define GROUP_MEMBERS_MAX 16

/* ---- user ---- */
extern String   userName;    // copy of core_name(); settings_sync() refreshes it
extern uint32_t userColor;   // 0xRRGGBB, picked on the Account colour wheel
extern bool     onboarded;   // false -> Naam screen on boot

void settings_set_name(const char *name);   // board + Bluetooth + Mac app see it
void settings_sync();                       // after the app/serial changed the name

/* ---- preset messages ---- */
const char *preset_get(int i);              // "" when the slot is empty
void preset_set(int i, const char *text);   // saves immediately
void preset_delete(int i);                  // removes and closes the gap
int  preset_used();

/* ---- group ---- */
bool        group_joined();                 // false on the built-in demo group
const char *group_name();                   // typed name, or "Group 1A2B3C4D" when set by the app
const char *group_pin();                    // "" when set by the app
int         group_member_count();           // friends + boards heard, not you
const char *group_member(int i);
void group_create(const char *name);        // generates a PIN like "RVV-MVG"
void group_join(const char *name, const char *pin);
void group_leave();

/* ---- storage ---- */
void settings_load();
void settings_save();      // onboarded, and the colour to the core
void settings_reset();     // UI settings only: name, group and presets stay
