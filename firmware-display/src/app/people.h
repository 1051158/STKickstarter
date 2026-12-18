#pragma once
/*
 * The people on your group, for Contacten and the compass:
 * friends the phone app named + every board heard on the group.
 * Each has the colour they picked. Until that is heard: a fixed one from the
 * board ID, from the palette of the Figma "Contacten" avatars.
 */
#include "core/core.h"

#define PEOPLE_MAX (2 * CORE_MAX_FRIENDS)   // friends + boards heard that are not in the list

struct Person {
  char     id[5];
  char     name[CORE_NAME_LEN + 1];
  uint32_t color;
  bool     lost;      // marked as lost by its owner
  bool     located;   // a position came in (peer below is valid)
  CorePeer peer;
};

int      people_list(Person *out, int max);       // sorted by board ID (stable)
bool     people_find(const char *id, Person *out);
uint32_t people_color(const char *id);
