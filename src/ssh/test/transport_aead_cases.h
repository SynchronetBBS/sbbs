#ifndef DSSH_TEST_TRANSPORT_AEAD_CASES_H
#define DSSH_TEST_TRANSPORT_AEAD_CASES_H

/* A framing probe, with no cryptographic purpose. Encode the length and
 * record the SSH sequence in a short trailer. Unlike GCM this module
 * has no IV, an eight-byte alignment and a 64-byte key. */
#define PROBE_EXPLICIT "probe-a"
#define PROBE_SECOND "probe-b"
#define PROBE_IMPLICIT "probe@test.invalid"

static int
probe_aead_init(const uint8_t *key, const uint8_t *iv, bool encrypt, dssh_aead_ctx **ctx)
{
	(void)encrypt;
	*ctx = NULL;
	return key != NULL && iv == NULL ? 0 : DSSH_ERROR_INVALID;
}

static void
probe_aead_cleanup(dssh_aead_ctx *ctx)
{
	(void)ctx;
}

static int
probe_aead_length(const uint8_t header[4], uint32_t seq, uint32_t *length, const dssh_aead_ctx *ctx)
{
	(void)ctx;
	*length = DSSH_GET_U32(header) ^ seq ^ UINT32_MAX;
	return 0;
}

static int
probe_aead_encrypt(uint8_t *wire, size_t len, uint32_t seq, dssh_aead_ctx *ctx)
{
	(void)ctx;
	if (len < 16 || (len - 8) % 8 != 0 || DSSH_GET_U32(wire) != len - 8)
		return DSSH_ERROR_INVALID;
	uint32_t encoded = DSSH_GET_U32(wire) ^ seq ^ UINT32_MAX;
	size_t pos = 0;
	DSSH_PUT_U32(encoded, wire, &pos);
	pos = len - 4;
	DSSH_PUT_U32(seq, wire, &pos);
	return 0;
}

static int
probe_aead_decrypt(uint8_t *wire, size_t len, uint32_t seq, dssh_aead_ctx *ctx)
{
	uint32_t length;
	if (len < 16 || probe_aead_length(wire, seq, &length, ctx) != 0
	    || length != len - 8 || DSSH_GET_U32(&wire[len - 4]) != seq)
		return DSSH_ERROR_INVALID;
	return 0;
}

static const struct dssh_aead_name probe_names[] = {
	{PROBE_EXPLICIT, DSSH_AEAD_MAC_EXPLICIT},
	{PROBE_IMPLICIT, DSSH_AEAD_MAC_IMPLICIT},
	{PROBE_SECOND, DSSH_AEAD_MAC_EXPLICIT},
};

static const struct dssh_aead_s probe_aead = {
	.names = probe_names, .name_count = 3, .bytes_per_key = UINT64_MAX,
	.key_size = 64, .iv_size = 0, .blocksize = 8, .tag_size = 4,
	.init = probe_aead_init, .cleanup = probe_aead_cleanup,
	.get_length = probe_aead_length, .encrypt = probe_aead_encrypt, .decrypt = probe_aead_decrypt,
};

static int
register_probe_aead(void)
{
	return dssh_transport_register_aead(&probe_aead);
}

static int
test_aead_registration(void)
{
	dssh_test_reset_global_config();
	ASSERT_EQ(dssh_transport_register_aead(NULL), DSSH_ERROR_INVALID);
	struct dssh_aead_s module;
#define REJECT(field, value, error) do { \
	module = probe_aead; \
	module.field = (value); \
	ASSERT_EQ(dssh_transport_register_aead(&module), error); \
	ASSERT_NULL(gconf.aead_head); \
} while (0)
	REJECT(names, NULL, DSSH_ERROR_INVALID);
	REJECT(name_count, 0, DSSH_ERROR_INVALID);
	REJECT(name_count, SIZE_MAX, DSSH_ERROR_TOOMANY);
	REJECT(bytes_per_key, 0, DSSH_ERROR_INVALID);
	REJECT(key_size, 0, DSSH_ERROR_INVALID);
	REJECT(blocksize, 7, DSSH_ERROR_INVALID);
	REJECT(blocksize, 253, DSSH_ERROR_INVALID);
	REJECT(tag_size, 0, DSSH_ERROR_INVALID);
	REJECT(tag_size, UINT16_MAX, DSSH_ERROR_INVALID);
	REJECT(init, NULL, DSSH_ERROR_INVALID);
	REJECT(encrypt, NULL, DSSH_ERROR_INVALID);
	REJECT(decrypt, NULL, DSSH_ERROR_INVALID);
	REJECT(cleanup, NULL, DSSH_ERROR_INVALID);
