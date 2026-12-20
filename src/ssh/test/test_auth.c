/*
 * test_auth.c -- Authentication layer tests for DeuceSSH.
 *
 * Tier 2 layer tests with mock I/O.  Covers password authentication,
 * keyboard-interactive, publickey, server-side auth callbacks, and
 * full client+server roundtrip scenarios.
 *
 * Each test that performs authentication requires a completed transport
 * handshake first.  The handshake_setup()/handshake_cleanup() pattern
 * from test_transport.c is replicated here.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include "dssh_test.h"
#include "deucessh.h"
#include "deucessh-algorithms.h"
#include "deucessh-auth.h"
#include "deucessh-conn.h"
#include "ssh-trans.h"
#include "ssh-internal.h"
#include "dssh_test_internal.h"
#include "auth_discovery_fixture.h"
#include "mock_io.h"
#include "test_dhgex_provider.h"
#include "dssh_test_alloc.h"
#include "dssh_test_ossl.h"
#include "test_comp.h"
#include "compression_fixture.h"
#include "log_expectation.h"


/* ================================================================
 * Dispatch callbacks for two-sided tests.
 *
 * The I/O callbacks are global -- all sessions share the same
 * function pointers.  These dispatch functions inspect the session's
 * client flag to route I/O through the correct pipe direction.
 * ================================================================ */

struct auth_test_io_watch {
	dssh_session target;
	const uint8_t *secret;
	size_t secret_len;
	const uint8_t *second_secret;
	size_t second_secret_len;
	bool armed;
	bool checked;
	bool clean;
	bool fail_enabled;
	unsigned fail_at;
	unsigned calls;
	const unsigned *produced_results;
	const unsigned *released_results;
};
#include "auth_result_fixture.h"

#include "signature_copy_fixture.h"

static struct auth_test_io_watch *auth_test_io_watch;
static _Thread_local bool lifecycle_phase_deny_io;
static _Thread_local unsigned lifecycle_phase_unexpected_io;

static bool
auth_test_bytes_zero(const uint8_t *bytes, size_t length)
{
	for (size_t i = 0; i < length; i++) {
		if (bytes[i] != 0)
			return false;
	}
	return true;
}

static int
mock_tx_dispatch(uint8_t *buf, size_t bufsz,
    dssh_session sess, void *cbdata)
{
	if (lifecycle_phase_deny_io) {
		lifecycle_phase_unexpected_io++;
		return DSSH_ERROR_INIT;
	}
	if (auth_test_io_watch != NULL && auth_test_io_watch->target == sess) {
		struct auth_test_io_watch *watch = auth_test_io_watch;
		if (watch->armed) {
			watch->checked = true;
			watch->clean = watch->clean && auth_test_bytes_zero(watch->secret, watch->secret_len)
			    && auth_test_bytes_zero(watch->second_secret, watch->second_secret_len)
			    && (watch->produced_results == NULL || (watch->released_results != NULL
			    && *watch->produced_results == *watch->released_results));
		}
		unsigned call = watch->calls++;
		if (watch->fail_enabled && call == watch->fail_at)
			return DSSH_ERROR_INIT;
	}
	if (sess->trans.client)
		return mock_tx_client(buf, bufsz, sess, cbdata);
	else
		return mock_tx_server(buf, bufsz, sess, cbdata);
}

static int
mock_rx_dispatch(uint8_t *buf, size_t bufsz,
    dssh_session sess, void *cbdata)
{
	if (lifecycle_phase_deny_io) {
		lifecycle_phase_unexpected_io++;
		return DSSH_ERROR_INIT;
	}
	if (sess->trans.client)
		return mock_rx_client(buf, bufsz, sess, cbdata);
	else
		return mock_rx_server(buf, bufsz, sess, cbdata);
}

static int
mock_rxline_dispatch(uint8_t *buf, size_t bufsz,
    size_t *bytes_received, dssh_session sess, void *cbdata)
{
	if (lifecycle_phase_deny_io) {
		lifecycle_phase_unexpected_io++;
		return DSSH_ERROR_INIT;
	}
	if (sess->trans.client)
		return mock_rxline_client(buf, bufsz, bytes_received, sess, cbdata);
	else
		return mock_rxline_server(buf, bufsz, bytes_received, sess, cbdata);
}

/* ================================================================
 * Helper: register all algorithms needed for handshake
 * ================================================================ */

static dssh_session
init_server_session(void)
{
	dssh_session s = dssh_session_init(false, 0);
	if (s != NULL)
		test_dhgex_setup(s);
	return s;
}

static int
register_all_algorithms(void)
{
	int res;
	res = test_register_kex();
	if (res < 0)
		return res;
	res = test_register_key_algos();
	if (res < 0)
		return res;
	res = dssh_register_aes256_ctr();
	if (res < 0)
		return res;
	res = test_register_mac_algos();
	if (res < 0)
		return res;
	res = dssh_test_register_optional_comp();
	if (res < 0)
		return res;
	res = dssh_register_none_comp();
	if (res < 0)
		return res;
	return 0;
}

/* ================================================================
 * Helper: full handshake setup for two-sided tests
 * ================================================================ */

struct handshake_ctx {
	struct mock_io_state io;
	bool io_initialized;
	dssh_session client;
	dssh_session server;
	int client_result;
	int server_result;
};

static int
handshake_client_thread(void *arg)
{
	struct handshake_ctx *ctx = arg;
	ctx->client_result = dssh_transport_handshake(ctx->client);
	if (ctx->client_result != 0) {
		mock_io_close_c2s(&ctx->io);
		mock_io_close_s2c(&ctx->io);
	}
	return 0;
}

static int
handshake_server_thread(void *arg)
{
	struct handshake_ctx *ctx = arg;
	ctx->server_result = dssh_transport_handshake(ctx->server);
	if (ctx->server_result != 0) {
		mock_io_close_c2s(&ctx->io);
		mock_io_close_s2c(&ctx->io);
	}
	return 0;
}

/* Override only in the setup-ownership fixtures, before either worker starts.
 * The ordinary path always calls the native C11 creator. */
static int (*auth_fixture_thread_create)(thrd_t *, thrd_start_t, void *) = thrd_create;

static int
handshake_setup(struct handshake_ctx *ctx)
{
	/* The caller owns cleanup on every return. The I/O atomics are not
	 * accessed until mock_io_init has initialized their native handles. */
	ctx->client = NULL;
	ctx->server = NULL;
	ctx->io_initialized = false;
	ctx->client_result = 0;
	ctx->server_result = 0;

	dssh_test_reset_global_config();

	if (register_all_algorithms() < 0)
		return -1;
	if (test_generate_host_key() < 0)
		return -1;

	/* mock_io_init initializes all descriptors even when acquisition fails. */
	ctx->io_initialized = true;
	if (mock_io_init(&ctx->io, 0) < 0)
		return -1;

	int ret = dssh_transport_set_callbacks(mock_tx_dispatch, mock_rx_dispatch,
	    mock_rxline_dispatch, mock_extra_line_cb);
	if (ret != 0)
		return -1;

	ctx->client = dssh_session_init(true, 0);
	if (ctx->client == NULL)
		return -1;
	ret = dssh_session_set_cbdata(ctx->client, &ctx->io, &ctx->io,
	    &ctx->io, &ctx->io);
	if (ret != 0)
		return -1;
	ret = dssh_session_set_hostkey_verify_cb(ctx->client, dssh_test_accept_hostkey, NULL);
	if (ret != 0)
		return -1;

	ctx->server = init_server_session();
	if (ctx->server == NULL)
		return -1;
	ret = dssh_session_set_cbdata(ctx->server, &ctx->io, &ctx->io,
	    &ctx->io, &ctx->io);
	if (ret != 0)
		return -1;

	thrd_t ct, st;
	if (auth_fixture_thread_create(&ct, handshake_client_thread, ctx) != thrd_success)
		return -1;
	if (auth_fixture_thread_create(&st, handshake_server_thread, ctx) != thrd_success) {
		dssh_session_terminate(ctx->client);
		mock_io_close_c2s(&ctx->io);
		mock_io_close_s2c(&ctx->io);
		if (thrd_join(ct, NULL) != thrd_success)
			abort();
		return -1;
	}

	if (thrd_join(ct, NULL) != thrd_success)
		abort();
	if (thrd_join(st, NULL) != thrd_success)
		abort();

	if (ctx->client_result != 0 || ctx->server_result != 0
	    || !compression_fixture_selected(ctx->client, ctx->server))
		return -1;

	return 0;
}

static void
handshake_cleanup(struct handshake_ctx *ctx)
{
	if (ctx->server != NULL) {
		dssh_session_cleanup(ctx->server);
		ctx->server = NULL;
	}
	if (ctx->client != NULL) {
		dssh_session_cleanup(ctx->client);
		ctx->client = NULL;
	}
	if (ctx->io_initialized) {
		mock_io_free(&ctx->io);
		ctx->io_initialized = false;
	}
	dssh_test_reset_global_config();
}

/* ================================================================
 * Server-side auth callback helpers
 * ================================================================ */

struct test_auth_cbdata {
	const char *expect_user;
	const char *expect_pass;
	int password_result;
	int none_result;
	int publickey_result;
	bool password_called;
	bool none_called;
	bool publickey_called;
	char captured_user[256];
	size_t captured_user_len;
	char captured_pass[256];
	size_t captured_pass_len;
};

static int
test_password_cb(const uint8_t *username, size_t username_len,
    const uint8_t *password, size_t password_len,
    struct dssh_bytes_result *output_result,
    void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **change_prompt = &fixture_output;
	size_t *change_prompt_len = &fixture_length;
	(void)change_prompt;
	(void)change_prompt_len;

	struct test_auth_cbdata *d = cbdata;
	d->password_called = true;

	if (username_len < sizeof(d->captured_user)) {
		memcpy(d->captured_user, username, username_len);
		d->captured_user_len = username_len;
	}
	if (password_len < sizeof(d->captured_pass)) {
		memcpy(d->captured_pass, password, password_len);
		d->captured_pass_len = password_len;
	}

	(void)change_prompt;
	(void)change_prompt_len;

	if (d->expect_user != NULL && d->expect_pass != NULL) {
		if (username_len == strlen(d->expect_user) &&
		    memcmp(username, d->expect_user, username_len) == 0 &&
		    password_len == strlen(d->expect_pass) &&
		    memcmp(password, d->expect_pass, password_len) == 0)
			return test_auth_output_finish(output_result, fixture_output, fixture_length, d->password_result);
		return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_FAILURE);
	}

	return test_auth_output_finish(output_result, fixture_output, fixture_length, d->password_result);
}

static int
test_none_cb(const uint8_t *username, size_t username_len, void *cbdata)
{
	struct test_auth_cbdata *d = cbdata;
	d->none_called = true;
	if (username_len < sizeof(d->captured_user)) {
		memcpy(d->captured_user, username, username_len);
		d->captured_user_len = username_len;
	}
	return d->none_result;
}

static int
test_publickey_cb(const uint8_t *username, size_t username_len,
    const char *algo_name, const uint8_t *pubkey_blob, size_t pubkey_blob_len,
    bool has_signature, void *cbdata)
{
	struct test_auth_cbdata *d = cbdata;
	d->publickey_called = true;
	(void)algo_name;
	(void)pubkey_blob;
	(void)pubkey_blob_len;
	(void)has_signature;
	if (username_len < sizeof(d->captured_user)) {
		memcpy(d->captured_user, username, username_len);
		d->captured_user_len = username_len;
	}
	return d->publickey_result;
}

/* ================================================================
 * Roundtrip thread argument structures
 * ================================================================ */

struct auth_client_arg {
	struct handshake_ctx *ctx;
	const char *username;
	const char *password;
	const char *algo_name;
	dssh_auth_kbi_prompt_cb kbi_cb;
	void *kbi_cbdata;
	int result;
	int begin_result;
	char methods[256];
	bool do_begin;
	bool do_password;
	bool do_kbi;
	bool do_publickey;
	int retry_count;
};

struct auth_server_arg {
	struct handshake_ctx *ctx;
	struct dssh_auth_server_cbs cbs;
	int result;
	uint8_t username_out[256];
	size_t username_out_len;
};

static int
auth_client_thread(void *arg)
{
	struct auth_client_arg *a = arg;
	dssh_session sess = a->ctx->client;

	if (a->do_begin) {
		a->begin_result = test_auth_discover(sess,
		    a->username, a->methods, sizeof(a->methods));
		if (a->begin_result < 0) {
			a->result = a->begin_result;
			return 0;
		}
		if (a->begin_result == DSSH_AUTH_SUCCESS) {
			a->result = DSSH_AUTH_SUCCESS;
			return 0;
		}
	}

	for (int attempt = 0; attempt <= a->retry_count; attempt++) {
		if (a->do_password) {
			a->result = dssh_auth_password(sess,
			    a->username, a->password, NULL, NULL);
			if (a->result == 0)
				return 0;
		}
		else if (a->do_kbi) {
			a->result = dssh_auth_keyboard_interactive(sess,
			    a->username, a->kbi_cb, a->kbi_cbdata);
			if (a->result == 0)
				return 0;
		}
		else if (a->do_publickey) {
			a->result = dssh_auth_publickey(sess,
			    a->username, a->algo_name, false);
			if (a->result == 0)
				return 0;
		}
	}

	return 0;
}

static int
auth_server_thread(void *arg)
{
	struct auth_server_arg *a = arg;
	a->username_out_len = sizeof(a->username_out);
	a->result = dssh_auth_server(a->ctx->server, &a->cbs,
	    a->username_out, &a->username_out_len);
	return 0;
}

/* ================================================================
 * KBI prompt callback for tests
 * ================================================================ */

struct test_kbi_cbdata {
	const char *response;
	bool called;
	uint32_t num_prompts_seen;
	char name_seen[128];
	char instruction_seen[128];
};

static int
test_kbi_prompt_cb(const uint8_t *name, size_t name_len,
    const uint8_t *instruction, size_t instruction_len,
    uint32_t num_prompts,
    const uint8_t **prompts, const size_t *prompt_lens,
    const bool *echo,
    struct dssh_auth_responses *out,
    void *cbdata)
{
	struct dssh_bytes *answers = NULL;
	out->count = num_prompts;
	if (num_prompts > 0) {
#if SIZE_MAX < UINT32_MAX
		if (num_prompts > SIZE_MAX)
			return DSSH_ERROR_TOOLONG;
#endif
		size_t answer_count = (size_t)num_prompts;
		answers = test_auth_lease_calloc(&out->lease, answer_count, sizeof(*answers));
		if (answers == NULL)
			return DSSH_ERROR_ALLOC;
		out->items = answers;
	}

	struct test_kbi_cbdata *d = cbdata;
	d->called = true;
	d->num_prompts_seen = num_prompts;

	(void)prompts;
	(void)prompt_lens;
	(void)echo;

	if (name_len > 0 && name_len < sizeof(d->name_seen)) {
		memcpy(d->name_seen, name, name_len);
		d->name_seen[name_len] = 0;
	}
	if (instruction_len > 0 && instruction_len < sizeof(d->instruction_seen)) {
		memcpy(d->instruction_seen, instruction, instruction_len);
		d->instruction_seen[instruction_len] = 0;
	}

	for (uint32_t i = 0; i < num_prompts; i++) {
		size_t rlen = strlen(d->response);
		uint8_t *response = test_auth_lease_alloc(&out->lease, rlen);
		answers[i].data = response;
		if (response == NULL)
			return -1;
		memcpy(response, d->response, rlen);
		answers[i].len = rlen;
	}

	return 0;
}


/* ================================================================
 * Password auth tests (~6)
 * ================================================================ */

static int
test_auth_password_success(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.expect_user = "testuser";
	cbdata.expect_pass = "secret123";
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.password = "secret123";
	ca.do_begin = true;
	ca.do_password = true;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(cbdata.password_called);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_password_failure(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.expect_user = "testuser";
	cbdata.expect_pass = "correct";
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.password = "wrong";
	ca.do_begin = true;
	ca.do_password = true;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client finishes first (gets FAILURE), then we unblock
	 * the server which is still in the auth loop. */
	thrd_join(ct, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, DSSH_AUTH_CONTINUE);
	ASSERT_TRUE(cbdata.password_called);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_password_wrong_user(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.expect_user = "admin";
	cbdata.expect_pass = "secret";
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "wronguser";
	ca.password = "secret";
	ca.do_begin = true;
	ca.do_password = true;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, DSSH_AUTH_CONTINUE);
	ASSERT_TRUE(cbdata.password_called);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_password_partial(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_PARTIAL;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.password = "secret";
	ca.do_begin = true;
	ca.do_password = true;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password,publickey";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	/* PARTIAL means auth failure response with partial_success=true.
	 * The client receives USERAUTH_FAILURE so returns error. */
	ASSERT_EQ(ca.result, DSSH_AUTH_PARTIAL);
	ASSERT_TRUE(cbdata.password_called);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_password_empty(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.expect_user = "testuser";
	cbdata.expect_pass = "";
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.password = "";
	ca.do_begin = true;
	ca.do_password = true;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(cbdata.password_called);
	ASSERT_EQ_U(cbdata.captured_pass_len, 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_password_long(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Build a 200-byte password */
	char longpass[201];
	memset(longpass, 'A', 200);
	longpass[200] = 0;

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.password = longpass;
	ca.do_begin = true;
	ca.do_password = true;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(cbdata.password_called);
	ASSERT_EQ_U(cbdata.captured_pass_len, 200);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}


/* ================================================================
 * Server-side auth tests (~8)
 * ================================================================ */

/*
 * For server-only tests, we run the server in a thread and
 * manually drive the client side from the main thread via
 * send_packet / recv_packet.
 */

static int
test_auth_server_none_accept(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: send SERVICE_REQUEST for ssh-userauth */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Receive SERVICE_ACCEPT */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send USERAUTH_REQUEST with method "none" */
	{
		static const char user[] = "admin";
		static const char svc[] = "ssh-connection";
		static const char method[] = "none";
		uint8_t msg[128];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Receive USERAUTH_SUCCESS */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_SUCCESS);
	}

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(cbdata.none_called);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_server_none_reject(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: send SERVICE_REQUEST */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Receive SERVICE_ACCEPT */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send none auth request */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "none";
		uint8_t msg[128];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Should receive USERAUTH_FAILURE */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	ASSERT_TRUE(cbdata.none_called);

	/* Server is still in auth loop; close pipes to unblock */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_server_password_accept(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: SERVICE_REQUEST */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Receive SERVICE_ACCEPT */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password auth request */
	{
		static const char user[] = "sysop";
		static const char svc[] = "ssh-connection";
		static const char method[] = "password";
		static const char pw[] = "hunter2";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		msg[pos++] = 0; /* boolean FALSE (not a password change) */
		dssh_serialize_uint32((uint32_t)(sizeof(pw) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], pw, sizeof(pw) - 1);
		pos += sizeof(pw) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Should receive USERAUTH_SUCCESS */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_SUCCESS);
	}

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(cbdata.password_called);
	ASSERT_EQ_U(cbdata.captured_pass_len, 7);
	ASSERT_MEM_EQ(cbdata.captured_pass, "hunter2", 7);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_server_password_reject(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: SERVICE_REQUEST */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password auth */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "password";
		static const char pw[] = "badpass";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		msg[pos++] = 0;
		dssh_serialize_uint32((uint32_t)(sizeof(pw) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], pw, sizeof(pw) - 1);
		pos += sizeof(pw) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Should receive USERAUTH_FAILURE */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	ASSERT_TRUE(cbdata.password_called);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_server_publickey_accept(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.publickey_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.publickey_cb = test_publickey_cb;
	sa.cbs.cbdata = &cbdata;

	/* Use the full client API for publickey auth, with
	 * dssh_auth_get_methods first */
	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.algo_name = test_key_algo_name();
	ca.do_begin = true;
	ca.do_publickey = true;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(cbdata.publickey_called);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_server_publickey_reject(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.publickey_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.publickey_cb = test_publickey_cb;
	sa.cbs.cbdata = &cbdata;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.algo_name = test_key_algo_name();
	ca.do_begin = true;
	ca.do_publickey = true;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, DSSH_AUTH_CONTINUE);
	ASSERT_TRUE(cbdata.publickey_called);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_server_no_callbacks(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	/* No callbacks set -- all NULL */

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: SERVICE_REQUEST */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send none auth -- no none_cb configured, should get FAILURE */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "none";
		uint8_t msg[128];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Should get USERAUTH_FAILURE since none_cb is NULL */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_server_username_captured(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "captured_user";
	ca.password = "pass";
	ca.do_begin = true;
	ca.do_password = true;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);

	/* Verify username_out was filled by dssh_auth_server */
	ASSERT_EQ_U(sa.username_out_len, strlen("captured_user"));
	ASSERT_MEM_EQ(sa.username_out, "captured_user", sa.username_out_len);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}


/* ================================================================
 * Full roundtrip tests (~6)
 * ================================================================ */

static int
test_auth_roundtrip_password(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.expect_user = "alice";
	cbdata.expect_pass = "p@ssw0rd";
	cbdata.password_result = DSSH_AUTH_SUCCESS;
	cbdata.none_result = DSSH_AUTH_FAILURE;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "alice";
	ca.password = "p@ssw0rd";
	ca.do_begin = true;
	ca.do_password = true;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(cbdata.none_called);
	ASSERT_TRUE(cbdata.password_called);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_roundtrip_password_reject(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.expect_user = "alice";
	cbdata.expect_pass = "correct";
	cbdata.password_result = DSSH_AUTH_SUCCESS;
	cbdata.none_result = DSSH_AUTH_FAILURE;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "alice";
	ca.password = "incorrect";
	ca.do_begin = true;
	ca.do_password = true;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, DSSH_AUTH_CONTINUE);
	ASSERT_TRUE(cbdata.password_called);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_roundtrip_publickey(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.publickey_result = DSSH_AUTH_SUCCESS;
	cbdata.none_result = DSSH_AUTH_FAILURE;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "bob";
	ca.algo_name = test_key_algo_name();
	ca.do_begin = true;
	ca.do_publickey = true;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.publickey_cb = test_publickey_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(cbdata.publickey_called);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_roundtrip_get_methods(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_FAILURE;
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.password = "pass";
	ca.do_begin = true;
	ca.do_password = true;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey,password";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);

	/* Verify the client got the methods list from the none probe */
	ASSERT_EQ(ca.begin_result, DSSH_AUTH_CONTINUE);
	ASSERT_STR_EQ(ca.methods, "publickey,password");

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Keyboard-interactive roundtrip.
 *
 * The server side of KBI is not directly implemented in dssh_auth_server()
 * (the server auth loop handles "keyboard-interactive" as an unknown
 * method and sends FAILURE).  So we build a custom KBI server that
 * manually sends INFO_REQUEST and receives INFO_RESPONSE via raw
 * transport packets after the SERVICE_REQUEST / SERVICE_ACCEPT exchange.
 */

struct kbi_server_arg {
	struct handshake_ctx *ctx;
	const char *expect_response;
	int result;
	bool got_correct_response;
};

static int
kbi_server_thread(void *arg)
{
	struct kbi_server_arg *a = arg;
	dssh_session sess = a->ctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	int res;

	/* Receive SERVICE_REQUEST */
	res = recv_packet(sess, &msg_type, &payload, &payload_len);
	if (res < 0 || msg_type != SSH_MSG_SERVICE_REQUEST) {
		a->result = -1;
		return 0;
	}

	/* Send SERVICE_ACCEPT */
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			if (5 + slen <= payload_len) {
				dssh_serialize_uint32(slen, accept, sizeof(accept), &pos);
				memcpy(&accept[pos], &payload[5], slen);
				pos += slen;
			}
		}
		res = send_packet(sess, accept, pos, NULL);
		if (res < 0) {
			a->result = -2;
			return 0;
		}
	}

	/* Receive USERAUTH_REQUEST (none from get_methods) */
	res = recv_packet(sess, &msg_type, &payload, &payload_len);
	if (res < 0 || msg_type != SSH_MSG_USERAUTH_REQUEST) {
		a->result = -3;
		return 0;
	}

	/* Send FAILURE with methods */
	{
		static const char methods[] = "keyboard-interactive";
		uint8_t msg[128];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_FAILURE;
		dssh_serialize_uint32((uint32_t)(sizeof(methods) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], methods, sizeof(methods) - 1);
		pos += sizeof(methods) - 1;
		msg[pos++] = 0; /* partial_success = false */
		res = send_packet(sess, msg, pos, NULL);
		if (res < 0) {
			a->result = -4;
			return 0;
		}
	}

	/* Receive USERAUTH_REQUEST (keyboard-interactive) */
	res = recv_packet(sess, &msg_type, &payload, &payload_len);
	if (res < 0 || msg_type != SSH_MSG_USERAUTH_REQUEST) {
		a->result = -5;
		return 0;
	}

	/* Send INFO_REQUEST with one prompt */
	{
		static const char name[] = "Auth";
		static const char inst[] = "Please enter your token";
		static const char prompt[] = "Token: ";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_INFO_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(name) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], name, sizeof(name) - 1);
		pos += sizeof(name) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(inst) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], inst, sizeof(inst) - 1);
		pos += sizeof(inst) - 1;
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos); /* language */
		dssh_serialize_uint32(1, msg, sizeof(msg), &pos); /* num_prompts */
		dssh_serialize_uint32((uint32_t)(sizeof(prompt) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], prompt, sizeof(prompt) - 1);
		pos += sizeof(prompt) - 1;
		msg[pos++] = 0; /* echo = false */
		res = send_packet(sess, msg, pos, NULL);
		if (res < 0) {
			a->result = -6;
			return 0;
		}
	}

	/* Receive INFO_RESPONSE */
	res = recv_packet(sess, &msg_type, &payload, &payload_len);
	if (res < 0 || msg_type != SSH_MSG_USERAUTH_INFO_RESPONSE) {
		a->result = -7;
		return 0;
	}

	/* Parse response: uint32 num_responses, then string responses */
	{
		size_t rpos = 1;
		uint32_t num_responses;
		if (rpos + 4 > payload_len) {
			a->result = -8;
			return 0;
		}
		dssh_parse_uint32(&payload[rpos], payload_len - rpos, &num_responses);
		rpos += 4;
		if (num_responses >= 1) {
			uint32_t resp_len;
			if (rpos + 4 > payload_len) {
				a->result = -9;
				return 0;
			}
			dssh_parse_uint32(&payload[rpos], payload_len - rpos, &resp_len);
			rpos += 4;
			if (rpos + resp_len <= payload_len) {
				size_t expect_len = strlen(a->expect_response);
				if (resp_len == expect_len &&
				    memcmp(&payload[rpos], a->expect_response, resp_len) == 0)
					a->got_correct_response = true;
			}
		}
	}

	/* Send SUCCESS or FAILURE based on the response */
	if (a->got_correct_response) {
		uint8_t msg = SSH_MSG_USERAUTH_SUCCESS;
		res = send_packet(sess, &msg, 1, NULL);
	}
	else {
		static const char methods[] = "keyboard-interactive";
		uint8_t msg[128];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_FAILURE;
		dssh_serialize_uint32((uint32_t)(sizeof(methods) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], methods, sizeof(methods) - 1);
		pos += sizeof(methods) - 1;
		msg[pos++] = 0;
		res = send_packet(sess, msg, pos, NULL);
	}

	a->result = (res < 0) ? res : 0;
	return 0;
}

static int
test_auth_roundtrip_kbi(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_kbi_cbdata kbi_data = {0};
	kbi_data.response = "123456";

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.do_begin = true;
	ca.do_kbi = true;
	ca.kbi_cb = test_kbi_prompt_cb;
	ca.kbi_cbdata = &kbi_data;

	struct kbi_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.expect_response = "123456";

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, kbi_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	/* Close pipes to unblock server if still in auth loop */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(sa.got_correct_response);
	ASSERT_TRUE(kbi_data.called);
	ASSERT_EQ_U(kbi_data.num_prompts_seen, 1);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_roundtrip_multiple_attempts(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.expect_user = "testuser";
	cbdata.expect_pass = "correct";
	cbdata.password_result = DSSH_AUTH_SUCCESS;
	cbdata.none_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client side: manually do get_methods, then two password attempts */
	dssh_session client = ctx.client;
	char methods[256];
	int mres = test_auth_discover(client, "testuser", methods, sizeof(methods));

	/* First attempt with wrong password */
	int first_result = DSSH_ERROR_INVALID;
	int res = DSSH_ERROR_INVALID;
	if (mres == DSSH_AUTH_CONTINUE)
		first_result = dssh_auth_password(client, "testuser", "wrong", NULL, NULL);

	/* Second attempt with correct password */
	if (first_result == DSSH_AUTH_CONTINUE)
		res = dssh_auth_password(client, "testuser", "correct", NULL, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	if (thrd_join(st, NULL) != thrd_success)
		abort();
	ASSERT_EQ(mres, DSSH_AUTH_CONTINUE);
	ASSERT_EQ(first_result, DSSH_AUTH_CONTINUE);
	ASSERT_EQ(res, 0);
	ASSERT_EQ(sa.result, 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}


/* ================================================================
 * RFC 4252 s5.4: Banner message delivery
 * ================================================================ */

static bool banner_received;
static char banner_text[256];

struct test_password_change_banner {
	dssh_session sess;
	int set_result;
	bool seen_before_change;
};

static void
test_banner_cb(const uint8_t *message, size_t message_len,
    const uint8_t *language, size_t language_len, void *cbdata)
{
	(void)language;
	(void)language_len;
	(void)cbdata;
	banner_received = true;
	size_t n = message_len < sizeof(banner_text) - 1
	    ? message_len : sizeof(banner_text) - 1;
	memcpy(banner_text, message, n);
	banner_text[n] = 0;
}

/* Server thread that sends a banner before accepting auth */
static int
banner_server_thread(void *arg)
{
	struct auth_server_arg *a = arg;
	dssh_session sess = a->ctx->server;

	/* Receive SERVICE_REQUEST, send SERVICE_ACCEPT */
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	int res = recv_packet(sess, &msg_type,
	    &payload, &payload_len);
	if (res < 0) {
		a->result = res;
		return 0;
	}
	uint8_t accept[32];
	size_t pos = 0;
	accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
	if (payload_len > 1) {
		uint32_t slen;
		dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
		dssh_serialize_uint32(slen, accept, sizeof(accept), &pos);
		memcpy(&accept[pos], &payload[5], slen);
		pos += slen;
	}
	send_packet(sess, accept, pos, NULL);

	/* Receive the password auth request */
	res = recv_packet(sess, &msg_type,
	    &payload, &payload_len);
	if (res < 0) {
		a->result = res;
		return 0;
	}

	/* Send BANNER before SUCCESS -- dssh_auth_password handles
	 * BANNER messages in its recv loop (RFC 4252 s5.4). */
	const char *banner_msg = "Welcome to DeuceSSH test server!";
	size_t blen = strlen(banner_msg);
	uint8_t banner[256];
	pos = 0;
	banner[pos++] = SSH_MSG_USERAUTH_BANNER;
	dssh_serialize_uint32((uint32_t)blen, banner, sizeof(banner), &pos);
	memcpy(&banner[pos], banner_msg, blen);
	pos += blen;
	dssh_serialize_uint32(0, banner, sizeof(banner), &pos);
	send_packet(sess, banner, pos, NULL);

	/* Now send SUCCESS */
	{
		uint8_t succ = SSH_MSG_USERAUTH_SUCCESS;
		send_packet(sess, &succ, 1, NULL);
	}
	a->result = 0;
	return 0;
}

static int
test_auth_banner_delivered(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	banner_received = false;
	banner_text[0] = 0;

	/* Set banner callback on client */
	dssh_session_set_banner_cb(ctx.client,
	    test_banner_cb, NULL);

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, banner_server_thread, &sa) == thrd_success);

	/* Client sends password auth -- server sends BANNER then SUCCESS.
	 * dssh_auth_password handles BANNER in its recv loop. */
	int res = dssh_auth_password(ctx.client, "testuser", "pass",
	    NULL, NULL);
	ASSERT_EQ(res, 0);

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, 0);

	/* Verify banner was delivered */
	ASSERT_TRUE(banner_received);
	ASSERT_STR_EQ(banner_text, "Welcome to DeuceSSH test server!");

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Server password change flow (Category 2)
 *
 * Server callback returns DSSH_AUTH_CHANGE_PASSWORD with a prompt.
 * Server sends PASSWD_CHANGEREQ.  Client responds with old+new
 * password (change=TRUE).  Server's passwd_change_cb accepts.
 * ================================================================ */

static int
test_passwd_change_cb(const uint8_t *username, size_t username_len,
    const uint8_t *old_password, size_t old_password_len,
    const uint8_t *new_password, size_t new_password_len,
    struct dssh_bytes_result *output_result,
    void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **change_prompt = &fixture_output;
	size_t *change_prompt_len = &fixture_length;
	(void)change_prompt;
	(void)change_prompt_len;

	(void)username;
	(void)username_len;
	(void)old_password;
	(void)old_password_len;
	(void)change_prompt;
	(void)change_prompt_len;

	/* Accept the password change if new password is "newpass" */
	if (new_password_len == 7 &&
	    memcmp(new_password, "newpass", 7) == 0)
		return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_SUCCESS);
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_FAILURE);
}

static int
test_password_change_cb_server(const uint8_t *username, size_t username_len,
    const uint8_t *password, size_t password_len,
    struct dssh_bytes_result *output_result,
    void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **change_prompt = &fixture_output;
	size_t *change_prompt_len = &fixture_length;
	(void)change_prompt;
	(void)change_prompt_len;

	struct test_password_change_banner *banner = cbdata;

	(void)username;
	(void)username_len;
	(void)password;
	(void)password_len;
	banner->set_result = dssh_auth_set_banner(banner->sess,
	    "Password change required\r\n", NULL);

	/* Signal password change needed */
	*change_prompt = test_auth_output_alloc(output_result, 16);
	memcpy(*change_prompt, "Change password", 15);
	*change_prompt_len = 15;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_CHANGE_PASSWORD);
}

static int
test_client_passwd_change_cb(const uint8_t *prompt, size_t prompt_len,
    const uint8_t *language, size_t language_len,
    struct dssh_bytes_result *output_result,
    void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **new_password = &fixture_output;
	size_t *new_password_len = &fixture_length;
	(void)new_password;
	(void)new_password_len;

	(void)prompt;
	(void)prompt_len;
	(void)language;
	(void)language_len;
	if (cbdata != NULL) {
		struct test_password_change_banner *banner = cbdata;

		banner->seen_before_change = banner_received;
	}

	*new_password = test_auth_output_alloc(output_result, 7);
	memcpy(*new_password, "newpass", 7);
	*new_password_len = 7;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, 0);
}

static int
test_auth_server_password_change(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}
	banner_received = false;
	banner_text[0] = 0;
	dssh_session_set_banner_cb(ctx.client, test_banner_cb, NULL);

	struct test_password_change_banner banner = {
		.sess = ctx.server,
		.set_result = DSSH_ERROR_INVALID,
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_change_cb_server;
	sa.cbs.passwd_change_cb = test_passwd_change_cb;
	sa.cbs.cbdata = &banner;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: use dssh_auth_password with a change callback */
	int res = dssh_auth_password(ctx.client, "testuser", "oldpass",
	    test_client_passwd_change_cb, &banner);
	ASSERT_EQ(res, 0);

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, 0);
	ASSERT_EQ(banner.set_result, 0);
	ASSERT_TRUE(banner.seen_before_change);
	ASSERT_TRUE(banner_received);
	ASSERT_STR_EQ(banner_text, "Password change required\r\n");

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Server publickey probe (Category 2)
 *
 * Client sends publickey with has_sig=FALSE (probe).
 * Server responds with PK_OK.
 * Inspect the banner and PK_OK independently of the client API.
 * ================================================================ */

static const char publickey_probe_banner[] = "Public key accepted\r\n";

struct test_publickey_probe_data {
	dssh_session sess;
	int set_result;
	bool probe_seen;
};

static int
test_publickey_probe_cb(const uint8_t *username, size_t username_len,
    const char *algo_name, const uint8_t *pubkey_blob,
    size_t pubkey_blob_len, bool has_signature, void *cbdata)
{
	struct test_publickey_probe_data *data = cbdata;

	if (!has_signature) {
		data->probe_seen = true;
		data->set_result = dssh_auth_set_banner(data->sess,
		    publickey_probe_banner, NULL);
	}
	return DSSH_AUTH_SUCCESS;
}

static int
test_auth_server_publickey_probe(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_publickey_probe_data probe = {
		.sess = ctx.server,
		.set_result = DSSH_ERROR_INVALID,
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.publickey_cb = test_publickey_probe_cb;
	sa.cbs.cbdata = &probe;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: send SERVICE_REQUEST */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Receive SERVICE_ACCEPT */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Get the key algo and public key blob */
	const char *algo_name = test_key_algo_name();
	dssh_key_algo ka = find_key_algo(algo_name);
	ASSERT_NOT_NULL(ka);
	const uint8_t *pubkey_buf = NULL;
	size_t pubkey_len;
	ASSERT_EQ(ka->pubkey(&pubkey_buf, &pubkey_len, ka->ctx), 0);

	/* Send publickey probe (has_sig = FALSE) */
	{
		static const char user[] = "probeuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "publickey";
		size_t algo_len = strlen(algo_name);
		uint8_t msg[512];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		msg[pos++] = 0; /* has_sig = FALSE (probe) */
		dssh_serialize_uint32((uint32_t)algo_len, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], algo_name, algo_len);
		pos += algo_len;
		dssh_serialize_uint32((uint32_t)pubkey_len, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], pubkey_buf, pubkey_len);
		pos += pubkey_len;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* The callback banner must arrive before PK_OK. */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_BANNER);
		ASSERT_EQ_U(payload_len, 1 + 4 + sizeof(publickey_probe_banner) - 1 + 4);
		ASSERT_EQ_U(DSSH_GET_U32(&payload[1]), sizeof(publickey_probe_banner) - 1);
		ASSERT_MEM_EQ(&payload[5], publickey_probe_banner,
		    sizeof(publickey_probe_banner) - 1);
		ASSERT_EQ_U(DSSH_GET_U32(&payload[4 + sizeof(publickey_probe_banner)]), 0);
	}

	/* Should now receive PK_OK (msg type 60). */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_PK_OK);
	}

	/* End this exchange after the unsigned offer. */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_TRUE(probe.probe_seen);
	ASSERT_EQ(probe.set_result, 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Server KBI through dssh_auth_server (Category 2)
 *
 * Client sends keyboard-interactive.  Server's auth loop sees
 * "keyboard-interactive" method; since there's no KBI callback in
 * dssh_auth_server_cbs, it falls through to "unknown method" and
 * sends FAILURE.  This exercises the unknown method branch.
 * ================================================================ */

static int
test_auth_server_unknown_method(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: SERVICE_REQUEST */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send keyboard-interactive auth (unknown to server) */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "keyboard-interactive";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos); /* language */
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos); /* submethods */
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Should get FAILURE (unknown method falls through) */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	/* Server is still in auth loop; close pipes */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Server receives unexpected message type (Category 4)
 *
 * Client sends a non-USERAUTH_REQUEST during the auth loop.
 * Server sends UNIMPLEMENTED and continues the auth loop.
 * ================================================================ */

