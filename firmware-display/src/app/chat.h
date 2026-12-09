#pragma once
/*
 * The last messages of the group chat, for the Berichten screen.
 * The core only keeps the last message in and out; this keeps a short
 * history in RAM (gone after a restart, like on a pager).
 */
#include "core/core.h"

#define CHAT_MAX 12
#define HELP_TEXT "Ik heb hulp nodig!"

struct ChatMsg {
  char      from[CORE_NAME_LEN + 1];   // "" for your own
  char      text[CORE_MAX_TEXT + 1];
  bool      mine;
  SendState state;                     // own messages only
};

void           chat_poll();             // after the core changed: picks up new messages
bool           chat_send(const char *text);
int            chat_count();
const ChatMsg *chat_get(int i);         // 0 = oldest
uint32_t       chat_revision();         // changes when something above changed
uint32_t       chat_received();         // messages received since boot
