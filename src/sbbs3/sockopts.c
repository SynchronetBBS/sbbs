/* Set socket options based on contents of ctrl/sockopts.ini */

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
#include "tls_policy.h"
#include "ini_file.h"   /* ini file API */

int set_socket_options(scfg_t* cfg, SOCKET sock, const char* protocol, char* error, size_t errlen)
{
	char       cfgfile[MAX_PATH + 1];
	FILE*      fp;
	int        type = 0;    // Assignment is to silence Valgrind
	int        result = 0;
	str_list_t list;
	socklen_t  len;

	len = sizeof(type);
	result = getsockopt(sock, SOL_SOCKET, SO_TYPE, (void*)&type, &len);
	if (result) {
		safe_snprintf(error, errlen, "%d getting socket option type (%d)"
		              , SOCKET_ERRNO, SO_TYPE);
		return result;
	}

	/* Set user defined socket options */
	iniFileName(cfgfile, sizeof(cfgfile), cfg->ctrl_dir, "sockopts.ini");
	if ((fp = iniOpenFile(cfgfile, FALSE)) == NULL) {
		int optval = 1;
#if defined(IPPROTO_IPV6) && defined(IPV6_V6ONLY)
		// Set the only sane choice...
		setsockopt(sock, IPPROTO_IPV6, IPV6_V6ONLY, (void *)&optval, sizeof(optval));
#endif
		return 0;
	}
	list = iniReadFile(fp);
	fclose(fp);

	result = iniGetSocketOptions(list, ROOT_SECTION, sock, error, errlen);

	if (result == 0) {
		const char*     section = (type == SOCK_STREAM) ? "tcp":"udp";
		struct sockaddr sockaddr;
		socklen_t       len = sizeof(sockaddr);
		if (getsockname(sock, &sockaddr, &len) == 0 && sockaddr.sa_family == PF_UNIX)
			section = "unix";
		result = iniGetSocketOptions(list, section, sock, error, errlen);
	}
	if (result == 0 && protocol != NULL && *protocol != 0)
		result = iniGetSocketOptions(list, protocol, sock, error, errlen);

	iniFreeStringList(list);

	return result;
}

const char *const sbbs_tls_policy_names[POLICY_COUNT] = {
	"min_version", "max_version", "max_certificate_chain_size", "require_ems",
	"middlebox_compatibility", "server_cipher_preference"
};

int sbbs_tls_policy_field_index(const char *name, bool server)
{
	for (int i = 0; i < (server ? POLICY_COUNT : POLICY_SERVER_PREFERENCE); i++)
		if (strcmp(name, sbbs_tls_policy_names[i]) == 0)
			return i;
	return -1;
}

bool sbbs_tls_set_policy_field(struct xp_tls_policy *policy, int field, int value)
{
	switch (field) {
		case POLICY_MIN:
		case POLICY_MAX:
			if (value != 102 && value != 103)
				return false;
			if (field == POLICY_MIN)
				policy->min_version = value == 102 ? XP_TLS_VERSION_1_2 : XP_TLS_VERSION_1_3;
			else
				policy->max_version = value == 102 ? XP_TLS_VERSION_1_2 : XP_TLS_VERSION_1_3;
			break;
		case POLICY_CHAIN: policy->max_certificate_chain_size = value; break;
		case POLICY_EMS: policy->require_ems = value; break;
		case POLICY_MIDDLEBOX: policy->middlebox_compatibility = value; break;
		case POLICY_SERVER_PREFERENCE: policy->server_cipher_preference = value; break;
		default: return false;
	}
	return true;
}

static bool read_policy_field(struct xp_tls_policy *policy, bool server, const named_string_t *pair)
{
	int field = sbbs_tls_policy_field_index(pair->name, server);
	if (field < 0)
		return false;
	if (field >= POLICY_EMS) {
		if (!stricmp(pair->value, "true") || !strcmp(pair->value, "1"))
			return sbbs_tls_set_policy_field(policy, field, 1);
		if (!stricmp(pair->value, "false") || !strcmp(pair->value, "0"))
			return sbbs_tls_set_policy_field(policy, field, 0);
		return false;
	}
	char *end;
	long number = strtol(pair->value, &end, 10);
	return end != pair->value && !*end && number > 0 && number <= 0xffffff
	    && sbbs_tls_set_policy_field(policy, field, (int)number);
}

static bool read_policy_section(str_list_t ini, const char *section,
    struct xp_tls_policy *policy, bool server, char *error, size_t errlen)
{
	named_string_t **items = iniGetNamedStringList(ini, section);
	for (size_t i = 0; items && items[i]; ++i) {
		if (!read_policy_field(policy, server, items[i])) {
			safe_snprintf(error, errlen, "Invalid sockopts.ini [%s] setting: %s", section, items[i]->name);
			iniFreeNamedStringList(items);
			return false;
		}
	}
	iniFreeNamedStringList(items);
	return true;
}

/* Socket creation can precede connect(), STARTTLS or selection of a mail
 * relay. Resolve TLS policy separately from the OS socket options above. */
bool sbbs_get_tls_policy(const scfg_t *cfg, bool server, const char *host,
    struct xp_tls_policy *policy, char *error, size_t errlen)
{
	*policy = xp_tls_get_default_policy(server);
	if (!cfg || !cfg->ctrl_dir[0])
		return true;

	char path[MAX_PATH + 1];
	iniFileName(path, sizeof path, cfg->ctrl_dir, "sockopts.ini");
	FILE *fp = iniOpenFile(path, false);
	if (!fp && !fexist(path))
		return true;
	str_list_t ini = fp ? iniReadFile(fp) : NULL;
	bool ok = ini && !ferror(fp);
	if (fp)
		iniCloseFile(fp);
	if (!ok) {
		iniFreeStringList(ini);
		safe_snprintf(error, errlen, "Cannot read %s", path);
		return false;
	}

	const char *section = server ? "tls_server" : "tls_client";
	ok = read_policy_section(ini, section, policy, server, error, errlen);
	/* Match the supplied name, never reverse DNS. Layer wildcard sections
	 * in file order, then the exact host last. */
	if (ok && !server && host && *host) {
		static const char prefix[] = "tls_client:";
		str_list_t sections = iniGetSectionList(ini, prefix);
		const char *exact = NULL;
		for (size_t i = 0; ok && sections && sections[i]; ++i) {
			const char *pattern = sections[i] + sizeof(prefix) - 1;
			if (!stricmp(host, pattern))
				exact = sections[i];
			else if (strpbrk(pattern, "*?") && wildmatchi(host, pattern, false))
				ok = read_policy_section(ini, sections[i], policy, false, error, errlen);
		}
		if (ok && exact)
			ok = read_policy_section(ini, exact, policy, false, error, errlen);
		strListFree(&sections);
	}
	iniFreeStringList(ini);
	if (ok && !xp_tls_policy_valid(policy)) {
		safe_snprintf(error, errlen, "Invalid sockopts.ini [%s] TLS policy or version range", section);
		return false;
	}
	return ok;
}
