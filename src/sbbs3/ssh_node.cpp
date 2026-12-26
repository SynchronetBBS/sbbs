#include "sbbs.h"
#ifdef WITHOUT_DEUCESSH
bool sbbs_t::init_ssh() { return false; }
bool sbbs_t::answer_ssh() { return false; }
bool sbbs_t::drain_ssh(int) { return true; }
bool sbbs_t::close_ssh_shell(bool) { return false; }
void sbbs_t::stop_ssh() {}
void sbbs_t::free_ssh() {}
int sbbs_t::ssh_write(const uint8_t *, size_t) { return -1; }
int sbbs_t::ssh_read(uint8_t *, size_t, bool &) { return 0; }
bool sbbs_t::write_sftp_channel(const uint8_t *, size_t) { return false; }
#else
#include <chrono>
#include <mutex>
#include <system_error>
#include <thread>
#include "terminal_ssh.h"
#include "ssh_userkey.h"
#include "../ssh/deucessh-auth.h"
#include "../ssh/deucessh-conn.h"

struct ssh_node {
	terminal_ssh_transport_t transport = nullptr;
	dssh_session session = nullptr;
	std::atomic<dssh_channel> shell{nullptr}, sftp{nullptr};
	std::thread acceptor;
	std::mutex shell_read;
	std::timed_mutex shell_write;
	unsigned node_number = 0;
	int error_level = LOG_WARNING;
	unsigned account = 0;
	bool allow_sftp = false;
	bool primary_channel_accepted = false;
};

static dssh_log_action log_ssh_record(const dssh_log_record *record, void *data)
{
	const auto *node = static_cast<const ssh_node *>(data);
	int level = LOG_ERR;
	if (record->level == DSSH_LOG_DEBUG)
		level = LOG_DEBUG;
	else if (record->level == DSSH_LOG_WARNING)
		level = LOG_WARNING;
	// DeuceSSH reports programming errors as CRITICAL. Keep those at LOG_ERR.
	if (record->level != DSSH_LOG_CRITICAL)
		level = MAX(level, node->error_level);

	// Peer debug and disconnect messages can contain arbitrary bytes.
	char message[DSSH_LOG_MESSAGE_MAX + 1];
	size_t len = record->message_len < sizeof(message) ? record->message_len : sizeof(message) - 1;
	for (size_t i = 0; i < len; ++i) {
		uint8_t c = record->message[i];
		message[i] = c >= ' ' && c <= '~' ? (char)c : '?';
	}
	message[len] = 0;
	lprintf(level, "Node %u DeuceSSH%s: %s", node->node_number,
	    record->source == DSSH_LOG_SOURCE_LIBRARY ? "" : " peer", message);
	return DSSH_LOG_LOCAL_ONLY;
}

