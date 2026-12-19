#ifndef DSSH_TEST_SIGNATURE_AUTH_RESULT_CASES_H
#define DSSH_TEST_SIGNATURE_AUTH_RESULT_CASES_H

#include "signature_result_provider.h"

/* Only the signing boundary is substituted, after the real handshake completes.
 * Native key/public-blob ownership and all transport state stay real. */
static struct test_signature_result_provider *signature_producer;

static int
signature_producer_adapter(struct dssh_bytes_result *out, const uint8_t *data,
    size_t length, dssh_key_algo_ctx *context)
{
	(void)context;
	dssh_key_algo_ctx *opaque = (dssh_key_algo_ctx *)signature_producer;
	return test_signature_result_produce(out, data, length, opaque);
}

/* A signer that fails on invocation distinguishes a matched PK_OK from
 * every response that must leave the private key untouched. */
static int
test_auth_publickey_probe_replies(void)
{
	struct handshake_ctx ctx;
	if (handshake_setup(&ctx) < 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}
	ctx.client->auth_service_requested = true;
	const char *name = test_key_algo_name();
	dssh_key_algo key = find_key_algo(name);
	const uint8_t *blob = NULL;
	size_t blob_len = 0;
	uint8_t reply[1024] = { SSH_MSG_USERAUTH_PK_OK };
	size_t length = 1;
	struct auth_frame_probe banner = {0};
	if (key == NULL || key->pubkey(&blob, &blob_len, key->ctx) != 0 || blob == NULL || blob_len == 0
	    || !auth_frame_string(reply, sizeof(reply), &length, name, strlen(name))
	    || !auth_frame_string(reply, sizeof(reply), &length, blob, blob_len)
	    || length == sizeof(reply) || dssh_session_set_banner_cb(ctx.client, auth_frame_banner, &banner) != 0) {
		handshake_cleanup(&ctx);
		return TEST_FAIL;
	}

	struct test_signature_result_provider producer = {.mode = 1, .valid = true};
	dssh_key_algo_sign saved_sign = key->sign;
	key->sign = signature_producer_adapter;
	signature_producer = &producer;

	const uint8_t note[] = { SSH_MSG_USERAUTH_BANNER, 0, 0, 0, 1, 'x', 0, 0, 0, 0 };
	const uint8_t rejected[] = { SSH_MSG_USERAUTH_FAILURE, 0, 0, 0, 8, 'p', 'a', 's', 's', 'w', 'o', 'r', 'd', 0 };
	const uint8_t success = SSH_MSG_USERAUTH_SUCCESS;
	bool valid = send_packet(ctx.server, note, sizeof(note), NULL) == 0
	    && send_packet(ctx.server, rejected, sizeof(rejected), NULL) == 0
	    && dssh_auth_publickey(ctx.client, "user", name, true) == DSSH_AUTH_CONTINUE
	    && banner.calls == 1 && banner.message_len == 1 && banner.message[0] == 'x' && producer.calls == 0;
	/* Same-length substitutions, truncation, trailing data and premature success. */
	uint8_t wrong_algorithm[sizeof(reply)], wrong_key[sizeof(reply)];
	memcpy(wrong_algorithm, reply, length);
	memcpy(wrong_key, reply, length);
	wrong_algorithm[5] ^= 1;
	wrong_key[length - 1] ^= 1;
	const struct {
		const uint8_t *packet;
		size_t size;
	} invalid[] = {
		{wrong_algorithm, length}, {wrong_key, length}, {reply, length - 1},
		{reply, length + 1}, {&success, 1},
	};
	for (size_t i = 0; valid && i < sizeof(invalid) / sizeof(invalid[0]); i++) {
		valid = send_packet(ctx.server, invalid[i].packet, invalid[i].size, NULL) == 0
		    && dssh_auth_publickey(ctx.client, "user", name, true) == DSSH_ERROR_PARSE
		    && producer.calls == 0 && !ctx.client->auth_complete;
	}
	char methods[16];
	valid = valid && send_packet(ctx.server, reply, length, NULL) == 0
	    && dssh_auth_publickey(ctx.client, "user", name, true) == -77
	    && producer.calls == 1 && producer.releases == 1 && producer.valid
	    && !ctx.client->auth_complete
	    && dssh_auth_get_methods(ctx.client, methods, sizeof(methods)) == sizeof("password")
	    && strcmp(methods, "password") == 0;

	struct auth_test_io_watch watch = {.target = ctx.client, .fail_enabled = true};
	auth_test_io_watch = &watch;
	valid = valid && dssh_auth_publickey(ctx.client, "user", name, true) == DSSH_ERROR_TERMINATED
	    && watch.calls == 1 && producer.calls == 1 && !tx_owner_is_current(ctx.client);
	auth_test_io_watch = NULL;
	key->sign = saved_sign;
	signature_producer = NULL;
	handshake_cleanup(&ctx);
	ASSERT_TRUE(valid);
	return TEST_PASS;
}

