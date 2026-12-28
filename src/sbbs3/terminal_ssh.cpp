#include "terminal_ssh.h"
#ifdef WITHOUT_DEUCESSH
unsigned terminal_ssh_configure(scfg_t *)
{
	return 0;
}
#else
#include "ssh_legacy.h"
#include "../ssh/deucessh-algorithms.h"
#include "../xptls/xp_keyset.h"
#include "../xptls/xp_keyset_lock.h"
#include "genwrap.h"
#include <atomic>
#include <climits>
#include <new>
#ifndef _WIN32
#include <netinet/tcp.h>
#endif

extern "C" int lprintf(int level, const char *fmt, ...);

struct terminal_ssh_transport {
	SOCKET socket = INVALID_SOCKET;
	dssh_session session = nullptr;
	bool allow_bare_lf = false;
	const char *line_error = nullptr;
	std::atomic<uint64_t> deadline{0};
	std::atomic<uint64_t> expired_deadline{0};
};

static int transfer(uint8_t *buf, size_t len, dssh_session session, terminal_ssh_transport *transport, bool write)
{
	const size_t requested = len;
	while (len) {
		if (dssh_session_is_terminated(session))
			return DSSH_ERROR_TERMINATED;
		uint64_t deadline = transport->deadline.load();
		if (deadline && xp_timer64() >= deadline) {
			transport->expired_deadline = deadline;
			return DSSH_ERROR_TIMEOUT;
		}
		SOCKET sock = transport->socket;
		if (!(write ? socket_writable(sock, 100) : socket_readable(sock, 100)))
			continue;
		int count = len > INT_MAX ? INT_MAX : (int)len;
		int rc = write ? sendsocket(sock, (const char *)buf, count) : recv(sock, (char *)buf, count, 0);
		if (rc < 0 && (SOCKET_ERRNO == EINTR || SOCKET_ERRNO == EAGAIN || SOCKET_ERRNO == EWOULDBLOCK))
			continue;
		if (rc == 0 && !write && len == requested && !dssh_session_is_terminated(session))
			return DSSH_ERROR_CLOSED;
		if (rc <= 0)
			return DSSH_ERROR_TERMINATED;
		buf += rc;
		len -= rc;
	}
	return 0;
}

static int send_bytes(uint8_t *buf, size_t len, dssh_session session, void *data)
{
	return transfer(buf, len, session, static_cast<terminal_ssh_transport *>(data), true);
}

static int receive_bytes(uint8_t *buf, size_t len, dssh_session session, void *data)
{
	return transfer(buf, len, session, static_cast<terminal_ssh_transport *>(data), false);
}

// Only the version exchange is line-oriented. Leave any following packet bytes on the socket.
static int receive_line(uint8_t *buf, size_t capacity, size_t *received, dssh_session session, void *data)
{
	auto transport = static_cast<terminal_ssh_transport *>(data);
	*received = 0;
	size_t used = 0;
	while (used < capacity) {
		uint8_t ch;
		int status = receive_bytes(&ch, 1, session, data);
		if (status == DSSH_ERROR_CLOSED && used != 0)
			return DSSH_ERROR_TERMINATED;
		if (status != 0)
			return status;
		const bool after_cr = used && buf[used - 1] == '\r';
		if (after_cr && ch != '\n') {
			transport->line_error = "CR not followed by LF in a peer identification or preamble line";
			return DSSH_ERROR_PARSE;
		}
		if (ch == '\n' && !after_cr) {
			if (!transport->allow_bare_lf) {
				transport->line_error = "bare LF in a peer identification or preamble line";
				return DSSH_ERROR_PARSE;
			}
			if (capacity - used < 2)
				return DSSH_ERROR_TOOLONG;
			buf[used++] = '\r';
		}
		buf[used++] = ch;
		if (ch == '\n') {
			*received = used;
			return 0;
		}
	}
	return DSSH_ERROR_TOOLONG;
}

static int key_password(void *data, void *out, size_t capacity, size_t *len)
{
	const char *password = static_cast<scfg_t *>(data)->sys_pass;
	*len = strlen(password);
	if (!*len)
		return XP_CRYPTO_ERR_AUTHORIZATION;
	if (out) {
		if (*len > capacity)
			return XP_CRYPTO_ERR_BUFFER_TOO_SMALL;
		memcpy(out, password, *len);
	}
	return XP_CRYPTO_OK;
}

static int pem_password(char *buf, int capacity, int, void *data)
{
	size_t len;
	return capacity > 0 && key_password(data, buf, capacity, &len) == XP_CRYPTO_OK ? (int)len : 0;
}

/* Distinguish a missing key from an inaccessible or non-regular file. */
static int regular_file(const char *path)
{
	struct stat st;
#ifdef _WIN32
	int rc = stat(path, &st);
#else
	int rc = lstat(path, &st);
#endif
	if (rc < 0)
		return errno == ENOENT ? 0 : -1;
	return (st.st_mode & S_IFMT) == S_IFREG ? 1 : -1;
}