bool sbbs_t::init_ssh()
{
	ssh = new(std::nothrow) ssh_node;
	if (!ssh)
		return false;
	const bool legacy = (startup->options & BBS_OPT_SSH_LEGACY_SHA1) != 0;
	ssh->transport = terminal_ssh_create(client_socket, startup->ssh_connect_timeout, legacy);
	if (!ssh->transport)
		return false;
	ssh->session = terminal_ssh_session(ssh->transport);
	ssh->node_number = cfg.node_num;
	ssh->error_level = startup->ssh_error_level;
	dssh_log_level level = startup->log_level >= LOG_DEBUG ? DSSH_LOG_DEBUG :
	    startup->log_level >= LOG_WARNING ? DSSH_LOG_WARNING :
	    startup->log_level >= LOG_ERR ? DSSH_LOG_ERROR : DSSH_LOG_CRITICAL;
	int log_status = dssh_session_set_log_cb(ssh->session, log_ssh_record, ssh);
	if (log_status == 0)
		log_status = dssh_session_set_log_level(ssh->session, level);
	if (log_status != 0)
		lprintf(LOG_WARNING, "Cannot configure SSH diagnostics: %s", dssh_strerror(log_status));
	if (!legacy || (startup->options & (BBS_OPT_NO_SSH_GROUP14 | BBS_OPT_SSH_PQ_KEX_ONLY))) {
		const char *kex[6];
		size_t count = 0;
		kex[count++] = "mlkem768x25519-sha256";
		kex[count++] = "sntrup761x25519-sha512";
		kex[count++] = "sntrup761x25519-sha512@openssh.com";
		if (!(startup->options & BBS_OPT_SSH_PQ_KEX_ONLY)) {
			kex[count++] = "curve25519-sha256";
			kex[count++] = "curve25519-sha256@libssh.org";
			if (!(startup->options & BBS_OPT_NO_SSH_GROUP14))
				kex[count++] = "diffie-hellman-group14-sha256";
		}
		int status = dssh_session_set_kex_filter(ssh->session, kex, count);
		if (status != 0) {
			lprintf(MAX(LOG_ERR, startup->ssh_error_level), "Cannot configure SSH key exchange: %s", dssh_strerror(status));
			return false;
		}
	}
	if (!legacy) {
		const char *keys[] = {"ssh-ed25519", "rsa-sha2-512", "rsa-sha2-256"};
		const char *macs[] = {"AEAD_AES_256_GCM", "hmac-sha2-256", "hmac-sha2-512"};
		int status = dssh_session_set_key_algo_filter(ssh->session, keys, sizeof(keys) / sizeof(keys[0]));
		if (status == 0 && !(startup->options & BBS_OPT_NO_SSH_HMAC))
			status = dssh_session_set_mac_filter(ssh->session, macs, sizeof(macs) / sizeof(macs[0]));
		if (status != 0) {
			lprintf(MAX(LOG_ERR, startup->ssh_error_level), "Cannot exclude SSH SHA-1 algorithms: %s", dssh_strerror(status));
			return false;
		}
	}
	if (startup->options & BBS_OPT_NO_SSH_HMAC) {
		// The RFC name selects both cipher and MAC. The OpenSSH name has an implicit MAC.
		const char *mac = "AEAD_AES_256_GCM";
		const char *ciphers[] = {mac, "aes256-gcm@openssh.com"};
		int status = dssh_session_set_enc_filter(ssh->session, ciphers, sizeof(ciphers) / sizeof(ciphers[0]));
		if (status == 0)
			status = dssh_session_set_mac_filter(ssh->session, &mac, 1);
		if (status != 0) {
			lprintf(MAX(LOG_ERR, startup->ssh_error_level), "Cannot configure SSH authenticated encryption: %s", dssh_strerror(status));
			return false;
		}
	}
	return true;
}

struct login_attempt {
	sbbs_t *bbs;
	unsigned failures;
	unsigned requests;
	terminal_ssh_transport_t transport;

	void reset_deadline() const
	{
		unsigned seconds = bbs->startup->max_login_inactivity;
		terminal_ssh_set_deadline(transport, seconds ? xp_timer64() + (uint64_t)seconds * 1000 : 0);
	}
};

static int auth_request(const uint8_t *name, size_t size, const uint8_t *method, size_t len, bool, void *data)
{
	auto attempt = static_cast<login_attempt *>(data);
	if (++attempt->requests > 16) {
		char id[LEN_NAME + 2];
		size_t copied = size < sizeof(id) ? size : sizeof(id) - 1;
		memcpy(id, name, copied);
		id[copied] = 0;
		attempt->bbs->lprintf(LOG_NOTICE, "SSH authentication request limit exceeded");
		attempt->bbs->badlogin(id, nullptr, "SSH", &attempt->bbs->client_addr);
		return DSSH_ERROR_TOOMANY;
	}
	if (attempt->failures >= 3)
		return DSSH_ERROR_TOOMANY;
	attempt->reset_deadline();
	// An invalid signature is rejected by DeuceSSH before auth_key is called.
	// Count the attempt here, then exempt unsigned public-key queries below.
	if (len != 4 || memcmp(method, "none", 4) != 0)
		++attempt->failures;
	return 0;
}

