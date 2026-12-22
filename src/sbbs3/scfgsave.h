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

#ifndef _SCFGSAVE_H_
#define _SCFGSAVE_H_

#include "scfgdefs.h"
#include "dllexport.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Re-encrypt the installed credentials and persist a changed system password. */
DLLEXPORT bool      change_system_password(scfg_t*, const char* old_password, char* error, size_t error_size);
DLLEXPORT bool      save_cfg(scfg_t*);
DLLEXPORT bool      save_cfg_after_main(scfg_t*);
str_list_t          main_cfg_ini(scfg_t*);
DLLEXPORT bool      write_node_cfg(scfg_t*);
DLLEXPORT bool      write_main_cfg(scfg_t*);
DLLEXPORT bool      write_msgs_cfg(scfg_t*);
DLLEXPORT bool      write_file_cfg(scfg_t*);
DLLEXPORT bool      write_chat_cfg(scfg_t*);
DLLEXPORT bool      write_xtrn_cfg(scfg_t*);
DLLEXPORT void      refresh_cfg(scfg_t*);
str_list_t sub_ini_section(scfg_t*, sub_t*, const char* name);
str_list_t dir_ini_section(scfg_t*, dir_t*, const char* name);

#ifdef __cplusplus
}
#endif
#endif /* Don't add anything after this line */
