/* Observe whole diagnostic sequences, including synchronous cleanup and
 * concurrent shutdown, with one scripted packet or I/O result per session. */
#include <stdatomic.h>
#include <threads.h>

#include "dssh_test.h"
#include "dssh_test_internal.h"
#include "dssh_test_alloc.h"
#include "dssh_test_ossl.h"
#include "dssh_test_wait.h"
#include "deucessh-auth.h"
#include "deucessh-algorithms.h"
#include "ssh-trans.h"

struct observation {
	dssh_log_level level;
	dssh_log_source source;
	int error;
	uint32_t reason;
	char text[DSSH_LOG_MESSAGE_MAX + 1];
	char language[DSSH_LOG_LANGUAGE_MAX + 1];
};

struct fixture {
	dssh_session session;
	uint8_t packet[48];
	size_t offset;
	size_t error_offset;
	int rx_error;
	int tx_error;
	bool block_rx;
	bool block_tx;
	atomic_bool entered;
	atomic_uint count;
	struct observation records[16];
};

static dssh_log_action
capture(const struct dssh_log_record *record, void *data)
{
	struct fixture *f = data;
	/* Each caller owns one slot. Only read them after all workers join. */
	unsigned i = atomic_fetch_add(&f->count, 1);
	if (i >= sizeof(f->records) / sizeof(f->records[0]))
		return DSSH_LOG_LOCAL_ONLY;
	struct observation *o = &f->records[i];
	o->level = record->level;
	o->source = record->source;
	o->error = record->error_code;
	o->reason = record->ssh_reason_code;
	if (record->message_len && record->message_len < sizeof(o->text))
		memcpy(o->text, record->message, record->message_len);
	if (record->language_len && record->language_len < sizeof(o->language))
		memcpy(o->language, record->language, record->language_len);
	return DSSH_LOG_LOCAL_ONLY;
}

static int
transmit(uint8_t *bytes, size_t length, dssh_session sess, void *data)
{
	struct fixture *f = data;
	(void)bytes;
	(void)length;
	if (f->block_tx) {
		atomic_store(&f->entered, true);
		if (!dssh_test_wait_bool(&sess->terminate, true))
			return DSSH_ERROR_INIT;
	}
	return f->tx_error;
}

static int
transmit_batch(const struct dssh_tx_iov *iov, size_t count, dssh_session sess, void *data)
{
	(void)iov;
	(void)sess;
	struct fixture *f = data;
	return count == 2 ? f->tx_error : DSSH_ERROR_INVALID;
}

static int
receive(uint8_t *bytes, size_t length, dssh_session sess, void *data)
{
	struct fixture *f = data;
	if (f->block_rx) {
		atomic_store(&f->entered, true);
		if (!dssh_test_wait_bool(&sess->terminate, true))
			return DSSH_ERROR_INIT;
	}
	if (f->rx_error != 0 && f->offset >= f->error_offset)
		return f->rx_error;
	if (length > sizeof(f->packet) - f->offset)
		return DSSH_ERROR_INIT;
	memcpy(bytes, f->packet + f->offset, length);
	f->offset += length;
	return 0;
}

static bool
setup_mode(struct fixture *f, bool client, dssh_log_level level, bool gather, dssh_transport_rxline_cb line)
{
	*f = (struct fixture){0};
	atomic_init(&f->entered, false);
	atomic_init(&f->count, 0);
	dssh_test_reset_global_config();
	if (dssh_transport_set_callbacks(transmit, receive, line, NULL) != 0
	    || (gather && dssh_transport_set_tx_gather(transmit_batch) != 0)
	    || dssh_register_none_comp() != 0)
		return false;
	f->session = dssh_session_init(client, 0);
	return f->session != NULL && dssh_session_set_cbdata(f->session, f, f, f, f) == 0
	    && dssh_session_set_log_cb(f->session, capture, f) == 0
	    && (level == DSSH_LOG_ERROR || dssh_session_set_log_level(f->session, level) == 0);
}

static bool
setup(struct fixture *f, bool client, dssh_log_level level)
{
	return setup_mode(f, client, level, false, NULL);
}

