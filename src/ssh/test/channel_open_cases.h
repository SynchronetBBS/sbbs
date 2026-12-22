/* Only the server runs a demux thread. The authenticated client checks the
 * first reply to each open before sending any channel requests. */
struct open_policy {
	dssh_session server;
	unsigned calls;
	unsigned decide_on;
	int decision;
	bool terminate;
	bool callback_error;
};

static int
open_policy_cb(void *opaque)
{
	struct open_policy *policy = opaque;
	policy->calls++;
	if (session_on_demux_thread(policy->server)
	    || dssh_session_set_channel_open_cb(policy->server, NULL, NULL) != DSSH_ERROR_INVALID)
		policy->callback_error = true;
	if (policy->terminate && !dssh_session_terminate(policy->server))
		policy->callback_error = true;
	return policy->calls == policy->decide_on ? policy->decision : 0;
}

static bool
open_policy_refused(dssh_session client, uint32_t id)
{
	uint8_t type, *packet;
	size_t length;
	return recv_packet(client, &type, &packet, &length) == 0
	    && type == SSH_MSG_CHANNEL_OPEN_FAILURE && length == 17
	    && DSSH_GET_U32(packet + 1) == id
	    && DSSH_GET_U32(packet + 5) == 1 /* SSH_OPEN_ADMINISTRATIVELY_PROHIBITED */
	    && DSSH_GET_U32(packet + 9) == 0 && DSSH_GET_U32(packet + 13) == 0;
}

static bool
open_policy_start(dssh_session client, uint32_t id, bool sftp)
{
	uint32_t remote;
	if (accept_failure_open(client, id) != 0
	    || !request_frame_receive(client, SSH_MSG_CHANNEL_OPEN_CONFIRMATION, id, &remote))
		return false;
	const uint8_t name[] = "subsystem";
	const uint8_t body[] = {0, 0, 0, 4, 's', 'f', 't', 'p'};
	int ret = sftp ? request_frame_send(client, remote, name, sizeof(name) - 1,
	    1, body, sizeof(body)) : accept_failure_request(client, remote, "shell", true);
	return ret == 0 && request_frame_receive(client, SSH_MSG_CHANNEL_SUCCESS, id, NULL)
	    && request_frame_receive(client, SSH_MSG_CHANNEL_WINDOW_ADJUST, id, NULL);
}

enum open_policy_case {
	OPEN_REFUSE_SECOND,
	OPEN_ALLOW_SECOND,
	OPEN_CLEAR_POLICY,
};

static int
open_policy_run(enum open_policy_case which)
{
	bool sftp_first = which == OPEN_REFUSE_SECOND;
	struct request_frame_fixture fixture = {0};
	struct conn_ctx *ctx = &fixture.ctx;
	ASSERT_OK(conn_setup_mode(ctx, false));
	struct open_policy policy = {.server = ctx->server, .decide_on = 2,
	    .decision = which == OPEN_ALLOW_SECOND ? 0 : DSSH_ERROR_REJECTED};
	ASSERT_EQ(dssh_session_set_channel_open_cb(NULL, NULL, NULL), DSSH_ERROR_INVALID);
	ASSERT_EQ(dssh_session_set_channel_open_cb(ctx->client, open_policy_cb, &policy),
	    DSSH_ERROR_INVALID);
	ASSERT_OK(dssh_session_set_channel_open_cb(ctx->server, open_policy_cb, &policy));
	if (which == OPEN_CLEAR_POLICY)
		ASSERT_OK(dssh_session_set_channel_open_cb(ctx->server, NULL, NULL));
	ASSERT_OK(dssh_session_start(ctx->server));
	ASSERT_EQ(dssh_session_set_channel_open_cb(ctx->server, NULL, NULL), DSSH_ERROR_TOOLATE);
	fixture.cbs = (struct dssh_chan_accept_cbs){.shell = request_frame_terminal,
	    .subsystem = request_frame_terminal, .cbdata = &fixture};
	struct two_channel_server_ctx server = {.server = ctx->server, .cbs = &fixture.cbs};
	struct channel_workers workers;
	channel_workers_init(&workers, ctx);
	ASSERT_OK(channel_worker_start(&workers, 0, server_accept_two_channels, &server));
	ASSERT_TRUE(open_policy_start(ctx->client, 42, sftp_first));
	if (sftp_first) {
		ASSERT_OK(accept_failure_open(ctx->client, UINT32_MAX));
		ASSERT_TRUE(open_policy_refused(ctx->client, UINT32_MAX));
	}
	/* A refused sender number can be reused in the same accept call. */
	ASSERT_TRUE(open_policy_start(ctx->client, UINT32_MAX, !sftp_first));
	channel_workers_finish(&workers);
	ASSERT_EQ(workers.results[0], 0);
	ASSERT_FALSE(policy.callback_error);
	unsigned expected = which == OPEN_CLEAR_POLICY ? 0u : sftp_first ? 3u : 2u;
	ASSERT_EQ_U(policy.calls, expected);
	ASSERT_EQ_U(atomic_load(&fixture.callbacks), 2);

	/* The first channel remains usable after the second open. */
	const uint8_t byte = 42;
	ASSERT_EQ(dssh_chan_write(server.ch1, 0, &byte, 1), 1);
	uint8_t type, *packet;
	size_t length;
	ASSERT_OK(recv_packet(ctx->client, &type, &packet, &length));
	ASSERT_EQ(type, SSH_MSG_CHANNEL_DATA);
	ASSERT_EQ_U(length, 10);
	ASSERT_EQ_U(DSSH_GET_U32(packet + 1), 42);
	ASSERT_EQ_U(DSSH_GET_U32(packet + 5), 1);
	ASSERT_EQ(packet[9], byte);
	conn_cleanup(ctx);
	return TEST_PASS;
}

