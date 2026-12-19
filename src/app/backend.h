// Network task (core 0): WiFi, login, polling, Spotify commands, images (spec 6.1, 6.8).
#pragma once

#include <cstdint>

#include "commands.h"
#include "events.h"

void backend_start();
// UI side, non-blocking. False when the queue is full (the command is dropped).
bool backend_send(const Command& cmd);
// UI side: next pending event, if any.
bool backend_poll(Event& out);
uint16_t backend_next_request_id();

#ifdef DEV_SHELL
void backend_dev_stack_report();
#endif