static bool
finish_level(struct fixture *f, dssh_log_level threshold, dssh_log_level expected,
    int error, const char *detail)
{
	dssh_session_cleanup(f->session);
	dssh_test_reset_global_config();
	unsigned count = atomic_load(&f->count);
	if (count > sizeof(f->records) / sizeof(f->records[0]))
		return false;
	unsigned matches = 0;
	unsigned summaries = 0;
	for (unsigned i = 0; i < count; i++) {
		struct observation *o = &f->records[i];
		if (o->level != DSSH_LOG_DEBUG || (expected == DSSH_LOG_DEBUG && o->error == error)) {
			matches++;
			if (o->level != expected || o->error != error || detail == NULL || strstr(o->text, detail) == NULL) {
				fprintf(stderr, "Unexpected diagnostic %d: %s\n", o->error, o->text);
				return false;
			}
		}
		else if (threshold != DSSH_LOG_DEBUG)
			return false;
		if (o->source == DSSH_LOG_SOURCE_LIBRARY && o->level == DSSH_LOG_DEBUG
		    && strncmp(o->text, "Session ", 8) == 0)
			summaries++;
	}
	return matches == (error != 0 ? 1U : 0U) && summaries == (threshold == DSSH_LOG_DEBUG ? 1U : 0U);
}

static bool
finish(struct fixture *f, dssh_log_level threshold, int error, const char *detail)
{
	return finish_level(f, threshold, DSSH_LOG_ERROR, error, detail);
}

static void
peer_disconnect(struct fixture *f, uint8_t reason)
{
	/* 32-byte packet, seven padding bytes, description and language. */
	uint8_t packet[32] = {0,0,0,28,7,SSH_MSG_DISCONNECT,0,0,0,reason,
	    0,0,0,5,'h','e','l','l','o',0,0,0,2,'e','n'};
	memcpy(f->packet, packet, sizeof(packet));
}

static int
test_application_errors(void)
{
	const dssh_log_level levels[] = {DSSH_LOG_CRITICAL, DSSH_LOG_ERROR, DSSH_LOG_WARNING, DSSH_LOG_DEBUG};
	struct fixture f;
	for (size_t i = 0; i < sizeof(levels) / sizeof(levels[0]); i++) {
		dssh_log_level level = levels[i];
		ASSERT_TRUE(setup(&f, true, level));
		ASSERT_ERR(dssh_transport_handshake(f.session), DSSH_ERROR_INIT);
		ASSERT_TRUE(finish_level(&f, level, DSSH_LOG_CRITICAL, DSSH_ERROR_INIT, "host-key verification"));

		/* The same numeric error is legal as an I/O failure. */
		ASSERT_TRUE(setup(&f, false, level));
		f.rx_error = DSSH_ERROR_INVALID;
		ASSERT_EQ(demux_thread_func(f.session), 0);
		ASSERT_TRUE(finish(&f, level, level == DSSH_LOG_CRITICAL ? 0 : DSSH_ERROR_INVALID, "reading"));

		ASSERT_TRUE(setup(&f, false, level));
		f.rx_error = 1;
		ASSERT_EQ(demux_thread_func(f.session), 0);
		ASSERT_TRUE(finish_level(&f, level, DSSH_LOG_CRITICAL, DSSH_ERROR_INVALID, "receive callback"));

		ASSERT_TRUE(setup(&f, false, level));
		f.tx_error = 1;
		ASSERT_ERR(dssh_transport_disconnect(f.session, SSH_DISCONNECT_BY_APPLICATION, "done"), DSSH_ERROR_INVALID);
		ASSERT_TRUE(finish_level(&f, level, DSSH_LOG_CRITICAL, DSSH_ERROR_INVALID, "Transmit callback"));
	}
	/* The identification exchange runs before the packet engine. */
	ASSERT_TRUE(setup(&f, false, DSSH_LOG_ERROR));
	f.tx_error = 1;
	ASSERT_ERR(dssh_transport_handshake(f.session), DSSH_ERROR_INVALID);
	ASSERT_TRUE(finish_level(&f, DSSH_LOG_ERROR, DSSH_LOG_CRITICAL, DSSH_ERROR_INVALID, "transmit callback"));

	ASSERT_TRUE(setup(&f, false, DSSH_LOG_ERROR));
	f.rx_error = 1;
	ASSERT_ERR(dssh_transport_handshake(f.session), DSSH_ERROR_INVALID);
	ASSERT_TRUE(finish_level(&f, DSSH_LOG_ERROR, DSSH_LOG_CRITICAL, DSSH_ERROR_INVALID, "receive callback"));

	ASSERT_TRUE(setup(&f, false, DSSH_LOG_CRITICAL));
	peer_disconnect(&f, SSH_DISCONNECT_PROTOCOL_ERROR);
	ASSERT_EQ(demux_thread_func(f.session), 0);
	ASSERT_EQ(dssh_session_get_disconnect_reason(f.session), SSH_DISCONNECT_PROTOCOL_ERROR);
	ASSERT_TRUE(finish(&f, DSSH_LOG_CRITICAL, 0, NULL));
	return TEST_PASS;
}