static int
test_open_policy_refuse(void)
{
	return open_policy_run(OPEN_REFUSE_SECOND);
}

static int
test_open_policy_allow(void)
{
	return open_policy_run(OPEN_ALLOW_SECOND);
}

static int
test_open_policy_clear(void)
{
	return open_policy_run(OPEN_CLEAR_POLICY);
}

static int
test_open_policy_errors(void)
{
	struct conn_ctx ctx;
	ASSERT_OK(conn_setup_mode(&ctx, false));
	struct open_policy policy = {.server = ctx.server, .decide_on = 1, .decision = 1};
	struct log_expectation expect = {
		.level = DSSH_LOG_CRITICAL, .error = DSSH_ERROR_INVALID,
		.stage = "channel open", .detail = "callback result",
	};
	ASSERT_OK(dssh_session_set_log_cb(ctx.server, expect_library_log, &expect));
	ASSERT_OK(dssh_session_set_channel_open_cb(ctx.server, open_policy_cb, &policy));
	ASSERT_OK(dssh_session_start(ctx.server));
	ASSERT_OK(peer_id_dispatch_open(ctx.server, "session", 8));
	ASSERT_OK(peer_id_dispatch_open(ctx.server, "session", 9));
	/* Invalid results fail closed and stop this accept before the next open. */
	dssh_channel out;
	ASSERT_EQ(dssh_chan_accept_ex(ctx.server, &accept_cbs_all, 0, &out), DSSH_ERROR_INVALID);
	ASSERT_NULL(out);
	ASSERT_TRUE(atomic_load(&expect.matched));
	ASSERT_EQ_U(policy.calls, 1);
	ASSERT_TRUE(open_policy_refused(ctx.client, 8));
	ASSERT_FALSE(dssh_session_is_terminated(ctx.server));
	policy.terminate = true;
	ASSERT_NULL(dssh_chan_accept(ctx.server, &accept_cbs_all, 0));
	ASSERT_EQ_U(policy.calls, 2);
	ASSERT_FALSE(policy.callback_error);
	ASSERT_TRUE(dssh_session_is_terminated(ctx.server));
	conn_cleanup(&ctx);
	return TEST_PASS;
}

static int
test_open_policy_send_failure(void)
{
	struct conn_ctx ctx;
	ASSERT_OK(conn_setup_mode(&ctx, false));
	struct open_policy policy = {.server = ctx.server, .decide_on = 1, .decision = -1};
	ASSERT_OK(dssh_session_set_channel_open_cb(ctx.server, open_policy_cb, &policy));
	ASSERT_OK(dssh_session_start(ctx.server));
	ASSERT_OK(peer_id_dispatch_open(ctx.server, "session", 8));
	mock_io_close_s2c(&ctx.io);
	ASSERT_NULL(dssh_chan_accept(ctx.server, &accept_cbs_all, 0));
	ASSERT_EQ_U(policy.calls, 1);
	ASSERT_TRUE(dssh_session_is_terminated(ctx.server));
	conn_cleanup(&ctx);
	return TEST_PASS;
}
