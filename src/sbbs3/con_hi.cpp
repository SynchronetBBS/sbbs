/* Synchronet hi-level console routines */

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

#include "sbbs.h"
#include "atcode_format.h"

int sbbs_t::uselect(bool add, uint num, const char *title, const char *name, const uchar *ar)
{
	if (title != nullptr && *title != '\0')
		uselect_title = title;

	if (add) {
		if (name == nullptr)
			return -1;
		if (ar != nullptr && !chk_ar(ar, &useron, &client))
			return 0;
		uselect_item item = { name, num };
		uselect_items.emplace_back(item);
		return 0;
	}

	if (uselect_items.size() < 1)
		return -1;

	bool invoked;
	int retval = exec_mod(&cfg.uselect_mod, &invoked, "%u", num);
	if (!invoked) {
		bprintf(text[SelectItemHdr], uselect_title.c_str());
		int dflt = 0;
		for (auto u = 0; u < static_cast<int>(uselect_items.size()); ++u) {
			bprintf(text[SelectItemFmt], u + 1, uselect_items[u].name.c_str());
			term->add_hotspot(u + 1);
			if (uselect_items[u].num == num)
				dflt = u;
		}

		char str[128];
		snprintf(str, sizeof str, text[SelectItemWhich], dflt + 1);
		mnemonics(str);
		int i = getnum(uselect_items.size());
		term->clear_hotspots();
		retval = -1;
		if (i == 0)                    // User hit ENTER, use default
			retval = num;
		else if (i > 0 && i <= static_cast<int>(uselect_items.size()))
			retval = uselect_items[i - 1].num;
	}
	uselect_items.clear();
	uselect_title = "";
	return retval;
}

unsigned count_set_bits(long val)
{
	unsigned count = 0;

	while (val) {
		val &= val - 1;
		count++;
	}
	return count;
}

int sbbs_t::mselect(const char *hdr, str_list_t list, unsigned max_selections, const char* item_fmt
                    , const char* selected_str, const char* unselected_str, const char* prompt_fmt)
{
	char prompt[128];
	int  i;
	int  max_item_len = 0;
	int  selected = 0;

	for (i = 0; list[i] != NULL; i++) {
		int len = strlen(list[i]);
		if (len > max_item_len)
			max_item_len = len;
	}
	unsigned items = i;
	if (max_selections > items)
		max_selections = items;
	while (online) {
		bputs(hdr);
		for (i = 0; list[i] != NULL; i++)
			bprintf(item_fmt, i + 1, max_item_len, max_item_len, list[i]
			        , (selected & (1 << i)) ? selected_str : unselected_str);
		SAFEPRINTF(prompt, prompt_fmt, max_selections);
		mnemonics(prompt);
		i = getnum(items);
		if (i < 0)
			return 0;
		if (i == 0)
			break;
		if (i && i <= (int)items && (selected & (1 << (i - 1)) || count_set_bits(selected) < max_selections))
			selected ^= 1 << (i - 1);
	}
	return selected;
}


/****************************************************************************/
/* Prompts user for System Password. Returns 1 if user entered correct PW	*/
/****************************************************************************/
bool sbbs_t::chksyspass(const char* sys_pw)
{
	char str[256];

	if (online == ON_REMOTE && !(cfg.sys_misc & SM_R_SYSOP)) {
		logline(LOG_NOTICE, "S!", "Remote sysop access disabled");
		return false;
	}
	if (time(NULL) - last_sysop_auth < cfg.sys_pass_timeout * 60)
		return true;
	if (sys_pw != NULL)
		SAFECOPY(str, sys_pw);
	else {
		bputs(text[SystemPassword]);
		getstr(str, sizeof(cfg.sys_pass) - 1, K_UPPER | K_NOECHO);
		term->newline();
		reset_pause();
	}
	if (stricmp(cfg.sys_pass, str)) {
		if (cfg.sys_misc & SM_ECHO_PW)
			llprintf(LOG_NOTICE, "S!", "%s #%u System password attempt: '%s'"
			            , useron.alias, useron.number, str);
		else
			llprintf(LOG_NOTICE, "S!", "System password verification failure");
		return false;
	}
	last_sysop_auth = time(NULL);
	return true;
}

// Draws the hint of the lightbar with command 'cmd' in 'field' (default: where @HINTHERE@ was
// displayed), padded to the field's width; a command with no hint blanks the field
bool sbbs_t::show_hint(const char* cmd, const hint_field* field)
{
	const bool on_screen = (field != nullptr); // a position on the screen, not where text was displayed
	if (field == nullptr) {
		if (!term->hint_field_set)
			return false;
		field = &term->hintfield;
	}
	if (!term->can_move())
		return false;

	char buf[1024] = "";
	if (cmd != nullptr) {
		auto hint = term->hints.find(cmd);
		if (hint != term->hints.end())
			expand_atcodes(hint->second.c_str(), buf, sizeof buf);
	}
	size_t bytes = 0;
	size_t len = term->bstrlen(buf, P_NONE, field->width, &bytes);
	buf[bytes] = '\0';
	unsigned pad = field->width > len ? field->width - (unsigned)len : 0;
	unsigned left = 0;
	if (field->align == atcode_format::center)
		left = pad / 2;
	else if (field->align == atcode_format::right)
		left = pad;

	unsigned col = term->column;
	unsigned row = term->row;
	uint     atr = curatr;
	if (on_screen)
		term->gotoxy(field->x + 1, field->y + 1);
	else
		term->move_to(field->x, field->y);
	attr(field->attr);
	bprintf("%*s", (int)left, "");
	bputs(buf);
	attr(field->attr);
	bprintf("%*s", (int)(pad - left), "");
	term->move_to(col, row);
	attr(atr);
	return true;
}