static int
test_disconnect_levels(void)
{
	const dssh_log_level levels[] = {DSSH_LOG_ERROR, DSSH_LOG_WARNING, DSSH_LOG_DEBUG};
	struct fixture f;
	for (size_t i = 0; i < sizeof(levels) / sizeof(levels[0]); i++) {
		dssh_log_level level = levels[i];
		ASSERT_TRUE(setup(&f, false, level));
		peer_disconnect(&f, SSH_DISCONNECT_BY_APPLICATION);
		ASSERT_EQ(demux_thread_func(f.session), 0);
		ASSERT_EQ(dssh_session_get_disconnect_reason(f.session), SSH_DISCONNECT_BY_APPLICATION);
		ASSERT_TRUE(finish(&f, level, 0, NULL));
		unsigned peers = 0;
		for (unsigned j = 0; j < atomic_load(&f.count); j++) {
			const struct observation *o = &f.records[j];
			if (o->source == DSSH_LOG_SOURCE_PEER_DISCONNECT) {
				peers++;
				ASSERT_EQ(o->level, DSSH_LOG_DEBUG);
				ASSERT_EQ(o->reason, SSH_DISCONNECT_BY_APPLICATION);
				ASSERT_EQ(o->error, DSSH_ERROR_TERMINATED);
				ASSERT_STR_EQ(o->text, "hello");
				ASSERT_STR_EQ(o->language, "en");
			}
		}
		ASSERT_EQ(peers, level == DSSH_LOG_DEBUG ? 1 : 0);

		ASSERT_TRUE(setup(&f, false, level));
		ASSERT_EQ(dssh_transport_disconnect(f.session, SSH_DISCONNECT_BY_APPLICATION, "done"), 0);
		ASSERT_TRUE(finish(&f, level, 0, NULL));
		if (level == DSSH_LOG_DEBUG) {
			unsigned count = atomic_load(&f.count);
			ASSERT_TRUE(count > 0);
			ASSERT_STR_EQ(f.records[count - 1].text, "Session was already marked for termination");
		}
	}

	ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
	peer_disconnect(&f, SSH_DISCONNECT_PROTOCOL_ERROR);
	ASSERT_EQ(demux_thread_func(f.session), 0);
	ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, DSSH_ERROR_TERMINATED, "hello"));
	bool protocol = false;
	for (unsigned i = 0; i < atomic_load(&f.count); i++) {
		const struct observation *o = &f.records[i];
		if (o->source == DSSH_LOG_SOURCE_PEER_DISCONNECT && o->reason == SSH_DISCONNECT_PROTOCOL_ERROR)
			protocol = true;
	}
	ASSERT_TRUE(protocol);

	ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
	peer_disconnect(&f, SSH_DISCONNECT_BY_APPLICATION);
	f.packet[22] = 3;
	ASSERT_EQ(demux_thread_func(f.session), 0);
	ASSERT_EQ(dssh_session_get_disconnect_reason(f.session), 0);
	ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, DSSH_ERROR_PARSE, "Malformed SSH_MSG_DISCONNECT"));

	ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
	f.session->trans.rekey_in_progress = true;
	peer_disconnect(&f, SSH_DISCONNECT_BY_APPLICATION);
	ASSERT_EQ(demux_thread_func(f.session), 0);
	ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, DSSH_ERROR_TERMINATED, "Connection demultiplexer"));

	ASSERT_TRUE(setup(&f, true, DSSH_LOG_DEBUG));
	peer_disconnect(&f, SSH_DISCONNECT_BY_APPLICATION);
	f.session->handshake_complete = true;
	ASSERT_ERR(dssh_auth_begin(f.session, "user"), DSSH_ERROR_TERMINATED);
	ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, DSSH_ERROR_TERMINATED, "Client authentication"));
	return TEST_PASS;
}