static int authorize(login_attempt *attempt, const uint8_t *username, size_t size,
    const uint8_t *password, size_t pwlen, const uint8_t *key, size_t keylen, bool final)
{
	sbbs_t *bbs = attempt->bbs;
	if (bbs->startup->options & BBS_OPT_SSH_ANYAUTH)
		return DSSH_AUTH_SUCCESS;
	char name[LEN_NAME + 2];
	if (size == 0 || size >= sizeof(name) || memchr(username, 0, size))
		return DSSH_AUTH_FAILURE;
	memcpy(name, username, size);
	name[size] = 0;
	const char *id = name + (*name == '*' || *name == '!');
	int number = *id ? find_login_id(&bbs->cfg, id) : -1;
	user_t user{};
	user.number = number > 0 ? number : 0;
	bool ok = false;
	if (number > 0 && getuserdat(&bbs->cfg, &user) == USER_SUCCESS && user_is_active(&user)) {
		if (key) {
			char path[sizeof(bbs->cfg.data_dir) + 32];
			snprintf(path, sizeof(path), "%suser/%04u.sshkeys", bbs->cfg.data_dir, user.number);
			FILE *file = fopen(path, "rb");
			if (file) {
				ok = ssh_userkey_authorized(file, key, keylen);
				fclose(file);
			}
		} else
			ok = pwlen == strlen(user.pass) && (!pwlen || strnicmp((const char *)password, user.pass, pwlen) == 0);
	} else if (number == 0 && strlen(id) < sizeof(bbs->rlogin_name))
		ok = true;  // The interactive registration path owns this unauthenticated name.
	if (!final) {
		bbs->lprintf(LOG_DEBUG, "SSH public key offer for '%s': %s", name, ok ? "accepted" : "declined");
		return ok ? DSSH_AUTH_SUCCESS : DSSH_AUTH_FAILURE;
	}
	if (!ok) {
		bbs->badlogin(id, nullptr, "SSH", &bbs->client_addr);
		return DSSH_AUTH_FAILURE;
	}
	bbs->parse_login(name);
	SAFECOPY(bbs->rlogin_name, number ? user.alias : id);
	bbs->useron = user;
	if (password && number)
		SAFECOPY(bbs->rlogin_pass, user.pass);
	if (!number)
		bbs->badlogin(id, nullptr, "SSH", &bbs->client_addr);
	return DSSH_AUTH_SUCCESS;
}

static int auth_password(const uint8_t *name, size_t size, const uint8_t *pw, size_t pwlen,
    dssh_bytes_result *, void *data)
{
	return authorize(static_cast<login_attempt *>(data), name, size, pw, pwlen, nullptr, 0, true);
}

static int auth_key(const uint8_t *name, size_t size, const char *, const uint8_t *key,
    size_t keylen, bool signed_request, void *data)
{
	auto attempt = static_cast<login_attempt *>(data);
	if (!signed_request)
		--attempt->failures;
	return authorize(attempt, name, size, nullptr, 0, key, keylen, signed_request);
}

static int accept_none(const uint8_t *, size_t, void *)
{
	return DSSH_AUTH_SUCCESS;
}

static int accept_pty(dssh_channel, const dssh_chan_params *, void *)
{
	return 0;
}

static int accept_shell(dssh_channel, const dssh_chan_params *, dssh_chan_accept_result *, void *)
{
	return 0;
}

static int accept_channel_open(void *data)
{
	const auto *state = static_cast<const ssh_node *>(data);
	if (!state->primary_channel_accepted)
		return 0;
	// A primary shell can host one SFTP subsystem at a time.
	return state->allow_sftp && state->shell.load() && !state->sftp.load()
	    ? 0 : DSSH_ERROR_REJECTED;
}

static int accept_sftp(dssh_channel, const dssh_chan_params *params, dssh_chan_accept_result *, void *data)
{
	auto state = static_cast<ssh_node *>(data);
	// The shell may have closed since the channel open was approved.
	return state->allow_sftp && accept_channel_open(data) == 0
	    && params->subsystem && strcmp(params->subsystem, "sftp") == 0
	    ? 0 : DSSH_ERROR_REJECTED;
}

static void accept_additional(ssh_node *state)
{
	dssh_chan_accept_cbs cbs{};
	cbs.subsystem = accept_sftp;
	cbs.cbdata = state;
	while (!dssh_session_is_terminated(state->session)) {
		dssh_channel ch;
		int status = dssh_chan_accept_ex(state->session, &cbs, -1, &ch);
		if (status != 0) {
			if (status != DSSH_ERROR_TERMINATED)
				lprintf(MAX(LOG_ERR, state->error_level), "Node %u SSH accepting additional channel failed: %s",
				    state->node_number, dssh_strerror(status));
			// A setup timeout closes just the pending channel.
			if (status == DSSH_ERROR_TIMEOUT)
				continue;
			break;
		}
		state->sftp.store(ch);
	}
}