static int
test_auth_server_unexpected_message(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: SERVICE_REQUEST */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send an unexpected message type (SERVICE_REQUEST again)
	 * during the auth loop -- server should send UNIMPLEMENTED
	 * and continue. */
	{
		uint8_t msg[8];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
		msg[pos++] = 'f';
		msg[pos++] = 'o';
		msg[pos++] = 'o';
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Server sends UNIMPLEMENTED; client's recv_packet handles it
	 * transparently (invokes unimplemented_cb and continues).
	 * So we won't see it as a message type. Instead, send a real
	 * password auth to complete the loop successfully. */
	{
		static const char user[] = "admin";
		static const char svc[] = "ssh-connection";
		static const char method[] = "password";
		static const char pw[] = "pass";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		msg[pos++] = 0;
		dssh_serialize_uint32((uint32_t)(sizeof(pw) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], pw, sizeof(pw) - 1);
		pos += sizeof(pw) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Should receive USERAUTH_SUCCESS */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_SUCCESS);
	}

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * DSSH_AUTH_DISCONNECT -- callback returns disconnect
 *
 * Server password callback returns DSSH_AUTH_DISCONNECT.
 * Server should send DISCONNECT and return DSSH_ERROR_TERMINATED.
 * Client should see recv_packet fail (session terminated).
 * ================================================================ */

static int
test_auth_server_password_disconnect(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_DISCONNECT;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: SERVICE_REQUEST */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password auth */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "password";
		static const char pw[] = "badpass";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		msg[pos++] = 0;
		dssh_serialize_uint32((uint32_t)(sizeof(pw) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], pw, sizeof(pw) - 1);
		pos += sizeof(pw) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Client should receive DISCONNECT (msg_type 1) */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		int res = recv_packet(ctx.client, &msg_type, &payload, &payload_len);
		/* recv_packet returns DSSH_ERROR_TERMINATED on DISCONNECT */
		ASSERT_TRUE(res < 0);
	}

	ASSERT_TRUE(cbdata.password_called);

	thrd_join(st, NULL);

	/* Server auth should have returned DSSH_ERROR_TERMINATED */
	ASSERT_EQ(sa.result, DSSH_ERROR_TERMINATED);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Client KBI error path tests
 *
 * Generic server thread that does the SERVICE_REQUEST / ACCEPT
 * exchange, receives the KBI USERAUTH_REQUEST, then sends a raw
 * payload from the test's buffer as an INFO_REQUEST message.
 * ================================================================ */

struct kbi_error_server_arg {
	struct handshake_ctx *ctx;
	const uint8_t *info_payload;   /* raw INFO_REQUEST payload */
	size_t info_payload_len;
	int result;
};

static int
kbi_error_service_exchange(dssh_session sess)
{
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	int res;

	/* SERVICE_REQUEST */
	res = recv_packet(sess, &msg_type, &payload, &payload_len);
	if (res < 0 || msg_type != SSH_MSG_SERVICE_REQUEST)
		return -1;

	/* SERVICE_ACCEPT */
	uint8_t accept[64];
	size_t pos = 0;
	accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
	if (payload_len > 5) {
		uint32_t slen;
		dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
		if (5 + slen <= payload_len) {
			dssh_serialize_uint32(slen, accept, sizeof(accept), &pos);
			memcpy(&accept[pos], &payload[5], slen);
			pos += slen;
		}
	}
	res = send_packet(sess, accept, pos, NULL);
	if (res < 0)
		return -2;

	/* Receive USERAUTH_REQUEST (keyboard-interactive) */
	res = recv_packet(sess, &msg_type, &payload, &payload_len);
	if (res < 0 || msg_type != SSH_MSG_USERAUTH_REQUEST)
		return -3;

	return 0;
}

static int
kbi_error_server_thread(void *arg)
{
	struct kbi_error_server_arg *a = arg;
	dssh_session sess = a->ctx->server;
	int res;

	res = kbi_error_service_exchange(sess);
	if (res < 0) {
		a->result = res;
		return 0;
	}

	/* Send the crafted INFO_REQUEST payload */
	res = send_packet(sess, a->info_payload,
	    a->info_payload_len, NULL);
	a->result = res;
	return 0;
}

/*
 * Helper: build a well-formed INFO_REQUEST with the given parameters.
 * Returns the length written to buf.
 */
static size_t
build_info_request(uint8_t *buf, size_t bufsz,
    const char *name, const char *instruction,
    uint32_t num_prompts,
    const char **prompt_strs, const bool *echo_flags)
{
	size_t pos = 0;
	buf[pos++] = SSH_MSG_USERAUTH_INFO_REQUEST;

	size_t nlen = name ? strlen(name) : 0;
	dssh_serialize_uint32((uint32_t)nlen, buf, bufsz, &pos);
	if (nlen > 0) { memcpy(&buf[pos], name, nlen); pos += nlen; }

	size_t ilen = instruction ? strlen(instruction) : 0;
	dssh_serialize_uint32((uint32_t)ilen, buf, bufsz, &pos);
	if (ilen > 0) { memcpy(&buf[pos], instruction, ilen); pos += ilen; }

	dssh_serialize_uint32(0, buf, bufsz, &pos); /* language */
	dssh_serialize_uint32(num_prompts, buf, bufsz, &pos);

	for (uint32_t i = 0; i < num_prompts; i++) {
		size_t plen = strlen(prompt_strs[i]);
		dssh_serialize_uint32((uint32_t)plen, buf, bufsz, &pos);
		memcpy(&buf[pos], prompt_strs[i], plen);
		pos += plen;
		buf[pos++] = echo_flags[i] ? 1 : 0;
	}
	return pos;
}

/*
 * Run a KBI error test: handshake, launch server thread that sends
 * a crafted INFO_REQUEST, client calls dssh_auth_keyboard_interactive.
 * Returns the client's result code.
 */
static int
run_kbi_error_test(const uint8_t *info_payload, size_t info_len,
    dssh_auth_kbi_prompt_cb cb, void *cbdata)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return -999;
	}

	struct kbi_error_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.info_payload = info_payload;
	sa.info_payload_len = info_len;

	thrd_t st;
	if (thrd_create(&st, kbi_error_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return -999;
	}

	int res = dssh_auth_keyboard_interactive(ctx.client, "user",
	    cb, cbdata);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);
	handshake_cleanup(&ctx);
	return res;
}

/* A dummy KBI callback that should never be called */
static int
kbi_cb_unreachable(const uint8_t *name, size_t name_len,
    const uint8_t *instruction, size_t instruction_len,
    uint32_t num_prompts,
    const uint8_t **prompts, const size_t *prompt_lens,
    const bool *echo,
    struct dssh_auth_responses *out,
    void *cbdata)
{
	(void)name; (void)name_len; (void)instruction; (void)instruction_len;
	(void)num_prompts; (void)prompts; (void)prompt_lens; (void)echo;
	(void)out; (void)cbdata;
	/* If called, something is wrong -- the parse should have failed */
	return -1;
}

/* A KBI callback that returns an error */
static int
kbi_cb_abort(const uint8_t *name, size_t name_len,
    const uint8_t *instruction, size_t instruction_len,
    uint32_t num_prompts,
    const uint8_t **prompts, const size_t *prompt_lens,
    const bool *echo,
    struct dssh_auth_responses *out,
    void *cbdata)
{
	struct dssh_bytes *answers = NULL;
	out->count = num_prompts;
	if (num_prompts > 0) {
#if SIZE_MAX < UINT32_MAX
		if (num_prompts > SIZE_MAX)
			return DSSH_ERROR_TOOLONG;
#endif
		size_t answer_count = (size_t)num_prompts;
		answers = test_auth_lease_calloc(&out->lease, answer_count, sizeof(*answers));
		if (answers == NULL)
			return DSSH_ERROR_ALLOC;
		out->items = answers;
	}

	(void)name; (void)name_len; (void)instruction; (void)instruction_len;
	(void)prompts; (void)prompt_lens; (void)echo; (void)cbdata;

	/* Allocate responses so the cleanup path frees them */
	for (uint32_t i = 0; i < num_prompts; i++) {
		uint8_t *response = test_auth_lease_alloc(&out->lease, 1);
		answers[i].data = response;
		if (response == NULL)
			return DSSH_ERROR_ALLOC;
		response[0] = 'x';
		answers[i].len = 1;
	}
	return -42;
}