static int
queue_reply(void *data)
{
	dssh_session sess = data;
	uint8_t reply = SSH_MSG_REQUEST_FAILURE;
	return send_to_slot(sess, &sess->trans.global_reply_slot, &reply, 1);
}

static int
line_closed(uint8_t *bytes, size_t length, size_t *received, dssh_session sess, void *data)
{
	(void)bytes;
	(void)length;
	(void)sess;
	struct fixture *f = data;
	*received = f->offset;
	return DSSH_ERROR_CLOSED;
}

static int
test_close_exchange(void)
{
	struct fixture f;
	ASSERT_STR_EQ(dssh_strerror(DSSH_ERROR_CLOSED), "Peer closed the transport");
	static const char *const prefixes[] = {"", "notice\r\n", "SSH-", "SSH-2.0-test\r"};
	for (size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++) {
		ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
		f.rx_error = DSSH_ERROR_CLOSED;
		f.error_offset = strlen(prefixes[i]);
		memcpy(f.packet, prefixes[i], f.error_offset);
		ASSERT_ERR(dssh_transport_handshake(f.session), DSSH_ERROR_TERMINATED);
		ASSERT_TRUE(dssh_session_is_terminated(f.session));
		if (i < 2)
			ASSERT_TRUE(finish_level(&f, DSSH_LOG_DEBUG, DSSH_LOG_WARNING, DSSH_ERROR_CLOSED,
			    "Protocol Version Exchange"));
		else
			ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, DSSH_ERROR_TERMINATED, "identification"));
	}

	ASSERT_TRUE(setup_mode(&f, false, DSSH_LOG_WARNING, false, line_closed));
	ASSERT_ERR(dssh_transport_handshake(f.session), DSSH_ERROR_TERMINATED);
	ASSERT_TRUE(finish_level(&f, DSSH_LOG_WARNING, DSSH_LOG_WARNING, DSSH_ERROR_CLOSED, "peer closed"));

	ASSERT_TRUE(setup_mode(&f, false, DSSH_LOG_ERROR, false, line_closed));
	f.offset = 1;
	ASSERT_ERR(dssh_transport_handshake(f.session), DSSH_ERROR_INVALID);
	ASSERT_TRUE(finish_level(&f, DSSH_LOG_ERROR, DSSH_LOG_CRITICAL, DSSH_ERROR_INVALID, "line reader"));

	ASSERT_TRUE(setup(&f, false, DSSH_LOG_ERROR));
	f.rx_error = DSSH_ERROR_CLOSED;
	ASSERT_ERR(dssh_transport_handshake(f.session), DSSH_ERROR_TERMINATED);
	ASSERT_TRUE(finish(&f, DSSH_LOG_ERROR, 0, NULL));

	ASSERT_TRUE(setup(&f, true, DSSH_LOG_DEBUG));
	f.session->handshake_complete = true;
	f.rx_error = DSSH_ERROR_CLOSED;
	ASSERT_ERR(dssh_auth_begin(f.session, "user"), DSSH_ERROR_TERMINATED);
	ASSERT_TRUE(finish_level(&f, DSSH_LOG_DEBUG, DSSH_LOG_WARNING, DSSH_ERROR_CLOSED, "Client authentication"));
	return TEST_PASS;
}