#undef REJECT
	struct dssh_aead_name names[2] = {probe_names[0], probe_names[1]};
	module = probe_aead;
	module.names = names;
	module.name_count = 2;
	const char *invalid[] = {NULL, "", "a b", "a,b", PROBE_EXPLICIT};
	for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); i++) {
		names[1].name = invalid[i];
		ASSERT_EQ(dssh_transport_register_aead(&module), DSSH_ERROR_INVALID);
	}
	names[1] = probe_names[1];
	names[1].mac = 2;
	ASSERT_EQ(dssh_transport_register_aead(&module), DSSH_ERROR_INVALID);
	ASSERT_NULL(gconf.enc_head);
	ASSERT_NULL(gconf.mac_head);
	module.names = &probe_names[1];
	module.name_count = 1;
	ASSERT_OK(dssh_transport_register_aead(&module));
	ASSERT_NULL(gconf.mac_head);
	ASSERT_NULL(gconf.mac_tail);
	ASSERT_EQ(register_probe_aead(), DSSH_ERROR_INVALID);
	ASSERT_OK(dssh_register_aead_aes_256_gcm());
	ASSERT_EQ(gconf.enc_entries, 3);
	ASSERT_EQ(gconf.mac_entries, 1);
	ASSERT_STR_EQ(gconf.enc_head->name, PROBE_IMPLICIT);
	ASSERT_STR_EQ(gconf.enc_tail->name, "aes256-gcm@openssh.com");
	ASSERT_STR_EQ(gconf.mac_head->name, "AEAD_AES_256_GCM");
	ASSERT_TRUE(gconf.mac_head == gconf.mac_tail);
	dssh_test_reset_global_config();
	return TEST_PASS;
}

static int
test_aead_preferences(void)
{
	ASSERT_EQ(negotiation_setup(), TEST_PASS);
	ASSERT_OK(dssh_register_aead_aes_256_gcm());
	ASSERT_OK(register_probe_aead());
	static const struct aead_offer_case offers[] = {
		{PROBE_EXPLICIT, PROBE_EXPLICIT, PROBE_EXPLICIT, PROBE_EXPLICIT},
		{PROBE_EXPLICIT, PROBE_SECOND, NULL, NULL},
		{PROBE_SECOND, "AEAD_AES_256_GCM", NULL, NULL},
		{"AEAD_AES_256_GCM", PROBE_EXPLICIT, NULL, NULL},
		{PROBE_IMPLICIT, "", PROBE_IMPLICIT, "<implicit>"},
		{PROBE_IMPLICIT, PROBE_SECOND, PROBE_IMPLICIT, "<implicit>"},
	};
	for (unsigned dir = 0; dir < 2; dir++) {
		for (size_t i = 0; i < sizeof(offers) / sizeof(*offers); i++) {
			for (unsigned role = 0; role < 2; role++)
				ASSERT_EQ(aead_offer(&offers[i], role == 0, dir, NULL, 0, NULL, 0), TEST_PASS);
		}
		const char *filter[] = {PROBE_SECOND, "aes256-ctr", "hmac-sha2-256"};
		const struct aead_offer_case filtered = {
			PROBE_EXPLICIT "," PROBE_SECOND, PROBE_EXPLICIT "," PROBE_SECOND, PROBE_SECOND, PROBE_SECOND,
		};
		ASSERT_EQ(aead_offer(&filtered, true, dir, filter, 3, NULL, 0), TEST_PASS);
		ASSERT_EQ(aead_offer(&filtered, true, dir, NULL, 0, filter, 3), TEST_PASS);
	}
	dssh_test_reset_global_config();
	return TEST_PASS;
}

static int
probe_capture(uint8_t *buf, size_t length, dssh_session sess, void *opaque)
{
	struct frame_probe *p = opaque;
	if (p == NULL || p->sess != sess || length > sizeof(p->wire))
		return DSSH_ERROR_INVALID;
	memcpy(p->wire, buf, length);
	p->wire_size = length;
	return 0;
}

static int
probe_bad_length(const uint8_t header[4], uint32_t seq, uint32_t *length, const dssh_aead_ctx *ctx)
{
	(void)header;
	(void)seq;
	(void)length;
	(void)ctx;
	return 1;
}

static int
probe_bad_packet(uint8_t *wire, size_t len, uint32_t seq, dssh_aead_ctx *ctx)
{
	(void)wire;
	(void)len;
	(void)seq;
	(void)ctx;
	return 1;
}

