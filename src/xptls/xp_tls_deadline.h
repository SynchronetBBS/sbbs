#ifndef _XP_TLS_DEADLINE_H
#define _XP_TLS_DEADLINE_H

#include <limits.h>
#include "sockwrap.h"
#include "genwrap.h"

struct operation_deadline {
	bool infinite;
	uint64_t end;
};

static inline struct operation_deadline
deadline_start(int timeout_ms)
{
	struct operation_deadline deadline = { timeout_ms < 0, 0 };
	if (!deadline.infinite)
		deadline.end = xp_timer64() + (uint64_t)timeout_ms;
	return deadline;
}

static inline int
deadline_remaining(const struct operation_deadline *deadline)
{
	if (deadline->infinite)
		return -1;
	uint64_t now = xp_timer64();
	if (now >= deadline->end)
		return 0;
	uint64_t remaining = deadline->end - now;
	return remaining > INT_MAX ? INT_MAX : (int)remaining;
}

/* The caller has already made its first nonblocking attempt. Readiness
 * permits a retry only while the original deadline is still in the future. */
static inline bool
deadline_wait(const struct operation_deadline *deadline, SOCKET sock, bool writing)
{
	int remaining = deadline_remaining(deadline);
	if (remaining == 0)
		return false;
	bool ready = writing ? socket_writable(sock, remaining) : socket_readable(sock, remaining);
	return ready && deadline_remaining(deadline) != 0;
}

#endif