static int
test_close_channels(void)
{
	static const struct dssh_aead_s aead = {.blocksize = 8, .tag_size = 16};
	static const struct {
		enum dssh_channel_id_phase phase;
		bool sent, received, retired;
		dssh_log_level level;
	} cases[] = {
		{DSSH_CHANNEL_ID_CONFIRMED, false, false, false, DSSH_LOG_WARNING},
		{DSSH_CHANNEL_ID_CONFIRMED, true, false, true, DSSH_LOG_WARNING},
		{DSSH_CHANNEL_ID_CONFIRMED, false, true, false, DSSH_LOG_WARNING},
		{DSSH_CHANNEL_ID_CONFIRMED, true, true, false, DSSH_LOG_DEBUG},
		{DSSH_CHANNEL_ID_OPENING, false, false, false, DSSH_LOG_WARNING},
		{DSSH_CHANNEL_ID_QUEUED, false, false, false, DSSH_LOG_WARNING},
		{DSSH_CHANNEL_ID_FAILED, false, false, false, DSSH_LOG_DEBUG},
		{DSSH_CHANNEL_ID_RESERVED, false, false, false, DSSH_LOG_DEBUG},
	};
	struct fixture f;
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
		ASSERT_EQ(mtx_init(&f.session->channel_mtx, mtx_plain), thrd_success);
		struct dssh_channel_id id = {.phase = cases[i].phase, .close_sent = cases[i].sent,
		    .close_received = cases[i].received, .retired = cases[i].retired};
		struct dssh_channel_id done = {.phase = DSSH_CHANNEL_ID_CONFIRMED, .close_sent = true,
		    .close_received = true, .next = &id};
		f.session->channel_ids = &done;
		f.rx_error = DSSH_ERROR_CLOSED;
		if (i % 2)
			f.session->trans.rx_aead = &aead;
		ASSERT_EQ(demux_thread_func(f.session), 0);
		f.session->channel_ids = NULL;
		mtx_destroy(&f.session->channel_mtx);
		ASSERT_TRUE(dssh_session_is_terminated(f.session));
		ASSERT_EQ(dssh_session_get_disconnect_reason(f.session), 0);
		ASSERT_TRUE(finish_level(&f, DSSH_LOG_DEBUG, cases[i].level, DSSH_ERROR_CLOSED, "peer closed"));
	}

	ASSERT_TRUE(setup(&f, false, DSSH_LOG_WARNING));
	ASSERT_EQ(mtx_init(&f.session->channel_mtx, mtx_plain), thrd_success);
	f.rx_error = DSSH_ERROR_CLOSED;
	ASSERT_EQ(demux_thread_func(f.session), 0);
	mtx_destroy(&f.session->channel_mtx);
	ASSERT_TRUE(finish(&f, DSSH_LOG_WARNING, 0, NULL));

	ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
	ASSERT_EQ(mtx_init(&f.session->channel_mtx, mtx_plain), thrd_success);
	f.rx_error = DSSH_ERROR_CLOSED;
	dssh_test_mtx_reject_once(&f.session->channel_mtx);
	ASSERT_EQ(demux_thread_func(f.session), 0);
	ASSERT_EQ(dssh_test_mtx_rejected_unlocks(), 0);
	dssh_test_thrd_reset();
	mtx_destroy(&f.session->channel_mtx);
	ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, DSSH_ERROR_TERMINATED, "locking channel state"));

	ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
	f.session->trans.rekey_in_progress = true;
	f.rx_error = DSSH_ERROR_CLOSED;
	ASSERT_EQ(demux_thread_func(f.session), 0);
	ASSERT_TRUE(finish_level(&f, DSSH_LOG_DEBUG, DSSH_LOG_WARNING, DSSH_ERROR_CLOSED, "peer closed"));
	return TEST_PASS;
}

static int
test_close_packet(void)
{
	static const struct dssh_aead_s aead = {.blocksize = 8, .tag_size = 16};
	static struct dssh_mac_s mac = {.digest_size = 16};
	static const struct {
		size_t offset;
		const char *detail;
	} cases[] = {
		{8, "remaining packet blocks"},
		{16, "packet MAC"},
		{4, "AEAD packet body and tag"},
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		struct fixture f;
		ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
		f.packet[3] = i == 2 ? 16 : 12;
		f.session->trans.mac_c2s_active = &mac;
		if (i == 2)
			f.session->trans.rx_aead = &aead;
		else
			ASSERT_OK(reserve_mac_buffers(f.session, mac.digest_size));
		f.rx_error = DSSH_ERROR_CLOSED;
		f.error_offset = cases[i].offset;
		ASSERT_EQ(demux_thread_func(f.session), 0);
		ASSERT_EQ(f.offset, cases[i].offset);
		ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, DSSH_ERROR_TERMINATED, cases[i].detail));
	}
	return TEST_PASS;
}

