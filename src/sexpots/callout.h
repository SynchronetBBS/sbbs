/* SEXPOTS callout protocol. See docs/sexpots-callout.md. */
#ifndef SEXPOTS_CALLOUT_H
#define SEXPOTS_CALLOUT_H

#include "sockwrap.h"
#include "ini_file.h"

bool callout_configure(str_list_t ini);
const char* callout_start(int (*status)(void));
void callout_stop(void);
void callout_available(bool idle);
SOCKET callout_take(void);
void callout_data_eof(void);
bool callout_active(void);
void callout_complete(bool drained);

#endif
