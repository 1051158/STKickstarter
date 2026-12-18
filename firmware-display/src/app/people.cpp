#include <string.h>
#include "people.h"

// Ring colours of the avatars in Figma "Contacten" (137:546)
static const uint32_t PALETTE[] = {0xa28692, 0x778dbb, 0x77a18a, 0x7e9fb7, 0x8a749a,
                                   0x85a4a9, 0x939d8c, 0xa29e90, 0x8a7bae, 0x647a6d};

uint32_t people_color(const char *id) {
  if (const uint32_t c = core_friend_color(id)) return c;
  uint32_t h = 2166136261u;
  for (const char *c = id; *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
  return PALETTE[h % (sizeof(PALETTE) / sizeof(*PALETTE))];
}

int people_list(Person *out, int max) {
  int n = 0;
  CorePeer peers[CORE_MAX_FRIENDS];
  const int np = core_peers(peers, CORE_MAX_FRIENDS);
  for (int i = 0; i < np && n < max; i++) {
    Person &p = out[n++];
    memset(&p, 0, sizeof(p));
    strncpy(p.id, peers[i].id, sizeof(p.id) - 1);
    strncpy(p.name, peers[i].name, sizeof(p.name) - 1);
    p.color = people_color(p.id);
    p.lost = core_friend_lost(p.id);
    p.located = true;
    p.peer = peers[i];
  }
  for (int i = 0; i < core_friend_count() && n < max; i++) {
    const char *id = core_friend_id(i);
    bool dup = false;
    for (int k = 0; k < n; k++) dup |= strcmp(out[k].id, id) == 0;
    if (dup) continue;
    Person &p = out[n++];
    memset(&p, 0, sizeof(p));
    strncpy(p.id, id, sizeof(p.id) - 1);
    strncpy(p.name, core_friend_name(i), sizeof(p.name) - 1);
    p.color = people_color(p.id);
    p.lost = core_friend_lost(p.id);
  }
  // fixed order (by board ID), so avatars keep their place on Contacten
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && strcmp(out[j].id, out[j - 1].id) < 0; j--) {
      Person t = out[j];
      out[j] = out[j - 1];
      out[j - 1] = t;
    }
  return n;
}

bool people_find(const char *id, Person *out) {
  Person all[PEOPLE_MAX];
  const int n = people_list(all, PEOPLE_MAX);
  for (int i = 0; i < n; i++)
    if (strcmp(all[i].id, id) == 0) {
      *out = all[i];
      return true;
    }
  return false;
}