static int
test_operation_errors(void)
{
	struct fixture f;
	ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
	f.tx_error = DSSH_ERROR_INIT;
	ASSERT_ERR(dssh_transport_disconnect(f.session, SSH_DISCONNECT_BY_APPLICATION, "done"), DSSH_ERROR_INIT);
	ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, DSSH_ERROR_INIT, "SSH_MSG_DISCONNECT"));

	ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
	f.packet[3] = 12;
	f.packet[4] = 10;
	f.packet[5] = SSH_MSG_DEBUG;
	ASSERT_EQ(demux_thread_func(f.session), 0);
	ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, DSSH_ERROR_PARSE, "Malformed SSH_MSG_DEBUG"));

	ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
	f.packet[3] = 12;
	f.packet[4] = 10;
	f.packet[5] = 200;
	f.tx_error = DSSH_ERROR_PARSE;
	ASSERT_EQ(demux_thread_func(f.session), 0);
	ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, DSSH_ERROR_PARSE, "dispatch"));

	for (int mode = 0; mode < 4; mode++) {
		bool gather = mode % 2 != 0;
		bool invalid = mode >= 2;
		ASSERT_TRUE(setup_mode(&f, false, DSSH_LOG_DEBUG, gather, NULL));
		f.tx_error = invalid ? 1 : DSSH_ERROR_INIT;
		dssh_session sess = f.session;
		ASSERT_EQ(alloc_tx_slot(&sess->trans.global_reply_slot, 1, 8, 0), 0);
		ASSERT_EQ(tx_acquire(sess, SSH_MSG_IGNORE), 0);
		thrd_t thread;
		ASSERT_EQ(thrd_create(&thread, queue_reply, sess), thrd_success);
		int result;
		if (thrd_join(thread, &result) != thrd_success)
			abort();
		ASSERT_EQ(result, 0);
		ASSERT_TRUE(sess->trans.global_reply_slot.ready);
		if (gather) {
			sess->trans.tx_packet[9] = SSH_MSG_IGNORE;
			ASSERT_ERR(send_commit(sess, 1, NULL), invalid ? DSSH_ERROR_INVALID : DSSH_ERROR_INIT);
		}
		else
			ASSERT_ERR(tx_unlock_with_result(sess, 0), DSSH_ERROR_TERMINATED);
		if (invalid)
			ASSERT_TRUE(finish_level(&f, DSSH_LOG_DEBUG, DSSH_LOG_CRITICAL, DSSH_ERROR_INVALID, "positive status"));
		else
			ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, DSSH_ERROR_INIT,
			    gather ? "queued control packet batch" : "queued global request reply"));
	}
	return TEST_PASS;
}

static int
cancel_session(void *data)
{
	struct fixture *f = data;
	return dssh_test_wait_bool(&f->entered, true) && dssh_session_terminate(f->session) ? 0 : 1;
}

static int
test_cancellation(void)
{
	struct fixture f;
	const int results[] = {DSSH_ERROR_TERMINATED, DSSH_ERROR_TIMEOUT, DSSH_ERROR_CLOSED};
	for (size_t i = 0; i < sizeof(results) / sizeof(results[0]); i++) {
		bool closed = results[i] == DSSH_ERROR_CLOSED;
		if (!closed) {
			ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
			f.rx_error = results[i];
			ASSERT_EQ(demux_thread_func(f.session), 0);
			ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, results[i], "reading the first packet block"));
		}
		for (int mode = 0; mode < (closed ? 2 : 3); mode++) {
			ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
			f.block_tx = mode == 2;
			f.block_rx = !f.block_tx;
			f.tx_error = f.block_tx ? results[i] : 0;
			f.rx_error = results[i];
			thrd_t thread;
			ASSERT_EQ(thrd_create(&thread, cancel_session, &f), thrd_success);
			int ret;
			if (mode == 0)
				ret = demux_thread_func(f.session);
			else if (mode == 1)
				ret = dssh_transport_handshake(f.session);
			else
				ret = dssh_transport_disconnect(f.session, SSH_DISCONNECT_BY_APPLICATION, "done");
			int cancelled;
			if (thrd_join(thread, &cancelled) != thrd_success)
				abort();
			ASSERT_EQ(cancelled, 0);
			int expected = closed ? DSSH_ERROR_TERMINATED : results[i];
			ASSERT_EQ(ret, mode == 0 ? 0 : expected);
			ASSERT_TRUE(finish(&f, DSSH_LOG_DEBUG, 0, NULL));
		}
	}
	return TEST_PASS;
}

static int
deny(const uint8_t *user, size_t length, void *data)
{
	(void)user;
	(void)length;
	(void)data;
	return DSSH_AUTH_DISCONNECT;
}

struct request_state {
	struct dssh_auth_server_cbs *callbacks;
	int result;
};

