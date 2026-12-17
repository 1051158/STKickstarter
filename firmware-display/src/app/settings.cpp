#include "settings.h"
#include <Preferences.h>

static constexpr const char *NS = "kickstarter";
static constexpr uint32_t DEFAULT_COLOR = 0x905fe5;

String   userName  = "";
uint32_t userColor = DEFAULT_COLOR;
bool     onboarded = false;

void settings_sync() {
  userName = core_name();
  if (core_color()) userColor = core_color();   // picked in the phone app
}

void settings_set_name(const char *name) {
  core_set_name(name);
  settings_sync();
}

void settings_load() {
  Preferences p;
  p.begin(NS, true);
  userColor = p.getUInt("color", DEFAULT_COLOR);
  onboarded = p.getBool("onboarded", false);
  p.end();
  if (!core_color()) core_set_color(userColor);   // from before the core kept the colour
  settings_sync();
  if (userName.length()) onboarded = true;  // named by the phone app: no need to onboard again
  Serial.printf("# settings: name='%s' color=#%06lx onboarded=%d\n", userName.c_str(), (unsigned long)userColor,
                onboarded);
}

void settings_save() {
  Preferences p;
  p.begin(NS, false);
  p.putBool("onboarded", onboarded);
  p.end();
  core_set_color(userColor);   // kept in the core: friends see it too
}

void settings_reset() {
  Preferences p;
  p.begin(NS, false);
  p.clear();
  p.end();
  userColor = DEFAULT_COLOR;
  core_set_color(userColor);
  onboarded = false;
}

/* ---------------- presets ---------------- */
const char *preset_get(int i) { return core_preset(i); }
void preset_set(int i, const char *text) {
  if (i > core_preset_count()) i = core_preset_count();  // no gaps
  core_preset_set(i, text);
}
void preset_delete(int i) { core_preset_delete(i); }
int preset_used() { return core_preset_count(); }

/* ---------------- group ---------------- */
bool group_joined() { return !core_demo_group(); }

const char *group_name() {
  static char buf[24];
  if (core_group_label()[0]) return core_group_label();
  char hex[9];
  core_group_id_hex(hex);
  snprintf(buf, sizeof(buf), "Group %s", hex);
  return buf;
}

const char *group_pin() { return core_group_pin(); }

static char members[GROUP_MEMBERS_MAX][CORE_NAME_LEN + 1];
static int member_n = 0;

static void collect_members() {
  member_n = 0;
  auto add = [](const char *n) {
    if (!n[0] || member_n >= GROUP_MEMBERS_MAX) return;
    for (int i = 0; i < member_n; i++)
      if (strcmp(members[i], n) == 0) return;
    strncpy(members[member_n], n, CORE_NAME_LEN);
    members[member_n++][CORE_NAME_LEN] = 0;
  };
  for (int i = 0; i < core_friend_count(); i++) add(core_friend_name(i));
  CorePeer peers[CORE_MAX_FRIENDS];
  int n = core_peers(peers, CORE_MAX_FRIENDS);
  for (int i = 0; i < n; i++) add(peers[i].name);
}

int group_member_count() {
  collect_members();
  return member_n;
}
const char *group_member(int i) { return i >= 0 && i < member_n ? members[i] : ""; }

void group_create(const char *name) {
  char pin[CORE_PIN_LEN + 1];
  core_group_create(name, pin);
}
void group_join(const char *name, const char *pin) { core_group_join(name, pin); }
void group_leave() { core_group_leave(); }
