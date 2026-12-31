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

#include "sbbs_api.h"
#include "build_info.h"
#include "os_info.h"
#include "ver.h"
#include <archive.h>

#ifdef __cplusplus
extern "C" {
#endif

const char*  git_hash = sbbs_git_hash;
const char*  git_date = sbbs_git_date;
const time_t git_time = sbbs_git_time;
const char*  git_branch = sbbs_git_branch;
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
#include "sbbs.h"
#include "xp_crypto.h"
#ifndef WITHOUT_DEUCESSH
#include "../ssh/deucessh.h"
#endif

char* crypto_lib_version(char* str, size_t size)
{
	if (size == 0)
		return str;
	strlcpy(str, xp_crypto_provider_version(), size);
	const char* build_labels[] = {", dated ", ", revision "};
	for (const char* label : build_labels) {
		char* pos = strstr(str, label);
		if (pos != nullptr) {
			const char* rest = pos + strlen(label);
			memmove(pos + strlen(", "), rest, strlen(rest) + 1);
		}
	}
	char* revision = strstr(str, "git:");
	if (revision != nullptr) {
		char* hash = revision + strlen("git:");
		size_t length = strspn(hash, "0123456789abcdefABCDEF");
		constexpr size_t short_length = 10;
		if (length > short_length)
			memmove(hash + short_length, hash + length, strlen(hash + length) + 1);
	}
	return str;
}

char* ssh_lib_version(char* str, size_t size)
{
#ifndef WITHOUT_DEUCESSH
	snprintf(str, size, "DeuceSSH %s", dssh_version());
#else
	strlcpy(str, "", size);
#endif
	return str;
}

char* archive_lib_version(char* str, size_t size)
{
	snprintf(str, size, "%s (%u)", archive_version_string(), ARCHIVE_VERSION_NUMBER);
	return str;
}

// The MQTT library version, or "" when there is none
char* mqtt_lib_version(char* str, size_t size)
{
	char tmp[128];

	*str = '\0';
	if (mqtt_libver(tmp, sizeof tmp) != NULL) {
		strlcpy(str, tmp, size);
#ifdef USE_MOSQUITTO
		snprintf(tmp, sizeof tmp, " (%u)", LIBMOSQUITTO_VERSION_NUMBER);
		(void)strlcat(str, tmp, size);
#endif
	}
	return str;
}

void sbbs_t::ver(int pmode, bool verbose)
{
	char str[128], compiler[32], os[128], cpu[128];
	char tmp[128];

	if (verbose && menu("version", P_NOERROR))
		return;

	// Prints "a" + "sep" + "b" as one line if it fits the terminal, otherwise as
	// two lines (so a narrow terminal doesn't wrap in the middle of a word)
	uint cols = term->print_cols(pmode);
	auto put2 = [&](const char* a, const char* sep, const char* b) {
		char line[256];
		snprintf(line, sizeof line, "%s%s%s", a, sep, b);
		if (strlen(line) < cols)
			bputs(line, pmode);
		else {
			bputs(a, pmode);
			term->newline();
			bputs(b, pmode);
		}
	};

	bputs(text[VersionSectionSep]);
	if (verbose) {
#if defined(_DEBUG)
		put2(VERSION_NOTICE, "  ", "Debug");
#else
		bputs(VERSION_NOTICE, pmode);
#endif
	} else {
		snprintf(str, sizeof str, "%s%c", VERSION_NOTICE, REVISION);
		bputs(str, pmode);
	}

	if (verbose) {
		bputs(text[VersionSectionSep]);
		DESCRIBE_COMPILER(compiler);

		snprintf(str, sizeof str, "Revision %c%s %s"
				 , toupper(REVISION)
				 , beta_version
				 , git_date);
		snprintf(tmp, sizeof tmp, "SMBLIB %s  %s", smb_lib_ver(), compiler);
		put2(str, "  ", tmp);
		bputs(text[VersionSectionSep]);

		put2("https://gitlab.synchro.net", " - ", sbbs_git_revision);
		bputs(text[VersionSectionSep]);
	} else
		term->newline();
	put2(COPYRIGHT_NOTICE, " - ", "http://synchro.net");

	if (!verbose)
		return;

	bputs(text[VersionSectionSep]);

#ifdef JAVASCRIPT
	if (!(startup->options & BBS_OPT_NO_JAVASCRIPT)) {
		bputs((char *)JS_GetImplementationVersion(), pmode);
		bputs(text[VersionSectionSep]);
	}
#endif

	bputs(archive_lib_version(str, sizeof str), pmode);
	bputs(text[VersionSectionSep]);

	bputs(crypto_lib_version(str, sizeof str), pmode);
	bputs(text[VersionSectionSep]);

	if (*ssh_lib_version(str, sizeof str) != '\0') {
		bputs(str, pmode);
		bputs(text[VersionSectionSep]);
	}

	if (*mqtt_lib_version(str, sizeof str) != '\0') {
		bputs(str, pmode);
		bputs(text[VersionSectionSep]);
	}

	put2(os_version(os, sizeof(os)), " ", os_cpuarch(cpu, sizeof(cpu)));
	term->newline();
}
#endif
