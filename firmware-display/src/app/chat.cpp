#include <string.h>
#include "chat.h"

static ChatMsg msgs[CHAT_MAX];
static int count = 0;
static int own_last = -1;   // index of our last sent message
static uint32_t rev = 0, received = 0;

static ChatMsg *push() {
  if (count == CHAT_MAX) {
    memmove(msgs, msgs + 1, sizeof(ChatMsg) * (CHAT_MAX - 1));
    count--;
    if (own_last >= 0) own_last--;
  }
  ChatMsg *m = &msgs[count++];
  memset(m, 0, sizeof(*m));
  rev++;
  return m;
}

void chat_poll() {
  if (core_take_sent_elsewhere()) {   // serial TEST: show it like a message typed here
    ChatMsg *m = push();
    m->mine = true;
    strncpy(m->text, core_send_text(), CORE_MAX_TEXT);
    m->state = core_send_state();
    own_last = count - 1;
  }
  if (core_take_incoming()) {
    received++;
    ChatMsg *m = push();
    strncpy(m->from, core_last_from(), CORE_NAME_LEN);
    strncpy(m->text, core_last_text(), CORE_MAX_TEXT);
  }
  if (own_last >= 0 && msgs[own_last].state != core_send_state()) {
    msgs[own_last].state = core_send_state();
    rev++;
  }
}

bool chat_send(const char *text) {
  if (!text || !text[0]) return false;
  if (!core_send(text)) return false;   // queue full
  ChatMsg *m = push();
  m->mine = true;
  strncpy(m->text, text, CORE_MAX_TEXT);
  m->state = core_send_state();
  own_last = count - 1;
  if (strcmp(text, HELP_TEXT) == 0) core_find_me();   // help: their lights flash too
  return true;
}

int chat_count() { return count; }
const ChatMsg *chat_get(int i) { return i >= 0 && i < count ? &msgs[i] : nullptr; }
uint32_t chat_revision() { return rev; }
uint32_t chat_received() { return received; }
