/* Cached mailbox counts shared by sbbs_t and the JavaScript User object. */

/****************************************************************************
 * @format.tab-size 4		(Plain Text/Source Code File Header)			*
 * @format.use-tabs true	(see http://www.synchro.net/ptsc_hdr.html)		*
 *																			*
 * Copyright Rob Swindell - http://www.synchro.net/copyright.html			*
 *																			*
 * This program is free software; you can redistribute it and/or			*
 * modify it under the terms of the GNU General Public License				*
 * as published by the Free Software Foundation; either version 2			*
 * of the License, or (at your option) any later version.					*
 * See the GNU General Public License for more details: gpl.txt or			*
 * http://www.fsf.org/copyleft/gpl.html										*
 *																			*
 * For Synchronet coding style and modification guidelines, see				*
 * http://www.synchro.net/source.html										*
 *																			*
 * Note: If this box doesn't appear square, then you need to fix your tabs.	*
 ****************************************************************************/

#ifndef CACHED_MAIL_COUNT_H_
#define CACHED_MAIL_COUNT_H_

#include <time.h>
#include "getmail.h"

class cached_mail_count {
	scfg_t* cfg;
	user_t* user;
	bool sent;
	int attr;
	int count{};
	time_t last{};
public:
	cached_mail_count(scfg_t* cfg, user_t* user, bool sent, int attr)
		: cfg(cfg)
		, user(user)
		, sent(sent)
		, attr(attr)
	{}
	int get() {
		if (last == 0 || difftime(time(nullptr), last) >= cfg->stats_interval) {
			count = getmail(cfg, user->number, sent, attr);
			last = time(nullptr);
		}
		return count;
	}
	void reset() {
		last = 0;
	}
};

#endif