static int prepare_host_key(scfg_t *cfg, const char *path, const xp_key_spec &spec, bool &migration_failed)
{
	int active = regular_file(path);
	if (active != 0)
		return active > 0 ? XP_CRYPTO_OK : XP_CRYPTO_ERR_IO;
	xp_keyset_config store{};
	store.path = path;
	store.mode = XP_KEYSET_CREATE;
	store.format = XP_KEYSET_FORMAT_PKCS8_PEM;
	store.password = key_password;
	store.password_context = cfg;
	if (spec.algorithm == XP_KEY_RSA) {
		char legacy[sizeof(cfg->ctrl_dir) + sizeof("cryptlib.key")];
		snprintf(legacy, sizeof(legacy), "%scryptlib.key", cfg->ctrl_dir);
		char archive[sizeof(legacy) + sizeof(".cryptlib")];
		snprintf(archive, sizeof(archive), "%s.cryptlib", legacy);
		int archived = regular_file(archive);
		if (archived < 0)
			return XP_CRYPTO_ERR_IO;
		/* An archive marks a completed import, even if an older server recreates the source. */
		int source = archived ? 0 : regular_file(legacy);
		if (source < 0)
			return XP_CRYPTO_ERR_IO;
		if (source) {
			int status = xp_keyset_migrate(&store, legacy, "ssh_server", "default");
			/* A concurrent startup may have already published the RSA PEM. */
			if ((status == XP_CRYPTO_ERR_CONFLICT || status == XP_CRYPTO_ERR_NOT_FOUND) && regular_file(path) > 0)
				return XP_CRYPTO_OK;
			if (status != XP_CRYPTO_ERR_NOT_FOUND) {
				migration_failed = status != XP_CRYPTO_OK;
				return status;
			}
		}
	}
	xp_key_t key = nullptr;
	int status = xp_key_generate(&key, &spec);
	if (status == XP_CRYPTO_OK)
		status = xp_keyset_store_identity(&store, "default", key, nullptr, 0, false);
	xp_key_release(key);
	return status == XP_CRYPTO_ERR_CONFLICT ? XP_CRYPTO_OK : status;
}

static int load_host_key(scfg_t *cfg, const char *path, const xp_key_spec &spec, unsigned &rsa_bits,
    FILE **lock, bool &migration_failed)
{
	int status = prepare_host_key(cfg, path, spec, migration_failed);
	if (status == XP_CRYPTO_OK)
		status = xp_keyset_writer_lock(path, lock);
	if (status != XP_CRYPTO_OK)
		return status;
	if (spec.algorithm == XP_KEY_ED25519)
		return dssh_ed25519_load_key_file(path, pem_password, cfg) == 0 ? XP_CRYPTO_OK : XP_CRYPTO_ERR;
	xp_key_t key = nullptr;
	xp_key_info info{};
	status = xp_key_load_private_pem_file(&key, path, cfg->sys_pass);
	if (status == XP_CRYPTO_OK)
		status = xp_key_get_info(key, &info);
	if (status == XP_CRYPTO_OK && info.spec.algorithm != XP_KEY_RSA)
		status = XP_CRYPTO_ERR_FORMAT;
	if (status == XP_CRYPTO_OK && ssh_legacy_set_host_key(key) != 0)
		status = XP_CRYPTO_ERR;
	xp_key_release(key);
	if (status != XP_CRYPTO_OK)
		return status;
	if (dssh_rsa_sha2_512_load_key_file(path, pem_password, cfg) != 0
	    || dssh_rsa_sha2_256_load_key_file(path, pem_password, cfg) != 0)
		return XP_CRYPTO_ERR;
	rsa_bits = info.spec.bits;
	return XP_CRYPTO_OK;
}