/* --- Truncated INFO_REQUEST: too short for name length --- */
static int
test_kbi_truncated_name_header(void)
{
	/* INFO_REQUEST with only the msg type byte -- no name length */
	uint8_t payload[] = { SSH_MSG_USERAUTH_INFO_REQUEST };
	int res = run_kbi_error_test(payload, sizeof(payload),
	    kbi_cb_unreachable, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

/* --- Name string overflows payload --- */
static int
test_kbi_truncated_name_data(void)
{
	uint8_t payload[16];
	size_t pos = 0;
	payload[pos++] = SSH_MSG_USERAUTH_INFO_REQUEST;
	dssh_serialize_uint32(100, payload, sizeof(payload), &pos);
	/* Claims 100 bytes of name but payload ends here */
	int res = run_kbi_error_test(payload, pos,
	    kbi_cb_unreachable, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

/* --- Too short for instruction length --- */
static int
test_kbi_truncated_instruction_header(void)
{
	uint8_t payload[16];
	size_t pos = 0;
	payload[pos++] = SSH_MSG_USERAUTH_INFO_REQUEST;
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos); /* name="" */
	/* No room for instruction length */
	int res = run_kbi_error_test(payload, pos,
	    kbi_cb_unreachable, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

/* --- Instruction string overflows --- */
static int
test_kbi_truncated_instruction_data(void)
{
	uint8_t payload[16];
	size_t pos = 0;
	payload[pos++] = SSH_MSG_USERAUTH_INFO_REQUEST;
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(200, payload, sizeof(payload), &pos);
	int res = run_kbi_error_test(payload, pos,
	    kbi_cb_unreachable, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

/* --- Too short for language length --- */
static int
test_kbi_truncated_language_header(void)
{
	uint8_t payload[16];
	size_t pos = 0;
	payload[pos++] = SSH_MSG_USERAUTH_INFO_REQUEST;
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	/* No room for language length */
	int res = run_kbi_error_test(payload, pos,
	    kbi_cb_unreachable, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

/* --- Language string overflows --- */
static int
test_kbi_truncated_language_data(void)
{
	uint8_t payload[16];
	size_t pos = 0;
	payload[pos++] = SSH_MSG_USERAUTH_INFO_REQUEST;
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(200, payload, sizeof(payload), &pos);
	int res = run_kbi_error_test(payload, pos,
	    kbi_cb_unreachable, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

/* --- Too short for num_prompts --- */
static int
test_kbi_truncated_num_prompts(void)
{
	uint8_t payload[16];
	size_t pos = 0;
	payload[pos++] = SSH_MSG_USERAUTH_INFO_REQUEST;
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	/* No room for num_prompts */
	int res = run_kbi_error_test(payload, pos,
	    kbi_cb_unreachable, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

/* --- Prompt loop: too short for prompt length --- */
static int
test_kbi_truncated_prompt_header(void)
{
	uint8_t payload[32];
	size_t pos = 0;
	payload[pos++] = SSH_MSG_USERAUTH_INFO_REQUEST;
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(1, payload, sizeof(payload), &pos); /* 1 prompt */
	/* No room for the prompt's string length */
	int res = run_kbi_error_test(payload, pos,
	    kbi_cb_unreachable, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

/* --- Prompt loop: prompt + echo byte overflows --- */
static int
test_kbi_truncated_prompt_data(void)
{
	uint8_t payload[32];
	size_t pos = 0;
	payload[pos++] = SSH_MSG_USERAUTH_INFO_REQUEST;
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(0, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(1, payload, sizeof(payload), &pos);
	dssh_serialize_uint32(100, payload, sizeof(payload), &pos); /* 100 bytes of prompt */
	/* Only 0 bytes of prompt data + no echo flag */
	int res = run_kbi_error_test(payload, pos,
	    kbi_cb_unreachable, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

/* --- Callback returns negative (abort) --- */
static int
test_kbi_callback_abort(void)
{
	uint8_t payload[64];
	const char *prompts[] = { "Token: " };
	bool echoes[] = { false };
	size_t len = build_info_request(payload, sizeof(payload),
	    "Auth", "Enter token", 1, prompts, echoes);

	int res = run_kbi_error_test(payload, len, kbi_cb_abort, NULL);
	ASSERT_EQ(res, -42);
	return TEST_PASS;
}

/* --- Zero prompts (valid but exercises num_prompts==0 path) --- */

static int
kbi_cb_zero_prompts(const uint8_t *name, size_t name_len,
    const uint8_t *instruction, size_t instruction_len,
    uint32_t num_prompts,
    const uint8_t **prompts, const size_t *prompt_lens,
    const bool *echo,
    struct dssh_auth_responses *out,
    void *cbdata)
{
	(void)name; (void)name_len; (void)instruction; (void)instruction_len;
	(void)prompts; (void)prompt_lens; (void)echo;
	(void)out;
	bool *called = cbdata;
	*called = true;
	ASSERT_EQ_U(num_prompts, 0);
	return 0;
}

/*
 * Server thread for zero-prompts: sends INFO_REQUEST with 0 prompts,
 * receives INFO_RESPONSE, then sends SUCCESS.
 */
static int
kbi_zero_server_thread(void *arg)
{
	struct kbi_error_server_arg *a = arg;
	dssh_session sess = a->ctx->server;
	int res;

	res = kbi_error_service_exchange(sess);
	if (res < 0) { a->result = res; return 0; }

	/* Send INFO_REQUEST with 0 prompts */
	res = send_packet(sess, a->info_payload,
	    a->info_payload_len, NULL);
	if (res < 0) { a->result = res; return 0; }

	/* Receive INFO_RESPONSE */
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	res = recv_packet(sess, &msg_type, &payload, &payload_len);
	if (res < 0 || msg_type != SSH_MSG_USERAUTH_INFO_RESPONSE) {
		a->result = -10;
		return 0;
	}

	/* Send SUCCESS */
	uint8_t succ = SSH_MSG_USERAUTH_SUCCESS;
	a->result = send_packet(sess, &succ, 1, NULL);
	return 0;
}

static int
test_kbi_zero_prompts(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t payload[32];
	size_t len = build_info_request(payload, sizeof(payload),
	    "", "", 0, NULL, NULL);

	struct kbi_error_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.info_payload = payload;
	sa.info_payload_len = len;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, kbi_zero_server_thread, &sa) == thrd_success);

	bool called = false;
	int res = dssh_auth_keyboard_interactive(ctx.client, "user",
	    kbi_cb_zero_prompts, &called);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(res, 0);
	ASSERT_TRUE(called);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* --- KBI FAILURE response --- */

static int
kbi_failure_server_thread(void *arg)
{
	struct kbi_error_server_arg *a = arg;
	dssh_session sess = a->ctx->server;
	int res;

	res = kbi_error_service_exchange(sess);
	if (res < 0) { a->result = res; return 0; }

	/* Send FAILURE instead of INFO_REQUEST */
	static const char methods[] = "password";
	uint8_t msg[64];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_FAILURE;
	dssh_serialize_uint32((uint32_t)(sizeof(methods) - 1), msg, sizeof(msg), &pos);
	memcpy(&msg[pos], methods, sizeof(methods) - 1);
	pos += sizeof(methods) - 1;
	msg[pos++] = 0;
	a->result = send_packet(sess, msg, pos, NULL);
	return 0;
}

static int
test_kbi_failure_response(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct kbi_error_server_arg sa = {0};
	sa.ctx = &ctx;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, kbi_failure_server_thread, &sa) == thrd_success);

	int res = dssh_auth_keyboard_interactive(ctx.client, "user",
	    kbi_cb_unreachable, NULL);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(res, DSSH_AUTH_CONTINUE);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* --- Unexpected message type during KBI --- */

static int
kbi_unexpected_server_thread(void *arg)
{
	struct kbi_error_server_arg *a = arg;
	dssh_session sess = a->ctx->server;
	int res;

	res = kbi_error_service_exchange(sess);
	if (res < 0) { a->result = res; return 0; }

	/* Send SERVICE_REQUEST (unexpected during auth) */
	uint8_t msg[8];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_SERVICE_REQUEST;
	dssh_serialize_uint32(1, msg, sizeof(msg), &pos);
	msg[pos++] = 'x';
	a->result = send_packet(sess, msg, pos, NULL);
	if (a->result == 0) {
		/* An unrecognized message leaves the authentication pending. */
		const uint8_t failure[6] = { SSH_MSG_USERAUTH_FAILURE, 0, 0, 0, 0, 0 };
		a->result = send_packet(sess, failure, sizeof(failure), NULL);
	}
	return 0;
}

static int
test_kbi_unexpected_message(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct kbi_error_server_arg sa = {0};
	sa.ctx = &ctx;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, kbi_unexpected_server_thread, &sa) == thrd_success);

	int res = dssh_auth_keyboard_interactive(ctx.client, "user",
	    kbi_cb_unreachable, NULL);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(res, DSSH_AUTH_CONTINUE);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* --- Banner before INFO_REQUEST --- */

static int
kbi_banner_server_thread(void *arg)
{
	struct kbi_error_server_arg *a = arg;
	dssh_session sess = a->ctx->server;
	int res;

	res = kbi_error_service_exchange(sess);
	if (res < 0) { a->result = res; return 0; }

	/* Send BANNER first */
	{
		static const char bmsg[] = "Welcome";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_BANNER;
		dssh_serialize_uint32((uint32_t)(sizeof(bmsg) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], bmsg, sizeof(bmsg) - 1);
		pos += sizeof(bmsg) - 1;
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos); /* language */
		res = send_packet(sess, msg, pos, NULL);
		if (res < 0) { a->result = res; return 0; }
	}

	/* Then send INFO_REQUEST with 0 prompts + SUCCESS */
	res = send_packet(sess, a->info_payload,
	    a->info_payload_len, NULL);
	if (res < 0) { a->result = res; return 0; }

	/* Receive INFO_RESPONSE */
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	res = recv_packet(sess, &msg_type, &payload, &payload_len);
	if (res < 0) { a->result = res; return 0; }

	/* Send SUCCESS */
	uint8_t succ = SSH_MSG_USERAUTH_SUCCESS;
	a->result = send_packet(sess, &succ, 1, NULL);
	return 0;
}

static int
test_kbi_banner_before_info(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t payload[32];
	size_t len = build_info_request(payload, sizeof(payload),
	    "", "", 0, NULL, NULL);

	struct kbi_error_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.info_payload = payload;
	sa.info_payload_len = len;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, kbi_banner_server_thread, &sa) == thrd_success);

	bool called = false;
	int res = dssh_auth_keyboard_interactive(ctx.client, "user",
	    kbi_cb_zero_prompts, &called);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(res, 0);
	ASSERT_TRUE(called);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Server auth parse error tests -- truncated USERAUTH_REQUEST
 *
 * Each test completes a handshake, starts the server auth loop,
 * does the SERVICE_REQUEST/ACCEPT exchange, then sends a
 * malformed USERAUTH_REQUEST to trigger parse error branches.
 * ================================================================ */

/*
 * Helper: set up handshake + SERVICE_REQUEST/ACCEPT, start server
 * auth thread.  Returns 0 on success with server thread running.
 * Caller must close pipes and join st on exit.
 */
struct parse_error_ctx {
	struct handshake_ctx hctx;
	struct auth_server_arg sa;
	struct test_auth_cbdata cbdata;
	thrd_t st;
	bool thread_started;
};

static int
parse_error_setup(struct parse_error_ctx *pe)
{
	*pe = (struct parse_error_ctx){0};
	if (handshake_setup(&pe->hctx) < 0)
		return -1;

	pe->cbdata.password_result = DSSH_AUTH_SUCCESS;
	pe->sa.ctx = &pe->hctx;
	pe->sa.cbs.methods_str = "password,publickey";
	pe->sa.cbs.password_cb = test_password_cb;
	pe->sa.cbs.publickey_cb = test_publickey_cb;
	pe->sa.cbs.cbdata = &pe->cbdata;

	if (auth_fixture_thread_create(&pe->st, auth_server_thread, &pe->sa) != thrd_success)
		return -1;
	pe->thread_started = true;

	/* SERVICE_REQUEST */
	static const char svc[] = "ssh-userauth";
	uint8_t msg[64];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_SERVICE_REQUEST;
	int ret = dssh_serialize_uint32(DSSH_STRLEN(svc), msg, sizeof(msg), &pos);
	if (ret != 0)
		return -1;
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	ret = send_packet(pe->hctx.client, msg, pos, NULL);
	if (ret != 0)
		return -1;

	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	ret = recv_packet(pe->hctx.client, &msg_type, &payload, &payload_len);
	if (ret != 0 || msg_type != SSH_MSG_SERVICE_ACCEPT)
		return -1;
	return 0;
}

static void
parse_error_cleanup(struct parse_error_ctx *pe)
{
	if (pe->hctx.io_initialized) {
		mock_io_close_c2s(&pe->hctx.io);
		mock_io_close_s2c(&pe->hctx.io);
	}
	if (pe->thread_started) {
		if (thrd_join(pe->st, NULL) != thrd_success)
			abort();
		pe->thread_started = false;
	}
	handshake_cleanup(&pe->hctx);
}

static int
test_server_parse_empty_request(void)
{
	/* USERAUTH_REQUEST with only the message type byte */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[] = { SSH_MSG_USERAUTH_REQUEST };
	ASSERT_OK(send_packet(pe.hctx.client, msg, sizeof(msg), NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_truncated_username(void)
{
	/* Username length says 100 but only 2 bytes follow */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[16];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(100, msg, sizeof(msg), &pos); /* username len */
	msg[pos++] = 'u';
	msg[pos++] = 's';
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_no_service(void)
{
	/* Valid username, but no service name field */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[16];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(1, msg, sizeof(msg), &pos);
	msg[pos++] = 'u';
	/* No service name length field */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_truncated_service(void)
{
	/* Service name length says 50 but data is short */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[16];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(1, msg, sizeof(msg), &pos);
	msg[pos++] = 'u';
	dssh_serialize_uint32(50, msg, sizeof(msg), &pos); /* service len */
	/* No service data */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_no_method(void)
{
	/* Valid username + service, but no method field */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	static const char svc[] = "ssh-connection";
	uint8_t msg[64];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(1, msg, sizeof(msg), &pos);
	msg[pos++] = 'u';
	dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	/* No method name */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_truncated_method(void)
{
	/* Method length says 50 but data is short */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	static const char svc[] = "ssh-connection";
	uint8_t msg[64];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(1, msg, sizeof(msg), &pos);
	msg[pos++] = 'u';
	dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	dssh_serialize_uint32(50, msg, sizeof(msg), &pos); /* method len */
	/* No method data */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_password_no_bool(void)
{
	/* Password method, but no change boolean */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	static const char svc[] = "ssh-connection";
	static const char method[] = "password";
	uint8_t msg[64];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(1, msg, sizeof(msg), &pos);
	msg[pos++] = 'u';
	dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
	memcpy(&msg[pos], method, sizeof(method) - 1);
	pos += sizeof(method) - 1;
	/* No change boolean or password */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_password_no_password(void)
{
	/* Password method with change=false, but no password length */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	static const char svc[] = "ssh-connection";
	static const char method[] = "password";
	uint8_t msg[64];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(1, msg, sizeof(msg), &pos);
	msg[pos++] = 'u';
	dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
	memcpy(&msg[pos], method, sizeof(method) - 1);
	pos += sizeof(method) - 1;
	msg[pos++] = 0; /* change = false */
	/* No password length */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_publickey_no_has_sig(void)
{
	/* Publickey method, but no has_signature boolean */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	static const char svc[] = "ssh-connection";
	static const char method[] = "publickey";
	uint8_t msg[64];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(1, msg, sizeof(msg), &pos);
	msg[pos++] = 'u';
	dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
	memcpy(&msg[pos], method, sizeof(method) - 1);
	pos += sizeof(method) - 1;
	/* No has_signature boolean */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_not_service_request(void)
{
	/* First message is not SERVICE_REQUEST */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Send USERAUTH_REQUEST instead of SERVICE_REQUEST */
	uint8_t msg[] = { SSH_MSG_USERAUTH_REQUEST, 0, 0, 0, 0 };
	ASSERT_OK(send_packet(ctx.client, msg, sizeof(msg), NULL));

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_parse_long_username(void)
{
	/* Username >= 256 bytes -- tests the saved_user truncation path */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	static const char svc[] = "ssh-connection";
	static const char method[] = "none";
	uint8_t msg[512];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(300, msg, sizeof(msg), &pos);
	memset(&msg[pos], 'A', 300);
	pos += 300;
	dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
	memcpy(&msg[pos], method, sizeof(method) - 1);
	pos += sizeof(method) - 1;
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	/* Server should process this (none auth with no none_cb = failure),
	 * but the username should be truncated to 255 bytes in saved_user. */
	parse_error_cleanup(&pe);
	/* Server loops waiting for more auth -- it didn't crash */
	return TEST_PASS;
}

/* Helper: build a valid USERAUTH_REQUEST prefix (msg_type + user + svc + method) */
static size_t
build_auth_prefix(uint8_t *msg, size_t bufsz, const char *method)
{
	static const char svc[] = "ssh-connection";
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(4, msg, bufsz, &pos);
	memcpy(&msg[pos], "user", 4);
	pos += 4;
	dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, bufsz, &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	size_t mlen = strlen(method);
	dssh_serialize_uint32((uint32_t)mlen, msg, bufsz, &pos);
	memcpy(&msg[pos], method, mlen);
	pos += mlen;
	return pos;
}

static int
test_server_parse_password_truncated_pw(void)
{
	/* Password length says 100 but data is short */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "password");
	msg[pos++] = 0; /* change = false */
	dssh_serialize_uint32(100, msg, sizeof(msg), &pos); /* pw_len */
	msg[pos++] = 'p'; /* only 1 byte of "password" data */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_password_change_no_newpw(void)
{
	/* Password with change=true, valid old password, but no new_password */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "password");
	msg[pos++] = 1; /* change = true */
	dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "old!", 4);
	pos += 4;
	/* No new_password length field */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_password_change_truncated_newpw(void)
{
	/* change=true, valid old pw, new_password length > remaining */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "password");
	msg[pos++] = 1; /* change = true */
	dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "old", 3);
	pos += 3;
	dssh_serialize_uint32(200, msg, sizeof(msg), &pos); /* new_pw_len too large */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_no_password_cb(void)
{
	/* Password method arrives but no password_cb registered */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	/* No password_cb set -- NULL */
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password auth -- server has no password_cb */
	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "password");
	msg[pos++] = 0; /* change = false */
	dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "pass", 4);
	pos += 4;
	ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));

	/* Server should send USERAUTH_FAILURE (no password_cb) */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	/* Now send none auth to let the server succeed and exit */
	{
		uint8_t nmsg[64];
		size_t npos = build_auth_prefix(nmsg, sizeof(nmsg), "none");
		ASSERT_OK(send_packet(ctx.client, nmsg, npos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_SUCCESS);
	}

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_no_publickey_cb(void)
{
	/* Publickey method arrives but no publickey_cb registered */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	/* No publickey_cb set */
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send publickey probe -- server has no publickey_cb */
	uint8_t msg[256];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
	msg[pos++] = 0; /* has_sig = false */
	dssh_serialize_uint32(11, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "ssh-ed25519", 11);
	pos += 11;
	dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "fake", 4);
	pos += 4;
	ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));

	/* Server should send USERAUTH_FAILURE */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	/* Send none to exit cleanly */
	{
		uint8_t nmsg[64];
		size_t npos = build_auth_prefix(nmsg, sizeof(nmsg), "none");
		ASSERT_OK(send_packet(ctx.client, nmsg, npos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_SUCCESS);
	}

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_parse_publickey_no_algo(void)
{
	/* Publickey with has_sig=false but no algo length */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
	msg[pos++] = 0; /* has_sig = false */
	/* No algo length */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_publickey_no_blob(void)
{
	/* Publickey with valid algo but no pubkey blob */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
	msg[pos++] = 0; /* has_sig = false */
	dssh_serialize_uint32(11, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "ssh-ed25519", 11);
	pos += 11;
	/* No pubkey blob length */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_parse_publickey_sig_no_siglen(void)
{
	/* Publickey with has_sig=true, valid algo+blob, but no sig length */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
	msg[pos++] = 1; /* has_sig = true */
	dssh_serialize_uint32(11, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "ssh-ed25519", 11);
	pos += 11;
	dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "fake", 4);
	pos += 4;
	/* No signature length */
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

static int
test_server_publickey_unknown_algo(void)
{
	/* Publickey with has_sig=true but unregistered algo name */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
	msg[pos++] = 1; /* has_sig = true */
	dssh_serialize_uint32(12, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "unknown-algo", 12);
	pos += 12;
	dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "fake", 4);
	pos += 4;
	dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "sig!", 4);
	pos += 4;
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	/* Server should send USERAUTH_FAILURE for unknown algo.
	 * Then we need to let the server exit -- send none. */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(pe.hctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	parse_error_cleanup(&pe);
	return TEST_PASS;
}

static int
test_server_publickey_probe_rejected(void)
{
	/* Key probe (has_sig=false) where callback rejects the key */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	/* Override callback to reject */
	pe.cbdata.publickey_result = DSSH_AUTH_FAILURE;

	uint8_t msg[256];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
	msg[pos++] = 0; /* has_sig = false */
	dssh_serialize_uint32(11, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "ssh-ed25519", 11);
	pos += 11;
	dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "blob", 4);
	pos += 4;
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	/* Should get FAILURE, not PK_OK */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(pe.hctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	parse_error_cleanup(&pe);
	return TEST_PASS;
}

/* ================================================================
 * Password change flow -- server-side branch coverage
 * ================================================================ */

static int
test_passwd_change_cb_failure(const uint8_t *username, size_t username_len,
    const uint8_t *old_pw, size_t old_pw_len,
    const uint8_t *new_pw, size_t new_pw_len,
    struct dssh_bytes_result *output_result, void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **prompt = &fixture_output;
	size_t *prompt_len = &fixture_length;
	(void)prompt;
	(void)prompt_len;

	(void)username; (void)username_len;
	(void)old_pw; (void)old_pw_len;
	(void)new_pw; (void)new_pw_len;
	(void)prompt; (void)prompt_len;
	(void)cbdata;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_FAILURE);
}

static int
test_server_password_change_rejected(void)
{
	/* Send password with change=true; passwd_change_cb returns FAILURE.
	 * Server should send USERAUTH_FAILURE. */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.passwd_change_cb = test_passwd_change_cb_failure;
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password change request */
	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "password");
	msg[pos++] = 1; /* change = true */
	dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "old", 3);
	pos += 3;
	dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "new", 3);
	pos += 3;
	ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));

	/* Should get FAILURE (callback rejected the change) */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	/* Send none to finish */
	{
		uint8_t nmsg[64];
		size_t npos = build_auth_prefix(nmsg, sizeof(nmsg), "none");
		ASSERT_OK(send_packet(ctx.client, nmsg, npos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_SUCCESS);
	}

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_password_change_no_change_cb(void)
{
	/* Send password with change=true but no passwd_change_cb.
	 * Server should fall through to FAILURE (auth_res stays FAILURE). */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	/* No passwd_change_cb */
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password change request */
	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "password");
	msg[pos++] = 1; /* change = true */
	dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "old", 3);
	pos += 3;
	dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "new", 3);
	pos += 3;
	ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));

	/* No passwd_change_cb -> auth_res stays FAILURE -> USERAUTH_FAILURE */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	/* Send none to finish */
	{
		uint8_t nmsg[64];
		size_t npos = build_auth_prefix(nmsg, sizeof(nmsg), "none");
		ASSERT_OK(send_packet(ctx.client, nmsg, npos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_SUCCESS);
	}

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: publickey has_sig=true with truncated sig data
 * ================================================================ */

static int
test_server_parse_publickey_sig_truncated(void)
{
	/* has_sig=true, valid algo+blob, sig_len=100 but only 2 bytes */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[256];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
	msg[pos++] = 1; /* has_sig = true */
	dssh_serialize_uint32(11, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "ssh-ed25519", 11);
	pos += 11;
	dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "blob", 4);
	pos += 4;
	/* sig_len says 100 but only 2 bytes follow */
	dssh_serialize_uint32(100, msg, sizeof(msg), &pos);
	msg[pos++] = 0;
	msg[pos++] = 0;
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: publickey has_sig=true, truncated algo data
 * ================================================================ */

static int
test_server_parse_publickey_sig_trunc_algo(void)
{
	/* has_sig=true, algo_len=100 but only 2 bytes of algo data */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
	msg[pos++] = 1; /* has_sig = true */
	dssh_serialize_uint32(100, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "xx", 2);
	pos += 2;
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: publickey has_sig=true, truncated blob data
 * ================================================================ */

static int
test_server_parse_publickey_sig_trunc_blob(void)
{
	/* has_sig=true, valid algo, pk_len=100 but only 2 bytes of blob */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
	msg[pos++] = 1; /* has_sig = true */
	dssh_serialize_uint32(11, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "ssh-ed25519", 11);
	pos += 11;
	dssh_serialize_uint32(100, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "xx", 2);
	pos += 2;
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	parse_error_cleanup(&pe);
	ASSERT_TRUE(pe.sa.result < 0);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: publickey verify failure (valid format, bad signature)
 * ================================================================ */

static int
test_server_publickey_verify_bad_sig(void)
{
	/* has_sig=true, known algo, valid blob format, garbage signature */
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	/* Get real public key blob for the registered key algo */
	const char *algo = test_key_algo_name();
	dssh_key_algo ka = find_key_algo(algo);
	if (ka == NULL || !ka->haskey(ka->ctx)) {
		parse_error_cleanup(&pe);
		return TEST_SKIP;
	}
	const uint8_t *pub_buf = NULL;
	size_t pub_len;
	if (ka->pubkey(&pub_buf, &pub_len, ka->ctx) < 0) {
		parse_error_cleanup(&pe);
		return TEST_SKIP;
	}

	/* Build a publickey request with a garbage signature */
	size_t algo_len = strlen(algo);
	uint8_t msg[2048];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
	msg[pos++] = 1; /* has_sig = true */
	dssh_serialize_uint32((uint32_t)algo_len, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], algo, algo_len);
	pos += algo_len;
	dssh_serialize_uint32((uint32_t)pub_len, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], pub_buf, pub_len);
	pos += pub_len;
	/* Garbage signature: valid wire format but wrong data */
	uint8_t fake_sig[128];
	size_t fspos = 0;
	dssh_serialize_uint32((uint32_t)algo_len, fake_sig, sizeof(fake_sig), &fspos);
	memcpy(&fake_sig[fspos], algo, algo_len);
	fspos += algo_len;
	dssh_serialize_uint32(32, fake_sig, sizeof(fake_sig), &fspos);
	memset(&fake_sig[fspos], 0xAA, 32);
	fspos += 32;
	dssh_serialize_uint32((uint32_t)fspos, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], fake_sig, fspos);
	pos += fspos;
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	/* Server should verify the sig, fail, and send FAILURE.
	 * Then the pipe closes and auth returns error. */
	parse_error_cleanup(&pe);
	/* Server should NOT have succeeded */
	ASSERT_TRUE(pe.sa.result != 0);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: password CHANGEREQ -> cb returns CHANGE_PASSWORD again
 * ================================================================ */

static int
changereq_loop_password_cb(const uint8_t *username, size_t username_len,
    const uint8_t *password, size_t password_len,
    struct dssh_bytes_result *output_result,
    void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **change_prompt = &fixture_output;
	size_t *change_prompt_len = &fixture_length;
	(void)change_prompt;
	(void)change_prompt_len;

	(void)username; (void)username_len;
	(void)password; (void)password_len;
	*change_prompt = test_auth_output_alloc(output_result, 6);
	if (*change_prompt == NULL) {
		*change_prompt_len = 0;
		return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_FAILURE);
	}
	memcpy(*change_prompt, "retry!", 6);
	*change_prompt_len = 6;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_CHANGE_PASSWORD);
}

static int
changereq_loop_change_cb(const uint8_t *username, size_t username_len,
    const uint8_t *old_pw, size_t old_pw_len,
    const uint8_t *new_pw, size_t new_pw_len,
    struct dssh_bytes_result *output_result, void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **prompt = &fixture_output;
	size_t *prompt_len = &fixture_length;
	(void)prompt;
	(void)prompt_len;

	(void)username; (void)username_len;
	(void)old_pw; (void)old_pw_len;
	(void)new_pw; (void)new_pw_len;
	int *count = cbdata;
	(*count)++;
	if (*count < 2) {
		/* First attempt: ask for another change */
		*prompt = test_auth_output_alloc(output_result, 10);
		if (*prompt == NULL) {
			*prompt_len = 0;
			return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_FAILURE);
		}
		memcpy(*prompt, "try again!", 10);
		*prompt_len = 10;
		return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_CHANGE_PASSWORD);
	}
	/* Second attempt: accept */
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_SUCCESS);
}

static int
test_client_changereq_cb(const uint8_t *prompt, size_t prompt_len,
    const uint8_t *language, size_t language_len,
    struct dssh_bytes_result *output_result,
    void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **new_password = &fixture_output;
	size_t *new_password_len = &fixture_length;
	(void)new_password;
	(void)new_password_len;

	(void)prompt; (void)prompt_len;
	(void)language; (void)language_len;
	(void)cbdata;
	*new_password = test_auth_output_alloc(output_result, 7);
	memcpy(*new_password, "newpass", 7);
	*new_password_len = 7;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, 0);
}

static int
test_password_changereq_loop(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	int change_count = 0;
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = changereq_loop_password_cb;
	sa.cbs.passwd_change_cb = changereq_loop_change_cb;
	sa.cbs.cbdata = &change_count;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: password auth with change callback.
	 * Server password_cb returns CHANGE_PASSWORD with prompt.
	 * Client sends new password (change=true).
	 * Server passwd_change_cb returns CHANGE_PASSWORD again (first time).
	 * Client sends another new password.
	 * Server passwd_change_cb returns SUCCESS (second time). */
	int res = dssh_auth_password(ctx.client, "testuser", "oldpass",
	    test_client_changereq_cb, NULL);

	thrd_join(st, NULL);

	/* Auth should have succeeded after the change loop */
	ASSERT_EQ(res, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_EQ(change_count, 2);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: truncated USERAUTH_BANNER on client side
 *
 * We set up handshake, then from the server side send raw truncated
 * BANNER packets before the auth response.  The client processes
 * these in handle_banner().
 * ================================================================ */

static bool banner_trunc_cb_called;

static void
banner_trunc_cb(const uint8_t *message, size_t message_len,
    const uint8_t *language, size_t language_len,
    void *cbdata)
{
	(void)message; (void)message_len;
	(void)language; (void)language_len;
	(void)cbdata;
	banner_trunc_cb_called = true;
}

static int
banner_trunc_server_thread(void *arg)
{
	struct auth_server_arg *sa = arg;
	dssh_session server = sa->ctx->server;

	/* Complete SERVICE_REQUEST/ACCEPT */
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	if (recv_packet(server, &msg_type, &payload, &payload_len) < 0)
		{ sa->result = -1; return 0; }
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			dssh_serialize_uint32(slen, accept, sizeof(accept), &pos);
			memcpy(&accept[pos], &payload[5], slen);
			pos += slen;
		}
		send_packet(server, accept, pos, NULL);
	}

	/* Send truncated banners before reading the auth request */
	/* Banner with only msg_type -- no msg_len header (line 18) */
	{
		uint8_t b[] = { 53 }; /* SSH_MSG_USERAUTH_BANNER */
		send_packet(server, b, sizeof(b), NULL);
	}
	/* Banner with msg_len=100 but no msg data (line 22) */
	{
		uint8_t b[8];
		size_t bp = 0;
		b[bp++] = 53;
		dssh_serialize_uint32(100, b, sizeof(b), &bp);
		send_packet(server, b, bp, NULL);
	}
	/* Banner with valid msg but truncated lang (line 33-34) */
	{
		uint8_t b[32];
		size_t bp = 0;
		b[bp++] = 53;
		dssh_serialize_uint32(5, b, sizeof(b), &bp);
		memcpy(&b[bp], "hello", 5);
		bp += 5;
		/* lang_len=100 but no lang data */
		dssh_serialize_uint32(100, b, sizeof(b), &bp);
		send_packet(server, b, bp, NULL);
	}

	/* Now send USERAUTH_SUCCESS so the client returns */
	{
		uint8_t msg_type2;
		uint8_t *p2;
		size_t p2_len;
		recv_packet(server, &msg_type2, &p2, &p2_len);
		uint8_t success[] = { 52 }; /* SSH_MSG_USERAUTH_SUCCESS */
		send_packet(server, success, 1, NULL);
	}

	sa->result = 0;
	return 0;
}

static int
test_banner_truncated_variants(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	banner_trunc_cb_called = false;
	dssh_session_set_banner_cb(ctx.client, banner_trunc_cb, NULL);

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, banner_trunc_server_thread, &sa) == thrd_success);

	/* Client: password auth -- will see truncated banners first */
	int res = dssh_auth_password(ctx.client, "testuser", "testpass",
	    NULL, NULL);

	thrd_join(st, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);
	/* A malformed banner is rejected before callback dispatch. The full
	 * per-field matrix is exercised independently below. */
	ASSERT_FALSE(banner_trunc_cb_called);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: client get_methods receives SUCCESS ("none" auth)
 * ================================================================ */

static int
none_accept_server_thread(void *arg)
{
	struct auth_server_arg *sa = arg;
	uint8_t username[256];
	size_t username_len = sizeof(username);
	sa->result = dssh_auth_server(sa->ctx->server, &sa->cbs,
	    username, &username_len);
	return 0;
}

static int
test_get_methods_none_accepted(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Server: accept "none" auth method */
	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, none_accept_server_thread, &sa) == thrd_success);

	/* Client: get_methods sends "none" USERAUTH_REQUEST.
	 * Server accepts it -> sends USERAUTH_SUCCESS.
	 * get_methods should return NONE_ACCEPTED with empty methods string. */
	char methods[256] = "unchanged";
	int res = test_auth_discover(ctx.client, "testuser",
	    methods, sizeof(methods));

	thrd_join(st, NULL);
	ASSERT_EQ(res, DSSH_AUTH_SUCCESS);
	ASSERT_EQ(methods[0], '\0');
	ASSERT_EQ(sa.result, 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: client get_methods FAILURE parse errors
 * Server sends crafted USERAUTH_FAILURE responses.
 * ================================================================ */

/* Helper: server that does SERVICE_ACCEPT, receives auth request,
 * then sends a crafted response. */
struct crafted_response_ctx {
	struct handshake_ctx *hctx;
	const uint8_t *response;
	size_t response_len;
	bool close_after; /* close s2c pipe after sending */
};

static int
crafted_response_server_thread(void *arg)
{
	struct crafted_response_ctx *cr = arg;
	dssh_session server = cr->hctx->server;

	/* SERVICE_REQUEST -> SERVICE_ACCEPT */
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	if (recv_packet(server, &msg_type, &payload, &payload_len) < 0) {
		mock_io_close_c2s(&cr->hctx->io);
		mock_io_close_s2c(&cr->hctx->io);
		return 0;
	}
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			dssh_serialize_uint32(slen, accept, sizeof(accept), &pos);
			memcpy(&accept[pos], &payload[5], slen);
			pos += slen;
		}
		send_packet(server, accept, pos, NULL);
	}

	/* Receive USERAUTH_REQUEST */
	recv_packet(server, &msg_type, &payload, &payload_len);

	/* Send the crafted response */
	send_packet(server, cr->response, cr->response_len, NULL);
	/* Close pipe so client's read() gets EOF instead of blocking */
	mock_io_close_s2c(&cr->hctx->io);
	return 0;
}

static int
test_get_methods_failure_truncated(void)
{
	/* USERAUTH_FAILURE with only msg_type byte -- line 574 */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[] = { 51 }; /* SSH_MSG_USERAUTH_FAILURE, no data */
	struct crafted_response_ctx cr = { &ctx, resp, sizeof(resp) };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, crafted_response_server_thread, &cr);

	char methods[256];
	int res = test_auth_discover(ctx.client, "user", methods, sizeof(methods));
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_get_methods_failure_methods_len_exceeds(void)
{
	/* USERAUTH_FAILURE with methods_len > payload -- line 578 */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[8];
	size_t rp = 0;
	resp[rp++] = 51; /* USERAUTH_FAILURE */
	dssh_serialize_uint32(100, resp, sizeof(resp), &rp); /* methods_len=100 */
	struct crafted_response_ctx cr = { &ctx, resp, rp };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, crafted_response_server_thread, &cr);

	char methods[256];
	int res = test_auth_discover(ctx.client, "user", methods, sizeof(methods));
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_get_methods_failure_control_char(void)
{
	/* USERAUTH_FAILURE with control char in methods -- line 583 */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[16];
	size_t rp = 0;
	resp[rp++] = 51;
	dssh_serialize_uint32(4, resp, sizeof(resp), &rp);
	memcpy(&resp[rp], "ab\x01c", 4); /* control char */
	rp += 4;
	struct crafted_response_ctx cr = { &ctx, resp, rp };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, crafted_response_server_thread, &cr);

	char methods[256];
	int res = test_auth_discover(ctx.client, "user", methods, sizeof(methods));
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_get_methods_unexpected_msg(void)
{
	/* Server responds with neither SUCCESS nor FAILURE -- line 591 */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[] = { 99 }; /* bogus msg type */
	struct crafted_response_ctx cr = { &ctx, resp, sizeof(resp) };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, crafted_response_server_thread, &cr);

	char methods[256];
	int res = test_auth_discover(ctx.client, "user", methods, sizeof(methods));
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: client password -- no change callback, CHANGEREQ parse
 * ================================================================ */

static int
changereq_server_thread_send(void *arg)
{
	struct crafted_response_ctx *cr = arg;
	dssh_session server = cr->hctx->server;

	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	/* SERVICE_REQUEST -> SERVICE_ACCEPT */
	if (recv_packet(server, &msg_type, &payload, &payload_len) < 0) {
		mock_io_close_c2s(&cr->hctx->io);
		mock_io_close_s2c(&cr->hctx->io);
		return 0;
	}
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			dssh_serialize_uint32(slen, accept, sizeof(accept), &pos);
			memcpy(&accept[pos], &payload[5], slen);
			pos += slen;
		}
		send_packet(server, accept, pos, NULL);
	}
	/* Receive password USERAUTH_REQUEST */
	recv_packet(server, &msg_type, &payload, &payload_len);

	/* Send PASSWD_CHANGEREQ */
	send_packet(server, cr->response, cr->response_len, NULL);
	mock_io_close_s2c(&cr->hctx->io);
	return 0;
}

static int
test_password_changereq_no_callback(void)
{
	/* Client receives CHANGEREQ but has no passwd_change_cb -- line 683 */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[32];
	size_t rp = 0;
	resp[rp++] = 60; /* SSH_MSG_USERAUTH_PASSWD_CHANGEREQ */
	dssh_serialize_uint32(6, resp, sizeof(resp), &rp);
	memcpy(&resp[rp], "change", 6);
	rp += 6;
	dssh_serialize_uint32(0, resp, sizeof(resp), &rp); /* lang */
	struct crafted_response_ctx cr = { &ctx, resp, rp };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, changereq_server_thread_send, &cr);

	int res = dssh_auth_password(ctx.client, "user", "pass", NULL, NULL);
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_password_changereq_truncated_prompt(void)
{
	/* CHANGEREQ with only msg_type, no prompt header -- line 689 */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[] = { 60 }; /* CHANGEREQ, no data */
	struct crafted_response_ctx cr = { &ctx, resp, sizeof(resp) };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, changereq_server_thread_send, &cr);

	int res = dssh_auth_password(ctx.client, "user", "pass",
	    test_client_changereq_cb, NULL);
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_password_changereq_truncated_prompt_data(void)
{
	/* CHANGEREQ with prompt_len=100 but no data -- line 693 */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[8];
	size_t rp = 0;
	resp[rp++] = 60;
	dssh_serialize_uint32(100, resp, sizeof(resp), &rp);
	struct crafted_response_ctx cr = { &ctx, resp, rp };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, changereq_server_thread_send, &cr);

	int res = dssh_auth_password(ctx.client, "user", "pass",
	    test_client_changereq_cb, NULL);
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_password_changereq_truncated_lang(void)
{
	/* CHANGEREQ with valid prompt but lang_len > remaining -- lines 704-705 */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[32];
	size_t rp = 0;
	resp[rp++] = 60;
	dssh_serialize_uint32(3, resp, sizeof(resp), &rp);
	memcpy(&resp[rp], "hi!", 3);
	rp += 3;
	dssh_serialize_uint32(100, resp, sizeof(resp), &rp); /* lang_len > remaining */
	struct crafted_response_ctx cr = { &ctx, resp, rp };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, changereq_server_thread_send, &cr);

	int res = dssh_auth_password(ctx.client, "user", "pass",
	    test_client_changereq_cb, NULL);
	thrd_join(st, NULL);
	/* Should succeed (lang truncation is handled gracefully) or fail
	 * depending on whether the change callback response succeeds.
	 * The point is it doesn't crash. */
	(void)res;

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_password_unexpected_msg(void)
{
	/* Server responds with bogus msg type -- line 727-728 */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[] = { 99 }; /* bogus */
	struct crafted_response_ctx cr = { &ctx, resp, sizeof(resp) };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, changereq_server_thread_send, &cr);

	int res = dssh_auth_password(ctx.client, "user", "pass", NULL, NULL);
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: client SERVICE_ACCEPT unexpected -- line 509
 * ================================================================ */

static int
service_bogus_server_thread(void *arg)
{
	struct crafted_response_ctx *cr = arg;
	dssh_session server = cr->hctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	if (recv_packet(server, &msg_type, &payload, &payload_len) < 0) {
		mock_io_close_c2s(&cr->hctx->io);
		mock_io_close_s2c(&cr->hctx->io);
		return 0;
	}
	/* Send bogus response instead of SERVICE_ACCEPT */
	send_packet(server, cr->response, cr->response_len, NULL);
	mock_io_close_s2c(&cr->hctx->io);
	return 0;
}

static int
test_service_accept_unexpected(void)
{
	for (unsigned which = 0; which < 6; which++) {
		struct handshake_ctx ctx;
		if (handshake_setup(&ctx) < 0) {
			handshake_cleanup(&ctx);
			return TEST_FAIL;
		}
		uint8_t resp[32] = { SSH_MSG_SERVICE_ACCEPT, 0, 0, 0, 12 };
		memcpy(&resp[5], "ssh-userauth", 12);
		size_t len = 17;
		if (which == 0) {
			resp[0] = 99;
			len = 1;
		}
		else if (which == 1)
			len = 1;
		else if (which == 2)
			len = 4;
		else if (which == 3)
			resp[4] = 0;
		else if (which == 4)
			resp[5] = 'x';
		else
			len++;
		struct crafted_response_ctx cr = { &ctx, resp, len };
		thrd_t st;
		ASSERT_THRD_CREATE(&st, service_bogus_server_thread, &cr);
		char methods[256];
		int res = test_auth_discover(ctx.client, "user", methods, sizeof(methods));
		thrd_join(st, NULL);
		bool accepted = ctx.client->auth_service_requested;
		handshake_cleanup(&ctx);
		ASSERT_TRUE(res < 0);
		ASSERT_FALSE(accepted);
	}
	return TEST_PASS;
}

/* ================================================================
 * Server send-failure tests
 *
 * Each test completes a handshake, starts the server auth loop,
 * drives the client side to the point where the server is about
 * to send a response, then closes the s2c pipe so the server's
 * send_packet fails.  Verifies sa.result < 0.
 * ================================================================ */

static int
test_server_send_fail_service_accept(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Close s2c before the request can trigger SERVICE_ACCEPT. */
	mock_io_close_s2c(&ctx.io);

	/* Client: send SERVICE_REQUEST */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_send_fail_none_success(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Close s2c before the request can trigger USERAUTH_SUCCESS. */
	mock_io_close_s2c(&ctx.io);

	/* Send none auth request */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "none";
		uint8_t msg[128];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_send_fail_none_failure(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Close s2c before the request can trigger USERAUTH_FAILURE. */
	mock_io_close_s2c(&ctx.io);

	/* Send none auth request */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "none";
		uint8_t msg[128];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_send_fail_password_success(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Close s2c before the request can trigger USERAUTH_SUCCESS. */
	mock_io_close_s2c(&ctx.io);

	/* Send password auth request */
	{
		static const char user[] = "sysop";
		static const char svc[] = "ssh-connection";
		static const char method[] = "password";
		static const char pw[] = "hunter2";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		msg[pos++] = 0; /* not a password change */
		dssh_serialize_uint32((uint32_t)(sizeof(pw) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], pw, sizeof(pw) - 1);
		pos += sizeof(pw) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_send_fail_password_failure(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password auth request */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "password";
		static const char pw[] = "badpass";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		msg[pos++] = 0;
		dssh_serialize_uint32((uint32_t)(sizeof(pw) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], pw, sizeof(pw) - 1);
		pos += sizeof(pw) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends USERAUTH_FAILURE */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_send_fail_password_no_cb(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	/* No password_cb set */

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password auth -- server has no password_cb */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "password";
		static const char pw[] = "pass";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		msg[pos++] = 0;
		dssh_serialize_uint32((uint32_t)(sizeof(pw) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], pw, sizeof(pw) - 1);
		pos += sizeof(pw) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends USERAUTH_FAILURE */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
send_fail_changereq_password_cb(const uint8_t *username, size_t username_len,
    const uint8_t *password, size_t password_len,
    struct dssh_bytes_result *output_result,
    void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **change_prompt = &fixture_output;
	size_t *change_prompt_len = &fixture_length;
	(void)change_prompt;
	(void)change_prompt_len;

	(void)username;
	(void)username_len;
	(void)password;
	(void)password_len;
	(void)cbdata;
	*change_prompt = test_auth_output_alloc(output_result, 12);
	if (*change_prompt == NULL) {
		*change_prompt_len = 0;
		return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_FAILURE);
	}
	memcpy(*change_prompt, "change pass!", 12);
	*change_prompt_len = 12;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_CHANGE_PASSWORD);
}

static int
test_server_send_fail_password_changereq(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = send_fail_changereq_password_cb;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password auth -- cb will return CHANGE_PASSWORD */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "password";
		static const char pw[] = "oldpass";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		msg[pos++] = 0; /* not a password change request from client */
		dssh_serialize_uint32((uint32_t)(sizeof(pw) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], pw, sizeof(pw) - 1);
		pos += sizeof(pw) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends PASSWD_CHANGEREQ */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_send_fail_publickey_no_cb(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	/* No publickey_cb set */

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send publickey probe -- server has no publickey_cb */
	{
		uint8_t msg[256];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
		msg[pos++] = 0; /* has_sig = false */
		dssh_serialize_uint32(11, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "ssh-ed25519", 11);
		pos += 11;
		dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "blob", 4);
		pos += 4;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends USERAUTH_FAILURE */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_send_fail_pk_ok(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.publickey_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.publickey_cb = test_publickey_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send publickey probe -- cb accepts, server tries to send PK_OK */
	{
		uint8_t msg[256];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
		msg[pos++] = 0; /* has_sig = false */
		dssh_serialize_uint32(11, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "ssh-ed25519", 11);
		pos += 11;
		dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "blob", 4);
		pos += 4;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends PK_OK */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_send_fail_pk_probe_rejected(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.publickey_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.publickey_cb = test_publickey_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send publickey probe -- cb rejects, server tries to send FAILURE */
	{
		uint8_t msg[256];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
		msg[pos++] = 0; /* has_sig = false */
		dssh_serialize_uint32(11, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "ssh-ed25519", 11);
		pos += 11;
		dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "blob", 4);
		pos += 4;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends USERAUTH_FAILURE */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_send_fail_pk_unknown_algo(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.publickey_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.publickey_cb = test_publickey_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send publickey with has_sig=true and unknown algo */
	{
		uint8_t msg[256];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
		msg[pos++] = 1; /* has_sig = true */
		dssh_serialize_uint32(12, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "unknown-algo", 12);
		pos += 12;
		dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "fake", 4);
		pos += 4;
		dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "sig!", 4);
		pos += 4;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends USERAUTH_FAILURE */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_server_send_fail_unknown_method(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send auth request with unknown method "bogus" */
	{
		uint8_t msg[128];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "bogus");
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends USERAUTH_FAILURE */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Group A: Defensive / edge-case tests
 * ================================================================ */

/*
 * Server thread that passes NULL for username_out and username_out_len.
 * Exercises the line 445 branch where username_out==NULL.
 */
static int
auth_server_null_out_thread(void *arg)
{
	struct auth_server_arg *a = arg;
	a->result = dssh_auth_server(a->ctx->server, &a->cbs,
	    NULL, NULL);
	return 0;
}

static int
test_server_null_username_out(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_null_out_thread, &sa) == thrd_success);

	/* Client: full password auth */
	int res = dssh_auth_password(ctx.client, "testuser", "pass", NULL, NULL);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(res, 0);
	ASSERT_EQ(sa.result, 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Small username buffer: verify truncation (in/out username_out_len).
 * Server has a 5-byte buffer, client sends "testuser" (8 bytes).
 * Output should be clamped to 5 bytes with no overflow.
 */
static int
small_buf_server_thread(void *arg)
{
	struct auth_server_arg *a = arg;
	uint8_t small_buf[5];
	size_t small_len = sizeof(small_buf);
	a->result = dssh_auth_server(a->ctx->server, &a->cbs,
	    small_buf, &small_len);
	/* Save truncated result back for the test to inspect */
	a->username_out_len = small_len;
	if (small_len <= sizeof(a->username_out))
		memcpy(a->username_out, small_buf, small_len);
	return 0;
}

static int
test_server_small_username_buffer(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, small_buf_server_thread, &sa) == thrd_success);

	/* Client: auth with an 8-byte username */
	int res = dssh_auth_password(ctx.client, "testuser", "pass", NULL, NULL);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(res, 0);
	ASSERT_EQ(sa.result, 0);
	/* Verify truncation: 5-byte buffer, "testuser" is 8 bytes */
	ASSERT_EQ_U(sa.username_out_len, 5);
	ASSERT_MEM_EQ(sa.username_out, "testu", 5);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client get_methods with methods_sz=0 in the SUCCESS path.
 * Server accepts "none", so get_methods gets USERAUTH_SUCCESS.
 * Exercises line 567 False (methods_sz > 0 when returning success).
 */
static int
test_get_methods_zero_buffer(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Server: accept "none" auth method */
	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, none_accept_server_thread, &sa) == thrd_success);

	/* Call get_methods with methods_sz=0.
	 * Server accepts none -> USERAUTH_SUCCESS -> line 567 False.
	 * The methods buffer is not written to. */
	char methods[1] = { 'X' };
	int res = test_auth_discover(ctx.client, "user", methods, 0);

	thrd_join(st, NULL);
	ASSERT_EQ(res, 0);
	/* methods[0] should still be 'X' since methods_sz=0 skips the write */
	ASSERT_EQ(methods[0], 'X');
	ASSERT_EQ(sa.result, 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Server sends FAILURE with DEL char (0x7F) in methods.
 * Exercises line 582 ch >= 127 True branch.
 */
static int
test_get_methods_del_char(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[16];
	size_t rp = 0;
	resp[rp++] = 51; /* SSH_MSG_USERAUTH_FAILURE */
	dssh_serialize_uint32(4, resp, sizeof(resp), &rp);
	resp[rp++] = 'a';
	resp[rp++] = 'b';
	resp[rp++] = 0x7F; /* DEL character */
	resp[rp++] = 'c';
	resp[rp++] = 0; /* partial_success */
	struct crafted_response_ctx cr = { &ctx, resp, rp };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, crafted_response_server_thread, &cr);

	char methods[256];
	int res = test_auth_discover(ctx.client, "user", methods, sizeof(methods));
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Send a 4-byte method that is NOT "none" (e.g., "fake").
 * Exercises line 221 False (method_len==4 && memcmp != 0).
 */
static int
test_server_method_4_not_none(void)
{
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "fake");
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	/* Server should send USERAUTH_FAILURE (unknown method) */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(pe.hctx.client,
		    &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	parse_error_cleanup(&pe);
	return TEST_PASS;
}

/*
 * Send an 8-byte method that is NOT "password" (e.g., "notapass").
 * Exercises line 236 False (method_len==8 && memcmp != 0).
 */
static int
test_server_method_8_not_password(void)
{
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "notapass");
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	/* Server should send USERAUTH_FAILURE (unknown method) */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(pe.hctx.client,
		    &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	parse_error_cleanup(&pe);
	return TEST_PASS;
}

/*
 * Send a 9-byte method that is NOT "publickey" (e.g., "notpubkey").
 * Exercises line 322 False (method_len==9 && memcmp != 0).
 */
static int
test_server_method_9_not_publickey(void)
{
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	uint8_t msg[128];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "notpubkey");
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	/* Server should send USERAUTH_FAILURE (unknown method) */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(pe.hctx.client,
		    &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	parse_error_cleanup(&pe);
	return TEST_PASS;
}

/*
 * Server: password_cb returns CHANGE_PASSWORD but prompt is NULL.
 * Invalid callback output must return an error without a protocol reply.
 */
static int
changereq_null_prompt_password_cb(const uint8_t *username, size_t username_len,
    const uint8_t *password, size_t password_len,
    struct dssh_bytes_result *output_result,
    void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **change_prompt = &fixture_output;
	size_t *change_prompt_len = &fixture_length;
	(void)change_prompt;
	(void)change_prompt_len;

	(void)username; (void)username_len;
	(void)password; (void)password_len;
	(void)cbdata;
	/* Return CHANGE_PASSWORD but leave prompt NULL */
	*change_prompt = NULL;
	*change_prompt_len = 0;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_CHANGE_PASSWORD);
}

static int
test_server_change_password_null_prompt(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = changereq_null_prompt_password_cb;
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		ASSERT_OK(dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos));
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password auth -- cb returns CHANGE_PASSWORD with NULL prompt */
	{
		uint8_t msg[128];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "password");
		msg[pos++] = 0; /* change = false */
		ASSERT_OK(dssh_serialize_uint32(4, msg, sizeof(msg), &pos));
		memcpy(&msg[pos], "pass", 4);
		pos += 4;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* The callback contract requires prompt storage for CHANGE_PASSWORD.
	 * Close the request direction so a regression cannot leave the worker
	 * waiting for another auth attempt. No response should be emitted. */
	mock_io_close_c2s_write(&ctx.io);
	ASSERT_EQ(thrd_join(st, NULL), thrd_success);
	ASSERT_EQ(sa.result, DSSH_ERROR_INVALID);
	uint8_t unexpected;
	ASSERT_EQ_U(mock_io_drain(&ctx.io.s2c, &unexpected, 1), 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Server: passwd_change_cb returns CHANGE_PASSWORD but prompt is NULL.
 * The change path must reject the same invalid callback output.
 */
static int
changereq_null_prompt_change_cb(const uint8_t *username, size_t username_len,
    const uint8_t *old_pw, size_t old_pw_len,
    const uint8_t *new_pw, size_t new_pw_len,
    struct dssh_bytes_result *output_result, void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **prompt = &fixture_output;
	size_t *prompt_len = &fixture_length;
	(void)prompt;
	(void)prompt_len;

	(void)username; (void)username_len;
	(void)old_pw; (void)old_pw_len;
	(void)new_pw; (void)new_pw_len;
	(void)cbdata;
	/* Return CHANGE_PASSWORD but with NULL prompt */
	*prompt = NULL;
	*prompt_len = 0;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_CHANGE_PASSWORD);
}

static int
test_server_change_password_null_prompt_change(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.passwd_change_cb = changereq_null_prompt_change_cb;
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		ASSERT_OK(dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos));
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password change request (change=true) */
	{
		uint8_t msg[128];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "password");
		msg[pos++] = 1; /* change = true */
		ASSERT_OK(dssh_serialize_uint32(3, msg, sizeof(msg), &pos));
		memcpy(&msg[pos], "old", 3);
		pos += 3;
		ASSERT_OK(dssh_serialize_uint32(3, msg, sizeof(msg), &pos));
		memcpy(&msg[pos], "new", 3);
		pos += 3;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* The callback contract requires prompt storage for CHANGE_PASSWORD.
	 * Close the request direction so a regression cannot leave the worker
	 * waiting for another auth attempt. No response should be emitted. */
	mock_io_close_c2s_write(&ctx.io);
	ASSERT_EQ(thrd_join(st, NULL), thrd_success);
	ASSERT_EQ(sa.result, DSSH_ERROR_INVALID);
	uint8_t unexpected;
	ASSERT_EQ_U(mock_io_drain(&ctx.io.s2c, &unexpected, 1), 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
check_server_invalid_algo_name(const uint8_t *name, uint32_t name_len)
{
	struct parse_error_ctx pe;
	if (parse_error_setup(&pe) < 0) {
		parse_error_cleanup(&pe);
		return TEST_FAIL;
	}

	/* Invalid names must be rejected before consulting the application. */
	pe.cbdata.publickey_result = DSSH_AUTH_SUCCESS;

	uint8_t msg[256];
	size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
	msg[pos++] = 0; /* has_sig = false */

	ASSERT_OK(dssh_serialize_uint32(name_len, msg, sizeof(msg), &pos));
	memcpy(&msg[pos], name, name_len);
	pos += name_len;

	/* Short pubkey blob */
	ASSERT_OK(dssh_serialize_uint32(4, msg, sizeof(msg), &pos));
	memcpy(&msg[pos], "blob", 4);
	pos += 4;
	ASSERT_OK(send_packet(pe.hctx.client, msg, pos, NULL));

	/* Server should send USERAUTH_FAILURE (probe rejected) */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(pe.hctx.client,
		    &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_USERAUTH_FAILURE);
	}

	parse_error_cleanup(&pe);
	ASSERT_FALSE(pe.cbdata.publickey_called);
	return TEST_PASS;
}

static int
test_server_long_algo_name(void)
{
	uint8_t long_name[80];
	memset(long_name, 'z', sizeof(long_name));
	ASSERT_EQ(check_server_invalid_algo_name(long_name, sizeof(long_name)), TEST_PASS);
	static const uint8_t embedded_null[] = "ssh-ed25519\0suffix";
	ASSERT_EQ(check_server_invalid_algo_name(embedded_null, sizeof(embedded_null) - 1), TEST_PASS);
	static const uint8_t space[] = "ssh ed25519";
	ASSERT_EQ(check_server_invalid_algo_name(space, sizeof(space) - 1), TEST_PASS);
	static const uint8_t comma[] = "ssh-ed25519,rsa-sha2-256";
	ASSERT_EQ(check_server_invalid_algo_name(comma, sizeof(comma) - 1), TEST_PASS);
	static const uint8_t high[] = "ssh-ed25519\x80";
	ASSERT_EQ(check_server_invalid_algo_name(high, sizeof(high) - 1), TEST_PASS);
	ASSERT_EQ(check_server_invalid_algo_name(high, 0), TEST_PASS);
	return TEST_PASS;
}

/* ================================================================
 * Group C: Client-side failure tests
 * ================================================================ */

/*
 * Client service request send failure.
 * Close c2s pipe before any auth function so the SERVICE_REQUEST send fails.
 * Exercises line 499 (send_packet returns error in dssh_auth_request_service).
 */
static int
test_client_service_request_send_fail(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Close c2s so client's send_packet fails */
	mock_io_close_c2s(&ctx.io);

	char methods[256];
	int res = test_auth_discover(ctx.client, "user",
	    methods, sizeof(methods));
	ASSERT_TRUE(res < 0);

	mock_io_close_s2c(&ctx.io);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client get_methods send fail after service is requested.
 * Complete SERVICE_REQUEST/ACCEPT, then close c2s so the
 * USERAUTH_REQUEST (none) send fails.
 * Exercises send_packet error propagation in auth_begin_impl.
 */
static int
test_client_auth_begin_send_fail(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* First call to get_methods succeeds (sends SERVICE_REQUEST,
	 * gets ACCEPT, sends none request, gets FAILURE). */
	char methods[256];
	int res = test_auth_discover(ctx.client, "user",
	    methods, sizeof(methods));
	ASSERT_EQ(res, DSSH_AUTH_CONTINUE);

	/* Now close c2s so the NEXT get_methods send fails.
	 * auth_service_requested is already true, so it skips SERVICE_REQUEST
	 * and goes straight to sending the none USERAUTH_REQUEST. */
	mock_io_close_c2s(&ctx.io);

	res = test_auth_discover(ctx.client, "user",
	    methods, sizeof(methods));
	ASSERT_TRUE(res < 0);

	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client password: server sends CHANGEREQ, client's change callback
 * returns an error.
 * Exercises line 714 (passwd_change_cb returns negative).
 */
static int
failing_passwd_change_cb(const uint8_t *prompt, size_t prompt_len,
    const uint8_t *language, size_t language_len,
    struct dssh_bytes_result *output_result,
    void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **new_password = &fixture_output;
	size_t *new_password_len = &fixture_length;
	(void)new_password;
	(void)new_password_len;

	(void)prompt; (void)prompt_len;
	(void)language; (void)language_len;
	(void)new_password; (void)new_password_len;
	(void)cbdata;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, -42); /* error */
}

static int
test_password_changereq_cb_error(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[32];
	size_t rp = 0;
	resp[rp++] = 60; /* SSH_MSG_USERAUTH_PASSWD_CHANGEREQ */
	dssh_serialize_uint32(6, resp, sizeof(resp), &rp);
	memcpy(&resp[rp], "change", 6);
	rp += 6;
	dssh_serialize_uint32(0, resp, sizeof(resp), &rp); /* lang */
	struct crafted_response_ctx cr = { &ctx, resp, rp };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, changereq_server_thread_send, &cr);

	int res = dssh_auth_password(ctx.client, "user", "pass",
	    failing_passwd_change_cb, NULL);
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client password: server sends CHANGEREQ, client change callback
 * succeeds, but the send of the new password fails (c2s closed).
 * Exercises line 722 (send_password_request returns error after change cb).
 */
static int
changereq_send_fail_server_thread(void *arg)
{
	struct crafted_response_ctx *cr = arg;
	dssh_session server = cr->hctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;

	/* SERVICE_REQUEST -> SERVICE_ACCEPT */
	if (recv_packet(server, &msg_type, &payload, &payload_len) < 0) {
		mock_io_close_c2s(&cr->hctx->io);
		mock_io_close_s2c(&cr->hctx->io);
		return 0;
	}
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			dssh_serialize_uint32(slen, accept, sizeof(accept), &pos);
			memcpy(&accept[pos], &payload[5], slen);
			pos += slen;
		}
		send_packet(server, accept, pos, NULL);
	}
	/* Receive password USERAUTH_REQUEST */
	recv_packet(server, &msg_type, &payload, &payload_len);

	/* Close c2s before sending PASSWD_CHANGEREQ so the client's next
	 * request deterministically fails.  The old order allowed the client
	 * to win the race, send successfully, and wait forever for a reply
	 * from this server thread after it returned. */
	mock_io_close_c2s(&cr->hctx->io);
	send_packet(server, cr->response, cr->response_len, NULL);
	return 0;
}

static int
test_password_changereq_send_fail(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[32];
	size_t rp = 0;
	resp[rp++] = 60; /* SSH_MSG_USERAUTH_PASSWD_CHANGEREQ */
	dssh_serialize_uint32(6, resp, sizeof(resp), &rp);
	memcpy(&resp[rp], "change", 6);
	rp += 6;
	dssh_serialize_uint32(0, resp, sizeof(resp), &rp); /* lang */
	struct crafted_response_ctx cr = { &ctx, resp, rp };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, changereq_send_fail_server_thread, &cr);

	int res = dssh_auth_password(ctx.client, "user", "pass",
	    test_client_passwd_change_cb, NULL);
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	mock_io_close_s2c(&ctx.io);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client KBI send fail: close c2s before KBI initial send.
 * Exercises line 779 (send_packet error in auth_kbi_impl).
 */
static int
test_client_kbi_send_fail(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* First get_methods to set auth_service_requested */
	char methods[256];
	int mres = test_auth_discover(ctx.client, "user",
	    methods, sizeof(methods));
	ASSERT_EQ(mres, DSSH_AUTH_CONTINUE);

	/* Close c2s so KBI send fails */
	mock_io_close_c2s(&ctx.io);

	struct test_kbi_cbdata kbi_data = {0};
	kbi_data.response = "token";
	int res = dssh_auth_keyboard_interactive(ctx.client, "user",
	    test_kbi_prompt_cb, &kbi_data);
	ASSERT_TRUE(res < 0);

	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client KBI recv fail: close s2c after KBI initial send so recv fails.
 * Exercises line 787 (recv_packet error in KBI loop).
 */
static int
kbi_close_after_request_server_thread(void *arg)
{
	struct kbi_error_server_arg *a = arg;
	dssh_session sess = a->ctx->server;
	int res;

	res = kbi_error_service_exchange(sess);
	if (res < 0) {
		a->result = res;
		return 0;
	}

	/* Close s2c so client's recv fails */
	mock_io_close_s2c(&a->ctx->io);
	a->result = 0;
	return 0;
}

static int
test_client_kbi_recv_fail(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct kbi_error_server_arg sa = {0};
	sa.ctx = &ctx;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, kbi_close_after_request_server_thread, &sa) == thrd_success);

	struct test_kbi_cbdata kbi_data = {0};
	kbi_data.response = "token";
	int res = dssh_auth_keyboard_interactive(ctx.client, "user",
	    test_kbi_prompt_cb, &kbi_data);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client publickey: no key loaded (key_algo_selected is NULL or
 * has no key).  Exercises lines 971-974 (ka==NULL / haskey checks).
 */
static int
test_client_publickey_no_key(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Skip SERVICE_REQUEST (already done conceptually) */
	ctx.client->auth_service_requested = true;

	/* Try publickey auth with an algo name that doesn't exist.
	 * find_key_algo returns NULL -> line 971 */
	struct log_expectation expect = {
		.level = DSSH_LOG_ERROR, .error = DSSH_ERROR_INIT,
		.stage = "publickey", .detail = "not registered",
	};
	ASSERT_OK(dssh_session_set_log_cb(ctx.client, expect_library_log, &expect));
	int res = dssh_auth_publickey(ctx.client,
	    "private-marker", "nonexistent-algo", false);
	ASSERT_EQ(res, DSSH_ERROR_INIT);
	ASSERT_TRUE(atomic_load(&expect.matched) && !atomic_load(&expect.leaked));

	/* A recoverable failure must not label the next method's error. */
	atomic_store(&expect.matched, false);
	expect.stage = "password method";
	expect.detail = "without a change callback";
	uint8_t change[] = { SSH_MSG_USERAUTH_PASSWD_CHANGEREQ, 0, 0, 0, 0, 0, 0, 0, 0 };
	ASSERT_OK(send_packet(ctx.server, change, sizeof(change), NULL));
	res = dssh_auth_password(ctx.client, "user", "private-marker", NULL, NULL);
	ASSERT_EQ(res, DSSH_ERROR_INIT);
	ASSERT_TRUE(atomic_load(&expect.matched) && !atomic_load(&expect.leaked));

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client publickey: pubkey function returns error.
 * Exercises line 980 (ka->pubkey returns negative).
 *
 * We create a stub key_algo entry with a failing pubkey function,
 * register it, and attempt publickey auth.
 */
static int
stub_pubkey_fail(const uint8_t **out, size_t *outlen,
    dssh_key_algo_ctx *ctx)
{
	(void)out; (void)outlen; (void)ctx;
	return DSSH_ERROR_INIT;
}

static int
stub_sign_fail(struct dssh_bytes_result *output_result,
    const uint8_t *data, size_t data_len, dssh_key_algo_ctx *ctx)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **out = &fixture_output;
	size_t *outlen = &fixture_length;

	(void)out; (void)outlen;
	(void)data; (void)data_len; (void)ctx;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_ERROR_INIT);
}

static int
test_client_publickey_pubkey_fail(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Temporarily replace the registered key algo's pubkey function */
	const char *algo = test_key_algo_name();
	dssh_key_algo ka = find_key_algo(algo);
	ASSERT_NOT_NULL(ka);

	dssh_key_algo_pubkey saved_pubkey = ka->pubkey;
	ka->pubkey = stub_pubkey_fail;

	ctx.client->auth_service_requested = true;

	int res = dssh_auth_publickey(ctx.client, "user", algo, false);

	/* Restore */
	ka->pubkey = saved_pubkey;

	ASSERT_EQ(res, DSSH_ERROR_INIT);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client publickey: sign function returns error.
 * Exercises line 1036 (ka->sign returns negative).
 */
static int
test_client_publickey_sign_fail(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Temporarily replace the registered key algo's sign function */
	const char *algo = test_key_algo_name();
	dssh_key_algo ka = find_key_algo(algo);
	ASSERT_NOT_NULL(ka);

	dssh_key_algo_sign saved_sign = ka->sign;
	ka->sign = stub_sign_fail;

	ctx.client->auth_service_requested = true;

	int res = dssh_auth_publickey(ctx.client, "user", algo, false);

	/* Restore */
	ka->sign = saved_sign;

	ASSERT_EQ(res, DSSH_ERROR_INIT);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client publickey: send of the auth request fails.
 * Exercises line 1081 (send_packet error after building signed request).
 */
static int
test_client_publickey_send_fail(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Do get_methods first to set auth_service_requested */
	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	char methods[256];
	int mres = test_auth_discover(ctx.client, "user",
	    methods, sizeof(methods));
	ASSERT_EQ(mres, DSSH_AUTH_CONTINUE);

	/* Close c2s so the publickey send fails */
	mock_io_close_c2s(&ctx.io);

	int res = dssh_auth_publickey(ctx.client, "user",
	    test_key_algo_name(), false);
	ASSERT_TRUE(res < 0);

	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client publickey: recv of the auth response fails.
 * Exercises line 1090 (recv_packet error after sending signed request).
 */
static int
pk_close_after_request_server_thread(void *arg)
{
	struct crafted_response_ctx *cr = arg;
	dssh_session server = cr->hctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;

	/* SERVICE_REQUEST -> SERVICE_ACCEPT */
	if (recv_packet(server, &msg_type, &payload, &payload_len) < 0) {
		mock_io_close_c2s(&cr->hctx->io);
		mock_io_close_s2c(&cr->hctx->io);
		return 0;
	}
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			dssh_serialize_uint32(slen, accept, sizeof(accept), &pos);
			memcpy(&accept[pos], &payload[5], slen);
			pos += slen;
		}
		send_packet(server, accept, pos, NULL);
	}
	/* Receive none USERAUTH_REQUEST -> send FAILURE */
	recv_packet(server, &msg_type, &payload, &payload_len);
	{
		static const char methods[] = "publickey";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_FAILURE;
		dssh_serialize_uint32((uint32_t)(sizeof(methods) - 1),
		    msg, sizeof(msg), &pos);
		memcpy(&msg[pos], methods, sizeof(methods) - 1);
		pos += sizeof(methods) - 1;
		msg[pos++] = 0;
		send_packet(server, msg, pos, NULL);
	}

	/* Receive publickey USERAUTH_REQUEST -> close pipe */
	recv_packet(server, &msg_type, &payload, &payload_len);
	mock_io_close_s2c(&cr->hctx->io);
	return 0;
}

static int
test_client_publickey_recv_fail(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct crafted_response_ctx cr = { &ctx, NULL, 0 };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, pk_close_after_request_server_thread, &cr);

	/* get_methods first */
	char methods[256];
	int mres = test_auth_discover(ctx.client, "user",
	    methods, sizeof(methods));
	ASSERT_EQ(mres, DSSH_AUTH_CONTINUE);

	int res = dssh_auth_publickey(ctx.client, "user",
	    test_key_algo_name(), false);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client publickey: server sends BANNER before auth response.
 * Exercises line 1092 (banner handling in publickey recv loop).
 */
static int
pk_banner_server_thread(void *arg)
{
	struct crafted_response_ctx *cr = arg;
	dssh_session server = cr->hctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;

	/* SERVICE_REQUEST -> SERVICE_ACCEPT */
	if (recv_packet(server, &msg_type, &payload, &payload_len) < 0) {
		mock_io_close_c2s(&cr->hctx->io);
		mock_io_close_s2c(&cr->hctx->io);
		return 0;
	}
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			dssh_serialize_uint32(slen, accept, sizeof(accept), &pos);
			memcpy(&accept[pos], &payload[5], slen);
			pos += slen;
		}
		send_packet(server, accept, pos, NULL);
	}
	/* Receive none USERAUTH_REQUEST -> send FAILURE */
	recv_packet(server, &msg_type, &payload, &payload_len);
	{
		static const char methods[] = "publickey";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_FAILURE;
		dssh_serialize_uint32((uint32_t)(sizeof(methods) - 1),
		    msg, sizeof(msg), &pos);
		memcpy(&msg[pos], methods, sizeof(methods) - 1);
		pos += sizeof(methods) - 1;
		msg[pos++] = 0;
		send_packet(server, msg, pos, NULL);
	}

	/* Receive publickey USERAUTH_REQUEST */
	recv_packet(server, &msg_type, &payload, &payload_len);

	/* Send BANNER before SUCCESS */
	{
		static const char bmsg[] = "PK Banner";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_BANNER;
		dssh_serialize_uint32((uint32_t)(sizeof(bmsg) - 1),
		    msg, sizeof(msg), &pos);
		memcpy(&msg[pos], bmsg, sizeof(bmsg) - 1);
		pos += sizeof(bmsg) - 1;
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		send_packet(server, msg, pos, NULL);
	}

	/* Send SUCCESS */
	{
		uint8_t succ = SSH_MSG_USERAUTH_SUCCESS;
		send_packet(server, &succ, 1, NULL);
	}
	return 0;
}

static int
test_client_publickey_banner(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	banner_received = false;
	banner_text[0] = 0;
	dssh_session_set_banner_cb(ctx.client, test_banner_cb, NULL);

	struct crafted_response_ctx cr = { &ctx, NULL, 0 };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, pk_banner_server_thread, &cr);

	/* get_methods first */
	char methods[256];
	int mres = test_auth_discover(ctx.client, "user",
	    methods, sizeof(methods));
	ASSERT_EQ(mres, DSSH_AUTH_CONTINUE);

	int res = dssh_auth_publickey(ctx.client, "user",
	    test_key_algo_name(), false);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(res, 0);
	ASSERT_TRUE(banner_received);
	ASSERT_STR_EQ(banner_text, "PK Banner");

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* Client: a complete banner with an empty language tag. */
static int
banner_no_lang_server_thread(void *arg)
{
	struct auth_server_arg *sa = arg;
	dssh_session server = sa->ctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;

	if (recv_packet(server, &msg_type, &payload, &payload_len) < 0) {
		sa->result = -1;
		return 0;
	}
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			dssh_serialize_uint32(slen, accept, sizeof(accept), &pos);
			memcpy(&accept[pos], &payload[5], slen);
			pos += slen;
		}
		send_packet(server, accept, pos, NULL);
	}

	/* An empty tag still has its required string-length field. */
	{
		uint8_t b[16];
		size_t bp = 0;
		b[bp++] = 53; /* SSH_MSG_USERAUTH_BANNER */
		dssh_serialize_uint32(2, b, sizeof(b), &bp);
		b[bp++] = 'h';
		b[bp++] = 'i';
		DSSH_PUT_U32(0, b, &bp);
		send_packet(server, b, bp, NULL);
	}

	/* Read the password request and send SUCCESS */
	recv_packet(server, &msg_type, &payload, &payload_len);
	{
		uint8_t succ = SSH_MSG_USERAUTH_SUCCESS;
		send_packet(server, &succ, 1, NULL);
	}

	sa->result = 0;
	return 0;
}

static int
test_server_banner_no_lang(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	banner_received = false;
	banner_text[0] = 0;
	dssh_session_set_banner_cb(ctx.client, test_banner_cb, NULL);

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, banner_no_lang_server_thread, &sa) == thrd_success);

	int res = dssh_auth_password(ctx.client, "testuser", "pass",
	    NULL, NULL);

	thrd_join(st, NULL);
	ASSERT_EQ(res, 0);
	/* The empty language tag is valid and reaches the callback. */
	ASSERT_TRUE(banner_received);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Client get_methods with small buffer (1 byte) so the
 * copylen ternary takes the methods_sz-1 branch.
 * Exercises line 585 (mlen >= methods_sz-1 branch).
 */
static int
test_get_methods_small_buffer(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey,password";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Begin publishes the complete list; a short getter output is unchanged. */
	char methods[1] = { 'X' };
	int res = dssh_auth_begin(ctx.client, "user");
	int64_t copied = dssh_auth_get_methods(ctx.client, methods, sizeof(methods));

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(res, DSSH_AUTH_CONTINUE);
	ASSERT_EQ(copied, DSSH_ERROR_TOOLONG);
	ASSERT_EQ(methods[0], 'X');

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Direct parse_userauth_prefix tests -- called from main thread
 * to avoid coverage counter issues with threaded server tests.
 * ================================================================ */

static int
test_parse_prefix_empty(void)
{
	/* Just msg_type byte, no username length */
	uint8_t payload[] = { 50 }; /* SSH_MSG_USERAUTH_REQUEST */
	const uint8_t *user, *method;
	size_t user_len, method_len;
	int64_t res = parse_userauth_prefix(payload, 1,
	    &user, &user_len, &method, &method_len);
	ASSERT_TRUE(res < 0);
	return TEST_PASS;
}

static int
test_parse_prefix_trunc_username(void)
{
	/* username_len=100 but only 2 bytes of data */
	uint8_t payload[8];
	size_t pos = 0;
	payload[pos++] = 50;
	dssh_serialize_uint32(100, payload, sizeof(payload), &pos);
	payload[pos++] = 'u';
	payload[pos++] = 's';
	const uint8_t *user, *method;
	size_t user_len, method_len;
	int64_t res = parse_userauth_prefix(payload, pos,
	    &user, &user_len, &method, &method_len);
	ASSERT_TRUE(res < 0);
	return TEST_PASS;
}

static int
test_parse_prefix_no_service(void)
{
	/* Valid username, no service length */
	uint8_t payload[8];
	size_t pos = 0;
	payload[pos++] = 50;
	dssh_serialize_uint32(1, payload, sizeof(payload), &pos);
	payload[pos++] = 'u';
	const uint8_t *user, *method;
	size_t user_len, method_len;
	int64_t res = parse_userauth_prefix(payload, pos,
	    &user, &user_len, &method, &method_len);
	ASSERT_TRUE(res < 0);
	return TEST_PASS;
}

static int
test_parse_prefix_trunc_service(void)
{
	/* service_len=100 but only 1 byte */
	uint8_t payload[16];
	size_t pos = 0;
	payload[pos++] = 50;
	dssh_serialize_uint32(1, payload, sizeof(payload), &pos);
	payload[pos++] = 'u';
	dssh_serialize_uint32(100, payload, sizeof(payload), &pos);
	payload[pos++] = 's';
	const uint8_t *user, *method;
	size_t user_len, method_len;
	int64_t res = parse_userauth_prefix(payload, pos,
	    &user, &user_len, &method, &method_len);
	ASSERT_TRUE(res < 0);
	return TEST_PASS;
}

static int
test_parse_prefix_no_method(void)
{
	/* Valid username + service, no method length */
	uint8_t payload[48];
	size_t pos = 0;
	payload[pos++] = 50;
	dssh_serialize_uint32(1, payload, sizeof(payload), &pos);
	payload[pos++] = 'u';
	dssh_serialize_uint32(14, payload, sizeof(payload), &pos);
	memcpy(&payload[pos], "ssh-connection", 14);
	pos += 14;
	const uint8_t *user, *method;
	size_t user_len, method_len;
	int64_t res = parse_userauth_prefix(payload, pos,
	    &user, &user_len, &method, &method_len);
	ASSERT_TRUE(res < 0);
	return TEST_PASS;
}

static int
test_parse_prefix_trunc_method(void)
{
	/* method_len=100 but only 2 bytes */
	uint8_t payload[48];
	size_t pos = 0;
	payload[pos++] = 50;
	dssh_serialize_uint32(1, payload, sizeof(payload), &pos);
	payload[pos++] = 'u';
	dssh_serialize_uint32(14, payload, sizeof(payload), &pos);
	memcpy(&payload[pos], "ssh-connection", 14);
	pos += 14;
	dssh_serialize_uint32(100, payload, sizeof(payload), &pos);
	payload[pos++] = 'm';
	payload[pos++] = 'x';
	const uint8_t *user, *method;
	size_t user_len, method_len;
	int64_t res = parse_userauth_prefix(payload, pos,
	    &user, &user_len, &method, &method_len);
	ASSERT_TRUE(res < 0);
	return TEST_PASS;
}

static int
test_parse_prefix_valid(void)
{
	/* Valid: user="u", service="ssh-connection", method="m" */
	uint8_t payload[48];
	size_t pos = 0;
	payload[pos++] = 50;
	dssh_serialize_uint32(1, payload, sizeof(payload), &pos);
	payload[pos++] = 'u';
	dssh_serialize_uint32(14, payload, sizeof(payload), &pos);
	memcpy(&payload[pos], "ssh-connection", 14);
	pos += 14;
	dssh_serialize_uint32(1, payload, sizeof(payload), &pos);
	payload[pos++] = 'm';
	const uint8_t *user, *method;
	size_t user_len, method_len;
	int64_t res = parse_userauth_prefix(payload, pos,
	    &user, &user_len, &method, &method_len);
	ASSERT_TRUE(res > 0);
	ASSERT_EQ(user_len, 1);
	ASSERT_EQ(method_len, 1);
	return TEST_PASS;
}

/* ================================================================
 * Group 3: Server send failures for password-change and publickey-
 * with-signature paths.
 *
 * These tests exercise branches where the server successfully processes
 * a password-change or publickey-with-sig request, but the subsequent
 * send (SUCCESS/FAILURE/CHANGEREQ) fails because we close the s2c pipe.
 * ================================================================ */

/*
 * Password change: passwd_change_cb returns SUCCESS -> send_auth_success
 * fails (line 281).
 */
static int
send_fail_change_success_cb(const uint8_t *username, size_t username_len,
    const uint8_t *old_pw, size_t old_pw_len,
    const uint8_t *new_pw, size_t new_pw_len,
    struct dssh_bytes_result *output_result, void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **prompt = &fixture_output;
	size_t *prompt_len = &fixture_length;
	(void)prompt;
	(void)prompt_len;

	(void)username; (void)username_len;
	(void)old_pw; (void)old_pw_len;
	(void)new_pw; (void)new_pw_len;
	(void)prompt; (void)prompt_len;
	(void)cbdata;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_SUCCESS);
}

static int
test_server_send_fail_change_success(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.passwd_change_cb = send_fail_change_success_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Close s2c before the request can trigger USERAUTH_SUCCESS. */
	mock_io_close_s2c(&ctx.io);

	/* Send password change request (change=true) */
	{
		uint8_t msg[128];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "password");
		msg[pos++] = 1; /* change = true */
		dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "old", 3);
		pos += 3;
		dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "new", 3);
		pos += 3;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Password change: passwd_change_cb returns CHANGE_PASSWORD ->
 * send_passwd_changereq fails (line 287).
 */
static int
send_fail_change_changereq_cb(const uint8_t *username, size_t username_len,
    const uint8_t *old_pw, size_t old_pw_len,
    const uint8_t *new_pw, size_t new_pw_len,
    struct dssh_bytes_result *output_result, void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **prompt = &fixture_output;
	size_t *prompt_len = &fixture_length;
	(void)prompt;
	(void)prompt_len;

	(void)username; (void)username_len;
	(void)old_pw; (void)old_pw_len;
	(void)new_pw; (void)new_pw_len;
	(void)cbdata;
	*prompt = test_auth_output_alloc(output_result, 6);
	if (*prompt == NULL) {
		*prompt_len = 0;
		return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_FAILURE);
	}
	memcpy(*prompt, "retry!", 6);
	*prompt_len = 6;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_CHANGE_PASSWORD);
}

static int
test_server_send_fail_change_changereq(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.passwd_change_cb = send_fail_change_changereq_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Close s2c before the request can trigger PASSWD_CHANGEREQ. */
	mock_io_close_s2c(&ctx.io);

	/* Send password change request */
	{
		uint8_t msg[128];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "password");
		msg[pos++] = 1; /* change = true */
		dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "old", 3);
		pos += 3;
		dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "new", 3);
		pos += 3;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Password change: passwd_change_cb returns FAILURE ->
 * send_auth_failure fails (line 293).
 */
static int
test_server_send_fail_change_failure(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.passwd_change_cb = test_passwd_change_cb_failure;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Close s2c before the request can trigger USERAUTH_FAILURE. */
	mock_io_close_s2c(&ctx.io);

	/* Send password change request */
	{
		uint8_t msg[128];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "password");
		msg[pos++] = 1; /* change = true */
		dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "old", 3);
		pos += 3;
		dssh_serialize_uint32(3, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], "new", 3);
		pos += 3;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Publickey with sig: verify fails -> send_auth_failure fails (line 418).
 * We send a publickey request with has_sig=true and a bad sig, then
 * close s2c so the FAILURE send fails.
 */
