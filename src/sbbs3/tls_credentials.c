#include "tls_credentials.h"
#include "keyset_migration.h"

int lprintf(int level, const char *fmt, ...);

static int keyset_password(void *context, void *out, size_t capacity, size_t *len)
{
	const scfg_t *cfg = context;
	*len = strlen(cfg->sys_pass);
	if (out != NULL) {
		if (capacity < *len)
			return XP_CRYPTO_ERR_BUFFER_TOO_SMALL;
		memcpy(out, cfg->sys_pass, *len);
	}
	return *len ? XP_CRYPTO_OK : XP_CRYPTO_ERR_AUTHORIZATION;
}

static int create_identity(const scfg_t *cfg, const struct xp_keyset_config *store, const char *label)
{
	const char *host = cfg->sys_inetaddr;
	char email[sizeof(cfg->sys_inetaddr) + sizeof("sysop@")];
	snprintf(email, sizeof(email), "sysop@%s", host);
	struct xp_ca_issue_request request = {0};
	request.subject.common_name = host;
	request.subject.dns_names = &host;
	request.subject.dns_name_count = 1;
	request.subject.organization = cfg->sys_name[0] ? cfg->sys_name : NULL;
	request.subject.country = "ZZ";
	request.subject.email_address = email;
	request.policy.path_length = -1;
	request.policy.key_usage = XP_CA_KEY_USE_SIGN | XP_CA_KEY_USE_KEY_ENCIPHERMENT;
	request.policy.extended_key_usage = XP_CA_EKU_SERVER_AUTH;
	request.policy.basic_constraints_critical = true;
	request.policy.key_usage_critical = true;
	request.not_before = time(NULL);
	if (request.not_before == (time_t)-1)
		return XP_CRYPTO_ERR;
	int64_t expiry = (int64_t)request.not_before + INT64_C(3650) * 86400;
	request.not_after = (sizeof(time_t) == 4 && expiry > INT32_MAX)
	    ? INT32_MAX : (time_t)expiry;

	const struct xp_key_spec spec = {XP_KEY_RSA, 2048, XP_KEY_CURVE_NONE};
	xp_key_t key = NULL;
	xp_ca_cert_t cert = NULL;
	int status = xp_key_generate(&key, &spec);
	if (status == XP_CRYPTO_OK)
		status = xp_ca_cert_create_self_signed(&cert, key, &request);
	if (status == XP_CRYPTO_OK)
		status = xp_keyset_create_identity(store, label, key, &cert, 1);
	xp_ca_cert_free(cert);
	xp_key_release(key);
	return status;
}

static int load_credentials(xp_tls_server_credentials_t *out, scfg_t *cfg, bool allow_create)
{
	if (out == NULL)
		return XP_CRYPTO_ERR_INVALID;
	*out = NULL;
	if (cfg == NULL)
		return XP_CRYPTO_ERR_INVALID;
	char path[sizeof(cfg->ctrl_dir) + sizeof("tls.keys")];
	char previous[sizeof(cfg->ctrl_dir) + sizeof("ssl.cert")];
	snprintf(path, sizeof(path), "%stls.keys", cfg->ctrl_dir);
	snprintf(previous, sizeof(previous), "%sssl.cert", cfg->ctrl_dir);
	struct xp_keyset_config store = {
		.path = path,
		.mode = XP_KEYSET_READ_ONLY,
		.password = keyset_password,
		.password_context = cfg,
	};
	const char *label = "tls";
	xp_keyset_t set = NULL;
	int status = sbbs_open_keyset(&set, &store, previous, "ssl_cert", label);
	if (status == XP_CRYPTO_OK && keyset_file_status(previous) == XP_CRYPTO_OK)
		lprintf(LOG_WARNING, "Using %s; ignoring legacy TLS keyset %s", path, previous);
	if (status == XP_CRYPTO_ERR_NOT_FOUND && allow_create && cfg->create_self_signed_cert) {
		store.mode = XP_KEYSET_CREATE;
		status = create_identity(cfg, &store, label);
		if (status == XP_CRYPTO_OK || status == XP_CRYPTO_ERR_CONFLICT) {
			store.mode = XP_KEYSET_READ_ONLY;
			status = xp_keyset_open(&set, &store);
		}
	}
	if (status == XP_CRYPTO_ERR_BUSY) {
		/* A concurrent writer may already have published the complete store. */
		store.mode = XP_KEYSET_READ_ONLY;
		status = xp_keyset_open(&set, &store);
		if (status == XP_CRYPTO_ERR_NOT_FOUND)
			status = XP_CRYPTO_ERR_BUSY;
	}
	if (status != XP_CRYPTO_OK)
		return status;
	xp_key_t key = NULL;
	xp_ca_cert_t *chain = NULL;
	size_t count = 0;
	status = xp_keyset_get_private_key(&key, set, label);
	if (status == XP_CRYPTO_OK)
		status = xp_keyset_get_certificate_chain(&chain, &count, set, label);
	xp_keyset_close(set);
	if (status == XP_CRYPTO_OK)
		status = xp_tls_server_credentials_create(out, chain, count, key);
	xp_ca_cert_chain_free(chain, count);
	xp_key_release(key);
	return status;
}

int sbbs_load_tls_credentials(xp_tls_server_credentials_t *out, scfg_t *cfg)
{
	return load_credentials(out, cfg, true);
}

int sbbs_refresh_tls_credentials(xp_tls_server_credentials_t *current, scfg_t *cfg)
{
	if (current == NULL)
		return XP_CRYPTO_ERR_INVALID;
	xp_tls_server_credentials_t next = NULL;
	int status = load_credentials(&next, cfg, *current == NULL);
	if (status == XP_CRYPTO_OK) {
		xp_tls_server_credentials_release(*current);
		*current = next;
	}
	return status;
}