unsigned terminal_ssh_configure(scfg_t *cfg)
{
	static unsigned loaded_bits;
	static char loaded_dir[sizeof(cfg->ctrl_dir)];
	if (*loaded_dir)
		return strcmp(cfg->ctrl_dir, loaded_dir) == 0 ? loaded_bits : 0;
	static const bool registered = dssh_transport_set_version("Synchronet", nullptr) == 0
	    && dssh_transport_set_callbacks(send_bytes, receive_bytes, receive_line, nullptr) == 0
	    && dssh_register_mlkem768x25519_sha256() == 0 && dssh_register_sntrup761x25519_sha512() == 0
	    && dssh_register_curve25519_sha256() == 0 && dssh_register_dh_group14_sha256() == 0
	    && dssh_register_ssh_ed25519() == 0
	    && dssh_register_rsa_sha2_512() == 0 && dssh_register_rsa_sha2_256() == 0
	    && dssh_register_aead_aes_256_gcm() == 0 && dssh_register_aes256_ctr() == 0
	    && dssh_register_hmac_sha2_256() == 0 && dssh_register_hmac_sha2_512() == 0
	    && dssh_register_none_comp() == 0 && ssh_legacy_register() == 0;
	if (!registered)
		return 0;
	char rsa[sizeof(cfg->ctrl_dir) + sizeof("ssh_host_rsa.pem")];
	char ed[sizeof(cfg->ctrl_dir) + sizeof("ssh_host_ed25519.pem")];
	snprintf(rsa, sizeof(rsa), "%sssh_host_rsa.pem", cfg->ctrl_dir);
	snprintf(ed, sizeof(ed), "%sssh_host_ed25519.pem", cfg->ctrl_dir);
	const struct {
		const char *path;
		xp_key_spec spec;
	} keys[] = {{rsa, {XP_KEY_RSA, 3072, XP_KEY_CURVE_NONE}}, {ed, {XP_KEY_ED25519, 0, XP_KEY_CURVE_NONE}}};
	uint64_t until = xp_timer64() + 5000;
	bool waiting = false;
	for (;;) {
		/* Verify the existing identity before generating its missing companion. Hold
		 * both locks across the loads so a password change cannot split the pair. */
		unsigned index = regular_file(rsa) == 0 && regular_file(ed) != 0 ? 1 : 0;
		FILE *first = nullptr, *second = nullptr;
		bool migration_failed = false;
		int status = load_host_key(cfg, keys[index].path, keys[index].spec, loaded_bits, &first, migration_failed);
		if (status == XP_CRYPTO_OK) {
			index = 1 - index;
			status = load_host_key(cfg, keys[index].path, keys[index].spec, loaded_bits, &second, migration_failed);
		}
		if (second)
			fclose(second);
		if (first)
			fclose(first);
		if (status == XP_CRYPTO_OK)
			break;
		if (status != XP_CRYPTO_ERR_BUSY || xp_timer64() >= until) {
			if (migration_failed)
				lprintf(LOG_WARNING, "Cannot migrate SSH host key from %scryptlib.key to %s: %s",
				    cfg->ctrl_dir, rsa, xp_crypto_status_string(status));
			else
				lprintf(LOG_WARNING, "Cannot load SSH host key %s: %s", keys[index].path, xp_crypto_status_string(status));
			return 0;
		}
		if (!waiting)
			lprintf(LOG_INFO, "Waiting for SSH host key lock on %s", keys[index].path);
		waiting = true;
		SLEEP(50);
	}
	strcpy(loaded_dir, cfg->ctrl_dir);
	return loaded_bits;
}

static void terminate_transport(dssh_session, void *data)
{
	auto transport = static_cast<terminal_ssh_transport *>(data);
	shutdown(transport->socket, SHUT_RDWR);
}

terminal_ssh_transport_t terminal_ssh_create(SOCKET sock, unsigned timeout_seconds, bool allow_bare_lf)
{
	auto transport = new(std::nothrow) terminal_ssh_transport;
	if (!transport)
		return nullptr;
	transport->allow_bare_lf = allow_bare_lf;
	transport->socket = socket_duplicate(sock);
	ulong nonblocking = 1;
	if (transport->socket != INVALID_SOCKET && ioctlsocket(transport->socket, FIONBIO, &nonblocking) == 0) {
		int nodelay = 1;
		setsockopt(transport->socket, IPPROTO_TCP, TCP_NODELAY, (const char *)&nodelay, sizeof(nodelay));
		transport->deadline = xp_timer64() + (uint64_t)(timeout_seconds ? timeout_seconds : 10) * 1000;
		transport->session = dssh_session_init(false, 0);
		if (transport->session
		    && dssh_session_set_cbdata(transport->session, transport, transport, transport, transport) == 0
		    && dssh_session_set_terminate_cb(transport->session, terminate_transport, transport) == 0)
			return transport;
	}
	terminal_ssh_free(transport);
	return nullptr;
}

dssh_session terminal_ssh_session(terminal_ssh_transport_t transport)
{
	return transport->session;
}

const char *terminal_ssh_strerror(terminal_ssh_transport_t transport, int status)
{
	return transport->line_error ? transport->line_error : dssh_strerror(status);
}

void terminal_ssh_set_deadline(terminal_ssh_transport_t transport, uint64_t deadline)
{
	transport->deadline = deadline;
}

bool terminal_ssh_timed_out(terminal_ssh_transport_t transport, uint64_t deadline)
{
	return deadline != 0 && transport->expired_deadline == deadline;
}

void terminal_ssh_free(terminal_ssh_transport_t transport)
{
	if (!transport)
		return;
	if (transport->session)
		dssh_session_cleanup(transport->session);
	if (transport->socket != INVALID_SOCKET)
		closesocket(transport->socket);
	delete transport;
}
#endif