static int
test_auth_signature_result_contract(void)
{
	const int expected[] = {0, -77, DSSH_ERROR_INVALID, DSSH_ERROR_INVALID,
	    DSSH_ERROR_INVALID, DSSH_ERROR_INVALID, DSSH_ERROR_INVALID, DSSH_ERROR_INVALID,
	    0, DSSH_ERROR_TERMINATED, DSSH_ERROR_TOOLONG};
	for (unsigned mode = 0; mode < sizeof(expected) / sizeof(expected[0]); mode++) {
		struct test_signature_result_provider producer = {.mode = mode, .valid = true};
		unsigned rounds = mode == 0 ? 2 : 1;
		for (unsigned round = 0; round < rounds; round++) {
			struct handshake_ctx ctx;
			if (handshake_setup(&ctx) < 0) {
				handshake_cleanup(&ctx);
				return TEST_FAIL;
			}
			ctx.client->auth_service_requested = true;
			producer.oversized_length = tx_payload_capacity(ctx.client);
			uint8_t success = SSH_MSG_USERAUTH_SUCCESS;
			bool valid = send_packet(ctx.server, &success, 1, NULL) == 0;
			struct password_release_probe release = {.session = ctx.client, .valid = true};
			producer.observe_release = password_release_probe;
			producer.observe_data = &release;
			dssh_key_algo key = find_key_algo(test_key_algo_name());
			if (key == NULL) {
				handshake_cleanup(&ctx);
				return TEST_FAIL;
			}
			dssh_key_algo_sign saved_sign = key->sign;
			key->sign = signature_producer_adapter;
			signature_producer = &producer;
			struct auth_test_io_watch watch = {.target = ctx.client, .secret = producer.storage,
			    .secret_len = sizeof(producer.storage), .armed = mode != 8, .clean = true,
			    .fail_enabled = mode == 9, .fail_at = 0};
			auth_test_io_watch = &watch;
			unsigned ownerless_before = test_signature_ownerless_releases();
			dssh_test_alloc_fail_after(1); /* Only the owned signing transcript. */
			int ret = valid ? dssh_auth_publickey(ctx.client, "u", test_key_algo_name(), false) : -999;
			int allocations = dssh_test_alloc_count();
			dssh_test_alloc_reset();
			auth_test_io_watch = NULL;
			signature_producer = NULL;
			key->sign = saved_sign;
			bool owned_release = mode != 5 && mode != 6 && mode != 8;
			unsigned per_round = owned_release ? 1 : 0;
			valid = valid && ret == expected[mode] && allocations == 1
			    && producer.calls == round + 1 && producer.releases == (owned_release ? round + 1 : 0)
			    && release.calls == per_round && release.valid && producer.valid
			    && !tx_owner_is_current(ctx.client);
			if (owned_release)
				valid = valid && auth_test_bytes_zero(producer.storage, sizeof(producer.storage));
			else
				valid = valid && producer.storage[0] == 's';
			if (mode == 8)
				valid = valid && test_signature_ownerless_releases() == ownerless_before + 1;
			if (ret == 0) {
				uint8_t type;
				uint8_t *payload;
				size_t length;
				int received = recv_packet(ctx.server, &type, &payload, &length);
				valid = valid && received == 0 && type == SSH_MSG_USERAUTH_REQUEST && length >= 7;
				if (received == 0 && length >= 7)
					valid = valid && DSSH_GET_U32(&payload[length - 7]) == 3
					    && payload[length - 3] == 's' && payload[length - 2] == 0 && payload[length - 1] == 'g';
			}
			if (ret == 0 || mode == 9)
				valid = valid && (mode == 8 || (watch.checked && watch.clean));
			handshake_cleanup(&ctx);
			if (!valid)
				fprintf(stderr, "signature producer mode=%u round=%u ret=%d expected=%d alloc=%d\n",
				    mode, round, ret, expected[mode], allocations);
			ASSERT_TRUE(valid);
		}
		dssh_cleanse(&producer, sizeof(producer));
	}
	return TEST_PASS;
}

#endif