bool sbbs_t::answer_ssh()
{
	login_attempt attempt{this, 0, 0, ssh->transport};
	dssh_auth_server_cbs auth{};
	auth.methods_str = "publickey,password";
	auth.password_cb = auth_password;
	auth.publickey_cb = auth_key;
	auth.request_cb = auth_request;
	if (startup->options & BBS_OPT_SSH_ANYAUTH)
		auth.none_cb = accept_none;
	auth.cbdata = &attempt;
	int status = dssh_transport_handshake(ssh->session);
	if (!status) {
		lprintf(LOG_DEBUG, "SSH negotiated key exchange %s, host key %s",
		    dssh_transport_get_kex_name(ssh->session), dssh_transport_get_hostkey_name(ssh->session));
		attempt.reset_deadline();
		status = dssh_auth_server(ssh->session, &auth, nullptr, nullptr);
	}
	unsigned channel_timeout = (startup->ssh_connect_timeout ? startup->ssh_connect_timeout : 10) * 1000;
	uint64_t channel_deadline = xp_timer64() + channel_timeout;
	if (!status)
		status = dssh_session_set_channel_open_cb(ssh->session, accept_channel_open, ssh);
	if (!status) {
		terminal_ssh_set_deadline(ssh->transport, channel_deadline);
		status = dssh_session_start(ssh->session);
	}
	if (status) {
		lprintf(MAX(LOG_NOTICE, startup->ssh_error_level), "SSH session establishment failed: %s",
		    terminal_ssh_strerror(ssh->transport, status));
		return false;
	}
	ssh->account = useron.number;
	sftp_user.number = useron.number;
	ssh->allow_sftp = ssh->account && (startup->options & BBS_OPT_ALLOW_SFTP) && !(startup->options & BBS_OPT_SSH_ANYAUTH);
	dssh_chan_accept_cbs cbs{};
	cbs.shell = accept_shell;
	cbs.pty_req = accept_pty;
	cbs.subsystem = accept_sftp;
	cbs.cbdata = ssh;
	dssh_channel ch;
	status = dssh_chan_accept_ex(ssh->session, &cbs, channel_timeout, &ch);
	if (status != 0) {
		// A transport timeout can stop the session while accept is waiting for channel setup.
		if (status == DSSH_ERROR_TIMEOUT ||
		    (status == DSSH_ERROR_TERMINATED && terminal_ssh_timed_out(ssh->transport, channel_deadline)))
			lprintf(LOG_INFO, "SSH [%s] TIMEOUT waiting for channel type", client_ipaddr);
		else if (status == DSSH_ERROR_TERMINATED)
			lprintf(LOG_DEBUG, "SSH [%s] Channel setup ended before a shell or subsystem was accepted", client_ipaddr);
		else
			lprintf(MAX(LOG_ERR, startup->ssh_error_level), "SSH [%s] Channel setup failed: %s",
			    client_ipaddr, dssh_strerror(status));
		return false;
	}
	ssh->primary_channel_accepted = true;
	if (dssh_chan_get_type(ch) == DSSH_CHAN_SUBSYSTEM) {
		ssh->sftp = ch;
		term_output_disabled = true;
		if (!init_sftp())
			return false;
	} else {
		const dssh_chan_params *pty = dssh_chan_get_pty(ch);
		if (pty) {
			if (pty->rows >= TERM_ROWS_MIN && pty->rows <= TERM_ROWS_MAX)
				term->rows = pty->rows;
			if (pty->cols >= TERM_COLS_MIN && pty->cols <= TERM_COLS_MAX)
				term->cols = pty->cols;
			if (pty->term)
				SAFECOPY(terminal, pty->term);
		}
		ssh->shell = ch;
	}
	terminal_ssh_set_deadline(ssh->transport, 0);
	try {
		ssh->acceptor = std::thread(accept_additional, ssh);
	} catch (const std::system_error &) {
		return false;
	}
	return true;
}

bool sbbs_t::drain_ssh(int timeout)
{
	if (!ssh)
		return true;
	uint64_t deadline = xp_timer64() + timeout;
	std::unique_lock<std::timed_mutex> lock(ssh->shell_write, std::defer_lock);
	if (!lock.try_lock_for(std::chrono::milliseconds(timeout)))
		return false;
	uint64_t now = xp_timer64();
	timeout = now < deadline ? (int)(deadline - now) : 0;
	dssh_channel shell = ssh->shell.load();
	return !shell || (dssh_chan_poll(shell, DSSH_POLL_DRAINED, timeout) == DSSH_POLL_DRAINED
	    && !dssh_session_is_terminated(ssh->session));
}