static int
request(const uint8_t *user, size_t length, const uint8_t *method, size_t method_len,
    bool changed, void *data)
{
	(void)user;
	(void)length;
	(void)method;
	(void)method_len;
	(void)changed;
	struct request_state *state = data;
	if (state->result == 0)
		state->callbacks->methods_str = NULL;
	return state->result;
}

static int
test_auth_diagnostics(void)
{
	static const uint8_t packet[48] = {0,0,0,44,11,SSH_MSG_USERAUTH_REQUEST,
	    0,0,0,1,'x',0,0,0,14,'s','s','h','-','c','o','n','n','e','c','t','i','o','n',
	    0,0,0,4,'n','o','n','e'};
	static const struct {
		bool allocation_failure;
		int send_error;
		bool change_methods;
		int request_result;
		int error;
		const char *detail;
	} cases[] = {
		{false, 0, false, 0, 0, NULL},
		{false, DSSH_ERROR_INIT, false, 0, DSSH_ERROR_INIT, "sending SSH_MSG_DISCONNECT"},
		{true, 0, false, 0, DSSH_ERROR_ALLOC, "identity storage"},
		{false, 0, true, 0, DSSH_ERROR_INVALID, "method list"},
		{false, 0, false, 1, DSSH_ERROR_INVALID, "positive status"},
		{false, 0, false, DSSH_ERROR_TIMEOUT, DSSH_ERROR_TIMEOUT, "request callback"},
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		struct fixture f;
		ASSERT_TRUE(setup(&f, false, DSSH_LOG_DEBUG));
		memcpy(f.packet, packet, sizeof(packet));
		f.session->handshake_complete = true;
		f.session->server_auth_service_accepted = true;
		struct dssh_auth_server_cbs callbacks = {.methods_str = "password", .none_cb = deny};
		f.tx_error = cases[i].send_error;
		if (cases[i].allocation_failure)
			dssh_test_alloc_fail_after(0);
		struct request_state state = {&callbacks, cases[i].request_result};
		if (cases[i].change_methods || cases[i].request_result != 0) {
			callbacks.request_cb = request;
			callbacks.cbdata = &state;
		}
		int ret = dssh_auth_server(f.session, &callbacks, NULL, NULL);
		dssh_test_alloc_reset();
		ASSERT_ERR(ret, DSSH_ERROR_TERMINATED);
		dssh_log_level level = cases[i].change_methods || cases[i].request_result > 0
		    ? DSSH_LOG_CRITICAL : DSSH_LOG_ERROR;
		ASSERT_TRUE(finish_level(&f, DSSH_LOG_DEBUG, level, cases[i].error, cases[i].detail));
	}

	/* The invalid callback and the independent I/O failure both matter. */
	struct fixture f;
	ASSERT_TRUE(setup(&f, false, DSSH_LOG_ERROR));
	memcpy(f.packet, packet, sizeof(packet));
	f.session->handshake_complete = true;
	f.session->server_auth_service_accepted = true;
	f.tx_error = DSSH_ERROR_TIMEOUT;
	struct request_state state = {.result = 1};
	struct dssh_auth_server_cbs callbacks = {.methods_str = "password", .request_cb = request, .cbdata = &state};
	ASSERT_ERR(dssh_auth_server(f.session, &callbacks, NULL, NULL), DSSH_ERROR_TERMINATED);
	dssh_session_cleanup(f.session);
	dssh_test_reset_global_config();
	ASSERT_EQ_U(atomic_load(&f.count), 2);
	ASSERT_EQ(f.records[0].level, DSSH_LOG_CRITICAL);
	ASSERT_EQ(f.records[0].error, DSSH_ERROR_INVALID);
	ASSERT_EQ(f.records[1].level, DSSH_LOG_ERROR);
	ASSERT_EQ(f.records[1].error, DSSH_ERROR_TIMEOUT);
	return TEST_PASS;
}

void
dssh_test_failure_cleanup(void)
{
	dssh_test_alloc_reset();
}

static struct dssh_test_entry tests[] = {
	{"log/application", test_application_errors},
	{"log/disconnect", test_disconnect_levels},
	{"log/close-exchange", test_close_exchange},
	{"log/close-channels", test_close_channels},
	{"log/close-packet", test_close_packet},
	{"log/operation", test_operation_errors},
	{"log/cancellation", test_cancellation},
	{"log/auth", test_auth_diagnostics},
};

DSSH_TEST_MAIN(tests)
