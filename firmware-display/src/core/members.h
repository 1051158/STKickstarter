#pragma once
/*
 * Who is in the group: names and colours by board ID, and who is lost.
 * Plain C++ without Arduino, so test/members_test.cpp runs on a computer.
 *
 * Lock requests: the owner of a lost board marks it as lost on their phone, which hands a friend's board a tag
 * that only the owner and the lost board can make. Every board in the group keeps that request and repeats it when
 * it hears the lost board, until that board says it is locked.
 */
#include <stdint.h>
#include <string.h>

#define NAME_LEN 12
#define MAX_FRIENDS 9   // a group has at most 10 people
#define LOCK_TAG_LEN 8

struct Friend {
  char id[5];
  char name[NAME_LEN + 1];
  uint32_t color;       // 0xRRGGBB, 0 = not heard yet
  bool lost;
};

struct Lock {
  char id[5];
  uint8_t tag[LOCK_TAG_LEN];
  bool confirmed;       // the board said it is locked
};

enum class Heard : uint8_t { Nothing, SendLock, NowLost, NowFound };

struct Members {
  Friend friends[MAX_FRIENDS] = {};
  Lock locks[MAX_FRIENDS] = {};
  uint32_t heardAt[MAX_FRIENDS] = {};

  Friend *find(const char *id) {
    for (auto &f : friends)
      if (f.id[0] && strcmp(f.id, id) == 0) return &f;
    return nullptr;
  }

  Lock *lockFor(const char *id) {
    for (auto &l : locks)
      if (l.id[0] && strcmp(l.id, id) == 0) return &l;
    return nullptr;
  }

  // A board told its name and colour. With a full table it takes the place of the one heard longest ago.
  // True if something changed.
  bool learn(const char *id, const char *name, uint32_t color, uint32_t now) {
    Friend *f = find(id);
    const bool isNew = !f;
    if (isNew) {
      int slot = 0;
      for (int i = 0; i < MAX_FRIENDS; i++) {
        if (!friends[i].id[0]) { slot = i; break; }
        if (now - heardAt[i] > now - heardAt[slot]) slot = i;
      }
      f = &friends[slot];
      memset(f, 0, sizeof(*f));
      strncpy(f->id, id, 4);
    }
    heardAt[f - friends] = now;
    char clean[NAME_LEN + 1] = "";
    int n = 0;
    for (const char *c = name; *c && n < NAME_LEN; c++)
      if (*c >= 0x20 && *c < 0x7f) clean[n++] = *c;
    if (!n) strcpy(clean, id);
    if (!isNew && strcmp(f->name, clean) == 0 && f->color == color) return false;
    strcpy(f->name, clean);
    f->color = color;
    return true;
  }

  // The app's list replaces ours. It has no colours, so the ones we know stay.
  void replace(const Friend *list) {
    Friend next[MAX_FRIENDS] = {};
    for (int i = 0; i < MAX_FRIENDS; i++) {
      if (!list[i].id[0]) continue;
      next[i] = list[i];
      if (const Friend *old = find(list[i].id)) {
        next[i].color = old->color;
        next[i].lost = old->lost;
      }
    }
    memcpy(friends, next, sizeof(friends));
    memset(heardAt, 0, sizeof(heardAt));
  }

  // A lock request from the app or from another board. True if it is new.
  bool addLock(const char *id, const uint8_t *tag) {
    Lock *l = lockFor(id);
    if (l && memcmp(l->tag, tag, LOCK_TAG_LEN) == 0) return false;
    if (!l) {
      l = &locks[0];
      for (auto &s : locks)
        if (!s.id[0]) { l = &s; break; }
    }
    memset(l, 0, sizeof(*l));
    strncpy(l->id, id, 4);
    memcpy(l->tag, tag, LOCK_TAG_LEN);
    return true;
  }

  // The board itself says this tag is no longer valid: its owner has it back.
  bool dropLock(const char *id, const uint8_t *tag) {
    Lock *l = lockFor(id);
    if (!l || memcmp(l->tag, tag, LOCK_TAG_LEN) != 0) return false;
    memset(l, 0, sizeof(*l));
    return true;
  }

  // A board was heard with or without its lost flag.
  Heard heard(const char *id, bool lost) {
    Friend *f = find(id);
    Lock *l = lockFor(id);
    const bool was = f && f->lost;
    if (f) f->lost = lost;
    if (lost) {
      if (l) l->confirmed = true;
      return f && !was ? Heard::NowLost : Heard::Nothing;
    }
    if (l && !l->confirmed) return Heard::SendLock;
    if (l) memset(l, 0, sizeof(*l));   // was locked and isn't any more: found
    return was ? Heard::NowFound : Heard::Nothing;
  }

  void clear() { *this = Members(); }
};