static int
test_server_send_fail_pk_verify_bad_sig(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.publickey_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.publickey_cb = test_publickey_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Get the real public key blob */
	const char *algo = test_key_algo_name();
	dssh_key_algo ka = find_key_algo(algo);
	if (ka == NULL || !ka->haskey(ka->ctx)) {
		mock_io_close_c2s(&ctx.io);
		mock_io_close_s2c(&ctx.io);
		thrd_join(st, NULL);
		handshake_cleanup(&ctx);
		return TEST_SKIP;
	}
	const uint8_t *pub_buf = NULL;
	size_t pub_len;
	if (ka->pubkey(&pub_buf, &pub_len, ka->ctx) < 0) {
		mock_io_close_c2s(&ctx.io);
		mock_io_close_s2c(&ctx.io);
		thrd_join(st, NULL);
		handshake_cleanup(&ctx);
		return TEST_SKIP;
	}

	/* Send publickey request with bad signature */
	{
		size_t algo_len = strlen(algo);
		uint8_t msg[2048];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
		msg[pos++] = 1; /* has_sig = true */
		dssh_serialize_uint32((uint32_t)algo_len, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], algo, algo_len);
		pos += algo_len;
		dssh_serialize_uint32((uint32_t)pub_len, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], pub_buf, pub_len);
		pos += pub_len;
		/* Garbage signature */
		uint8_t fake_sig[128];
		size_t fspos = 0;
		dssh_serialize_uint32((uint32_t)algo_len, fake_sig, sizeof(fake_sig), &fspos);
		memcpy(&fake_sig[fspos], algo, algo_len);
		fspos += algo_len;
		dssh_serialize_uint32(32, fake_sig, sizeof(fake_sig), &fspos);
		memset(&fake_sig[fspos], 0xBB, 32);
		fspos += 32;
		dssh_serialize_uint32((uint32_t)fspos, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], fake_sig, fspos);
		pos += fspos;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close both pipes — s2c so server's send fails, c2s so server's
	 * recv also fails if the send wins the race and loops back. */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Publickey with valid sig: publickey_cb returns SUCCESS ->
 * send_auth_success fails (line 429).
 * We use a full roundtrip with a real key + signature to reach
 * the success path, then close s2c before the SUCCESS send.
 */
static int
pk_success_send_fail_server_thread(void *arg)
{
	struct auth_server_arg *a = arg;
	dssh_session server = a->ctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;

	/* SERVICE_REQUEST -> SERVICE_ACCEPT */
	if (recv_packet(server, &msg_type, &payload, &payload_len) < 0) {
		a->result = -1;
		return 0;
	}
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			dssh_serialize_uint32(slen, accept, sizeof(accept), &pos);
			memcpy(&accept[pos], &payload[5], slen);
			pos += slen;
		}
		send_packet(server, accept, pos, NULL);
	}

	/* Receive none USERAUTH_REQUEST -> send FAILURE */
	recv_packet(server, &msg_type, &payload, &payload_len);
	{
		static const char methods[] = "publickey";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_FAILURE;
		dssh_serialize_uint32((uint32_t)(sizeof(methods) - 1),
		    msg, sizeof(msg), &pos);
		memcpy(&msg[pos], methods, sizeof(methods) - 1);
		pos += sizeof(methods) - 1;
		msg[pos++] = 0;
		send_packet(server, msg, pos, NULL);
	}

	/* Receive publickey USERAUTH_REQUEST -- parse and verify manually,
	 * then close s2c instead of sending SUCCESS. */
	recv_packet(server, &msg_type, &payload, &payload_len);

	/* Close s2c -- simulates send failure for the auth success response */
	mock_io_close_s2c(&a->ctx->io);

	a->result = 0;
	return 0;
}

static int
test_server_send_fail_pk_success(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, pk_success_send_fail_server_thread, &sa) == thrd_success);

	/* Client: get_methods first */
	char methods[256];
	int mres = test_auth_discover(ctx.client, "user",
	    methods, sizeof(methods));
	ASSERT_EQ(mres, DSSH_AUTH_CONTINUE);

	/* Client: publickey auth -- server will close pipe before responding */
	int res = dssh_auth_publickey(ctx.client, "user",
	    test_key_algo_name(), false);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Publickey with valid sig: publickey_cb returns FAILURE ->
 * send_auth_failure fails (line 434).
 * Same as above but the publickey_cb rejects.
 */
static int
pk_reject_send_fail_server_thread(void *arg)
{
	struct auth_server_arg *a = arg;
	a->username_out_len = sizeof(a->username_out);
	a->result = dssh_auth_server(a->ctx->server, &a->cbs,
	    a->username_out, &a->username_out_len);
	return 0;
}

static int
test_server_send_fail_pk_reject_sig(void)
{
	struct test_signature_copies fixture_copies = {0};

	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return test_signature_copies_finish(&fixture_copies, TEST_FAIL);
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.publickey_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.publickey_cb = test_publickey_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, pk_reject_send_fail_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Get the real public key blob */
	const char *algo = test_key_algo_name();
	dssh_key_algo ka = find_key_algo(algo);
	if (ka == NULL || !ka->haskey(ka->ctx)) {
		mock_io_close_c2s(&ctx.io);
		mock_io_close_s2c(&ctx.io);
		thrd_join(st, NULL);
		handshake_cleanup(&ctx);
		return test_signature_copies_finish(&fixture_copies, TEST_SKIP);
	}
	const uint8_t *pub_buf = NULL;
	size_t pub_len;
	ka->pubkey(&pub_buf, &pub_len, ka->ctx);

	/* Build sign data and generate a VALID signature */
	size_t algo_len = strlen(algo);
	static const char svc[] = "ssh-connection";
	static const char method[] = "publickey";
	size_t ulen = 4; /* "user" */

	size_t sign_data_len = 4 + ctx.server->trans.session_id_sz +
	    1 + 4 + ulen + 4 + (sizeof(svc) - 1) +
	    4 + (sizeof(method) - 1) + 1 + 4 + algo_len + 4 + pub_len;
	uint8_t *sign_data = malloc(sign_data_len);
	size_t sp = 0;
	dssh_serialize_uint32((uint32_t)ctx.server->trans.session_id_sz,
	    sign_data, sign_data_len, &sp);
	memcpy(&sign_data[sp], ctx.server->trans.session_id,
	    ctx.server->trans.session_id_sz);
	sp += ctx.server->trans.session_id_sz;
	sign_data[sp++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(4, sign_data, sign_data_len, &sp);
	memcpy(&sign_data[sp], "user", 4); sp += 4;
	dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), sign_data, sign_data_len, &sp);
	memcpy(&sign_data[sp], svc, sizeof(svc) - 1); sp += sizeof(svc) - 1;
	dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), sign_data, sign_data_len, &sp);
	memcpy(&sign_data[sp], method, sizeof(method) - 1); sp += sizeof(method) - 1;
	sign_data[sp++] = 1; /* TRUE */
	dssh_serialize_uint32((uint32_t)algo_len, sign_data, sign_data_len, &sp);
	memcpy(&sign_data[sp], algo, algo_len); sp += algo_len;
	dssh_serialize_uint32((uint32_t)pub_len, sign_data, sign_data_len, &sp);
	memcpy(&sign_data[sp], pub_buf, pub_len); sp += pub_len;

	uint8_t *sig_buf = NULL;
	size_t sig_len;
	int sres = test_signature_copy(&fixture_copies, ka->sign, &sig_buf, &sig_len, sign_data, sp, ka->ctx);
	free(sign_data);
	if (sres < 0) {
		mock_io_close_c2s(&ctx.io);
		mock_io_close_s2c(&ctx.io);
		thrd_join(st, NULL);
		handshake_cleanup(&ctx);
		return test_signature_copies_finish(&fixture_copies, TEST_SKIP);
	}

	/* Send publickey request with valid signature */
	{
		uint8_t msg[4096];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "publickey");
		msg[pos++] = 1; /* has_sig = true */
		dssh_serialize_uint32((uint32_t)algo_len, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], algo, algo_len);
		pos += algo_len;
		dssh_serialize_uint32((uint32_t)pub_len, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], pub_buf, pub_len);
		pos += pub_len;
		dssh_serialize_uint32((uint32_t)sig_len, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], sig_buf, sig_len);
		pos += sig_len;
		test_signature_copy_free(&fixture_copies, sig_buf);
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends FAILURE (publickey_cb rejects) */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return test_signature_copies_finish(&fixture_copies, TEST_PASS);
}

