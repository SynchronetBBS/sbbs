/* Synchronet version info */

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
#ifdef SBBS
#include "ssl.h"
#endif
#include "git_hash.h"
#include "git_branch.h"
#include "os_info.h"
#include "ver.h"
#include <archive.h>

#ifdef __cplusplus
extern "C" {
#endif

const char*  git_hash = GIT_HASH;
const char*  git_date = GIT_DATE;
const time_t git_time = GIT_TIME;
const char*  git_branch = GIT_BRANCH;
const char*  beta_version = " "; /* Space if non-beta, " beta" otherwise */

#ifdef __cplusplus
}
#endif

#if defined(_WINSOCKAPI_)
extern WSADATA WSAData;
	#define SOCKLIB_DESC WSAData.szDescription
#else
	#define SOCKLIB_DESC NULL
#endif

#if defined(__unix__)
	#include <sys/utsname.h>    /* uname() */
#endif

char* socklib_version(char* str, size_t size, const char* winsock_ver)
{
#if defined(_WINSOCKAPI_)

	strlcpy(str, winsock_ver, size);

#elif defined(__GLIBC__)

	snprintf(str, size, "GLIBC %u.%u", __GLIBC__, __GLIBC_MINOR__);

#else

	*str = '\0';

#endif

	return str;
}

#if defined(SBBS) && !defined(JSDOOR)
void sbbs_t::ver(int pmode, bool verbose)
{
	char str[128], compiler[32], os[128], cpu[128];
	char tmp[128];

	term->cond_blankline();
	strcpy(str, VERSION_NOTICE);
	if (verbose) {
#if defined(_DEBUG)
		strcat(str, "  Debug");
#endif
	} else
		snprintf(str + strlen(str), sizeof(str) - strlen(str), "%c", REVISION);
	bputs(str, pmode);

	if (verbose) {
		term->cond_blankline();
		DESCRIBE_COMPILER(compiler);

		snprintf(str, sizeof str, "Revision %c%s %s  "
				 "SMBLIB %s  %s"
				 , toupper(REVISION)
				 , beta_version
				 , git_date
				 , smb_lib_ver(), compiler);

		bputs(str, pmode);
		term->cond_blankline();

		bputs("https://gitlab.synchro.net - " GIT_BRANCH "/" GIT_HASH, pmode);
		term->cond_blankline();
	} else
		term->newline();
	snprintf(str, sizeof str, "%s - http://synchro.net", COPYRIGHT_NOTICE);
	bputs(str, pmode);

	if (!verbose)
		return;

	term->cond_blankline();

#ifdef JAVASCRIPT
	if (!(startup->options & BBS_OPT_NO_JAVASCRIPT)) {
		bputs((char *)JS_GetImplementationVersion(), pmode);
		term->cond_blankline();
	}
#endif

#ifdef USE_CRYPTLIB
	if (is_crypt_initialized()) {
		int cl_major = 0, cl_minor = 0, cl_step = 0;
		int result;
		result = cryptGetAttribute(CRYPT_UNUSED, CRYPT_OPTION_INFO_MAJORVERSION, &cl_major);
		result = cryptGetAttribute(CRYPT_UNUSED, CRYPT_OPTION_INFO_MINORVERSION, &cl_minor);
		result = cryptGetAttribute(CRYPT_UNUSED, CRYPT_OPTION_INFO_STEPPING, &cl_step);
		(void)result;
		safe_snprintf(str, sizeof(str), "cryptlib %u.%u.%u (%u)", cl_major, cl_minor, cl_step, CRYPTLIB_VERSION);
		bputs(str, pmode);
		term->cond_blankline();
	}
#endif

	safe_snprintf(str, sizeof str, "%s (%u)", archive_version_string(), ARCHIVE_VERSION_NUMBER);
	bputs(str, pmode);
	term->cond_blankline();

	if (mqtt_libver(tmp, sizeof tmp) != NULL) {
		SAFECOPY(str, tmp);
#ifdef USE_MOSQUITTO
		safe_snprintf(tmp, sizeof tmp, " (%u)", LIBMOSQUITTO_VERSION_NUMBER);
		SAFECAT(str, tmp);
#endif
		bputs(str, pmode);
		term->cond_blankline();
	}

	safe_snprintf(str, sizeof(str), "%s %s", os_version(os, sizeof(os)), os_cpuarch(cpu, sizeof(cpu)));
	bputs(str, pmode);
	term->newline();
}
#endif
