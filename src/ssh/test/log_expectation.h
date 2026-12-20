#ifndef DSSH_TEST_LOG_EXPECTATION_H
#define DSSH_TEST_LOG_EXPECTATION_H

#include <stdatomic.h>
#include <string.h>
#include "deucessh.h"

/* Match within one callback record. A subsequent termination notification
 * must not mask a missing or truncated operation diagnostic. */
struct log_expectation {
	dssh_log_level level;
	int error;
	const char *stage;
	const char *detail;
	atomic_bool matched;
	atomic_bool leaked;
};

static dssh_log_action
expect_library_log(const struct dssh_log_record *record, void *data)
{
	struct log_expectation *expect = data;
	char message[DSSH_LOG_MESSAGE_MAX + 1];

	if (record->source != DSSH_LOG_SOURCE_LIBRARY || record->message_len > DSSH_LOG_MESSAGE_MAX)
		return DSSH_LOG_LOCAL_ONLY;
	if (record->message_len != 0)
		memcpy(message, record->message, record->message_len);
	message[record->message_len] = 0;
	if (strstr(message, "private-marker") != NULL)
		atomic_store(&expect->leaked, true);
	if (record->level == expect->level && record->error_code == expect->error && !record->truncated
	    && strstr(message, expect->stage) != NULL && strstr(message, expect->detail) != NULL)
		atomic_store(&expect->matched, true);
	return DSSH_LOG_LOCAL_ONLY;
}

#endif