// Return true if the input thread should continue serving an existing subsystem.
bool sbbs_t::close_ssh_shell(bool keep_sftp)
{
	if (!ssh || !ssh->session || dssh_session_is_terminated(ssh->session))
		return false;
	dssh_channel shell = ssh->shell.exchange(nullptr);
	if (!shell)
		return false;
	keep_sftp = keep_sftp && ssh->sftp.load() && useron.number == ssh->account;
	// No new caller can acquire this handle. Finish any operation that
	// already has it before sending exit status, EOF and channel close.
	uint64_t deadline = xp_timer64() + 1000;
	terminal_ssh_set_deadline(ssh->transport, deadline);
	{
		std::lock_guard<std::mutex> reader(ssh->shell_read);
		std::lock_guard<std::timed_mutex> writer(ssh->shell_write);
		dssh_chan_set_close_linger(shell, 0);
		dssh_chan_close(shell, 0);
	}
	if (keep_sftp && !dssh_session_is_terminated(ssh->session)) {
		// The close deadline applies to the entire transport, including SFTP.
		terminal_ssh_set_deadline(ssh->transport, 0);
		return true;
	}
	while (!dssh_session_is_terminated(ssh->session) && xp_timer64() < deadline)
		SLEEP(10);
	return false;
}

void sbbs_t::stop_ssh()
{
	if (ssh && ssh->session)
		dssh_session_terminate(ssh->session);
}

void sbbs_t::free_ssh()
{
	if (ssh) {
		stop_ssh();
		if (ssh->acceptor.joinable())
			ssh->acceptor.join();
		terminal_ssh_free(ssh->transport);
		delete ssh;
		ssh = nullptr;
	}
}

int sbbs_t::ssh_write(const uint8_t *bytes, size_t len)
{
	if (!ssh)
		return (int)len;
	std::lock_guard<std::timed_mutex> lock(ssh->shell_write);
	dssh_channel ch = ssh->shell.load();
	if (!ch)
		return (int)len; // Pre-login banners and SFTP sessions have no terminal.
	int rc = (int)dssh_chan_write(ch, 0, bytes, len);
	if (rc == DSSH_ERROR_NOMORE) {
		dssh_chan_poll(ch, DSSH_POLL_WRITE, 100);
		return 0;
	}
	return rc;
}

bool sbbs_t::write_sftp_channel(const uint8_t *bytes, size_t len)
{
	dssh_channel ch = ssh->sftp.load();
	uint64_t deadline = xp_timer64() + 5000;
	while (len) {
		int64_t n = dssh_chan_write(ch, 0, bytes, len);
		if (n == DSSH_ERROR_NOMORE && xp_timer64() < deadline) {
			dssh_chan_poll(ch, DSSH_POLL_WRITE, 100);
			continue;
		}
		if (n <= 0)
			return false;
		bytes += n;
		len -= n;
		deadline = xp_timer64() + 5000;
	}
	return true;
}

/* Return terminal bytes, zero on closure, or -1 to continue waiting. */
int sbbs_t::ssh_read(uint8_t *buf, size_t len, bool &activity)
{
	dssh_channel sftp = ssh->sftp.load();
	if (sftp) {
		int64_t n = dssh_chan_read(sftp, 0, buf, len);
		if (n > 0 && useron.number == ssh->account && init_sftp()) {
			SFTPS_OUTCOME_DECL(out, 256);
			activity = true;
			if (!sftps_recv(sftp_state, buf, n, out)) {
				lprintf(LOG_NOTICE, "SFTP receive failed: %s", out->estr);
				n = 0;
			}
		} else if (n > 0)
			n = 0;
		if (n <= 0 && n != DSSH_ERROR_NOMORE) {
			sftp_end();
			dssh_chan_close(sftp, 0);
			ssh->sftp = nullptr;
			if (!ssh->shell.load())
				return 0;
			sftp = nullptr;
		}
	}
	std::lock_guard<std::mutex> lock(ssh->shell_read);
	dssh_channel shell = ssh->shell.load();
	if (!shell && !sftp)
		return 0;
	if (shell) {
		int64_t n = dssh_chan_read(shell, 0, buf, len);
		if (n != DSSH_ERROR_NOMORE)
			return n > 0 ? (int)n : 0;
	}
	if (!activity)
		dssh_chan_poll(shell ? shell : sftp, DSSH_POLL_READ, 50);
	return -1;
}
#endif