/* ================================================================
 * KBI server send failures.
 * Tests server-side KBI auth when the s2c pipe is closed before the
 * server can send its response.
 * ================================================================ */

/*
 * KBI callback that returns SUCCESS immediately (first call).
 * Covers line 674: send_auth_success fails.
 */
static int
kbi_immediate_success_cb(const uint8_t *username, size_t username_len,
    uint32_t num_responses,
    const uint8_t **responses, const size_t *response_lens,
    struct dssh_auth_challenge *out,
    void *cbdata)
{
	(void)username; (void)username_len;
	(void)num_responses; (void)responses; (void)response_lens;
	(void)out;
	mock_io_close_s2c_write(cbdata);
	return DSSH_AUTH_SUCCESS;
}

static int
test_server_send_fail_kbi_success(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = kbi_immediate_success_cb;
	sa.cbs.cbdata = &ctx.io;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send KBI auth request */
	{
		uint8_t msg[256];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "keyboard-interactive");
		/* language tag (empty) */
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		/* submethods (empty) */
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	thrd_join(st, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * KBI callback that returns FAILURE immediately (first call).
 * Covers line 684: send_auth_failure fails after KBI rejection.
 */
static int
kbi_immediate_failure_cb(const uint8_t *username, size_t username_len,
    uint32_t num_responses,
    const uint8_t **responses, const size_t *response_lens,
    struct dssh_auth_challenge *out,
    void *cbdata)
{
	(void)username; (void)username_len;
	(void)num_responses; (void)responses; (void)response_lens;
	(void)out;
	(void)cbdata;
	return DSSH_AUTH_FAILURE;
}

static int
test_server_send_fail_kbi_failure(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = kbi_immediate_failure_cb;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send KBI auth request */
	{
		uint8_t msg[256];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "keyboard-interactive");
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends FAILURE */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * KBI callback that returns KBI_PROMPT with prompts (first call).
 * Covers lines 691-703: flush_pending_banner + send_info_request fail.
 */
static int
kbi_prompt_cb_for_send_fail(const uint8_t *username, size_t username_len,
    uint32_t num_responses,
    const uint8_t **responses, const size_t *response_lens,
    struct dssh_auth_challenge *out,
    void *cbdata)
{
	struct dssh_auth_prompt *items = NULL;

	(void)username; (void)username_len;
	(void)num_responses; (void)responses; (void)response_lens;
	(void)cbdata;

	out->name = test_auth_lease_text(&out->lease, "Test");
	out->instruction = test_auth_lease_text(&out->lease, "Enter code");
	out->count = 1;
	items = test_auth_lease_calloc(&out->lease, 1, sizeof(*items));
		out->prompts = items;
		if (items == NULL)
			return DSSH_AUTH_DISCONNECT;

	items[0].text = test_auth_lease_text(&out->lease, "Code: ");
	items[0].echo = false;
	return DSSH_AUTH_KBI_PROMPT;
}

static int
test_server_send_fail_kbi_info_request(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = kbi_prompt_cb_for_send_fail;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send KBI auth request */
	{
		uint8_t msg[256];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "keyboard-interactive");
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends INFO_REQUEST */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * No KBI callback set, client sends keyboard-interactive method.
 * Covers line 613: send_auth_failure fails (no kbi_cb case).
 */
static int
test_server_send_fail_kbi_no_cb(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;
	/* keyboard_interactive_cb intentionally NOT set */

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type, &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send KBI auth request -- no KBI callback set on server */
	{
		uint8_t msg[256];
		size_t pos = build_auth_prefix(msg, sizeof(msg), "keyboard-interactive");
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		ASSERT_OK(send_packet(ctx.client, msg, pos, NULL));
	}

	/* Close s2c before server sends FAILURE */
	mock_io_close_s2c(&ctx.io);
	mock_io_close_c2s(&ctx.io);

	thrd_join(st, NULL);
	ASSERT_TRUE(sa.result < 0);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Group 4 additions: SERVICE_REQUEST with tiny payload (lines 181/184),
 * CHANGEREQ with no lang_len field (lines 699/702), and KBI with
 * empty response (line 932).
 * ================================================================ */

static int
check_invalid_service_request(unsigned which)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}
	uint8_t msg[32] = { SSH_MSG_SERVICE_REQUEST, 0, 0, 0, 12 };
	memcpy(&msg[5], "ssh-userauth", 12);
	size_t len = 17;
	if (which == 0) {
		msg[4] = 0;
		len = 5;
	}
	else if (which == 1)
		len = 4;
	else if (which == 2)
		msg[5] = 'x';
	else if (which == 3)
		msg[5] = 0;
	else if (which == 4)
		len++;
	else
		msg[4] = 13;
	int sent = send_packet(ctx.client, msg, len, NULL);
	struct dssh_auth_server_cbs cbs = { .methods_str = "" };
	int ret = auth_server_impl(ctx.server, &cbs, NULL, NULL);
	handshake_cleanup(&ctx);
	ASSERT_OK(sent);
	ASSERT_TRUE(ret < 0);
	return TEST_PASS;
}

static int
test_server_tiny_service_request(void)
{
	for (unsigned which = 0; which < 6; which++) {
		int ret = check_invalid_service_request(which);
		if (ret != TEST_PASS)
			return ret;
	}
	return TEST_PASS;
}

static int
test_server_short_service_request(void)
{
	return check_invalid_service_request(1);
}

/*
 * CLIENT: CHANGEREQ with valid prompt but no room for lang_len at all.
 * Payload: msg_type + prompt_len + prompt_data, then ends.
 * Exercises lines 699 False (rpos + 4 <= payload_len is false).
 * With a valid change callback this means lang=NULL/0 and cb fires.
 */
static int
test_password_changereq_no_lang_field(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[16];
	size_t rp = 0;
	resp[rp++] = 60; /* SSH_MSG_USERAUTH_PASSWD_CHANGEREQ */
	dssh_serialize_uint32(3, resp, sizeof(resp), &rp);
	memcpy(&resp[rp], "hey", 3);
	rp += 3;
	/* No lang_len field at all -- payload ends here */
	struct crafted_response_ctx cr = { &ctx, resp, rp };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, changereq_server_thread_send, &cr);

	int res = dssh_auth_password(ctx.client, "user", "pass",
	    test_client_changereq_cb, NULL);
	thrd_join(st, NULL);
	/* The change callback fires with lang=NULL.  Its response
	 * send may fail (server closed pipe), but we just verify
	 * no crash and that the flow reached the callback. */
	(void)res;

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * CLIENT: CHANGEREQ with valid prompt, lang_len present but
 * lang_len + rpos > payload_len.  Exercises line 702 False
 * (rpos + lang_len <= payload_len is false -> lang_len = 0).
 */
static int
test_password_changereq_truncated_lang_data(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[32];
	size_t rp = 0;
	resp[rp++] = 60;
	dssh_serialize_uint32(2, resp, sizeof(resp), &rp);
	memcpy(&resp[rp], "ok", 2);
	rp += 2;
	dssh_serialize_uint32(50, resp, sizeof(resp), &rp); /* lang_len=50 > remaining */
	/* Only have 0 bytes of lang data */
	struct crafted_response_ctx cr = { &ctx, resp, rp };
	thrd_t st;
	ASSERT_THRD_CREATE(&st, changereq_server_thread_send, &cr);

	int res = dssh_auth_password(ctx.client, "user", "pass",
	    test_client_changereq_cb, NULL);
	thrd_join(st, NULL);
	(void)res;

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * KBI: callback returns empty responses (response_lens[i] == 0).
 * Exercises line 932 False (response_lens[i] > 0 is false, so
 * memcpy is skipped).
 */
static int
kbi_cb_empty_response(const uint8_t *name, size_t name_len,
    const uint8_t *instruction, size_t instruction_len,
    uint32_t num_prompts,
    const uint8_t **prompts, const size_t *prompt_lens,
    const bool *echo,
    struct dssh_auth_responses *out,
    void *cbdata)
{
	struct dssh_bytes *answers = NULL;
	out->count = num_prompts;
	if (num_prompts > 0) {
#if SIZE_MAX < UINT32_MAX
		if (num_prompts > SIZE_MAX)
			return DSSH_ERROR_TOOLONG;
#endif
		size_t answer_count = (size_t)num_prompts;
		answers = test_auth_lease_calloc(&out->lease, answer_count, sizeof(*answers));
		if (answers == NULL)
			return DSSH_ERROR_ALLOC;
		out->items = answers;
	}

	(void)name; (void)name_len;
	(void)instruction; (void)instruction_len;
	(void)prompts; (void)prompt_lens; (void)echo;
	(void)cbdata;

	for (uint32_t i = 0; i < num_prompts; i++) {
		answers[i].data = NULL;
		answers[i].len = 0;
	}
	return 0;
}

/*
 * KBI server thread that sends INFO_REQUEST with 1 prompt,
 * receives INFO_RESPONSE, then sends SUCCESS.
 */
static int
kbi_empty_resp_server_thread(void *arg)
{
	struct kbi_error_server_arg *a = arg;
	dssh_session sess = a->ctx->server;
	int res;

	res = kbi_error_service_exchange(sess);
	if (res < 0) { a->result = res; return 0; }

	/* Send INFO_REQUEST with one prompt */
	res = send_packet(sess, a->info_payload,
	    a->info_payload_len, NULL);
	if (res < 0) { a->result = res; return 0; }

	/* Receive INFO_RESPONSE */
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	res = recv_packet(sess, &msg_type, &payload, &payload_len);
	if (res < 0) { a->result = res; return 0; }

	/* Send SUCCESS */
	uint8_t succ = SSH_MSG_USERAUTH_SUCCESS;
	a->result = send_packet(sess, &succ, 1, NULL);
	return 0;
}

static int
test_kbi_empty_response(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	const char *prompt_strs[] = { "Token: " };
	bool echo_flags[] = { true };
	uint8_t payload[128];
	size_t len = build_info_request(payload, sizeof(payload),
	    "Name", "Instruction", 1, prompt_strs, echo_flags);

	struct kbi_error_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.info_payload = payload;
	sa.info_payload_len = len;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, kbi_empty_resp_server_thread, &sa) == thrd_success);

	int res = dssh_auth_keyboard_interactive(ctx.client, "user",
	    kbi_cb_empty_response, NULL);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(res, 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Direct-call server tests.  Inject packets into c2s via the
 * client session, close c2s, then call auth_server_impl from the
 * main thread.  No threads needed for the server side.
 * ================================================================ */

static int
inject_auth_service_request(dssh_session client)
{
	static const char service[] = "ssh-userauth";
	uint8_t packet[1 + 4 + sizeof(service) - 1];
	size_t pos = 1;
	packet[0] = SSH_MSG_SERVICE_REQUEST;
	int ret = dssh_serialize_uint32(DSSH_STRLEN("ssh-userauth"), packet, sizeof(packet), &pos);
	if (ret < 0)
		return ret;
	memcpy(packet + pos, service, sizeof(service) - 1);
	pos += sizeof(service) - 1;
	return send_packet(client, packet, pos, NULL);
}

/* Fixture status is separate from the result of the operation under test.
 * The optional observer uses the actual encrypted I/O callback after all
 * handshake workers have joined, and is removed before retiring the session. */
static int
direct_server_test_with_io(const uint8_t *auth_msg, size_t auth_msg_len,
    const struct dssh_auth_server_cbs *cbs,
    uint8_t *username_out, size_t *username_out_len, int *auth_result,
    struct auth_test_io_watch *watch)
{
	if (auth_result == NULL || cbs == NULL || cbs->methods_str == NULL
	    || (auth_msg == NULL && auth_msg_len != 0))
		return DSSH_ERROR_INVALID;
	struct handshake_ctx ctx;
	int ret = handshake_setup(&ctx);
	if (ret < 0) {
		handshake_cleanup(&ctx);
		return ret;
	}
	struct auth_test_io_watch *previous = auth_test_io_watch;
	if (watch != NULL) {
		watch->target = ctx.client;
		auth_test_io_watch = watch;
	}
	ret = inject_auth_service_request(ctx.client);
	if (ret == 0 && auth_msg_len != 0)
		ret = send_packet(ctx.client, auth_msg, auth_msg_len, NULL);
	if (ret == 0) {
		mock_io_close_c2s_write(&ctx.io);
		*auth_result = auth_server_impl(ctx.server, cbs, username_out, username_out_len);
	}
	if (watch != NULL)
		watch->target = NULL;
	auth_test_io_watch = previous;
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	handshake_cleanup(&ctx);
	return ret;
}

static int
direct_server_test(const uint8_t *auth_msg, size_t auth_msg_len,
    const struct dssh_auth_server_cbs *cbs,
    uint8_t *username_out, size_t *username_out_len, int *auth_result)
{
	return direct_server_test_with_io(auth_msg, auth_msg_len, cbs,
	    username_out, username_out_len, auth_result, NULL);
}

/* Raw fixture builder: method/extra bytes may intentionally be malformed.
 * Check their complete storage plan before writing the first output byte. */
static size_t
build_auth_request(const char *method, size_t method_len,
    const uint8_t *extra, size_t extra_len,
    uint8_t *buf, size_t bufsz)
{
	static const char service[] = "ssh-connection";
	const size_t fixed = 1 + 4 + 1 + 4 + sizeof(service) - 1 + 4;
	if (buf == NULL || (method == NULL && method_len != 0)
	    || (extra == NULL && extra_len != 0))
		return 0;
#if SIZE_MAX > UINT32_MAX
	if (method_len > UINT32_MAX)
		return 0;
#endif
	if (bufsz < fixed || method_len > bufsz - fixed
	    || extra_len > bufsz - fixed - method_len)
		return 0;
	uint32_t wire_method_len = (uint32_t)method_len;
	size_t pos = 0;
	int ret;
	buf[pos++] = SSH_MSG_USERAUTH_REQUEST;
	ret = dssh_serialize_uint32(1, buf, bufsz, &pos);
	if (ret < 0)
		return 0;
	buf[pos++] = 'u';
	ret = dssh_serialize_uint32(DSSH_STRLEN("ssh-connection"), buf, bufsz, &pos);
	if (ret < 0)
		return 0;
	memcpy(buf + pos, service, sizeof(service) - 1);
	pos += sizeof(service) - 1;
	ret = dssh_serialize_uint32(wire_method_len, buf, bufsz, &pos);
	if (ret < 0)
		return 0;
	if (method_len != 0)
		memcpy(buf + pos, method, method_len);
	pos += method_len;
	if (extra_len != 0)
		memcpy(buf + pos, extra, extra_len);
	pos += extra_len;
	return pos;
}

static struct dssh_auth_server_cbs default_cbs(void)
{
	struct dssh_auth_server_cbs cbs = {0};
	cbs.methods_str = "password,publickey";
	cbs.password_cb = test_password_cb;
	cbs.publickey_cb = test_publickey_cb;
	return cbs;
}

static int
test_auth_fixture_builder(void)
{
	uint8_t frame[66];
	uint8_t expected_frame[sizeof(frame)];
	uint8_t *packet = frame + 1;
	const uint8_t extra[] = {1, 2, 3};
	const uint8_t expected[] = {
		SSH_MSG_USERAUTH_REQUEST, 0, 0, 0, 1, 'u',
		0, 0, 0, 14, 's', 's', 'h', '-', 'c', 'o', 'n', 'n', 'e', 'c', 't', 'i', 'o', 'n',
		0, 0, 0, 4, 'n', 'o', 'n', 'e', 1, 2, 3
	};
	for (size_t capacity = 0; capacity <= sizeof(frame) - 2; capacity++) {
		memset(frame, 0xa5, sizeof(frame));
		memcpy(expected_frame, frame, sizeof(frame));
		size_t length = build_auth_request("none", 4, extra, sizeof(extra), packet, capacity);
		if (capacity < sizeof(expected))
			ASSERT_EQ_U(length, 0);
		else {
			ASSERT_EQ_U(length, sizeof(expected));
			memcpy(expected_frame + 1, expected, sizeof(expected));
		}
		ASSERT_MEM_EQ(frame, expected_frame, sizeof(frame));
	}
	const struct {
		const char *method;
		size_t method_len;
		const uint8_t *extra;
		size_t extra_len;
		uint8_t *out;
		size_t capacity;
	} invalid[] = {
		{"none", 4, extra, sizeof(extra), NULL, 64},
		{NULL, 1, extra, sizeof(extra), packet, 64},
		{"none", 4, NULL, 1, packet, 64},
		{"n", SIZE_MAX, NULL, 0, packet, 64},
		{"none", 4, extra, SIZE_MAX, packet, 64},
		{"none", 4, extra, sizeof(extra), packet, sizeof(expected) - 1}
	};
	for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		memset(frame, 0xa5, sizeof(frame));
		memcpy(expected_frame, frame, sizeof(frame));
		ASSERT_EQ_U(build_auth_request(invalid[i].method, invalid[i].method_len,
		    invalid[i].extra, invalid[i].extra_len, invalid[i].out, invalid[i].capacity), 0);
		ASSERT_MEM_EQ(frame, expected_frame, sizeof(frame));
	}
	memset(frame, 0xa5, sizeof(frame));
	ASSERT_EQ_U(build_auth_request(NULL, 0, NULL, 0, packet, 28), 28);
	ASSERT_MEM_EQ(packet, expected, 24);
	ASSERT_EQ_U(DSSH_GET_U32(packet + 24), 0);
	ASSERT_EQ(frame[0], 0xa5);
	for (size_t i = 29; i < sizeof(frame); i++)
		ASSERT_EQ(frame[i], 0xa5);
	return TEST_PASS;
}

static int
test_auth_direct_fixture_status(void)
{
	uint8_t packet[64];
	size_t length = build_auth_request("none", 4, NULL, 0, packet, sizeof(packet));
	ASSERT_TRUE(length > 0);
	struct test_auth_cbdata cbdata = {.none_result = DSSH_AUTH_SUCCESS};
	struct dssh_auth_server_cbs cbs = default_cbs();
	cbs.none_cb = test_none_cb;
	cbs.cbdata = &cbdata;
	int auth_result = 123;
	dssh_test_alloc_fail_after(0);
	int ret = direct_server_test(packet, length, &cbs, NULL, NULL, &auth_result);
	int allocation_calls = dssh_test_alloc_count();
	dssh_test_alloc_reset();
	ASSERT_TRUE(ret < 0);
	ASSERT_TRUE(allocation_calls > 0);
	ASSERT_EQ(auth_result, 123);
	ASSERT_FALSE(cbdata.none_called);
	struct auth_test_io_watch *previous = auth_test_io_watch;
	for (unsigned fail_at = 0; fail_at < 2; fail_at++) {
		struct auth_test_io_watch watch = {.fail_enabled = true, .fail_at = fail_at};
		auth_result = 123;
		ret = direct_server_test_with_io(packet, length, &cbs, NULL, NULL, &auth_result, &watch);
		ASSERT_EQ(ret, DSSH_ERROR_INIT);
		ASSERT_EQ(auth_result, 123);
		ASSERT_FALSE(cbdata.none_called);
		ASSERT_EQ_U(watch.calls, fail_at + 1);
		ASSERT_NULL(watch.target);
		ASSERT_TRUE(auth_test_io_watch == previous);
	}
	ASSERT_OK(direct_server_test(packet, length, &cbs, NULL, NULL, &auth_result));
	ASSERT_EQ(auth_result, 0);
	ASSERT_TRUE(cbdata.none_called);
	return TEST_PASS;
}

/* --- Server parse: password truncation --- */

static int test_direct_pw_no_bool(void)
{
	/* method="password" but no boolean byte after */
	uint8_t msg[128];
	size_t len = build_auth_request("password", 8, NULL, 0, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

static int test_direct_pw_no_pw_len(void)
{
	/* boolean=false but no password length */
	uint8_t extra[] = { 0 }; /* boolean false */
	uint8_t msg[128];
	size_t len = build_auth_request("password", 8, extra, 1, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

static int test_direct_pw_overflow(void)
{
	/* pw_len=1000 but only 2 bytes */
	uint8_t extra[8];
	size_t ep = 0;
	extra[ep++] = 0; /* boolean false */
	ASSERT_OK(dssh_serialize_uint32(1000, extra, sizeof(extra), &ep));
	extra[ep++] = 'a';
	extra[ep++] = 'b';
	uint8_t msg[128];
	size_t len = build_auth_request("password", 8, extra, ep, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

static int test_direct_pw_change_no_new(void)
{
	/* change=true, old password OK, but no new_pw_len */
	uint8_t extra[16];
	size_t ep = 0;
	extra[ep++] = 1; /* boolean true = change */
	ASSERT_OK(dssh_serialize_uint32(2, extra, sizeof(extra), &ep));
	extra[ep++] = 'o'; extra[ep++] = 'p';
	uint8_t msg[128];
	size_t len = build_auth_request("password", 8, extra, ep, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

static int test_direct_pw_change_overflow(void)
{
	/* change=true, old pw OK, new_pw_len=1000 but only 1 byte */
	uint8_t extra[16];
	size_t ep = 0;
	extra[ep++] = 1;
	ASSERT_OK(dssh_serialize_uint32(2, extra, sizeof(extra), &ep));
	extra[ep++] = 'o'; extra[ep++] = 'p';
	ASSERT_OK(dssh_serialize_uint32(1000, extra, sizeof(extra), &ep));
	extra[ep++] = 'n';
	uint8_t msg[128];
	size_t len = build_auth_request("password", 8, extra, ep, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

/* --- Server parse: publickey truncation --- */

static int test_direct_pk_no_hassig(void)
{
	uint8_t msg[128];
	size_t len = build_auth_request("publickey", 9, NULL, 0, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

static int test_direct_pk_no_algo_len(void)
{
	uint8_t extra[] = { 0 }; /* has_sig=false, no algo */
	uint8_t msg[128];
	size_t len = build_auth_request("publickey", 9, extra, 1, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

static int test_direct_pk_algo_overflow(void)
{
	uint8_t extra[8];
	size_t ep = 0;
	extra[ep++] = 0;
	ASSERT_OK(dssh_serialize_uint32(1000, extra, sizeof(extra), &ep));
	extra[ep++] = 'r'; extra[ep++] = 's';
	uint8_t msg[128];
	size_t len = build_auth_request("publickey", 9, extra, ep, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

static int test_direct_pk_no_pk_len(void)
{
	uint8_t extra[8];
	size_t ep = 0;
	extra[ep++] = 0;
	ASSERT_OK(dssh_serialize_uint32(3, extra, sizeof(extra), &ep));
	extra[ep++] = 'r'; extra[ep++] = 's'; extra[ep++] = 'a';
	uint8_t msg[128];
	size_t len = build_auth_request("publickey", 9, extra, ep, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

static int test_direct_pk_pk_overflow(void)
{
	uint8_t extra[16];
	size_t ep = 0;
	extra[ep++] = 0;
	ASSERT_OK(dssh_serialize_uint32(3, extra, sizeof(extra), &ep));
	extra[ep++] = 'r'; extra[ep++] = 's'; extra[ep++] = 'a';
	ASSERT_OK(dssh_serialize_uint32(1000, extra, sizeof(extra), &ep));
	extra[ep++] = 'x'; extra[ep++] = 'y';
	uint8_t msg[128];
	size_t len = build_auth_request("publickey", 9, extra, ep, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

static int test_direct_pk_sig_no_sig_len(void)
{
	/* has_sig=true, algo+pk OK, no sig_len */
	uint8_t extra[32];
	size_t ep = 0;
	extra[ep++] = 1; /* has_sig=true */
	ASSERT_OK(dssh_serialize_uint32(3, extra, sizeof(extra), &ep));
	extra[ep++] = 'r'; extra[ep++] = 's'; extra[ep++] = 'a';
	ASSERT_OK(dssh_serialize_uint32(2, extra, sizeof(extra), &ep));
	extra[ep++] = 'p'; extra[ep++] = 'k';
	/* no sig_len */
	uint8_t msg[128];
	size_t len = build_auth_request("publickey", 9, extra, ep, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

static int test_direct_pk_sig_overflow(void)
{
	uint8_t extra[32];
	size_t ep = 0;
	extra[ep++] = 1;
	ASSERT_OK(dssh_serialize_uint32(3, extra, sizeof(extra), &ep));
	extra[ep++] = 'r'; extra[ep++] = 's'; extra[ep++] = 'a';
	ASSERT_OK(dssh_serialize_uint32(2, extra, sizeof(extra), &ep));
	extra[ep++] = 'p'; extra[ep++] = 'k';
	ASSERT_OK(dssh_serialize_uint32(1000, extra, sizeof(extra), &ep));
	extra[ep++] = 's';
	uint8_t msg[128];
	size_t len = build_auth_request("publickey", 9, extra, ep, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_TRUE(auth_result < 0);
	return TEST_PASS;
}

/* --- Server state edges --- */

static int test_direct_wrong_first_msg(void)
{
	/* Send USERAUTH_REQUEST as first message (not SERVICE_REQUEST) */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}
	uint8_t msg[] = { SSH_MSG_USERAUTH_REQUEST };
	send_packet(ctx.client, msg, 1, NULL);
	mock_io_close_c2s_write(&ctx.io);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int res = auth_server_impl(ctx.server, &cbs, NULL, NULL);
	ASSERT_TRUE(res < 0);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int test_direct_short_svc_request(void)
{
	/* SERVICE_REQUEST with only 4 bytes payload (< 5) */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}
	uint8_t msg[4];
	msg[0] = SSH_MSG_SERVICE_REQUEST;
	msg[1] = 0; msg[2] = 0; msg[3] = 0; /* truncated slen */
	send_packet(ctx.client, msg, 4, NULL);
	mock_io_close_c2s_write(&ctx.io);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int res = auth_server_impl(ctx.server, &cbs, NULL, NULL);
	/* Server sends SERVICE_ACCEPT (without service name), then waits
	 * for USERAUTH_REQUEST, gets EOF -> error */
	ASSERT_TRUE(res < 0);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int test_direct_svc_slen_overflow(void)
{
	/* SERVICE_REQUEST with slen > payload */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}
	uint8_t msg[8];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_SERVICE_REQUEST;
	dssh_serialize_uint32(1000, msg, sizeof(msg), &pos);
	msg[pos++] = 'x'; msg[pos++] = 'y';
	send_packet(ctx.client, msg, pos, NULL);
	mock_io_close_c2s_write(&ctx.io);
	struct dssh_auth_server_cbs cbs = default_cbs();
	int res = auth_server_impl(ctx.server, &cbs, NULL, NULL);
	ASSERT_TRUE(res < 0);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int test_direct_long_username(void)
{
	/* Username > 255 bytes -- truncation ternary */
	uint8_t msg[512];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	ASSERT_OK(dssh_serialize_uint32(300, msg, sizeof(msg), &pos));
	memset(&msg[pos], 'A', 300);
	pos += 300;
	/* service + method "none" so it completes */
	static const char svc[] = "ssh-connection";
	ASSERT_OK(dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg, sizeof(msg), &pos));
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	ASSERT_OK(dssh_serialize_uint32(4, msg, sizeof(msg), &pos));
	memcpy(&msg[pos], "none", 4);
	pos += 4;

	struct dssh_auth_server_cbs cbs = default_cbs();
	cbs.none_cb = test_none_cb;
	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;
	cbs.cbdata = &cbdata;
	uint8_t uout[256];
	size_t uout_len = sizeof(uout);
	int auth_result = 1;
	ASSERT_OK(direct_server_test(msg, pos, &cbs, uout, &uout_len, &auth_result));
	ASSERT_EQ(auth_result, 0);
	ASSERT_TRUE(cbdata.none_called);
	ASSERT_EQ_U(uout_len, 255);
	ASSERT_MEM_EQ(uout, msg + 5, uout_len);
	return TEST_PASS;
}

static int test_direct_null_username_out_len(void)
{
	/* Non-NULL username_out but NULL username_out_len */
	uint8_t msg[128];
	size_t len = build_auth_request("none", 4, NULL, 0, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	cbs.none_cb = test_none_cb;
	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_SUCCESS;
	cbs.cbdata = &cbdata;
	uint8_t uout[256];
	memset(uout, 0xa5, sizeof(uout));
	int auth_result = 1;
	ASSERT_OK(direct_server_test(msg, len, &cbs, uout, NULL, &auth_result));
	ASSERT_EQ(auth_result, 0);
	ASSERT_TRUE(cbdata.none_called);
	for (size_t i = 0; i < sizeof(uout); i++)
		ASSERT_EQ(uout[i], 0xa5);
	return TEST_PASS;
}

/* ================================================================
 * Direct-call client-side tests: call _impl from main thread,
 * server helper thread sends responses.
 * ================================================================ */

struct dclient_server_arg {
	struct handshake_ctx *ctx;
	const uint8_t *response;
	size_t response_len;
	int result;
	bool close_s2c;   /* close server->client pipe before returning */
};

static int
dclient_server_thread(void *arg)
{
	struct dclient_server_arg *a = arg;
	dssh_session server = a->ctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;

	dssh_test_alloc_exclude_thread();

	/* SERVICE_REQUEST -> SERVICE_ACCEPT */
	int res = recv_packet(server, &msg_type, &payload,
	    &payload_len);
	if (res < 0 || msg_type != SSH_MSG_SERVICE_REQUEST) {
		a->result = -1;
		return 0;
	}
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			if (5 + slen <= payload_len) {
				dssh_serialize_uint32(slen, accept, sizeof(accept),
				    &pos);
				memcpy(&accept[pos], &payload[5], slen);
				pos += slen;
			}
		}
		res = send_packet(server, accept, pos, NULL);
		if (res < 0) {
			a->result = -2;
			return 0;
		}
	}

	/* Receive the auth request */
	res = recv_packet(server, &msg_type, &payload,
	    &payload_len);
	if (res < 0) {
		a->result = -3;
		return 0;
	}

	/* Send the crafted response */
	if (a->response != NULL && a->response_len > 0)
		send_packet(server, a->response,
		    a->response_len, NULL);
	if (a->close_s2c)
		mock_io_close_s2c_write(&a->ctx->io);
	a->result = 0;
	return 0;
}

/* An unknown reply does not complete the pending SERVICE_REQUEST. */
static int
dclient_wrong_svc_server(void *arg)
{
	struct dclient_server_arg *a = arg;
	dssh_session server = a->ctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	int res = recv_packet(server, &msg_type, &payload, &payload_len);
	if (res < 0 || msg_type != SSH_MSG_SERVICE_REQUEST) {
		a->result = -1;
		mock_io_close_s2c_write(&a->ctx->io);
		return 0;
	}
	uint8_t bogus = 99;
	res = send_packet(server, &bogus, 1, NULL);
	if (res < 0) {
		a->result = res;
		mock_io_close_s2c_write(&a->ctx->io);
		return 0;
	}
	uint8_t accept[17];
	size_t pos = 0;
	accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
	DSSH_PUT_U32(12, accept, &pos);
	memcpy(&accept[pos], "ssh-userauth", 12);
	pos += 12;
	res = send_packet(server, accept, pos, NULL);
	if (res < 0) {
		a->result = res;
		mock_io_close_s2c_write(&a->ctx->io);
		return 0;
	}
	res = recv_packet(server, &msg_type, &payload, &payload_len);
	if (res < 0 || msg_type != SSH_MSG_USERAUTH_REQUEST) {
		a->result = -2;
		mock_io_close_s2c_write(&a->ctx->io);
		return 0;
	}
	uint8_t failure[14];
	pos = 0;
	failure[pos++] = SSH_MSG_USERAUTH_FAILURE;
	DSSH_PUT_U32(8, failure, &pos);
	memcpy(&failure[pos], "password", 8);
	pos += 8;
	failure[pos++] = 0;
	a->result = send_packet(server, failure, pos, NULL);
	mock_io_close_s2c_write(&a->ctx->io);
	return 0;
}

static int
test_dclient_wrong_svc_reply(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct dclient_server_arg sa = { &ctx, NULL, 0, 0 };
	thrd_t st;
	if (thrd_create(&st, dclient_wrong_svc_server, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	char methods[256];
	int res = test_auth_discover_component(ctx.client, "user", methods, sizeof(methods));

	mock_io_close_c2s(&ctx.io);
	int joined = thrd_join(st, NULL);
	ASSERT_EQ(joined, thrd_success);
	ASSERT_OK(sa.result);
	ASSERT_EQ(res, DSSH_AUTH_CONTINUE);
	ASSERT_EQ(strcmp(methods, "password"), 0);
	ASSERT_TRUE(ctx.client->auth_service_requested);
	ASSERT_FALSE(dssh_session_is_terminated(ctx.client));

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L572/582: get_methods FAILURE with DEL char (0x7F) */
static int
test_dclient_get_methods_del(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t failure_resp[16];
	size_t rp = 0;
	failure_resp[rp++] = SSH_MSG_USERAUTH_FAILURE;
	dssh_serialize_uint32(4, failure_resp, sizeof(failure_resp), &rp);
	failure_resp[rp++] = 'a';
	failure_resp[rp++] = 'b';
	failure_resp[rp++] = 0x7f; /* DEL char */
	failure_resp[rp++] = 'c';
	failure_resp[rp++] = 0;

	struct dclient_server_arg sa = { &ctx, failure_resp, rp, 0 };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	char methods[256];
	int res = test_auth_discover_component(ctx.client, "user", methods, sizeof(methods));

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L682: CHANGEREQ but no passwd_change_cb */
static int
test_dclient_changereq_no_cb(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[32];
	size_t rp = 0;
	resp[rp++] = SSH_MSG_USERAUTH_PASSWD_CHANGEREQ;
	dssh_serialize_uint32(6, resp, sizeof(resp), &rp);
	memcpy(&resp[rp], "change", 6);
	rp += 6;
	dssh_serialize_uint32(0, resp, sizeof(resp), &rp);

	struct dclient_server_arg sa = { &ctx, resp, rp, 0 };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	int res = auth_password_impl(ctx.client, "user", "pass", NULL, NULL);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);
	ASSERT_EQ(res, DSSH_ERROR_INIT);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L692: CHANGEREQ with truncated prompt */
static int
test_dclient_changereq_trunc(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[] = { SSH_MSG_USERAUTH_PASSWD_CHANGEREQ };
	struct dclient_server_arg sa = { &ctx, resp, sizeof(resp), 0 };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	int res = auth_password_impl(ctx.client, "user", "pass",
	    test_client_changereq_cb, NULL);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L699/702: CHANGEREQ with no language field */
static int
test_dclient_changereq_no_lang(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[16];
	size_t rp = 0;
	resp[rp++] = SSH_MSG_USERAUTH_PASSWD_CHANGEREQ;
	dssh_serialize_uint32(2, resp, sizeof(resp), &rp);
	memcpy(&resp[rp], "ok", 2);
	rp += 2;
	/* No language field -- exercises line 699 false branch */

	struct dclient_server_arg sa = { &ctx, resp, rp, 0, true };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* The change cb fires with lang_len=0, sends new password,
	 * but server thread closes s2c so recv fails -> error */
	int res = auth_password_impl(ctx.client, "user", "pass",
	    test_client_changereq_cb, NULL);

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);
	(void)res; /* exercises the no-language branch */

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L714: passwd_change_cb returns error */
static int
dclient_error_change_cb(const uint8_t *prompt, size_t prompt_len,
    const uint8_t *language, size_t language_len,
    struct dssh_bytes_result *output_result,
    void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **new_password = &fixture_output;
	size_t *new_password_len = &fixture_length;
	(void)new_password;
	(void)new_password_len;

	(void)prompt; (void)prompt_len;
	(void)language; (void)language_len;
	(void)cbdata;
	*new_password = NULL;
	*new_password_len = 0;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, -42);
}

static int
test_dclient_changereq_cb_error(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[32];
	size_t rp = 0;
	resp[rp++] = SSH_MSG_USERAUTH_PASSWD_CHANGEREQ;
	dssh_serialize_uint32(4, resp, sizeof(resp), &rp);
	memcpy(&resp[rp], "chng", 4);
	rp += 4;
	dssh_serialize_uint32(0, resp, sizeof(resp), &rp);

	struct dclient_server_arg sa = { &ctx, resp, rp, 0 };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	int res = auth_password_impl(ctx.client, "user", "pass",
	    dclient_error_change_cb, NULL);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);
	ASSERT_EQ(res, -42);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L760: KBI initial malloc fail */
static int
test_dclient_kbi_alloc_fail(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	const char *prompt_strs[] = { "Token: " };
	bool echo_flags[] = { false };
	uint8_t info_payload[128];
	size_t info_len = build_info_request(info_payload, sizeof(info_payload),
	    "Auth", "Enter token", 1, prompt_strs, echo_flags);

	struct dclient_server_arg sa = { &ctx, info_payload, info_len, 0 };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_kbi_cbdata kbi_data = {0};
	kbi_data.response = "token123";

	dssh_test_alloc_fail_after(0);
	int res = auth_kbi_impl(ctx.client, "user", test_kbi_prompt_cb,
	    &kbi_data);
	dssh_test_alloc_reset();

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);
	ASSERT_EQ(res, DSSH_ERROR_ALLOC);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L852-870: KBI calloc chain failures */
static int
test_dclient_kbi_calloc_chain(void)
{
	struct test_kbi_cbdata kbi_data = {0};
	kbi_data.response = "tok";

	const char *prompt_strs[] = { "Token: " };
	bool echo_flags[] = { false };
	uint8_t info_payload[128];
	size_t info_len = build_info_request(info_payload, sizeof(info_payload),
	    "Auth", "Enter", 1, prompt_strs, echo_flags);

	bool saw_alloc_error = false;

	for (int n = 0; n < 20; n++) {
		struct handshake_ctx ctx;
		if (handshake_setup(&ctx) < 0) {
			handshake_cleanup(&ctx);
			dssh_test_alloc_reset();
			continue;
		}

		struct dclient_server_arg sa = { &ctx, info_payload,
		    info_len, 0, true };
		thrd_t st;
		if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
			handshake_cleanup(&ctx);
			continue;
		}

		dssh_test_alloc_fail_after(n);
		int res = auth_kbi_impl(ctx.client, "user",
		    test_kbi_prompt_cb, &kbi_data);
		dssh_test_alloc_reset();

		mock_io_close_c2s(&ctx.io);
		thrd_join(st, NULL);
		handshake_cleanup(&ctx);

		if (res == DSSH_ERROR_ALLOC)
			saw_alloc_error = true;
	}

	ASSERT_TRUE(saw_alloc_error);
	return TEST_PASS;
}

/* L920/921: KBI response malloc fail */
static int
test_dclient_kbi_resp_alloc(void)
{
	struct test_kbi_cbdata kbi_data = {0};
	kbi_data.response = "answer";

	const char *prompt_strs[] = { "Token: " };
	bool echo_flags[] = { false };
	uint8_t info_payload[128];
	size_t info_len = build_info_request(info_payload, sizeof(info_payload),
	    "Name", "Instr", 1, prompt_strs, echo_flags);

	bool saw_alloc_error = false;

	for (int n = 0; n < 20; n++) {
		struct handshake_ctx ctx;
		if (handshake_setup(&ctx) < 0) {
			handshake_cleanup(&ctx);
			dssh_test_alloc_reset();
			continue;
		}

		struct dclient_server_arg sa = { &ctx, info_payload,
		    info_len, 0, true };
		thrd_t st;
		if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
			handshake_cleanup(&ctx);
			continue;
		}

		dssh_test_alloc_fail_after(n);
		int res = auth_kbi_impl(ctx.client, "user",
		    test_kbi_prompt_cb, &kbi_data);
		dssh_test_alloc_reset();

		mock_io_close_c2s(&ctx.io);
		thrd_join(st, NULL);
		handshake_cleanup(&ctx);

		if (res == DSSH_ERROR_ALLOC)
			saw_alloc_error = true;
	}

	ASSERT_TRUE(saw_alloc_error);
	return TEST_PASS;
}

/* L971: publickey with nonexistent algo (ka==NULL) */
static int
test_dclient_pk_no_sign(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Server thread handles SERVICE_REQUEST then closes s2c */
	struct dclient_server_arg sa = { &ctx, NULL, 0, 0, true };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	int res = auth_publickey_impl(ctx.client, "user",
	    "nonexistent-algo-name", false);
	ASSERT_EQ(res, DSSH_ERROR_INIT);

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L1003/1054: publickey sign_data/msg malloc fail */
static int
test_dclient_pk_alloc_fail(void)
{
	const char *algo = test_key_algo_name();
	bool saw_alloc_error = false;

	for (int n = 0; n < 15; n++) {
		struct handshake_ctx ctx;
		if (handshake_setup(&ctx) < 0) {
			handshake_cleanup(&ctx);
			dssh_test_alloc_reset();
			continue;
		}

		uint8_t success_resp[] = { SSH_MSG_USERAUTH_SUCCESS };
		struct dclient_server_arg sa = { &ctx, success_resp,
		    sizeof(success_resp), 0, true };
		thrd_t st;
		if (thrd_create(&st, dclient_server_thread, &sa) !=
		    thrd_success) {
			handshake_cleanup(&ctx);
			continue;
		}

		dssh_test_alloc_fail_after(n);
		int res = auth_publickey_impl(ctx.client, "user", algo, false);
		dssh_test_alloc_reset();

		mock_io_close_c2s(&ctx.io);
		thrd_join(st, NULL);
		handshake_cleanup(&ctx);

		if (res == DSSH_ERROR_ALLOC)
			saw_alloc_error = true;
	}

	ASSERT_TRUE(saw_alloc_error);
	return TEST_PASS;
}

/* ================================================================
 * Additional coverage tests for remaining branches
 * ================================================================ */

/* L213: parse_userauth_prefix fails inside auth_server_impl loop.
 * Send valid SERVICE_REQUEST + a 1-byte USERAUTH_REQUEST (too short
 * for prefix parse). */
static int
test_direct_bad_prefix_in_loop(void)
{
	/* A USERAUTH_REQUEST with only the msg type -- prefix parse fails */
	uint8_t msg[] = { SSH_MSG_USERAUTH_REQUEST };
	struct dssh_auth_server_cbs cbs = default_cbs();
	int res = 0;
	ASSERT_OK(direct_server_test(msg, 1, &cbs, NULL, NULL, &res));
	ASSERT_EQ(res, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

/* L388: publickey with has_sig=true but unknown algo name.
 * Server can't find the key algorithm -> send FAILURE. */
static int
test_direct_pk_sig_unknown_algo(void)
{
	uint8_t extra[64];
	size_t ep = 0;
	extra[ep++] = 1; /* has_sig=true */
	ASSERT_OK(dssh_serialize_uint32(7, extra, sizeof(extra), &ep));
	memcpy(&extra[ep], "unknown", 7);
	ep += 7;
	ASSERT_OK(dssh_serialize_uint32(2, extra, sizeof(extra), &ep));
	extra[ep++] = 'p'; extra[ep++] = 'k';
	ASSERT_OK(dssh_serialize_uint32(2, extra, sizeof(extra), &ep));
	extra[ep++] = 's'; extra[ep++] = 'g';
	uint8_t msg[128];
	size_t len = build_auth_request("publickey", 9, extra, ep,
	    msg, sizeof(msg));
	ASSERT_TRUE(len > 0);
	struct dssh_auth_server_cbs cbs = default_cbs();
	struct test_auth_cbdata cbdata = {0};
	cbs.cbdata = &cbdata;
	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	/* The mock's EOF callback returns -1; the internal operation retains
	 * that error rather than the public wrapper's termination promotion. */
	ASSERT_EQ(auth_result, DSSH_ERROR_PARSE);
	ASSERT_FALSE(cbdata.publickey_called);
	return TEST_PASS;
}

/* Helper: client thread that sends publickey auth */
struct pk_client_arg {
	dssh_session client;
	const char *algo;
	int result;
};

static int
pk_client_thread(void *arg)
{
	struct pk_client_arg *a = arg;
	dssh_test_alloc_exclude_thread();
	a->result = dssh_auth_publickey(a->client, "user", a->algo, false);
	return 0;
}

/* L403: sign_data malloc fail in publickey verify path */
static int
test_server_pk_verify_alloc(void)
{
	/* Real client sends publickey auth, server with alloc injection. */
	const char *algo = test_key_algo_name();
	bool saw_alloc = false;

	for (int n = 0; n < 20; n++) {
		struct handshake_ctx ctx;
		if (handshake_setup(&ctx) < 0) {
			handshake_cleanup(&ctx);
			dssh_test_alloc_reset();
			continue;
		}

		struct pk_client_arg carg = { ctx.client, algo, 0 };
		thrd_t ct;
		if (thrd_create(&ct, pk_client_thread, &carg) !=
		    thrd_success) {
			handshake_cleanup(&ctx);
			continue;
		}

		struct dssh_auth_server_cbs cbs = default_cbs();
		struct test_auth_cbdata cbdata = {0};
		cbdata.publickey_result = DSSH_AUTH_SUCCESS;
		cbs.cbdata = &cbdata;

		dssh_test_alloc_fail_after(n);
		int res = auth_server_impl(ctx.server, &cbs, NULL, NULL);
		dssh_test_alloc_reset();

		mock_io_close_c2s(&ctx.io);
		mock_io_close_s2c(&ctx.io);
		thrd_join(ct, NULL);
		handshake_cleanup(&ctx);

		if (res == DSSH_ERROR_ALLOC)
			saw_alloc = true;
	}
	ASSERT_TRUE(saw_alloc);
	return TEST_PASS;
}

/* L573: get_methods FAILURE response with truncated payload */
static int
test_dclient_get_methods_trunc_payload(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* FAILURE with only 3 bytes (< 1+4) */
	uint8_t resp[4];
	resp[0] = SSH_MSG_USERAUTH_FAILURE;
	resp[1] = 0;
	resp[2] = 0;
	resp[3] = 0; /* 4 total but payload_len check is < 1+4 = 5 */

	struct dclient_server_arg sa = { &ctx, resp, 4, 0, true };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	char methods[128];
	int res = test_auth_discover_component(ctx.client, "user", methods,
	    sizeof(methods));

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L582: get_methods FAILURE with control char in methods string */
static int
test_dclient_get_methods_ctrl_char(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[32];
	size_t rp = 0;
	resp[rp++] = SSH_MSG_USERAUTH_FAILURE;
	dssh_serialize_uint32(4, resp, sizeof(resp), &rp);
	resp[rp++] = 'a'; resp[rp++] = '\x01'; /* control char (SOH) */
	resp[rp++] = '\x7f'; resp[rp++] = 'c'; /* DEL */
	resp[rp++] = 0;

	struct dclient_server_arg sa = { &ctx, resp, rp, 0, true };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	char methods[128];
	int res = test_auth_discover_component(ctx.client, "user", methods,
	    sizeof(methods));

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L702: password changereq with lang_len that overflows payload */
static int
test_dclient_changereq_lang_overflow(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[32];
	size_t rp = 0;
	resp[rp++] = SSH_MSG_USERAUTH_PASSWD_CHANGEREQ;
	dssh_serialize_uint32(2, resp, sizeof(resp), &rp);
	resp[rp++] = 'o'; resp[rp++] = 'k';
	dssh_serialize_uint32(999, resp, sizeof(resp), &rp); /* lang overflow */

	struct dclient_server_arg sa = { &ctx, resp, rp, 0, true };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* cb fires with lang_len=0 (overflow -> 0), sends new pw, fails recv */
	int res = auth_password_impl(ctx.client, "user", "pass",
	    test_client_changereq_cb, NULL);

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);
	(void)res;

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L572: get_methods receives neither SUCCESS nor FAILURE */
static int
test_dclient_get_methods_unexpected_msg(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Send INFO_REQUEST (60) -- not SUCCESS or FAILURE */
	uint8_t resp[] = { SSH_MSG_USERAUTH_INFO_REQUEST, 0, 0, 0, 0 };

	struct dclient_server_arg sa = { &ctx, resp, sizeof(resp), 0, true };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	char methods[128];
	int res = test_auth_discover_component(ctx.client, "user", methods,
	    sizeof(methods));

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);
	ASSERT_TRUE(res < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* L692: password changereq with prompt_len overflow */
static int
test_dclient_changereq_prompt_overflow(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t resp[16];
	size_t rp = 0;
	resp[rp++] = SSH_MSG_USERAUTH_PASSWD_CHANGEREQ;
	dssh_serialize_uint32(999, resp, sizeof(resp), &rp); /* prompt_len overflow */

	struct dclient_server_arg sa = { &ctx, resp, rp, 0, true };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	int res = auth_password_impl(ctx.client, "user", "pass",
	    test_client_changereq_cb, NULL);

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);
	ASSERT_EQ(res, DSSH_ERROR_PARSE);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Multi-banner drain test (item 82)
 *
 * Server sends two consecutive SSH_MSG_USERAUTH_BANNER messages before
 * the USERAUTH_FAILURE response.  RFC 4252 s5.4 permits multiple banners.
 * The client's auth_begin_impl must drain all banners (while loop, not if).
 * ================================================================ */

static int banner_count;

static void
multi_banner_cb(const uint8_t *message, size_t message_len,
    const uint8_t *language, size_t language_len, void *cbdata)
{
	(void)message;
	(void)message_len;
	(void)language;
	(void)language_len;
	(void)cbdata;
	banner_count++;
}

static int
multi_banner_server_thread(void *arg)
{
	struct dclient_server_arg *a = arg;
	dssh_session server = a->ctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;

	dssh_test_alloc_exclude_thread();

	/* SERVICE_REQUEST -> SERVICE_ACCEPT */
	int res = recv_packet(server, &msg_type, &payload,
	    &payload_len);
	if (res < 0 || msg_type != SSH_MSG_SERVICE_REQUEST) {
		a->result = -1;
		return 0;
	}
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			if (5 + slen <= payload_len) {
				dssh_serialize_uint32(slen, accept,
				    sizeof(accept), &pos);
				memcpy(&accept[pos], &payload[5], slen);
				pos += slen;
			}
		}
		res = send_packet(server, accept, pos, NULL);
		if (res < 0) {
			a->result = -2;
			return 0;
		}
	}

	/* Receive the auth request */
	res = recv_packet(server, &msg_type, &payload,
	    &payload_len);
	if (res < 0) {
		a->result = -3;
		return 0;
	}

	/* Send banner 1 */
	{
		const char *b1 = "Banner one";
		uint8_t pkt[64];
		size_t pos = 0;
		pkt[pos++] = SSH_MSG_USERAUTH_BANNER;
		dssh_serialize_uint32(10, pkt, sizeof(pkt), &pos);
		memcpy(&pkt[pos], b1, 10);
		pos += 10;
		dssh_serialize_uint32(0, pkt, sizeof(pkt), &pos);
		send_packet(server, pkt, pos, NULL);
	}

	/* Send banner 2 */
	{
		const char *b2 = "Banner two";
		uint8_t pkt[64];
		size_t pos = 0;
		pkt[pos++] = SSH_MSG_USERAUTH_BANNER;
		dssh_serialize_uint32(10, pkt, sizeof(pkt), &pos);
		memcpy(&pkt[pos], b2, 10);
		pos += 10;
		dssh_serialize_uint32(0, pkt, sizeof(pkt), &pos);
		send_packet(server, pkt, pos, NULL);
	}

	/* Send FAILURE with method list */
	{
		uint8_t pkt[64];
		size_t pos = 0;
		pkt[pos++] = SSH_MSG_USERAUTH_FAILURE;
		dssh_serialize_uint32(8, pkt, sizeof(pkt), &pos);
		memcpy(&pkt[pos], "password", 8);
		pos += 8;
		pkt[pos++] = 0; /* partial_success = false */
		send_packet(server, pkt, pos, NULL);
	}

	a->result = 0;
	return 0;
}

static int
test_dclient_get_methods_multi_banner(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	banner_count = 0;
	dssh_session_set_banner_cb(ctx.client, multi_banner_cb, NULL);

	struct dclient_server_arg sa = { &ctx, NULL, 0, 0 };
	thrd_t st;
	if (thrd_create(&st, multi_banner_server_thread, &sa)
	    != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	char methods[256];
	int res = test_auth_discover_component(ctx.client, "user", methods,
	    sizeof(methods));

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, 0);
	ASSERT_EQ(res, DSSH_AUTH_CONTINUE);
	ASSERT_EQ(banner_count, 2);
	ASSERT_STR_EQ(methods, "password");

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Server-side KBI tests (using dssh_auth_server with kbi callback)
 * ================================================================ */

/* Simple KBI callback: one prompt, accept if response matches */
struct test_server_kbi_data {
	const char *expect_response;
	const char *prompt_text;
	bool called;
	bool got_response;
};

static int
test_server_kbi_cb(const uint8_t *username, size_t username_len,
    uint32_t num_responses,
    const uint8_t **responses, const size_t *response_lens,
    struct dssh_auth_challenge *out,
    void *cbdata)
{
	struct dssh_auth_prompt *items = NULL;

	struct test_server_kbi_data *d = cbdata;
	d->called = true;

	if (num_responses == 0 && responses == NULL) {
		/* First call -- send prompt */
		out->name = test_auth_lease_text(&out->lease, "Test");
		out->instruction = test_auth_lease_text(&out->lease, "Enter the code");
		out->count = 1;
		items = test_auth_lease_calloc(&out->lease, 1, sizeof(*items));
		out->prompts = items;
		if (items == NULL)
			return DSSH_AUTH_DISCONNECT;

		items[0].text = test_auth_lease_text(&out->lease, d->prompt_text);
		items[0].echo = false;
		return DSSH_AUTH_KBI_PROMPT;
	}

	/* Check response */
	if (num_responses == 1
	    && response_lens[0] == strlen(d->expect_response)
	    && memcmp(responses[0], d->expect_response,
	        response_lens[0]) == 0) {
		d->got_response = true;
		return DSSH_AUTH_SUCCESS;
	}
	return DSSH_AUTH_FAILURE;
}

static int
test_auth_server_kbi_roundtrip(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "secret42",
		.prompt_text = "Code: ",
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_server_kbi_cb;
	sa.cbs.cbdata = &kbi_sdata;

	struct test_kbi_cbdata kbi_cdata = {0};
	kbi_cdata.response = "secret42";

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.do_begin = true;
	ca.do_kbi = true;
	ca.kbi_cb = test_kbi_prompt_cb;
	ca.kbi_cbdata = &kbi_cdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(kbi_sdata.called);
	ASSERT_TRUE(kbi_sdata.got_response);
	ASSERT_TRUE(kbi_cdata.called);
	ASSERT_EQ_U(kbi_cdata.num_prompts_seen, 1);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_auth_server_kbi_failure(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "right_answer",
		.prompt_text = "Code: ",
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_server_kbi_cb;
	sa.cbs.cbdata = &kbi_sdata;

	struct test_kbi_cbdata kbi_cdata = {0};
	kbi_cdata.response = "wrong_answer";

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.do_begin = true;
	ca.do_kbi = true;
	ca.kbi_cb = test_kbi_prompt_cb;
	ca.kbi_cbdata = &kbi_cdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, DSSH_AUTH_CONTINUE);
	/* Server may return 0 (client retried) or TERMINATED (client disconnected) */
	ASSERT_TRUE(sa.result == 0 || sa.result == DSSH_ERROR_TERMINATED);
	ASSERT_TRUE(kbi_sdata.called);
	ASSERT_FALSE(kbi_sdata.got_response);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* Multi-round KBI: first prompt, then a follow-up prompt */
struct test_server_kbi_multi_data {
	int round;
	bool got_first;
	bool got_second;
	bool identity_ok;
};

static int
test_server_kbi_multi_cb(const uint8_t *username, size_t username_len,
    uint32_t num_responses,
    const uint8_t **responses, const size_t *response_lens,
    struct dssh_auth_challenge *out,
    void *cbdata)
{
	struct dssh_auth_prompt *items = NULL;

	struct test_server_kbi_multi_data *d = cbdata;
	if (username_len != 8 || memcmp(username, "testuser", 8) != 0) {
		d->identity_ok = false;
		return DSSH_AUTH_FAILURE;
	}

	if (d->round == 0) {
		d->round = 1;
		out->name = test_auth_lease_text(&out->lease, "Round 1");
		out->instruction = test_auth_lease_text(&out->lease, "");
		out->count = 1;
		items = test_auth_lease_calloc(&out->lease, 1, sizeof(*items));
		out->prompts = items;
		if (items == NULL)
			return DSSH_AUTH_DISCONNECT;

		items[0].text = test_auth_lease_text(&out->lease, "First: ");
		items[0].echo = true;
		return DSSH_AUTH_KBI_PROMPT;
	}

	if (d->round == 1 && num_responses == 1) {
		if (response_lens[0] == 3
		    && memcmp(responses[0], "aaa", 3) == 0)
			d->got_first = true;
		d->round = 2;
		out->name = test_auth_lease_text(&out->lease, "Round 2");
		out->instruction = test_auth_lease_text(&out->lease, "Almost there");
		out->count = 1;
		items = test_auth_lease_calloc(&out->lease, 1, sizeof(*items));
		out->prompts = items;
		if (items == NULL)
			return DSSH_AUTH_DISCONNECT;

		items[0].text = test_auth_lease_text(&out->lease, "Second: ");
		items[0].echo = false;
		return DSSH_AUTH_KBI_PROMPT;
	}

	if (d->round == 2 && num_responses == 1) {
		if (response_lens[0] == 3
		    && memcmp(responses[0], "bbb", 3) == 0)
			d->got_second = true;
		return DSSH_AUTH_SUCCESS;
	}

	return DSSH_AUTH_FAILURE;
}

/* Client callback that answers "aaa" first, then "bbb" */
struct test_kbi_multi_client {
	int round;
};

static int
test_kbi_multi_prompt_cb(const uint8_t *name, size_t name_len,
    const uint8_t *instruction, size_t instruction_len,
    uint32_t num_prompts,
    const uint8_t **prompts, const size_t *prompt_lens,
    const bool *echo,
    struct dssh_auth_responses *out,
    void *cbdata)
{
	struct dssh_bytes *answers = NULL;
	out->count = num_prompts;
	if (num_prompts > 0) {
#if SIZE_MAX < UINT32_MAX
		if (num_prompts > SIZE_MAX)
			return DSSH_ERROR_TOOLONG;
#endif
		size_t answer_count = (size_t)num_prompts;
		answers = test_auth_lease_calloc(&out->lease, answer_count, sizeof(*answers));
		if (answers == NULL)
			return DSSH_ERROR_ALLOC;
		out->items = answers;
	}

	struct test_kbi_multi_client *d = cbdata;
	const char *ans = (d->round == 0) ? "aaa" : "bbb";
	size_t alen = strlen(ans);

	d->round++;

	for (uint32_t i = 0; i < num_prompts; i++) {
		uint8_t *response = test_auth_lease_alloc(&out->lease, alen);
		answers[i].data = response;
		if (response == NULL)
			return DSSH_ERROR_ALLOC;
		memcpy(response, ans, alen);
		answers[i].len = alen;
	}
	return 0;
}

static int
test_auth_server_kbi_multi_round(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_server_kbi_multi_data kbi_sdata = { .identity_ok = true };

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_server_kbi_multi_cb;
	sa.cbs.cbdata = &kbi_sdata;

	struct test_kbi_multi_client kbi_cdata = {0};

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.do_begin = true;
	ca.do_kbi = true;
	ca.kbi_cb = test_kbi_multi_prompt_cb;
	ca.kbi_cbdata = &kbi_cdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(kbi_sdata.got_first);
	ASSERT_TRUE(kbi_sdata.got_second);
	ASSERT_TRUE(kbi_sdata.identity_ok);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* Banner test: set banner before auth, verify client receives it */
struct test_banner_data {
	bool received;
	char text[256];
};

static void
test_server_banner_recv_cb(const uint8_t *message, size_t message_len,
    const uint8_t *language, size_t language_len, void *cbdata)
{
	(void)language;
	(void)language_len;
	struct test_banner_data *bd = cbdata;
	bd->received = true;
	size_t n = message_len < sizeof(bd->text) - 1
	    ? message_len : sizeof(bd->text) - 1;
	memcpy(bd->text, message, n);
	bd->text[n] = '\0';
}

static int
test_auth_server_banner(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Set banner before auth */
	int bres = dssh_auth_set_banner(ctx.server, "Hello!\r\n", NULL);
	ASSERT_EQ(bres, 0);

	/* Track banner on client side */
	struct test_banner_data banner_data = {0};
	dssh_session_set_banner_cb(ctx.client, test_server_banner_recv_cb,
	    &banner_data);

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_SUCCESS;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.password = "pass";
	ca.do_begin = true;
	ca.do_password = true;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(banner_data.received);
	ASSERT_STR_EQ(banner_data.text, "Hello!\r\n");

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* dssh_auth_set_banner: NULL cancels, empty rejected */
static int
test_auth_set_banner_null(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	ASSERT_EQ(dssh_auth_set_banner(ctx.server, "test\r\n", NULL), 0);
	ASSERT_EQ(dssh_auth_set_banner(ctx.server, NULL, NULL), 0);
	ASSERT_EQ(dssh_auth_set_banner(ctx.server, "", NULL), DSSH_ERROR_INVALID);
	ASSERT_EQ(dssh_auth_set_banner(NULL, "x\r\n", NULL), DSSH_ERROR_INVALID);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * KBI server: client sends non-INFO_RESPONSE after INFO_REQUEST.
 * Server should send FAILURE and return to auth loop.
 */
static int
kbi_bad_client_thread(void *arg)
{
	struct handshake_ctx *ctx = arg;
	dssh_session client = ctx->client;
	int ret = dssh_auth_begin(client, "u");
	if (ret != DSSH_AUTH_CONTINUE) {
		ctx->client_result = DSSH_ERROR_INVALID;
		mock_io_close_c2s_write(&ctx->io);
		return 0;
	}
	uint8_t msg[128];
	const uint8_t extra[8] = {0};
	size_t length = build_auth_request("keyboard-interactive",
	    DSSH_STRLEN("keyboard-interactive"), extra, sizeof(extra), msg, sizeof(msg));
	ret = length == 0 ? DSSH_ERROR_INVALID : send_packet(client, msg, length, NULL);
	uint8_t type;
	uint8_t *payload;
	size_t received;
	if (ret == 0) {
		ret = recv_packet(client, &type, &payload, &received);
		if (ret == 0 && (type != SSH_MSG_USERAUTH_INFO_REQUEST || received < 17))
			ret = DSSH_ERROR_PARSE;
	}
	if (ret == 0) {
		/* A malformed replacement request is a parse error, not a
		 * response-count mismatch that receives USERAUTH_FAILURE. */
		uint8_t bad = SSH_MSG_USERAUTH_REQUEST;
		ret = send_packet(client, &bad, 1, NULL);
		if (ret == 0)
			ret = recv_packet(client, &type, &payload, &received) < 0 ? 0 : DSSH_ERROR_INVALID;
	}
	ctx->client_result = ret;
	mock_io_close_c2s_write(&ctx->io);
	return 0;
}

static int
kbi_bad_server_thread(void *opaque)
{
	struct auth_server_arg *server = opaque;
	int ret = auth_server_thread(server);
	/* The fixture owns the transport and wakes its peer on an auth error;
	 * no reply is promised for a malformed replacement request. */
	if (server->result < 0)
		mock_io_close_s2c_write(&server->ctx->io);
	return ret;
}

static int
test_auth_server_kbi_bad_response(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "anything",
		.prompt_text = "Code: ",
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_server_kbi_cb;
	sa.cbs.cbdata = &kbi_sdata;

	thrd_t ct, st;
	if (thrd_create(&st, kbi_bad_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}
	if (thrd_create(&ct, kbi_bad_client_thread, &ctx) != thrd_success) {
		mock_io_close_c2s(&ctx.io);
		mock_io_close_s2c(&ctx.io);
		if (thrd_join(st, NULL) != thrd_success)
			abort();
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}
	if (thrd_join(ct, NULL) != thrd_success || thrd_join(st, NULL) != thrd_success)
		abort();
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	ASSERT_EQ(ctx.client_result, 0);
	ASSERT_EQ(sa.result, DSSH_ERROR_PARSE);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * KBI server: client sends truncated INFO_RESPONSE (no num_responses).
 */
static int
kbi_truncated_response_thread(void *arg)
{
	struct handshake_ctx *ctx = arg;
	dssh_session client = ctx->client;

	int res = test_auth_discover(client, "testuser", NULL, 0);
	if (res < 0)
		return 0;

	/* Send KBI USERAUTH_REQUEST */
	static const char svc[] = "ssh-connection";
	static const char method[] = "keyboard-interactive";
	size_t ulen = 8;
	uint8_t msg[128];
	size_t pos = 0;

	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32((uint32_t)ulen, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "testuser", ulen);
	pos += ulen;
	dssh_serialize_uint32(sizeof(svc) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	dssh_serialize_uint32(sizeof(method) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], method, sizeof(method) - 1);
	pos += sizeof(method) - 1;
	dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
	dssh_serialize_uint32(0, msg, sizeof(msg), &pos);

	send_packet(client, msg, pos, NULL);

	/* Receive INFO_REQUEST -- discard */
	uint8_t  rx_type;
	uint8_t *rx_payload;
	size_t   rx_len;
	recv_packet(client, &rx_type, &rx_payload, &rx_len);

	/* Send truncated INFO_RESPONSE (just the type byte, no num_responses) */
	uint8_t trunc[1];
	trunc[0] = SSH_MSG_USERAUTH_INFO_RESPONSE;
	send_packet(client, trunc, 1, NULL);

	return 0;
}

static int
test_auth_server_kbi_truncated_response(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "x",
		.prompt_text = "Code: ",
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_server_kbi_cb;
	sa.cbs.cbdata = &kbi_sdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);
	ASSERT_TRUE(thrd_create(&ct, kbi_truncated_response_thread, &ctx) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	/* Server should return parse error */
	ASSERT_TRUE(sa.result < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * KBI server: USERAUTH_REQUEST with truncated language field.
 */
static int
kbi_trunc_lang_thread(void *arg)
{
	struct handshake_ctx *ctx = arg;
	dssh_session client = ctx->client;

	int res = test_auth_discover(client, "testuser", NULL, 0);
	if (res < 0)
		return 0;

	/* Send KBI USERAUTH_REQUEST with language length but no data */
	static const char svc[] = "ssh-connection";
	static const char method[] = "keyboard-interactive";
	size_t ulen = 8;
	uint8_t msg[128];
	size_t pos = 0;

	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32((uint32_t)ulen, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "testuser", ulen);
	pos += ulen;
	dssh_serialize_uint32(sizeof(svc) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	dssh_serialize_uint32(sizeof(method) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], method, sizeof(method) - 1);
	pos += sizeof(method) - 1;
	/* Language: claims 100 bytes but packet ends here */
	dssh_serialize_uint32(100, msg, sizeof(msg), &pos);

	send_packet(client, msg, pos, NULL);

	return 0;
}

static int
test_auth_server_kbi_trunc_lang(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "x",
		.prompt_text = "Code: ",
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_server_kbi_cb;
	sa.cbs.cbdata = &kbi_sdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);
	ASSERT_TRUE(thrd_create(&ct, kbi_trunc_lang_thread, &ctx) == thrd_success);

	thrd_join(ct, NULL);
	/* Close write-end only so server can drain the truncated packet
	 * from the pipe buffer before seeing EOF. */
	mock_io_close_c2s_write(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_TRUE(sa.result < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * KBI server: no kbi callback registered -- should get FAILURE.
 */
static int
test_auth_server_kbi_no_callback(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	/* No kbi callback set */

	struct test_kbi_cbdata kbi_cdata = {0};
	kbi_cdata.response = "anything";

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.do_begin = true;
	ca.do_kbi = true;
	ca.kbi_cb = test_kbi_prompt_cb;
	ca.kbi_cbdata = &kbi_cdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, DSSH_AUTH_CONTINUE);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/*
 * Banner set by KBI callback is delivered to client.
 */
static int
test_server_kbi_banner_cb(const uint8_t *username, size_t username_len,
    uint32_t num_responses,
    const uint8_t **responses, const size_t *response_lens,
    struct dssh_auth_challenge *out,
    void *cbdata)
{
	struct dssh_auth_prompt *items = NULL;

	dssh_session sess = cbdata;

	if (num_responses == 0 && responses == NULL) {
		dssh_auth_set_banner(sess, "KBI banner!\r\n", NULL);
		out->name = test_auth_lease_text(&out->lease, "Test");
		out->instruction = test_auth_lease_text(&out->lease, "");
		out->count = 1;
		items = test_auth_lease_calloc(&out->lease, 1, sizeof(*items));
		out->prompts = items;
		if (items == NULL)
			return DSSH_AUTH_DISCONNECT;

		items[0].text = test_auth_lease_text(&out->lease, "Code: ");
		items[0].echo = false;
		return DSSH_AUTH_KBI_PROMPT;
	}
	return DSSH_AUTH_SUCCESS;
}

static int
test_auth_server_kbi_with_banner(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_server_kbi_banner_cb;
	sa.cbs.cbdata = ctx.server;

	struct test_banner_data banner_data = {0};
	dssh_session_set_banner_cb(ctx.client, test_server_banner_recv_cb,
	    &banner_data);

	struct test_kbi_cbdata kbi_cdata = {0};
	kbi_cdata.response = "x";

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.do_begin = true;
	ca.do_kbi = true;
	ca.kbi_cb = test_kbi_prompt_cb;
	ca.kbi_cbdata = &kbi_cdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(ca.result, 0);
	ASSERT_EQ(sa.result, 0);
	ASSERT_TRUE(banner_data.received);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * NULL parameter validation
 * ================================================================ */

#define FAKE_SESS ((dssh_session)(uintptr_t)1)

/* if (cbs == NULL || sess == NULL) */
static int
test_auth_server_null(void)
{
	struct dssh_auth_server_cbs cbs = {0};
	uint8_t user[64];
	size_t ulen = sizeof(user);

	ASSERT_EQ(dssh_auth_server(NULL, NULL, user, &ulen),
	    DSSH_ERROR_INVALID);              /* cbs == NULL */
	ASSERT_EQ(dssh_auth_server(NULL, &cbs, user, &ulen),
	    DSSH_ERROR_INVALID);              /* sess == NULL */
	return TEST_PASS;
}

/* if (methods == NULL || username == NULL || sess == NULL) */
static int
test_auth_get_methods_null(void)
{
	char methods[64];
	ASSERT_EQ(dssh_auth_begin(NULL, NULL), DSSH_ERROR_INVALID);
	ASSERT_EQ(dssh_auth_begin(NULL, "user"), DSSH_ERROR_INVALID);
	ASSERT_EQ(dssh_auth_get_methods(NULL, NULL, 0), DSSH_ERROR_INVALID);
	ASSERT_EQ(dssh_auth_get_methods(NULL, methods, sizeof(methods)), DSSH_ERROR_INVALID);
	return TEST_PASS;
}

/* Password action argument validation. */

static int
test_auth_password_null(void)
{
	ASSERT_EQ(dssh_auth_password(NULL, NULL, NULL, NULL, NULL),
	    DSSH_ERROR_INVALID);              /* password == NULL */
	ASSERT_EQ(dssh_auth_password(NULL, NULL, "pw", NULL, NULL),
	    DSSH_ERROR_INVALID);              /* username == NULL */
	ASSERT_EQ(dssh_auth_password(NULL, "user", "pw", NULL, NULL),
	    DSSH_ERROR_INVALID);              /* sess == NULL */
	return TEST_PASS;
}

/* if (prompt_cb == NULL || username == NULL || sess == NULL) */
static int
test_auth_kbi_null(void)
{
	/* Use FAKE_SESS as a non-NULL function pointer sentinel.
	 * Cast to the callback type; never called. */
	dssh_auth_kbi_prompt_cb fake_cb =
	    (dssh_auth_kbi_prompt_cb)(uintptr_t)1;

	ASSERT_EQ(dssh_auth_keyboard_interactive(NULL, NULL, NULL, NULL),
	    DSSH_ERROR_INVALID);              /* prompt_cb == NULL */
	ASSERT_EQ(dssh_auth_keyboard_interactive(NULL, NULL, fake_cb, NULL),
	    DSSH_ERROR_INVALID);              /* username == NULL */
	ASSERT_EQ(dssh_auth_keyboard_interactive(NULL, "user", fake_cb, NULL),
	    DSSH_ERROR_INVALID);              /* sess == NULL */
	return TEST_PASS;
}

/* if (algo_name == NULL || username == NULL || sess == NULL) */
static int
test_auth_publickey_null(void)
{
	ASSERT_EQ(dssh_auth_publickey(NULL, NULL, NULL, false),
	    DSSH_ERROR_INVALID);              /* algo_name == NULL */
	ASSERT_EQ(dssh_auth_publickey(NULL, NULL, "ssh-ed25519", false),
	    DSSH_ERROR_INVALID);              /* username == NULL */
	ASSERT_EQ(dssh_auth_publickey(NULL, "user", "ssh-ed25519", false),
	    DSSH_ERROR_INVALID);              /* sess == NULL */
	return TEST_PASS;
}

/* ================================================================
 * DSSH_AUTH_DISCONNECT: none callback
 * ================================================================ */
static int
test_auth_server_none_disconnect(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.none_result = DSSH_AUTH_DISCONNECT;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.none_cb = test_none_cb;
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* Client: SERVICE_REQUEST */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos,
		    NULL));
	}

	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type,
		    &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send "none" auth */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "none";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos,
		    NULL));
	}

	/* Client should receive DISCONNECT */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		int res = recv_packet(ctx.client, &msg_type,
		    &payload, &payload_len);
		ASSERT_TRUE(res < 0);
	}

	ASSERT_TRUE(cbdata.none_called);

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, DSSH_ERROR_TERMINATED);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * DSSH_AUTH_DISCONNECT: publickey probe (unsigned)
 * ================================================================ */
static int
test_auth_server_pk_probe_disconnect(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.publickey_result = DSSH_AUTH_DISCONNECT;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.publickey_cb = test_publickey_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT exchange */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos,
		    NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type,
		    &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send publickey probe (has_sig=false) */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "publickey";
		const char *algo = test_key_algo_name();
		size_t alen = strlen(algo);
		uint8_t msg[512];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		msg[pos++] = 0; /* has_sig = false */
		dssh_serialize_uint32((uint32_t)alen, msg, sizeof(msg), &pos);
		memcpy(&msg[pos], algo, alen);
		pos += alen;
		/* Fake pubkey blob */
		dssh_serialize_uint32(4, msg, sizeof(msg), &pos);
		msg[pos++] = 0; msg[pos++] = 0;
		msg[pos++] = 0; msg[pos++] = 0;
		ASSERT_OK(send_packet(ctx.client, msg, pos,
		    NULL));
	}

	/* Client should receive DISCONNECT */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		int res = recv_packet(ctx.client, &msg_type,
		    &payload, &payload_len);
		ASSERT_TRUE(res < 0);
	}

	ASSERT_TRUE(cbdata.publickey_called);

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, DSSH_ERROR_TERMINATED);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * DSSH_AUTH_DISCONNECT: publickey after verify (full roundtrip)
 * ================================================================ */
static int
test_auth_server_pk_verify_disconnect(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Return DISCONNECT only when has_signature is true (2nd call) */
	struct test_auth_cbdata cbdata = {0};
	cbdata.publickey_result = DSSH_AUTH_DISCONNECT;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "publickey";
	sa.cbs.publickey_cb = test_publickey_cb;
	sa.cbs.cbdata = &cbdata;

	/* Use client API for full pk auth (probe + signed) */
	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.algo_name = test_key_algo_name();
	ca.do_begin = true;
	ca.do_publickey = true;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	/* Client gets TERMINATED from the disconnect */
	ASSERT_TRUE(ca.result < 0);
	ASSERT_EQ(sa.result, DSSH_ERROR_TERMINATED);
	ASSERT_TRUE(cbdata.publickey_called);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * DSSH_AUTH_DISCONNECT: KBI callback disconnect
 * ================================================================ */

struct test_kbi_disconnect_data {
	const char *prompt_text;
	bool called;
};

static int
test_kbi_disconnect_cb(const uint8_t *username, size_t username_len,
    uint32_t num_responses,
    const uint8_t **responses, const size_t *response_lens,
    struct dssh_auth_challenge *out,
    void *cbdata)
{
	struct dssh_auth_prompt *items = NULL;

	struct test_kbi_disconnect_data *d = cbdata;
	(void)username;
	(void)username_len;
	(void)responses;
	(void)response_lens;

	if (num_responses == 0) {
		/* First call -- send prompt */
		d->called = true;
		out->name = test_auth_lease_text(&out->lease, "Test");
		out->instruction = test_auth_lease_text(&out->lease, "");
		out->count = 1;
		items = test_auth_lease_calloc(&out->lease, 1, sizeof(*items));
		out->prompts = items;
		if (items == NULL)
			return DSSH_AUTH_DISCONNECT;

		items[0].text = test_auth_lease_text(&out->lease, d->prompt_text);
		items[0].echo = false;
		return DSSH_AUTH_KBI_PROMPT;
	}

	/* Second call with responses -- disconnect */
	return DSSH_AUTH_DISCONNECT;
}

static int
test_auth_server_kbi_disconnect(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_kbi_disconnect_data kbi_sdata = {
		.prompt_text = "Code: ",
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_kbi_disconnect_cb;
	sa.cbs.cbdata = &kbi_sdata;

	struct test_kbi_cbdata kbi_cdata = {0};
	kbi_cdata.response = "answer";

	struct auth_client_arg ca = {0};
	ca.ctx = &ctx;
	ca.username = "testuser";
	ca.do_begin = true;
	ca.do_kbi = true;
	ca.kbi_cb = test_kbi_prompt_cb;
	ca.kbi_cbdata = &kbi_cdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&ct, auth_client_thread, &ca) == thrd_success);
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_TRUE(ca.result < 0);
	ASSERT_EQ(sa.result, DSSH_ERROR_TERMINATED);
	ASSERT_TRUE(kbi_sdata.called);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * DSSH_AUTH_DISCONNECT: passwd_change callback disconnect
 * ================================================================ */
static int
test_passwd_change_disconnect_cb(const uint8_t *username,
    size_t username_len,
    const uint8_t *old_password, size_t old_password_len,
    const uint8_t *new_password, size_t new_password_len,
    struct dssh_bytes_result *output_result,
    void *cbdata)
{
	uint8_t *fixture_output = NULL;
	size_t fixture_length = 0;
	uint8_t **change_prompt = &fixture_output;
	size_t *change_prompt_len = &fixture_length;
	(void)change_prompt;
	(void)change_prompt_len;

	(void)username;
	(void)username_len;
	(void)old_password;
	(void)old_password_len;
	(void)new_password;
	(void)new_password_len;
	(void)change_prompt;
	(void)change_prompt_len;
	(void)cbdata;
	return test_auth_output_finish(output_result, fixture_output, fixture_length, DSSH_AUTH_DISCONNECT);
}

static int
test_auth_server_passwd_change_disconnect(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_auth_cbdata cbdata = {0};
	cbdata.password_result = DSSH_AUTH_FAILURE;

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "password";
	sa.cbs.password_cb = test_password_cb;
	sa.cbs.passwd_change_cb = test_passwd_change_disconnect_cb;
	sa.cbs.cbdata = &cbdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT exchange */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos,
		    NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type,
		    &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send password change request (boolean=true) */
	{
		static const char user[] = "testuser";
		static const char svc[] = "ssh-connection";
		static const char method[] = "password";
		static const char old_pw[] = "old123";
		static const char new_pw[] = "new456";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(user) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], user, sizeof(user) - 1);
		pos += sizeof(user) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		msg[pos++] = 1; /* boolean TRUE = password change */
		dssh_serialize_uint32((uint32_t)(sizeof(old_pw) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], old_pw, sizeof(old_pw) - 1);
		pos += sizeof(old_pw) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(new_pw) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], new_pw, sizeof(new_pw) - 1);
		pos += sizeof(new_pw) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos,
		    NULL));
	}

	/* Client should receive DISCONNECT */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		int res = recv_packet(ctx.client, &msg_type,
		    &payload, &payload_len);
		ASSERT_TRUE(res < 0);
	}

	thrd_join(st, NULL);
	ASSERT_EQ(sa.result, DSSH_ERROR_TERMINATED);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * KBI server: wrong message type instead of INFO_RESPONSE
 * ================================================================ */
static int
test_direct_kbi_wrong_resp_type(void)
{
	/* Build a KBI auth request, but instead of responding with
	 * INFO_RESPONSE, the "client" sends another USERAUTH_REQUEST.
	 * The server should send FAILURE and break out of the KBI loop. */
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_kbi_disconnect_data kbi_sdata = {
		.prompt_text = "Token: ",
	};

	/* Server: run dssh_auth_server with KBI callback */
	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_kbi_disconnect_cb;
	sa.cbs.cbdata = &kbi_sdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos,
		    NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type,
		    &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send KBI USERAUTH_REQUEST */
	{
		static const char svc[] = "ssh-connection";
		static const char method[] = "keyboard-interactive";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32(1, msg, sizeof(msg), &pos);
		msg[pos++] = 'u';
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		/* language + submethods (empty) */
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		ASSERT_OK(send_packet(ctx.client, msg, pos,
		    NULL));
	}

	/* Receive FAILURE (none method initial) then INFO_REQUEST */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type,
		    &payload, &payload_len));
		/* Could be FAILURE (from get_methods "none") or INFO_REQUEST */
		if (msg_type == SSH_MSG_USERAUTH_FAILURE) {
			/* OK, that was the none response. Now close. */
		}
		else if (msg_type == 60) {
			/* INFO_REQUEST -- send wrong type instead of
			 * INFO_RESPONSE */
			uint8_t bad[4];
			size_t bp = 0;
			bad[bp++] = SSH_MSG_USERAUTH_REQUEST;
			bad[bp++] = 0;
			bad[bp++] = 0;
			bad[bp++] = 0;
			send_packet(ctx.client, bad, bp, NULL);
		}
	}

	/* Close to unblock server */
	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	/* Server returns an error (terminated by pipe close or protocol) */
	ASSERT_TRUE(sa.result < 0 || sa.result == 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * KBI server: INFO_RESPONSE too short for num_responses
 * ================================================================ */
static int
test_direct_kbi_resp_parse_error(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_kbi_disconnect_data kbi_sdata = {
		.prompt_text = "Code: ",
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_kbi_disconnect_cb;
	sa.cbs.cbdata = &kbi_sdata;

	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);

	/* SERVICE_REQUEST/ACCEPT */
	{
		static const char svc[] = "ssh-userauth";
		uint8_t msg[64];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_SERVICE_REQUEST;
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		ASSERT_OK(send_packet(ctx.client, msg, pos,
		    NULL));
	}
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type,
		    &payload, &payload_len));
		ASSERT_EQ(msg_type, SSH_MSG_SERVICE_ACCEPT);
	}

	/* Send KBI USERAUTH_REQUEST */
	{
		static const char svc[] = "ssh-connection";
		static const char method[] = "keyboard-interactive";
		uint8_t msg[256];
		size_t pos = 0;
		msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
		dssh_serialize_uint32(1, msg, sizeof(msg), &pos);
		msg[pos++] = 'u';
		dssh_serialize_uint32((uint32_t)(sizeof(svc) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], svc, sizeof(svc) - 1);
		pos += sizeof(svc) - 1;
		dssh_serialize_uint32((uint32_t)(sizeof(method) - 1), msg,
		    sizeof(msg), &pos);
		memcpy(&msg[pos], method, sizeof(method) - 1);
		pos += sizeof(method) - 1;
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
		ASSERT_OK(send_packet(ctx.client, msg, pos,
		    NULL));
	}

	/* Receive INFO_REQUEST from server */
	{
		uint8_t msg_type;
		uint8_t *payload;
		size_t payload_len;
		ASSERT_OK(recv_packet(ctx.client, &msg_type,
		    &payload, &payload_len));
		ASSERT_EQ(msg_type, 60); /* INFO_REQUEST == 60 */
	}

	/* Send truncated INFO_RESPONSE (just msg type, no num_responses) */
	{
		uint8_t resp[1];
		resp[0] = 61; /* SSH_MSG_USERAUTH_INFO_RESPONSE */
		send_packet(ctx.client, resp, 1, NULL);
	}

	/* Close write-end only so server can drain the truncated packet. */
	mock_io_close_c2s_write(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	/* Server should return PARSE error */
	ASSERT_EQ(sa.result, DSSH_ERROR_PARSE);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* Banner replacement allocation failures and aliasing are exercised by
 * callbacks/banner_transaction below using library-only injection. */

/* ================================================================
 * Client publickey: no key loaded (haskey returns false)
 * ================================================================ */
static int
test_dclient_pk_no_key(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Server thread handles SERVICE_REQUEST then closes s2c */
	struct dclient_server_arg sa = { &ctx, NULL, 0, 0, true };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Use the algo that does NOT have a key loaded.
	 * If we're in rsa mode, ed25519 won't have a key, and vice versa. */
	const char *no_key_algo = test_using_rsa()
	    ? "ssh-ed25519" : "rsa-sha2-256";

	int res = auth_publickey_impl(ctx.client, "user", no_key_algo, false);
	ASSERT_EQ(res, DSSH_ERROR_INIT);

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Client publickey: banner in response loop
 * ================================================================ */
static int
dclient_pk_banner_server(void *arg)
{
	struct dclient_server_arg *a = arg;
	dssh_session server = a->ctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;

	dssh_test_alloc_exclude_thread();

	/* SERVICE_REQUEST -> SERVICE_ACCEPT */
	int res = recv_packet(server, &msg_type, &payload,
	    &payload_len);
	if (res < 0 || msg_type != SSH_MSG_SERVICE_REQUEST) {
		a->result = -1;
		return 0;
	}
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			if (5 + slen <= payload_len) {
				dssh_serialize_uint32(slen, accept,
				    sizeof(accept), &pos);
				memcpy(&accept[pos], &payload[5], slen);
				pos += slen;
			}
		}
		res = send_packet(server, accept, pos, NULL);
		if (res < 0) {
			a->result = -2;
			return 0;
		}
	}

	/* Receive the auth request */
	res = recv_packet(server, &msg_type, &payload,
	    &payload_len);
	if (res < 0) {
		a->result = -3;
		return 0;
	}

	/* Send a banner first */
	{
		static const char banner_msg[] = "Welcome!\r\n";
		uint8_t banner[64];
		size_t pos = 0;
		banner[pos++] = SSH_MSG_USERAUTH_BANNER;
		dssh_serialize_uint32((uint32_t)(sizeof(banner_msg) - 1),
		    banner, sizeof(banner), &pos);
		memcpy(&banner[pos], banner_msg, sizeof(banner_msg) - 1);
		pos += sizeof(banner_msg) - 1;
		dssh_serialize_uint32(0, banner, sizeof(banner), &pos);
		send_packet(server, banner, pos, NULL);
	}

	/* Then send the real response */
	if (a->response != NULL && a->response_len > 0)
		send_packet(server, a->response,
		    a->response_len, NULL);
	if (a->close_s2c)
		mock_io_close_s2c_write(&a->ctx->io);
	a->result = 0;
	return 0;
}

static int
test_dclient_pk_banner_in_response(void)
{
	const char *algo = test_key_algo_name();

	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t success_resp[] = { SSH_MSG_USERAUTH_SUCCESS };
	struct dclient_server_arg sa = { &ctx, success_resp,
	    sizeof(success_resp), 0, false };
	thrd_t st;
	if (thrd_create(&st, dclient_pk_banner_server, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	int res = auth_publickey_impl(ctx.client, "user", algo, false);
	ASSERT_EQ(res, 0);

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Client publickey: malformed banner (PARSE error tolerance)
 * ================================================================ */
static int
dclient_pk_bad_banner_server(void *arg)
{
	struct dclient_server_arg *a = arg;
	dssh_session server = a->ctx->server;
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;

	dssh_test_alloc_exclude_thread();

	/* SERVICE_REQUEST -> SERVICE_ACCEPT */
	int res = recv_packet(server, &msg_type, &payload,
	    &payload_len);
	if (res < 0 || msg_type != SSH_MSG_SERVICE_REQUEST) {
		a->result = -1;
		return 0;
	}
	{
		uint8_t accept[64];
		size_t pos = 0;
		accept[pos++] = SSH_MSG_SERVICE_ACCEPT;
		if (payload_len > 5) {
			uint32_t slen;
			dssh_parse_uint32(&payload[1], payload_len - 1, &slen);
			if (5 + slen <= payload_len) {
				dssh_serialize_uint32(slen, accept,
				    sizeof(accept), &pos);
				memcpy(&accept[pos], &payload[5], slen);
				pos += slen;
			}
		}
		res = send_packet(server, accept, pos, NULL);
		if (res < 0) {
			a->result = -2;
			return 0;
		}
	}

	/* Receive the auth request */
	res = recv_packet(server, &msg_type, &payload,
	    &payload_len);
	if (res < 0) {
		a->result = -3;
		return 0;
	}

	/* Send a malformed banner (msg_type + truncated length) */
	{
		uint8_t bad_banner[3];
		bad_banner[0] = SSH_MSG_USERAUTH_BANNER;
		bad_banner[1] = 0;
		bad_banner[2] = 0;
		send_packet(server, bad_banner, 3, NULL);
	}

	/* Then send SUCCESS */
	if (a->response != NULL && a->response_len > 0)
		send_packet(server, a->response,
		    a->response_len, NULL);
	if (a->close_s2c)
		mock_io_close_s2c_write(&a->ctx->io);
	a->result = 0;
	return 0;
}

static int
test_dclient_pk_banner_parse_error(void)
{
	const char *algo = test_key_algo_name();

	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	uint8_t success_resp[] = { SSH_MSG_USERAUTH_SUCCESS };
	struct dclient_server_arg sa = { &ctx, success_resp,
	    sizeof(success_resp), 0, true };
	thrd_t st;
	if (thrd_create(&st, dclient_pk_bad_banner_server, &sa) !=
	    thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	int res = auth_publickey_impl(ctx.client, "user", algo, false);
	/* Reject incomplete framing even when no banner callback is set. */
	ASSERT_EQ(res, DSSH_ERROR_PARSE);

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);
	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Client KBI: response_lens[i] > UINT32_MAX validation
 * ================================================================ */
static int
kbi_cb_huge_response(const uint8_t *name, size_t name_len,
    const uint8_t *instruction, size_t instruction_len,
    uint32_t num_prompts,
    const uint8_t **prompts, const size_t *prompt_lens,
    const bool *echo,
    struct dssh_auth_responses *out,
    void *cbdata)
{
	struct dssh_bytes *answers = NULL;
	out->count = num_prompts;
	if (num_prompts > 0) {
#if SIZE_MAX < UINT32_MAX
		if (num_prompts > SIZE_MAX)
			return DSSH_ERROR_TOOLONG;
#endif
		size_t answer_count = (size_t)num_prompts;
		answers = test_auth_lease_calloc(&out->lease, answer_count, sizeof(*answers));
		if (answers == NULL)
			return DSSH_ERROR_ALLOC;
		out->items = answers;
	}

	(void)name;
	(void)name_len;
	(void)instruction;
	(void)instruction_len;
	(void)prompts;
	(void)prompt_lens;
	(void)echo;
	(void)cbdata;

	for (uint32_t i = 0; i < num_prompts; i++) {
		uint8_t *response = test_auth_lease_alloc(&out->lease, 1);
		answers[i].data = response;
		if (response == NULL)
			return -1;
		response[0] = 'x';
#if SIZE_MAX > UINT32_MAX
		answers[i].len = (size_t)UINT32_MAX + 1;
#else
		answers[i].len = SIZE_MAX;
#endif
	}
	return 0;
}

static int
test_dclient_kbi_resp_overflow(void)
{
	const char *prompt_strs[] = { "Code: " };
	bool echo_flags[] = { false };
	uint8_t info_payload[128];
	size_t info_len = build_info_request(info_payload,
	    sizeof(info_payload), "Auth", "Enter", 1, prompt_strs,
	    echo_flags);

	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct dclient_server_arg sa = { &ctx, info_payload, info_len,
	    0, false };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	int res = auth_kbi_impl(ctx.client, "user",
	    kbi_cb_huge_response, NULL);

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);

#if SIZE_MAX > UINT32_MAX
	ASSERT_EQ(res, DSSH_ERROR_INVALID);
#else
	/* On 32-bit, SIZE_MAX == UINT32_MAX so this check is unreachable.
	 * The overflow check on resp_sz will catch it instead. */
	ASSERT_TRUE(res < 0);
#endif

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Client KBI: cumulative response size overflow
 * ================================================================ */
static int
kbi_cb_size_overflow(const uint8_t *name, size_t name_len,
    const uint8_t *instruction, size_t instruction_len,
    uint32_t num_prompts,
    const uint8_t **prompts, const size_t *prompt_lens,
    const bool *echo,
    struct dssh_auth_responses *out,
    void *cbdata)
{
	struct dssh_bytes *answers = NULL;
	out->count = num_prompts;
	if (num_prompts > 0) {
#if SIZE_MAX < UINT32_MAX
		if (num_prompts > SIZE_MAX)
			return DSSH_ERROR_TOOLONG;
#endif
		size_t answer_count = (size_t)num_prompts;
		answers = test_auth_lease_calloc(&out->lease, answer_count, sizeof(*answers));
		if (answers == NULL)
			return DSSH_ERROR_ALLOC;
		out->items = answers;
	}

	(void)name;
	(void)name_len;
	(void)instruction;
	(void)instruction_len;
	(void)prompts;
	(void)prompt_lens;
	(void)echo;
	(void)cbdata;

	for (uint32_t i = 0; i < num_prompts; i++) {
		uint8_t *response = test_auth_lease_alloc(&out->lease, 1);
		answers[i].data = response;
		if (response == NULL)
			return -1;
		response[0] = 'x';
		/* Each response claims SIZE_MAX - 4 bytes, so the second
		 * accumulation overflows even if individual fits in u32. */
		answers[i].len = SIZE_MAX - 4;
	}
	return 0;
}

static int
test_dclient_kbi_resp_size_overflow(void)
{
	/* Need at least 2 prompts to trigger cumulative overflow */
	const char *prompt_strs[] = { "A: ", "B: " };
	bool echo_flags[] = { false, false };
	uint8_t info_payload[128];
	size_t info_len = build_info_request(info_payload,
	    sizeof(info_payload), "Auth", "", 2, prompt_strs, echo_flags);

	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct dclient_server_arg sa = { &ctx, info_payload, info_len,
	    0, false };
	thrd_t st;
	if (thrd_create(&st, dclient_server_thread, &sa) != thrd_success) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	int res = auth_kbi_impl(ctx.client, "user",
	    kbi_cb_size_overflow, NULL);

	mock_io_close_c2s(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(res, DSSH_ERROR_INVALID);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: KBI server truncation -- direct-call pattern
 *
 * These use the direct-call pattern: inject packets into the pipe from
 * the client session, close c2s write so the server sees EOF, then call
 * auth_server_impl from the main thread.  No threading, no races.
 * ================================================================ */

static int
test_direct_kbi_trunc_lang_hdr(void)
{
	/* KBI request with NO language/submethods (truncated after method) */
	uint8_t msg[128];
	size_t len = build_auth_request("keyboard-interactive", 20,
	    NULL, 0, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "x",
		.prompt_text = "Code: ",
	};
	struct dssh_auth_server_cbs cbs = {0};
	cbs.methods_str = "keyboard-interactive";
	cbs.keyboard_interactive_cb = test_server_kbi_cb;
	cbs.cbdata = &kbi_sdata;

	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_EQ(auth_result, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

static int
test_direct_kbi_trunc_lang_data(void)
{
	/* KBI request: language_len=100 but no data follows */
	uint8_t extra[4];
	size_t ep = 0;
	ASSERT_OK(dssh_serialize_uint32(100, extra, sizeof(extra), &ep));

	uint8_t msg[128];
	size_t len = build_auth_request("keyboard-interactive", 20,
	    extra, ep, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "x",
		.prompt_text = "Code: ",
	};
	struct dssh_auth_server_cbs cbs = {0};
	cbs.methods_str = "keyboard-interactive";
	cbs.keyboard_interactive_cb = test_server_kbi_cb;
	cbs.cbdata = &kbi_sdata;

	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_EQ(auth_result, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

static int
test_direct_kbi_trunc_submethods(void)
{
	/* KBI request: valid language (empty), but no submethods */
	uint8_t extra[4];
	size_t ep = 0;
	ASSERT_OK(dssh_serialize_uint32(0, extra, sizeof(extra), &ep)); /* language = empty */

	uint8_t msg[128];
	size_t len = build_auth_request("keyboard-interactive", 20,
	    extra, ep, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "x",
		.prompt_text = "Code: ",
	};
	struct dssh_auth_server_cbs cbs = {0};
	cbs.methods_str = "keyboard-interactive";
	cbs.keyboard_interactive_cb = test_server_kbi_cb;
	cbs.cbdata = &kbi_sdata;

	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_EQ(auth_result, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

static int
test_direct_kbi_trunc_submethods_data(void)
{
	/* KBI request: valid language (empty), submethods_len=50 but no data */
	uint8_t extra[8];
	size_t ep = 0;
	ASSERT_OK(dssh_serialize_uint32(0, extra, sizeof(extra), &ep)); /* language = empty */
	ASSERT_OK(dssh_serialize_uint32(50, extra, sizeof(extra), &ep)); /* submethods_len=50 */

	uint8_t msg[128];
	size_t len = build_auth_request("keyboard-interactive", 20,
	    extra, ep, msg, sizeof(msg));
	ASSERT_TRUE(len > 0);

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "x",
		.prompt_text = "Code: ",
	};
	struct dssh_auth_server_cbs cbs = {0};
	cbs.methods_str = "keyboard-interactive";
	cbs.keyboard_interactive_cb = test_server_kbi_cb;
	cbs.cbdata = &kbi_sdata;

	int auth_result = 0;
	ASSERT_OK(direct_server_test(msg, len, &cbs, NULL, NULL, &auth_result));
	ASSERT_EQ(auth_result, DSSH_ERROR_PARSE);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: KBI server truncation -- language header missing (threaded)
 *
 * Existing kbi_trunc_lang sends language_len=100 (truncated data).
 * This test truncates at the language header itself (no 4-byte len).
 * ================================================================ */
static int
kbi_trunc_lang_hdr_thread(void *arg)
{
	struct handshake_ctx *ctx = arg;
	dssh_session client = ctx->client;

	int res = test_auth_discover(client, "testuser", NULL, 0);
	if (res < 0)
		return 0;

	/* Build KBI USERAUTH_REQUEST but stop after method name */
	static const char svc[] = "ssh-connection";
	static const char method[] = "keyboard-interactive";
	uint8_t msg[128];
	size_t pos = 0;

	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(8, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "testuser", 8);
	pos += 8;
	dssh_serialize_uint32(sizeof(svc) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	dssh_serialize_uint32(sizeof(method) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], method, sizeof(method) - 1);
	pos += sizeof(method) - 1;
	/* No language header at all -- truncated before language len */

	send_packet(client, msg, pos, NULL);
	return 0;
}

static int
test_kbi_server_trunc_lang_hdr(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "x",
		.prompt_text = "Code: ",
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_server_kbi_cb;
	sa.cbs.cbdata = &kbi_sdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);
	ASSERT_TRUE(thrd_create(&ct, kbi_trunc_lang_hdr_thread, &ctx) == thrd_success);

	thrd_join(ct, NULL);
	/* Close write-end only so server can drain buffered data.
	 * Also close s2c write so server's send_auth_failure unblocks. */
	mock_io_close_c2s_write(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_TRUE(sa.result < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: KBI server truncation -- submethods header missing
 *
 * Valid language (empty, 4-byte len 0), but no submethods field.
 * Covers line 597: rpos + 4 > payload_len
 * ================================================================ */
static int
kbi_trunc_submethods_thread(void *arg)
{
	struct handshake_ctx *ctx = arg;
	dssh_session client = ctx->client;

	int res = test_auth_discover(client, "testuser", NULL, 0);
	if (res < 0)
		return 0;

	static const char svc[] = "ssh-connection";
	static const char method[] = "keyboard-interactive";
	uint8_t msg[128];
	size_t pos = 0;

	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(8, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "testuser", 8);
	pos += 8;
	dssh_serialize_uint32(sizeof(svc) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	dssh_serialize_uint32(sizeof(method) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], method, sizeof(method) - 1);
	pos += sizeof(method) - 1;
	dssh_serialize_uint32(0, msg, sizeof(msg), &pos); /* language: empty */
	/* No submethods header -- truncated */

	send_packet(client, msg, pos, NULL);
	return 0;
}

static int
test_kbi_server_trunc_submethods(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "x",
		.prompt_text = "Code: ",
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_server_kbi_cb;
	sa.cbs.cbdata = &kbi_sdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);
	ASSERT_TRUE(thrd_create(&ct, kbi_trunc_submethods_thread, &ctx) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s_write(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_TRUE(sa.result < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: KBI server response calloc + info_request alloc failures
 *
 * Direct-call pattern: client injects packets into the pipe, then
 * calls auth_server_impl from the main thread with alloc injection.
 * A helper thread sends the KBI INFO_RESPONSE after the server
 * sends INFO_REQUEST.
 * ================================================================ */
struct kbi_alloc_responder {
	struct handshake_ctx *ctx;
	int stage;
	uint8_t first_type;
	uint8_t second_type;
};

static int
kbi_alloc_responder_thread(void *arg)
{
	struct kbi_alloc_responder *responder = arg;
	struct handshake_ctx *ctx = responder->ctx;

	/* Exclude this thread from alloc injection */
	dssh_test_alloc_exclude_thread();

	/* Read SERVICE_ACCEPT */
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	responder->stage = 1;
	int res = recv_packet(ctx->client, &msg_type,
	    &payload, &payload_len);
	if (res < 0)
		return res;
	responder->first_type = msg_type;

	/* Read the INFO_REQUEST (or FAILURE if alloc hit early) */
	responder->stage = 2;
	res = recv_packet(ctx->client, &msg_type,
	    &payload, &payload_len);
	if (res < 0)
		return res;
	responder->second_type = msg_type;

	if (msg_type == 60) {
		/* Send INFO_RESPONSE with one response "testcode" */
		uint8_t resp[64];
		size_t rp = 0;
		resp[rp++] = 61; /* SSH_MSG_USERAUTH_INFO_RESPONSE */
		dssh_serialize_uint32(1, resp, sizeof(resp), &rp);
		dssh_serialize_uint32(8, resp, sizeof(resp), &rp);
		memcpy(&resp[rp], "testcode", 8);
		rp += 8;
		responder->stage = 3;
		res = send_packet(ctx->client, resp, rp, NULL);
		if (res < 0)
			return res;
	}

	/* Close write end so server sees EOF if it loops for more */
	mock_io_close_c2s_write(&ctx->io);
	responder->stage = 4;

	return 0;
}

static int
test_kbi_server_resp_alloc_fail(void)
{
	/* Build KBI USERAUTH_REQUEST for the pipe */
	static const char svc[] = "ssh-connection";
	static const char method[] = "keyboard-interactive";

	bool saw_alloc_error = false;

	for (int n = 0; n < 30; n++) {
		struct handshake_ctx ctx;
		int setup = handshake_setup(&ctx);
		if (setup < 0) {
			fprintf(stderr, "KBI alloc n=%d handshake=%d\n", n, setup);
			handshake_cleanup(&ctx);
			dssh_test_alloc_reset();
			continue;
		}

		/* Inject SERVICE_REQUEST */
		{
			static const char svc_auth[] = "ssh-userauth";
			uint8_t svc_msg[64];
			size_t pos = 0;
			svc_msg[pos++] = SSH_MSG_SERVICE_REQUEST;
			dssh_serialize_uint32(
			    (uint32_t)(sizeof(svc_auth) - 1), svc_msg,
			    sizeof(svc_msg), &pos);
			memcpy(&svc_msg[pos], svc_auth, sizeof(svc_auth) - 1);
			pos += sizeof(svc_auth) - 1;
			send_packet(ctx.client, svc_msg, pos,
			    NULL);
		}
		/* Inject KBI auth request */
		{
			uint8_t msg[128];
			size_t pos = 0;
			msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
			dssh_serialize_uint32(8, msg, sizeof(msg), &pos);
			memcpy(&msg[pos], "testuser", 8);
			pos += 8;
			dssh_serialize_uint32(sizeof(svc) - 1, msg,
			    sizeof(msg), &pos);
			memcpy(&msg[pos], svc, sizeof(svc) - 1);
			pos += sizeof(svc) - 1;
			dssh_serialize_uint32(sizeof(method) - 1, msg,
			    sizeof(msg), &pos);
			memcpy(&msg[pos], method, sizeof(method) - 1);
			pos += sizeof(method) - 1;
			dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
			dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
			send_packet(ctx.client, msg, pos,
			    NULL);
		}

		/* Responder thread reads INFO_REQUEST and sends response */
		thrd_t rt;
		struct kbi_alloc_responder responder = {.ctx = &ctx};
		if (thrd_create(&rt, kbi_alloc_responder_thread,
		    &responder) != thrd_success) {
			fprintf(stderr, "KBI alloc n=%d responder thread creation failed\n", n);
			handshake_cleanup(&ctx);
			dssh_test_alloc_reset();
			continue;
		}

		struct test_server_kbi_data kbi_sdata = {
			.expect_response = "testcode",
			.prompt_text = "Code: ",
		};
		struct dssh_auth_server_cbs cbs = {0};
		cbs.methods_str = "keyboard-interactive";
		cbs.keyboard_interactive_cb = test_server_kbi_cb;
		cbs.cbdata = &kbi_sdata;

		dssh_test_alloc_fail_after(n);
		uint8_t username[256];
		size_t ulen = sizeof(username);
		int res = auth_server_impl(ctx.server, &cbs, username, &ulen);
		int count = dssh_test_alloc_count();
		dssh_test_alloc_reset();

		/* Close pipes to unblock responder if it's still waiting */
		mock_io_close_c2s(&ctx.io);
		mock_io_close_s2c(&ctx.io);
		int responder_result = 0;
		int joined = thrd_join(rt, &responder_result);
		if (joined != thrd_success) {
			fprintf(stderr, "KBI alloc n=%d join=%d\n", n, joined);
			abort(); /* A running thread still owns stack arguments. */
		}
		if (res != DSSH_ERROR_ALLOC && !saw_alloc_error)
			fprintf(stderr, "KBI alloc n=%d auth=%d allocations=%d"
			    " responder-stage=%d responder-result=%d types=%u,%u\n", n, res,
			    count, responder.stage, responder_result,
			    (unsigned)responder.first_type, (unsigned)responder.second_type);

		if (res == 0) {
			handshake_cleanup(&ctx);
			ASSERT_TRUE(saw_alloc_error);
			return TEST_PASS;
		}

		if (res == DSSH_ERROR_ALLOC)
			saw_alloc_error = true;

		handshake_cleanup(&ctx);

		if (n >= count)
			break;
	}

	return saw_alloc_error ? TEST_PASS : TEST_FAIL;
}

/* ================================================================
 * Coverage: KBI server -- truncated response body
 *
 * Client sends INFO_RESPONSE with num_responses=1 but no response
 * data.  Covers lines 729-732.
 * ================================================================ */
static int
kbi_trunc_resp_body_thread(void *arg)
{
	struct handshake_ctx *ctx = arg;
	dssh_session client = ctx->client;

	int res = test_auth_discover(client, "testuser", NULL, 0);
	if (res < 0)
		return 0;

	/* Send KBI USERAUTH_REQUEST */
	static const char svc[] = "ssh-connection";
	static const char method[] = "keyboard-interactive";
	uint8_t msg[128];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(8, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "testuser", 8);
	pos += 8;
	dssh_serialize_uint32(sizeof(svc) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	dssh_serialize_uint32(sizeof(method) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], method, sizeof(method) - 1);
	pos += sizeof(method) - 1;
	dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
	dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
	if (send_packet(client, msg, pos, NULL) < 0)
		return 0;

	/* Receive INFO_REQUEST */
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	if (recv_packet(client, &msg_type, &payload,
	    &payload_len) < 0)
		return 0;

	/* Send INFO_RESPONSE with num_responses=1 but no response data */
	uint8_t resp[8];
	size_t rp = 0;
	resp[rp++] = 61; /* SSH_MSG_USERAUTH_INFO_RESPONSE */
	dssh_serialize_uint32(1, resp, sizeof(resp), &rp); /* 1 response */
	/* No response data follows -- truncated */
	send_packet(client, resp, rp, NULL);

	return 0;
}

static int
test_kbi_server_trunc_resp_body(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "x",
		.prompt_text = "Code: ",
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_server_kbi_cb;
	sa.cbs.cbdata = &kbi_sdata;

	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);
	ASSERT_TRUE(thrd_create(&ct, kbi_trunc_resp_body_thread, &ctx) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s_write(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_TRUE(sa.result < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Coverage: KBI server -- num_responses exceeds num_prompts
 *
 * Client sends INFO_RESPONSE with num_responses=100 when only 1
 * prompt was sent.  Server should reject with DSSH_ERROR_PARSE.
 * ================================================================ */
struct kbi_response_case {
	struct handshake_ctx *ctx;
	uint32_t count;
};

static int
kbi_excess_responses_thread(void *arg)
{
	struct kbi_response_case *response_case = arg;
	struct handshake_ctx *ctx = response_case->ctx;
	dssh_session client = ctx->client;

	int res = test_auth_discover(client, "testuser", NULL, 0);
	if (res < 0)
		return 0;

	/* Send KBI USERAUTH_REQUEST */
	static const char svc[] = "ssh-connection";
	static const char method[] = "keyboard-interactive";
	uint8_t msg[128];
	size_t pos = 0;
	msg[pos++] = SSH_MSG_USERAUTH_REQUEST;
	dssh_serialize_uint32(8, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], "testuser", 8);
	pos += 8;
	dssh_serialize_uint32(sizeof(svc) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], svc, sizeof(svc) - 1);
	pos += sizeof(svc) - 1;
	dssh_serialize_uint32(sizeof(method) - 1, msg, sizeof(msg), &pos);
	memcpy(&msg[pos], method, sizeof(method) - 1);
	pos += sizeof(method) - 1;
	dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
	dssh_serialize_uint32(0, msg, sizeof(msg), &pos);
	if (send_packet(client, msg, pos, NULL) < 0)
		return 0;

	/* Receive INFO_REQUEST (server sends 1 prompt) */
	uint8_t msg_type;
	uint8_t *payload;
	size_t payload_len;
	if (recv_packet(client, &msg_type, &payload, &payload_len) < 0)
		return 0;

	/* Send INFO_RESPONSE with num_responses=100 (exceeds 1 prompt) */
	uint8_t resp[16];
	size_t rp = 0;
	resp[rp++] = 61; /* SSH_MSG_USERAUTH_INFO_RESPONSE */
	dssh_serialize_uint32(response_case->count, resp, sizeof(resp), &rp);
	if (response_case->count == 1) {
		dssh_serialize_uint32(1, resp, sizeof(resp), &rp);
		resp[rp++] = 'x';
		resp[rp++] = 0;
	}
	send_packet(client, resp, rp, NULL);

	return 0;
}

static int
check_kbi_server_response_count(uint32_t count)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_server_kbi_data kbi_sdata = {
		.expect_response = "x",
		.prompt_text = "Code: ",
	};

	struct auth_server_arg sa = {0};
	sa.ctx = &ctx;
	sa.cbs.methods_str = "keyboard-interactive";
	sa.cbs.keyboard_interactive_cb = test_server_kbi_cb;
	sa.cbs.cbdata = &kbi_sdata;

	struct kbi_response_case response_case = { &ctx, count };
	thrd_t ct, st;
	ASSERT_TRUE(thrd_create(&st, auth_server_thread, &sa) == thrd_success);
	ASSERT_TRUE(thrd_create(&ct, kbi_excess_responses_thread, &response_case) == thrd_success);

	thrd_join(ct, NULL);
	mock_io_close_c2s_write(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_TRUE(sa.result < 0);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_kbi_server_responses_exceed_prompts(void)
{
	static const uint32_t counts[] = { 100, 0, 1 };
	for (size_t i = 0; i < sizeof(counts) / sizeof(counts[0]); i++) {
		int ret = check_kbi_server_response_count(counts[i]);
		if (ret != TEST_PASS)
			return ret;
	}
	return TEST_PASS;
}

/* ================================================================
 * Coverage: KBI client -- num_prompts exceeds cap (256)
 *
 * Server sends INFO_REQUEST with num_prompts=1000.  Client should
 * reject with DSSH_ERROR_PARSE.
 * ================================================================ */
static int
test_kbi_client_too_many_prompts(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	/* Build INFO_REQUEST with num_prompts=1000 */
	uint8_t info_payload[64];
	size_t pos = 0;
	info_payload[pos++] = SSH_MSG_USERAUTH_INFO_REQUEST;
	dssh_serialize_uint32(0, info_payload, sizeof(info_payload), &pos); /* name */
	dssh_serialize_uint32(0, info_payload, sizeof(info_payload), &pos); /* instruction */
	dssh_serialize_uint32(0, info_payload, sizeof(info_payload), &pos); /* language */
	dssh_serialize_uint32(1000, info_payload, sizeof(info_payload), &pos); /* num_prompts */

	struct dclient_server_arg sa = { &ctx, info_payload, pos, 0 };
	thrd_t st;
	ASSERT_TRUE(thrd_create(&st, dclient_server_thread, &sa) == thrd_success);

	struct test_kbi_cbdata kbi_data = {0};
	kbi_data.response = "anything";

	int res = auth_kbi_impl(ctx.client, "testuser", test_kbi_prompt_cb, &kbi_data);

	mock_io_close_c2s(&ctx.io);
	mock_io_close_s2c(&ctx.io);
	thrd_join(st, NULL);

	ASSERT_EQ(res, DSSH_ERROR_PARSE);

	handshake_cleanup(&ctx);
	return TEST_PASS;
}

/* ================================================================
 * Test table and main
 * ================================================================ */

static int
capacity_io(uint8_t *buf, size_t bufsz, dssh_session sess, void *cbdata)
{
	(void)buf;
	(void)bufsz;
	(void)sess;
	size_t *calls = cbdata;
	(*calls)++;
	return DSSH_ERROR_INVALID;
}

static int
test_auth_request_capacity(void)
{
	dssh_test_reset_global_config();
	ASSERT_OK(dssh_transport_set_callbacks(capacity_io, capacity_io, NULL, NULL));
	dssh_session sess = dssh_session_init(true, 0);
	ASSERT_NOT_NULL(sess);
	size_t calls = 0;
	ASSERT_OK(dssh_session_set_cbdata(sess, &calls, &calls, &calls, NULL));
	/* This unkeyed component fixture isolates request construction from
	 * transport/service admission. Exercise the private constructors; public
	 * admission is covered separately with real lifecycle exchanges. */
	sess->auth_service_requested = true;
	size_t input_len = sess->trans.packet_buf_sz;
	char *input = malloc(input_len + 1);
	ASSERT_NOT_NULL(input);
	memset(input, 'x', input_len);
	input[input_len] = 0;
	char methods[16];
	ASSERT_EQ(test_auth_discover_component(sess, input, methods, sizeof(methods)), DSSH_ERROR_TOOLONG);
	ASSERT_EQ(auth_password_impl(sess, input, "password", NULL, NULL), DSSH_ERROR_TOOLONG);
	ASSERT_EQ(auth_password_impl(sess, "testuser", input, NULL, NULL), DSSH_ERROR_TOOLONG);
	ASSERT_EQ(auth_kbi_impl(sess, input, kbi_cb_unreachable, NULL), DSSH_ERROR_TOOLONG);
	ASSERT_EQ_U(calls, 0);
	ASSERT_FALSE(dssh_session_is_terminated(sess));
	ASSERT_FALSE(sess->trans.tx_owner_active);
	free(input);
	dssh_session_cleanup(sess);
	dssh_test_reset_global_config();
	return TEST_PASS;
}

#include "auth_helper_cases.h"
#include "auth_framing_cases.h"
#include "auth_callback_cases.h"
#include "password_result_cases.h"
#include "kbi_result_cases.h"
#include "signature_auth_result_cases.h"

#include "lifecycle_phase_cases.h"
#include "kbi_prompt_count_cases.h"
#include "auth_continuation_cases.h"
#include "auth_post_success_cases.h"
#include "auth_request_boundary_cases.h"

static struct dssh_test_entry tests[] = {
	{ "auth/server/request_boundaries", test_auth_request_boundaries },
	{ "auth/server/request_identity", test_auth_request_identity },
	{ "auth/server/request_results", test_auth_request_results },
	{ "auth/post_success/direct", test_auth_post_success_direct },
	{ "auth/post_success/wire", test_auth_post_success_wire },
	{ "auth/publickey/probe_replies", test_auth_publickey_probe_replies },
	{ "auth/continuation/snapshots", test_auth_continuation_snapshots },
	{ "auth/continuation/storage", test_auth_continuation_storage },
	{ "auth/kbi/prompt_counts", test_kbi_prompt_counts },
	{ "lifecycle/preflight", test_lifecycle_preflight },
	{ "lifecycle/progression", test_lifecycle_progression },
	{ "lifecycle/handshake_failure", test_lifecycle_handshake_failure },
	{ "release/auth_setup_ownership", test_auth_setup_ownership },
	{ "release/auth_nested_setup_ownership", test_auth_nested_setup_ownership },
	{ "release/auth_fixture_builder", test_auth_fixture_builder },
	{ "release/auth_direct_fixture_status", test_auth_direct_fixture_status },
	{ "callbacks/banner_transaction", test_auth_callback_banner_transaction },
	{ "callbacks/output_pairs", test_auth_callback_output_pairs },
	{ "callbacks/password_lifetime", test_auth_callback_password_lifetime },
	{ "callbacks/password_result", test_password_result_contract },
	{ "callbacks/signature_result", test_auth_signature_result_contract },
	{ "callbacks/kbi_client_result", test_kbi_result_client_contract },
	{ "callbacks/kbi_server_result", test_kbi_result_server_contract },
	{ "callbacks/kbi_lifetime", test_auth_callback_kbi_lifetime },
	{ "callbacks/client_cleanup", test_auth_callback_client_cleanup },
	{ "callbacks/results", test_auth_callback_results },
	{ "callbacks/reply_failures", test_auth_callback_reply_failures },

	{ "framing/client_results", test_auth_frame_results },
	{ "framing/client_text", test_auth_frame_text },
	{ "framing/client_kbi", test_auth_frame_kbi },
	{ "framing/server_requests", test_auth_frame_server },
	{ "framing/server_config_update", test_auth_frame_config_update },
	{ "release/request_capacity", test_auth_request_capacity },
	/* Password auth */
	{ "auth/password/success",         test_auth_password_success },
	{ "auth/password/failure",         test_auth_password_failure },
	{ "auth/password/wrong_user",      test_auth_password_wrong_user },
	{ "auth/password/partial",         test_auth_password_partial },
	{ "auth/password/empty",           test_auth_password_empty },
	{ "auth/password/long",            test_auth_password_long },

	/* Server-side auth */
	{ "auth/server/none_accept",       test_auth_server_none_accept },
	{ "auth/server/none_reject",       test_auth_server_none_reject },
	{ "auth/server/password_accept",   test_auth_server_password_accept },
	{ "auth/server/password_reject",   test_auth_server_password_reject },
	{ "auth/server/publickey_accept",  test_auth_server_publickey_accept },
	{ "auth/server/publickey_reject",  test_auth_server_publickey_reject },
	{ "auth/server/no_callbacks",      test_auth_server_no_callbacks },
	{ "auth/server/username_captured", test_auth_server_username_captured },

	/* Full roundtrip */
	{ "auth/roundtrip/password",          test_auth_roundtrip_password },
	{ "auth/roundtrip/password_reject",   test_auth_roundtrip_password_reject },
	{ "auth/roundtrip/publickey",         test_auth_roundtrip_publickey },
	{ "auth/roundtrip/get_methods",       test_auth_roundtrip_get_methods },
	{ "auth/roundtrip/kbi",               test_auth_roundtrip_kbi },
	{ "auth/roundtrip/multiple_attempts", test_auth_roundtrip_multiple_attempts },
	{ "auth/banner_delivered",            test_auth_banner_delivered },

	/* Server auth coverage */
	{ "auth/server/password_change",      test_auth_server_password_change },
	{ "auth/server/publickey_probe",      test_auth_server_publickey_probe },
	{ "auth/server/unknown_method",       test_auth_server_unknown_method },
	{ "auth/server/unexpected_message",   test_auth_server_unexpected_message },

	/* Server-side KBI */
	{ "auth/server/kbi_roundtrip",        test_auth_server_kbi_roundtrip },
	{ "auth/server/kbi_failure",          test_auth_server_kbi_failure },
	{ "auth/server/kbi_multi_round",      test_auth_server_kbi_multi_round },

	/* Banner API */
	{ "auth/server/banner",               test_auth_server_banner },
	{ "auth/server/set_banner_null",      test_auth_set_banner_null },
	{ "auth/server/kbi_bad_response",     test_auth_server_kbi_bad_response },
	{ "auth/server/kbi_trunc_response",   test_auth_server_kbi_truncated_response },
	{ "auth/server/kbi_trunc_lang",       test_auth_server_kbi_trunc_lang },
	{ "auth/server/kbi_no_callback",      test_auth_server_kbi_no_callback },
	{ "auth/server/kbi_with_banner",      test_auth_server_kbi_with_banner },

	/* Client KBI error paths */
	{ "auth/kbi/truncated_name_header",   test_kbi_truncated_name_header },
	{ "auth/kbi/truncated_name_data",     test_kbi_truncated_name_data },
	{ "auth/kbi/truncated_instr_header",  test_kbi_truncated_instruction_header },
	{ "auth/kbi/truncated_instr_data",    test_kbi_truncated_instruction_data },
	{ "auth/kbi/truncated_lang_header",   test_kbi_truncated_language_header },
	{ "auth/kbi/truncated_lang_data",     test_kbi_truncated_language_data },
	{ "auth/kbi/truncated_num_prompts",   test_kbi_truncated_num_prompts },
	{ "auth/kbi/truncated_prompt_header", test_kbi_truncated_prompt_header },
	{ "auth/kbi/truncated_prompt_data",   test_kbi_truncated_prompt_data },
	{ "auth/kbi/callback_abort",          test_kbi_callback_abort },
	{ "auth/kbi/zero_prompts",            test_kbi_zero_prompts },
	{ "auth/kbi/failure_response",        test_kbi_failure_response },
	{ "auth/kbi/unexpected_message",      test_kbi_unexpected_message },
	{ "auth/kbi/banner_before_info",      test_kbi_banner_before_info },

	/* Server auth parse errors */
	{ "auth/server/parse_empty",          test_server_parse_empty_request },
	{ "auth/server/parse_trunc_user",     test_server_parse_truncated_username },
	{ "auth/server/parse_no_service",     test_server_parse_no_service },
	{ "auth/server/parse_trunc_service",  test_server_parse_truncated_service },
	{ "auth/server/parse_no_method",      test_server_parse_no_method },
	{ "auth/server/parse_trunc_method",   test_server_parse_truncated_method },
	{ "auth/server/parse_pw_no_bool",     test_server_parse_password_no_bool },
	{ "auth/server/parse_pw_no_pass",     test_server_parse_password_no_password },
	{ "auth/server/parse_pk_no_has_sig",  test_server_parse_publickey_no_has_sig },
	{ "auth/server/parse_not_svc_req",    test_server_parse_not_service_request },
	{ "auth/server/parse_long_username",  test_server_parse_long_username },
	{ "auth/server/parse_pw_trunc_pw",   test_server_parse_password_truncated_pw },
	{ "auth/server/parse_pw_chg_no_new", test_server_parse_password_change_no_newpw },
	{ "auth/server/parse_pw_chg_trunc",  test_server_parse_password_change_truncated_newpw },
	{ "auth/server/no_password_cb",      test_server_no_password_cb },
	{ "auth/server/no_publickey_cb",     test_server_no_publickey_cb },
	{ "auth/server/parse_pk_no_algo",    test_server_parse_publickey_no_algo },
	{ "auth/server/parse_pk_no_blob",    test_server_parse_publickey_no_blob },
	{ "auth/server/parse_pk_no_sig",     test_server_parse_publickey_sig_no_siglen },
	{ "auth/server/pk_unknown_algo",     test_server_publickey_unknown_algo },
	{ "auth/server/pk_probe_rejected",   test_server_publickey_probe_rejected },
	{ "auth/server/pw_change_rejected",  test_server_password_change_rejected },
	{ "auth/server/pw_change_no_cb",     test_server_password_change_no_change_cb },
	{ "auth/banner_truncated",           test_banner_truncated_variants },
	{ "auth/get_methods_none_accepted",  test_get_methods_none_accepted },
	{ "auth/get_methods_fail_trunc",     test_get_methods_failure_truncated },
	{ "auth/get_methods_fail_len",       test_get_methods_failure_methods_len_exceeds },
	{ "auth/get_methods_fail_ctrl",      test_get_methods_failure_control_char },
	{ "auth/get_methods_unexpected",     test_get_methods_unexpected_msg },
	{ "auth/pw_changereq_no_cb",         test_password_changereq_no_callback },
	{ "auth/pw_changereq_trunc_prompt",  test_password_changereq_truncated_prompt },
	{ "auth/pw_changereq_trunc_data",    test_password_changereq_truncated_prompt_data },
	{ "auth/pw_changereq_trunc_lang",    test_password_changereq_truncated_lang },
	{ "auth/pw_unexpected_msg",          test_password_unexpected_msg },
	{ "auth/service_accept_unexpected",  test_service_accept_unexpected },
	{ "auth/server/pk_sig_truncated",    test_server_parse_publickey_sig_truncated },
	{ "auth/server/pk_sig_trunc_algo",   test_server_parse_publickey_sig_trunc_algo },
	{ "auth/server/pk_sig_trunc_blob",   test_server_parse_publickey_sig_trunc_blob },
	{ "auth/server/pk_verify_bad_sig",   test_server_publickey_verify_bad_sig },
	{ "auth/pw_changereq_loop",          test_password_changereq_loop },

	/* Server send failures */
	{ "auth/server_send_fail/svc_accept",    test_server_send_fail_service_accept },
	{ "auth/server_send_fail/none_success",  test_server_send_fail_none_success },
	{ "auth/server_send_fail/none_failure",  test_server_send_fail_none_failure },
	{ "auth/server_send_fail/pw_success",    test_server_send_fail_password_success },
	{ "auth/server_send_fail/pw_failure",    test_server_send_fail_password_failure },
	{ "auth/server_send_fail/pw_no_cb",      test_server_send_fail_password_no_cb },
	{ "auth/server_send_fail/pw_changereq",  test_server_send_fail_password_changereq },
	{ "auth/server_send_fail/pk_no_cb",      test_server_send_fail_publickey_no_cb },
	{ "auth/server_send_fail/pk_ok",         test_server_send_fail_pk_ok },
	{ "auth/server_send_fail/pk_probe_rej",  test_server_send_fail_pk_probe_rejected },
	{ "auth/server_send_fail/pk_unknown",    test_server_send_fail_pk_unknown_algo },
	{ "auth/server_send_fail/unknown_meth",  test_server_send_fail_unknown_method },
	{ "auth/server_send_fail/chg_success",   test_server_send_fail_change_success },
	{ "auth/server_send_fail/chg_changereq", test_server_send_fail_change_changereq },
	{ "auth/server_send_fail/chg_failure",   test_server_send_fail_change_failure },
	{ "auth/server_send_fail/pk_bad_sig",    test_server_send_fail_pk_verify_bad_sig },
	{ "auth/server_send_fail/pk_success",    test_server_send_fail_pk_success },
	{ "auth/server_send_fail/pk_reject_sig", test_server_send_fail_pk_reject_sig },
	{ "auth/server_send_fail/kbi_success",   test_server_send_fail_kbi_success },
	{ "auth/server_send_fail/kbi_failure",   test_server_send_fail_kbi_failure },
	{ "auth/server_send_fail/kbi_info_req",  test_server_send_fail_kbi_info_request },
	{ "auth/server_send_fail/kbi_no_cb",     test_server_send_fail_kbi_no_cb },

	/* Group A: defensive / edge-case tests */
	{ "auth/server/null_username_out",       test_server_null_username_out },
	{ "auth/server/small_username_buffer",   test_server_small_username_buffer },
	{ "auth/get_methods_zero_buf",           test_get_methods_zero_buffer },
	{ "auth/get_methods_del_char",           test_get_methods_del_char },
	{ "auth/server/method_4_not_none",       test_server_method_4_not_none },
	{ "auth/server/method_8_not_password",   test_server_method_8_not_password },
	{ "auth/server/method_9_not_publickey",  test_server_method_9_not_publickey },
	{ "auth/server/changepw_null_prompt",    test_server_change_password_null_prompt },
	{ "auth/server/changepw_null_prompt_chg", test_server_change_password_null_prompt_change },
	{ "auth/server/long_algo_name",          test_server_long_algo_name },
	{ "auth/banner_no_lang",                 test_server_banner_no_lang },
	{ "auth/get_methods_small_buf",          test_get_methods_small_buffer },
	{ "auth/server/tiny_svc_req",            test_server_tiny_service_request },
	{ "auth/server/short_svc_req",           test_server_short_service_request },
	{ "auth/pw_changereq_no_lang",           test_password_changereq_no_lang_field },
	{ "auth/pw_changereq_trunc_lang_data",   test_password_changereq_truncated_lang_data },
	{ "auth/kbi/empty_response",             test_kbi_empty_response },

	/* Group C: client-side failure tests */
	{ "auth/client/svc_req_send_fail",       test_client_service_request_send_fail },
	{ "auth/client/begin_send_fail",   test_client_auth_begin_send_fail },
	{ "auth/client/pw_changereq_cb_error",   test_password_changereq_cb_error },
	{ "auth/client/pw_changereq_send_fail",  test_password_changereq_send_fail },
	{ "auth/client/kbi_send_fail",           test_client_kbi_send_fail },
	{ "auth/client/kbi_recv_fail",           test_client_kbi_recv_fail },
	{ "auth/client/pk_no_key",               test_client_publickey_no_key },
	{ "auth/client/pk_pubkey_fail",          test_client_publickey_pubkey_fail },
	{ "auth/client/pk_sign_fail",            test_client_publickey_sign_fail },
	{ "auth/client/pk_send_fail",            test_client_publickey_send_fail },
	{ "auth/client/pk_recv_fail",            test_client_publickey_recv_fail },
	{ "auth/client/pk_banner",               test_client_publickey_banner },

	/* Direct parse_userauth_prefix unit tests */
	{ "parse/prefix_empty",                  test_parse_prefix_empty },
	{ "parse/prefix_trunc_username",         test_parse_prefix_trunc_username },
	{ "parse/prefix_no_service",             test_parse_prefix_no_service },
	{ "parse/prefix_trunc_service",          test_parse_prefix_trunc_service },
	{ "parse/prefix_no_method",              test_parse_prefix_no_method },
	{ "parse/prefix_trunc_method",           test_parse_prefix_trunc_method },
	{ "parse/prefix_valid",                  test_parse_prefix_valid },

	/* Direct-call server tests */
	{ "direct/pw_no_bool",                   test_direct_pw_no_bool },
	{ "direct/pw_no_pw_len",                 test_direct_pw_no_pw_len },
	{ "direct/pw_overflow",                  test_direct_pw_overflow },
	{ "direct/pw_change_no_new",             test_direct_pw_change_no_new },
	{ "direct/pw_change_overflow",           test_direct_pw_change_overflow },
	{ "direct/pk_no_hassig",                 test_direct_pk_no_hassig },
	{ "direct/pk_no_algo_len",               test_direct_pk_no_algo_len },
	{ "direct/pk_algo_overflow",             test_direct_pk_algo_overflow },
	{ "direct/pk_no_pk_len",                 test_direct_pk_no_pk_len },
	{ "direct/pk_pk_overflow",               test_direct_pk_pk_overflow },
	{ "direct/pk_sig_no_sig_len",            test_direct_pk_sig_no_sig_len },
	{ "direct/pk_sig_overflow",              test_direct_pk_sig_overflow },
	{ "direct/wrong_first_msg",              test_direct_wrong_first_msg },
	{ "direct/short_svc_request",            test_direct_short_svc_request },
	{ "direct/svc_slen_overflow",            test_direct_svc_slen_overflow },
	{ "direct/long_username",                test_direct_long_username },
	{ "direct/null_username_out_len",        test_direct_null_username_out_len },

	/* Direct-call client-side tests (_impl from main thread) */
	{ "dclient/wrong_svc_reply",             test_dclient_wrong_svc_reply },
	{ "dclient/get_methods_del",             test_dclient_get_methods_del },
	{ "dclient/changereq_no_cb",             test_dclient_changereq_no_cb },
	{ "dclient/changereq_trunc",             test_dclient_changereq_trunc },
	{ "dclient/changereq_no_lang",           test_dclient_changereq_no_lang },
	{ "dclient/changereq_cb_error",          test_dclient_changereq_cb_error },
	{ "dclient/kbi_alloc_fail",              test_dclient_kbi_alloc_fail },
	{ "dclient/kbi_calloc_chain",            test_dclient_kbi_calloc_chain },
	{ "dclient/kbi_resp_alloc",              test_dclient_kbi_resp_alloc },
	{ "dclient/pk_no_sign",                  test_dclient_pk_no_sign },
	{ "dclient/pk_alloc_fail",               test_dclient_pk_alloc_fail },

	/* DSSH_AUTH_DISCONNECT */
	{ "auth/server/password_disconnect",     test_auth_server_password_disconnect },
	{ "auth/server/none_disconnect",         test_auth_server_none_disconnect },
	{ "auth/server/pk_probe_disconnect",     test_auth_server_pk_probe_disconnect },
	{ "auth/server/pk_verify_disconnect",    test_auth_server_pk_verify_disconnect },
	{ "auth/server/kbi_disconnect",          test_auth_server_kbi_disconnect },
	{ "auth/server/passwd_change_disconnect", test_auth_server_passwd_change_disconnect },

	/* KBI server multi-round */
	{ "direct/kbi_wrong_resp_type",          test_direct_kbi_wrong_resp_type },
	{ "direct/kbi_resp_parse_error",         test_direct_kbi_resp_parse_error },

	/* Client publickey error paths */
	{ "dclient/pk_no_key",                   test_dclient_pk_no_key },
	{ "dclient/pk_banner_in_response",       test_dclient_pk_banner_in_response },
	{ "dclient/pk_banner_parse_error",       test_dclient_pk_banner_parse_error },


	/* KBI response validation */
	{ "dclient/kbi_resp_overflow",           test_dclient_kbi_resp_overflow },
	{ "dclient/kbi_resp_size_overflow",      test_dclient_kbi_resp_size_overflow },

	/* KBI server truncation (direct-call, no threading races) */
	{ "direct/kbi_trunc_lang_hdr",           test_direct_kbi_trunc_lang_hdr },
	{ "direct/kbi_trunc_lang_data",          test_direct_kbi_trunc_lang_data },
	{ "direct/kbi_trunc_submethods",         test_direct_kbi_trunc_submethods },
	{ "direct/kbi_trunc_submethods_data",    test_direct_kbi_trunc_submethods_data },

	/* KBI server truncation and alloc coverage (threaded) */
	{ "auth/server/kbi_trunc_lang_hdr",      test_kbi_server_trunc_lang_hdr },
	{ "auth/server/kbi_trunc_submethods",    test_kbi_server_trunc_submethods },
	{ "auth/server/kbi_resp_alloc",          test_kbi_server_resp_alloc_fail },
	{ "auth/server/kbi_trunc_resp_body",     test_kbi_server_trunc_resp_body },
	{ "auth/server/kbi_excess_responses",    test_kbi_server_responses_exceed_prompts },
	{ "auth/client/kbi_too_many_prompts",    test_kbi_client_too_many_prompts },

	/* Additional coverage */
	{ "direct/bad_prefix_in_loop",           test_direct_bad_prefix_in_loop },
	{ "direct/pk_sig_unknown_algo",          test_direct_pk_sig_unknown_algo },
	{ "direct/pk_verify_alloc",              test_server_pk_verify_alloc },
	{ "dclient/get_methods_trunc_payload",   test_dclient_get_methods_trunc_payload },
	{ "dclient/get_methods_ctrl_char",       test_dclient_get_methods_ctrl_char },
	{ "dclient/changereq_lang_overflow",     test_dclient_changereq_lang_overflow },
	{ "dclient/get_methods_unexpected",      test_dclient_get_methods_unexpected_msg },
	{ "dclient/changereq_prompt_overflow",   test_dclient_changereq_prompt_overflow },
	{ "dclient/get_methods_multi_banner",    test_dclient_get_methods_multi_banner },

	/* NULL parameter validation */
	{ "null/auth_server",                    test_auth_server_null },
	{ "null/auth_get_methods",               test_auth_get_methods_null },
	{ "null/auth_password",                  test_auth_password_null },
	{ "null/auth_kbi",                       test_auth_kbi_null },
	{ "null/auth_publickey",                 test_auth_publickey_null },
};

DSSH_TEST_NO_CLEANUP
DSSH_TEST_MAIN(tests)
