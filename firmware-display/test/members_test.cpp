// Run on a computer: c++ -std=c++17 -Wall -o /tmp/members_test test/members_test.cpp && /tmp/members_test
#include <stdio.h>
#include "../src/core/members.h"

static int failed = 0;
#define CHECK(x) do { if (!(x)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

int main() {
  const uint8_t tag[8] = {1, 2, 3, 4, 5, 6, 7, 8}, other[8] = {9};
  Members m;

  CHECK(m.learn("0E58", "Jan", 0x112233, 100));
  CHECK(!m.learn("0E58", "Jan", 0x112233, 200));          // nothing new
  CHECK(m.learn("0E58", "Jan-Peter", 0x112233, 300));     // a new name
  CHECK(strcmp(m.find("0E58")->name, "Jan-Peter") == 0);
  CHECK(m.learn("AAAA", "", 0xffffff, 300) && strcmp(m.find("AAAA")->name, "AAAA") == 0);
  m.learn("BBBB", "A\x01\x80 very long name", 1, 300);
  CHECK(strcmp(m.find("BBBB")->name, "A very long ") == 0);

  // the app's list: people who left go, known colours stay
  Friend list[MAX_FRIENDS] = {};
  strcpy(list[0].id, "0E58"); strcpy(list[0].name, "Jan");
  strcpy(list[1].id, "CCCC"); strcpy(list[1].name, "Sanne");
  m.replace(list);
  CHECK(m.find("0E58")->color == 0x112233 && m.find("CCCC")->color == 0 && !m.find("AAAA"));

  // a full table: the one heard longest ago goes
  m.clear();
  char id[5] = "1000";
  for (int i = 0; i < MAX_FRIENDS; i++) { id[3] = '0' + i; m.learn(id, "x", 1, 1000 + i); }
  m.learn("1000", "x", 1, 5000);
  m.learn("FFFF", "Nieuw", 1, 6000);
  CHECK(m.find("FFFF") && m.find("1000") && !m.find("1001"));

  // lost: repeat until it confirms, then stop
  m.clear();
  m.learn("0E58", "Jan", 1, 1);
  CHECK(m.heard("0E58", false) == Heard::Nothing);
  CHECK(m.addLock("0E58", tag) && !m.addLock("0E58", tag));
  CHECK(m.heard("0E58", false) == Heard::SendLock);
  CHECK(m.heard("0E58", false) == Heard::SendLock);
  CHECK(m.heard("0E58", true) == Heard::NowLost && m.find("0E58")->lost);
  CHECK(m.heard("0E58", true) == Heard::Nothing);
  CHECK(m.heard("0E58", false) == Heard::NowFound && !m.find("0E58")->lost && !m.lockFor("0E58"));
  CHECK(m.heard("0E58", false) == Heard::Nothing);         // no new lock after it was found

  // found before this board ever heard it locked: the board itself voids the old tag
  m.addLock("0E58", tag);
  CHECK(!m.dropLock("0E58", other) && m.heard("0E58", false) == Heard::SendLock);
  CHECK(m.dropLock("0E58", tag) && m.heard("0E58", false) == Heard::Nothing);

  // lost again later, with a new tag
  m.addLock("0E58", tag);
  m.heard("0E58", true);
  CHECK(m.addLock("0E58", other) && !m.lockFor("0E58")->confirmed);

  printf(failed ? "%d checks failed\n" : "all checks passed\n", failed);
  return failed != 0;
}
