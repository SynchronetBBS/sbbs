/* Width, alignment and case modifiers of an @-code (e.g. @NAME|L20@, @NAME-L20@) */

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

#ifndef ATCODE_FORMAT_H_
#define ATCODE_FORMAT_H_

#include <stdlib.h>
#include <string.h>
#include "genwrap.h"

struct atcode_format {
	int disp_len;
	enum {
		none,
		left,
		right,
		center
	} align = none;
	bool zero_padded = false;
	bool truncated = true;
	bool doubled = false;
	bool thousep = false;       // thousands-separated
	bool uppercase = false;
	bool lowercase = false;
	bool width_specified = false;
	bool hanging = false;       // wrapped, continuation lines indented to the first's column
	bool marquee = false;       // scrolling through its field
	bool bounce = false;        // ... back and forth
	bool ticker = false;        // ... leaving the field before coming back in
	bool glint = false;         // a highlight sweeping across it
	bool sparkle = false;       // a highlight sweeping back across it now and then
	char* parse(char* sp) {
		char* p;

		disp_len = strlen(sp) + 2;
		if ((p = strchr(sp, '|')) != NULL) {
			if (strchr(p, 'T') != NULL)
				thousep = true;
			if (strchr(p, 'U') != NULL)
				uppercase = true;
			if (strchr(p, 'D') != NULL)
				lowercase = true;
			if (strchr(p, 'M') != NULL)
				marquee = true;
			if (strchr(p, 'B') != NULL)
				marquee = bounce = true;
			if (strchr(p, 'K') != NULL)
				marquee = ticker = true;
			if (strchr(p, 'G') != NULL)
				glint = true;
			if (strchr(p, 'S') != NULL)
				sparkle = true;
			if (strchr(p, 'I') != NULL) {
				hanging = true;
				truncated = false;
			}
			if (strchr(p, 'L') != NULL)
				align = left;
			else if (strchr(p, 'R') != NULL)
				align = right;
			else if (strchr(p, 'C') != NULL)
				align = center;
			else if (strchr(p, 'W') != NULL)
				doubled = true;
			else if (strchr(p, 'Z') != NULL)
				zero_padded = true;
			else if (strchr(p, '>') != NULL)
				truncated = false;
		}
		else if (strchr(sp, ':') != NULL)
			p = NULL;
		else if ((p = strstr(sp, "-L")) != NULL)
			align = left;
		else if ((p = strstr(sp, "-R")) != NULL)
			align = right;
		else if ((p = strstr(sp, "-C")) != NULL)
			align = center;
		else if ((p = strstr(sp, "-W")) != NULL)  /* wide */
			doubled = true;
		else if ((p = strstr(sp, "-Z")) != NULL)
			zero_padded = true;
		else if ((p = strstr(sp, "-T")) != NULL)
			thousep = true;
		else if ((p = strstr(sp, "-U")) != NULL)
			uppercase = true;
		else if ((p = strstr(sp, "-D")) != NULL)
			lowercase = true;
		else if ((p = strstr(sp, "-M")) != NULL)
			marquee = true;
		else if ((p = strstr(sp, "-B")) != NULL)
			marquee = bounce = true;
		else if ((p = strstr(sp, "-K")) != NULL)
			marquee = ticker = true;
		else if ((p = strstr(sp, "-G")) != NULL)
			glint = true;
		else if ((p = strstr(sp, "-S")) != NULL)
			sparkle = true;
		else if ((p = strstr(sp, "->")) != NULL)  /* wrap */
			truncated = false;
		else if ((p = strstr(sp, "-I")) != NULL) { /* wrap with a hanging indent */
			hanging = true;
			truncated = false;
		}
		if (p != NULL) {
			char* lp = p;
			lp++;   // skip the '|' or '-'
			while (*lp == '>' || IS_ALPHA(*lp))
				lp++;
			if (*lp)
				width_specified = true;
			while (*lp && !IS_DIGIT(*lp))
				lp++;
			if (*lp && IS_DIGIT(*lp)) {
				disp_len = atoi(lp);
				width_specified = true;
			}
			*p = 0;
		}

		return p;
	}
};

#endif /* ATCODE_FORMAT_H_ */