static int
test_aead_packet(void)
{
	const uint32_t seq = UINT32_C(0x81432567);
	for (unsigned i = 0; i < 7; i++) {
		dssh_test_reset_global_config();
		ASSERT_OK(dssh_transport_set_callbacks(probe_capture, frame_rx, boundary_line, NULL));
		struct dssh_aead_s module = probe_aead;
		if (i == 4)
			module.get_length = probe_bad_length;
		if (i == 5)
			module.decrypt = probe_bad_packet;
		if (i == 6)
			module.encrypt = probe_bad_packet;
		ASSERT_OK(dssh_transport_register_aead(&module));
		dssh_session sess = dssh_session_init(true, 0);
		ASSERT_NOT_NULL(sess);
		struct frame_probe p = {.sess = sess, .valid = true};
		ASSERT_OK(dssh_session_set_cbdata(sess, &p, &p, NULL, NULL));
		sess->trans.tx_aead = &module;
		sess->trans.rx_aead = &module;
		sess->trans.enc_c2s_active = gconf.enc_head;
		sess->trans.enc_s2c_active = gconf.enc_head;
		sess->trans.mac_c2s_active = gconf.mac_head;
		sess->trans.mac_s2c_active = gconf.mac_head;
		sess->trans.tx_seq = seq;
		sess->trans.rx_seq = seq;
		uint8_t message[] = {SSH_MSG_IGNORE};
		int ret = send_packet(sess, message, sizeof(message), NULL);
		if (i == 6) {
			ASSERT_EQ(ret, DSSH_ERROR_INVALID);
			ASSERT_EQ(p.wire_size, 0);
			ASSERT_EQ(sess->trans.tx_seq, seq);
			ASSERT_TRUE(dssh_session_is_terminated(sess));
		}
		else {
			ASSERT_OK(ret);
			ASSERT_EQ(p.wire_size, 16);
			ASSERT_EQ(DSSH_GET_U32(p.wire), 8 ^ seq ^ UINT32_MAX);
			ASSERT_EQ(DSSH_GET_U32(&p.wire[12]), seq);
			int expected = i == 0 ? 0 : DSSH_ERROR_INVALID;
			if (i == 1) {
				p.wire[0] ^= 1;
				expected = DSSH_ERROR_TOOLONG;
			}
			if (i == 2) {
				p.wire[3] ^= 1;
				expected = DSSH_ERROR_PARSE;
			}
			if (i == 3)
				p.wire[15] ^= 1;
			uint8_t type = 0, *payload = NULL;
			size_t length = 0;
			ASSERT_EQ(recv_packet_raw(sess, &type, &payload, &length), expected);
			ASSERT_TRUE(p.valid && p.reads[0] == 4);
			ASSERT_EQ(p.read_count, i == 1 || i == 2 || i == 4 ? 1 : 2);
			if (i == 0) {
				ASSERT_TRUE(type == SSH_MSG_IGNORE && length == 1);
				ASSERT_EQ(sess->trans.rx_seq, seq + 1);
			}
			else {
				ASSERT_TRUE(dssh_session_is_terminated(sess));
				ASSERT_NULL(payload);
				ASSERT_EQ(length, 0);
				ASSERT_EQ(sess->trans.rx_seq, seq);
			}
		}
		dssh_session_cleanup(sess);
		dssh_test_reset_global_config();
	}
	return TEST_PASS;
}

static int
test_aead_rekey(void)
{
	struct test_session_pair pair;
	extra_algorithm_registration = register_probe_aead;
	int ret = transport_pair_prepare(&pair, 2);
	extra_algorithm_registration = NULL;
	ASSERT_OK(ret);
	ASSERT_OK(test_pair_run(&pair, dssh_transport_handshake));
	const char *names[] = {PROBE_EXPLICIT, PROBE_IMPLICIT, PROBE_SECOND, "aes256-ctr"};
	const char *macs[] = {PROBE_EXPLICIT, "<implicit>", PROBE_SECOND,
	    test_using_hmac256() ? "hmac-sha2-256" : "hmac-sha2-512"};
	for (size_t i = 0; i < 4; i++) {
		if (i != 0) {
			ASSERT_OK(dssh_session_set_enc_filter(pair.client, &names[i], 1));
			ASSERT_OK(test_pair_run(&pair, transport_rekey_operation));
		}
		ASSERT_TRUE(transport_transition_algorithms(&pair, test_kex_algo_name(), names[i], macs[i]));
		ASSERT_TRUE(transport_pair_exchange(pair.client, pair.server, true, SSH_MSG_SERVICE_REQUEST));
		ASSERT_TRUE(transport_pair_exchange(pair.server, pair.client, true, SSH_MSG_SERVICE_ACCEPT));
	}
	transport_pair_finish(&pair);
	ASSERT_TRUE(transport_pair_retired(&pair));
	return TEST_PASS;
}

#undef PROBE_EXPLICIT
#undef PROBE_SECOND
#undef PROBE_IMPLICIT
#endif
