#ifndef DSSH_TEST_TRANSPORT_GCM_CASES_H
#define DSSH_TEST_TRANSPORT_GCM_CASES_H

#define GCM "AEAD_AES_256_GCM"
#define ALIAS "aes256-gcm@openssh.com"
#define CTR "aes256-ctr"
#define HMAC256 "hmac-sha2-256"
#define IMPLICIT "<implicit>"

static int
test_gcm_registration(void)
{
	dssh_test_reset_global_config();
	for (int i = 0; i < 6; i++) {
		dssh_test_alloc_fail_after(i);
		int ret = dssh_register_aead_aes_256_gcm();
		dssh_test_alloc_reset();
		ASSERT_EQ(ret, DSSH_ERROR_ALLOC);
		ASSERT_TRUE(gconf.enc_head == NULL && gconf.mac_head == NULL);
		ASSERT_TRUE(gconf.enc_entries == 0 && gconf.mac_entries == 0);
	}
	/* A third-party implementation owns its wire name. A collision in
	 * either registry must leave both registries exactly as they were. */
	for (unsigned i = 0; i < 2; i++) {
		ASSERT_OK(dssh_register_aes256_ctr());
		ASSERT_OK(dssh_register_hmac_sha2_256());
		enum registration_kind kind = i == 0 ? REG_ENC : REG_MAC;
		char *name = NULL;
		void *item = registration_item(kind, false, &name);
		ASSERT_NOT_NULL(item);
		if (i == 0)
			memcpy(name, ALIAS, sizeof(ALIAS));
		else
			memcpy(name, GCM, sizeof(GCM));
		ASSERT_OK(registration_submit(kind, item));
		ASSERT_EQ(dssh_register_aead_aes_256_gcm(), DSSH_ERROR_INVALID);
		ASSERT_TRUE(gconf.enc_entries == (i == 0 ? 2U : 1U) && gconf.mac_entries == (i == 0 ? 1U : 2U));
		ASSERT_TRUE(gconf.aead_head == NULL);
		dssh_test_reset_global_config();
	}
	ASSERT_OK(dssh_register_aead_aes_256_gcm());
	ASSERT_EQ(dssh_register_aead_aes_256_gcm(), DSSH_ERROR_INVALID);
	ASSERT_OK(dssh_register_aes256_ctr());
	ASSERT_OK(dssh_register_hmac_sha2_256());
	ASSERT_TRUE(gconf.enc_entries == 3 && gconf.mac_entries == 2);
	ASSERT_STR_EQ(gconf.enc_head->name, GCM);
	ASSERT_STR_EQ(gconf.enc_head->next->name, ALIAS);
	ASSERT_STR_EQ(gconf.enc_tail->name, CTR);
	ASSERT_STR_EQ(gconf.mac_head->name, GCM);
	ASSERT_STR_EQ(gconf.mac_tail->name, HMAC256);
	dssh_session sess = dssh_session_init(true, 0);
	ASSERT_NOT_NULL(sess);
	ASSERT_EQ(dssh_register_aead_aes_256_gcm(), DSSH_ERROR_TOOLATE);
	dssh_session_cleanup(sess);
	dssh_test_reset_global_config();
	return TEST_PASS;
}

/* Feed actual KEXINIT packets through both roles. Keep the other direction
 * on CTR to catch cross-direction dependencies and error reporting. */
struct aead_offer_case {
	const char *enc;
	const char *mac;
	const char *chosen_enc;
	const char *chosen_mac;
};

static int
aead_offer(const struct aead_offer_case *offer, bool client, unsigned dir,
    const char *const *enc_filter, size_t enc_count, const char *const *mac_filter, size_t mac_count)
{
	dssh_session sess = dssh_session_init(client, 0);
	ASSERT_NOT_NULL(sess);
	ASSERT_OK(dssh_session_set_enc_filter(sess, enc_filter, enc_count));
	ASSERT_OK(dssh_session_set_mac_filter(sess, mac_filter, mac_count));
	const char *names[10] = {"curve25519-sha256", "ssh-ed25519", CTR, CTR, HMAC256, HMAC256,
	    "none", "none", "", ""};
	names[2 + dir] = offer->enc;
	names[4 + dir] = offer->mac;
	sess->trans.peer_kexinit = malloc(512);
	ASSERT_NOT_NULL(sess->trans.peer_kexinit);
	sess->trans.peer_kexinit_sz = make_peer_offer(names, 0, sess->trans.peer_kexinit, 512);
	ASSERT_TRUE(sess->trans.peer_kexinit_sz > 0);
	int ret = kexinit(sess);
	if (offer->chosen_enc == NULL) {
		ASSERT_EQ(ret, DSSH_ERROR_INVALID);
		ASSERT_TRUE(dssh_session_is_terminated(sess));
		ASSERT_NOT_NULL(sess->rx_detail);
		ASSERT_NOT_NULL(strstr(sess->rx_detail, dir == 0 ? "client-to-server" : "server-to-client"));
		ASSERT_NOT_NULL(strstr(sess->rx_detail, "AEAD"));
	}
	else {
		ASSERT_EQ(ret, 0);
		const enum dssh_direction directions[] = {DSSH_CLIENT_TO_SERVER, DSSH_SERVER_TO_CLIENT};
		for (unsigned i = 0; i < 2; i++) {
			ASSERT_STR_EQ(dssh_transport_get_enc_name(sess, directions[i]), i == dir ? offer->chosen_enc : CTR);
			ASSERT_STR_EQ(dssh_transport_get_mac_name(sess, directions[i]), i == dir ? offer->chosen_mac : HMAC256);
		}
	}
	dssh_session_cleanup(sess);
	return TEST_PASS;
}

static int
test_gcm_preferences(void)
{
	static const struct aead_offer_case offers[] = {
		{GCM, GCM, GCM, GCM},
		{GCM "," ALIAS "," CTR, GCM "," HMAC256, GCM, GCM},
		{CTR, HMAC256, CTR, HMAC256},
		{GCM, HMAC256, NULL, NULL},
		{CTR, GCM, NULL, NULL},
		{GCM "," CTR, HMAC256, NULL, NULL},
		{CTR, GCM "," HMAC256, NULL, NULL},
		{ALIAS, "", ALIAS, IMPLICIT},
		{ALIAS, "unknown", ALIAS, IMPLICIT},
		{ALIAS, HMAC256, ALIAS, IMPLICIT},
		{ALIAS, GCM, ALIAS, IMPLICIT},
		{ALIAS, "AEAD_AES_128_GCM", ALIAS, IMPLICIT},
	};
	ASSERT_EQ(negotiation_setup(), TEST_PASS);
	ASSERT_OK(dssh_register_aead_aes_256_gcm());
	for (unsigned dir = 0; dir < 2; dir++) {
		for (size_t i = 0; i < sizeof(offers) / sizeof(offers[0]); i++) {
			for (unsigned role = 0; role < 2; role++)
				ASSERT_EQ(aead_offer(&offers[i], role == 0, dir, NULL, 0, NULL, 0), TEST_PASS);
		}
		/* The client's order wins even when the other side prefers GCM. */
		static const struct aead_offer_case reversed[] = {
			{CTR "," GCM, HMAC256 "," GCM, CTR, HMAC256},
			{CTR "," GCM, GCM "," HMAC256, NULL, NULL},
			{GCM "," CTR, HMAC256 "," GCM, NULL, NULL},
			{ALIAS "," GCM "," CTR, GCM "," HMAC256, ALIAS, IMPLICIT},
		};
		const char *ctr_first[] = {CTR, GCM};
		const char *mac_first[] = {HMAC256, GCM};
		const char *alias_first[] = {ALIAS, GCM, CTR};
		const char *const *client_ciphers[] = {ctr_first, ctr_first, NULL, alias_first};
		const char *const *client_macs[] = {mac_first, NULL, mac_first, NULL};
		for (size_t i = 0; i < sizeof(reversed) / sizeof(reversed[0]); i++) {
			ASSERT_EQ(aead_offer(&reversed[i], false, dir, NULL, 0, NULL, 0), TEST_PASS);
			struct aead_offer_case preferred = {reversed[i].enc, reversed[i].mac, GCM, GCM};
			ASSERT_EQ(aead_offer(&preferred, true, dir, NULL, 0, NULL, 0), TEST_PASS);
			ASSERT_EQ(aead_offer(&reversed[i], true, dir,
			    client_ciphers[i], i == 3 ? 3 : 2, client_macs[i], 2), TEST_PASS);
		}
		/* Filtering either half suppresses both explicit offers. The MAC
		 * filter has no bearing on an implicit cipher. */
		const struct aead_offer_case filtered = {GCM "," ALIAS "," CTR, GCM "," HMAC256, ALIAS, IMPLICIT};
		ASSERT_EQ(aead_offer(&filtered, true, dir, NULL, 0, mac_first, 1), TEST_PASS);
		const struct aead_offer_case legacy = {GCM "," ALIAS "," CTR, GCM "," HMAC256, CTR, HMAC256};
		ASSERT_EQ(aead_offer(&legacy, true, dir, ctr_first, 1, NULL, 0), TEST_PASS);
	}
	dssh_test_reset_global_config();
	return TEST_PASS;
}

static int
test_gcm_rekey(void)
{
	struct test_session_pair pair;
	extra_algorithm_registration = dssh_register_aead_aes_256_gcm;
	int ret = transport_pair_prepare(&pair, 2);
	extra_algorithm_registration = NULL;
	ASSERT_OK(ret);
	ASSERT_OK(test_pair_run(&pair, dssh_transport_handshake));
	const char *hmac = test_using_hmac256() ? HMAC256 : "hmac-sha2-512";
	const char *enc[] = {GCM, ALIAS, CTR, GCM};
	const char *mac[] = {GCM, IMPLICIT, hmac, GCM};
	for (size_t i = 0; i < 4; i++) {
		if (i != 0) {
			ASSERT_OK(dssh_session_set_enc_filter(pair.client, &enc[i], 1));
			/* Exercise the empty MAC list allowed by RFC 9212 section 5. */
			const char *unavailable = "unsupported";
			ASSERT_OK(dssh_session_set_mac_filter(pair.client, i == 1 ? &unavailable : NULL, 1));
			ASSERT_OK(test_pair_run(&pair, transport_rekey_operation));
		}
		ASSERT_TRUE(transport_transition_algorithms(&pair, test_kex_algo_name(), enc[i], mac[i]));
		/* Existing HMAC and both GCM paths must also work with every
		 * subsequent library allocation disabled. */
		dssh_test_alloc_fail_after(0);
		bool sent = transport_pair_exchange(pair.client, pair.server, true, SSH_MSG_SERVICE_REQUEST)
		    && transport_pair_exchange(pair.server, pair.client, true, SSH_MSG_SERVICE_ACCEPT);
		int allocations = dssh_test_alloc_count();
		dssh_test_alloc_reset();
		ASSERT_TRUE(sent);
		ASSERT_EQ(allocations, 0);
	}
	transport_pair_finish(&pair);
	ASSERT_TRUE(transport_pair_retired(&pair));
	return TEST_PASS;
}

/* AESGCM(bytes(32)).encrypt(iv, bytes(16), bytes.fromhex("00000010"))
 * with fixed field 12345678, across the 64-bit invocation counter wrap. */
static int
test_gcm_vectors(void)
{
	static const uint8_t expected[][32] = {
		{0x31,0x54,0xc2,0x8d,0x16,0x30,0x0b,0x5b,0x6c,0x78,0x79,0xae,0x03,0x01,0x0b,0xf7,
		 0x5e,0xb2,0x33,0xa5,0xdd,0x27,0x48,0x4e,0xab,0x35,0x8d,0xb2,0x25,0xf0,0x9a,0xf1},
		{0x05,0x92,0xc5,0x00,0x32,0x4b,0xf7,0xe8,0x2f,0xb8,0x4b,0x9c,0xf5,0x42,0xc0,0xb0,
		 0xcc,0x8d,0xdd,0x26,0xcf,0x6c,0xa5,0x36,0x59,0xf5,0x61,0x9f,0x41,0x58,0x8f,0xbd},
	};
	const uint8_t key[32] = {0};
	const uint8_t iv[12] = {0x12,0x34,0x56,0x78,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff};
	dssh_test_reset_global_config();
	ASSERT_OK(dssh_register_aead_aes_256_gcm());
	dssh_aead enc = gconf.aead_head->module;
	dssh_enc_ctx *tx = NULL, *rx = NULL;
	ASSERT_OK(enc->init(key, iv, true, &tx));
	ASSERT_OK(enc->init(key, iv, false, &rx));
	for (size_t i = 0; i < 2; i++) {
		uint8_t wire[36] = {0, 0, 0, 16};
		const uint8_t plain[20] = {0, 0, 0, 16};
		ASSERT_OK(enc->encrypt(wire, sizeof(wire), 0, tx));
		ASSERT_MEM_EQ(wire, plain, 4);
		ASSERT_MEM_EQ(wire + 4, expected[i], 32);
		ASSERT_OK(enc->decrypt(wire, sizeof(wire), 0, rx));
		ASSERT_MEM_EQ(wire, plain, sizeof(plain));
	}
	enc->cleanup(tx);
	enc->cleanup(rx);
	dssh_test_reset_global_config();
	return TEST_PASS;
}

static int
test_gcm_packet(void)
{
	dssh_test_reset_global_config();
	ASSERT_OK(dssh_transport_set_callbacks(boundary_tx, frame_rx, boundary_line, NULL));
	ASSERT_OK(dssh_register_aead_aes_256_gcm());
	dssh_aead enc = gconf.aead_head->module;
	const uint8_t key[32] = {0}, iv[12] = {0};
	for (unsigned i = 0; i < 7; i++) {
		struct frame_probe p = {.wire_size = 36, .valid = true};
		dssh_session sess = dssh_session_init(true, 0);
		ASSERT_NOT_NULL(sess);
		p.sess = sess;
		ASSERT_OK(dssh_session_set_cbdata(sess, NULL, &p, NULL, NULL));
		sess->trans.enc_s2c_active = gconf.enc_head;
		sess->trans.mac_s2c_active = gconf.mac_head;
		sess->trans.rx_aead = enc;
		ASSERT_OK(enc->init(key, iv, false, &sess->trans.enc_s2c_ctx));
		dssh_enc_ctx *tx = NULL;
		ASSERT_OK(enc->init(key, iv, true, &tx));
		p.wire[3] = 16;
		p.wire[4] = 14;
		p.wire[5] = SSH_MSG_IGNORE;
		ASSERT_OK(enc->encrypt(p.wire, p.wire_size, 0, tx));
		enc->cleanup(tx);
		int expected = 0;
		switch (i) {
			case 1:
				p.wire[35] ^= 1;
				expected = DSSH_ERROR_INVALID;
				break;
			case 2:
				p.wire[5] ^= 1;
				expected = DSSH_ERROR_INVALID;
				break;
			case 3:
				p.wire[3] = 12;
				expected = DSSH_ERROR_PARSE;
				break;
			case 4:
				p.wire[2] = 0x82;
				p.wire[3] = 0;
				expected = DSSH_ERROR_TOOLONG;
				break;
			case 6:
				/* 33264 bytes fit with the length but not the tag. */
				p.wire[2] = 0x81;
				p.wire[3] = 0xf0;
				expected = DSSH_ERROR_TOOLONG;
				break;
			case 5:
				p.wire[3] = 32;
				p.wire_size = 52;
				expected = DSSH_ERROR_INVALID;
				break;
		}
		uint8_t type = 0, *payload = NULL;
		size_t length = 0;
		ASSERT_EQ(recv_packet_raw(sess, &type, &payload, &length), expected);
		ASSERT_TRUE(p.valid && p.reads[0] == 4);
		if (expected == 0) {
			ASSERT_TRUE(type == SSH_MSG_IGNORE && length == 1 && payload != NULL);
			ASSERT_EQ(sess->trans.rx_bytes_since_rekey, 36);
		}
		else {
			ASSERT_TRUE(dssh_session_is_terminated(sess) && payload == NULL && length == 0);
			ASSERT_EQ(sess->trans.rx_seq, 0);
			if (expected == DSSH_ERROR_INVALID)
				ASSERT_STR_EQ(sess->rx_detail, "AEAD packet tag verification failed");
			else
				ASSERT_EQ(p.read_count, 1);
		}
		dssh_session_cleanup(sess);
	}
	dssh_test_reset_global_config();
	return TEST_PASS;
}

/* Exercise the exact maximum payload for every possible alignment. */
static int
test_gcm_capacity(void)
{
	dssh_test_reset_global_config();
	ASSERT_OK(dssh_transport_set_callbacks(boundary_tx, boundary_rx, boundary_line, NULL));
	ASSERT_OK(dssh_register_aead_aes_256_gcm());
	const uint8_t key[32] = {0}, iv[12] = {0};
	for (size_t i = 0; i < 16; i++) {
		size_t limit = SSH_BPP_PACKET_SIZE_MIN + i;
		dssh_session sess = dssh_session_init(true, limit);
		ASSERT_NOT_NULL(sess);
		sess->trans.enc_c2s_active = gconf.enc_head;
		sess->trans.mac_c2s_active = gconf.mac_head;
		sess->trans.tx_aead = gconf.aead_head->module;
		ASSERT_OK(gconf.enc_head->init(key, iv, true, &sess->trans.enc_c2s_ctx));
		size_t body = ((limit - 20) / 16) * 16;
		size_t capacity = tx_payload_capacity(sess);
		ASSERT_EQ(capacity, body - 5);
		uint8_t *message = calloc(1, capacity + 1);
		ASSERT_NOT_NULL(message);
		message[0] = SSH_MSG_IGNORE;
		ASSERT_EQ(send_packet(sess, message, capacity + 1, NULL), DSSH_ERROR_TOOLONG);
		ASSERT_EQ(sess->trans.tx_seq, 0);
		ASSERT_OK(send_packet(sess, message, capacity, NULL));
		ASSERT_EQ(sess->trans.tx_bytes_since_rekey, body + 20);
		free(message);
		dssh_session_cleanup(sess);
	}
	dssh_test_reset_global_config();
	return TEST_PASS;
}

#ifdef DSSH_CRYPTO_OPENSSL
static int
test_gcm_provider_errors(void)
{
	dssh_test_reset_global_config();
	ASSERT_OK(dssh_register_aead_aes_256_gcm());
	dssh_aead enc = gconf.aead_head->module;
	const uint8_t key[32] = {0}, iv[12] = {0};
	for (int i = 0; i < 3; i++) {
		dssh_enc_ctx *ctx = NULL;
		if (i == 0)
			dssh_test_alloc_fail_after(0);
		else
			dssh_test_ossl_fail_after(i - 1);
		int ret = enc->init(key, iv, true, &ctx);
		dssh_test_alloc_reset();
		dssh_test_ossl_reset();
		ASSERT_EQ(ret, i == 2 ? DSSH_ERROR_INIT : DSSH_ERROR_ALLOC);
		ASSERT_NULL(ctx);
	}
	for (int i = 0; i < 4; i++) {
		dssh_enc_ctx *ctx = NULL;
		ASSERT_OK(enc->init(key, iv, true, &ctx));
		uint8_t wire[36] = {0, 0, 0, 16};
		if (i == 3)
			dssh_test_ossl_encrypt_length(15);
		else
			dssh_test_ossl_fail_after(i);
		int ret = enc->encrypt(wire, sizeof(wire), 0, ctx);
		dssh_test_ossl_reset();
		enc->cleanup(ctx);
		ASSERT_EQ(ret, DSSH_ERROR_INIT);
	}
	dssh_test_reset_global_config();
	return TEST_PASS;
}
#endif

#undef GCM
#undef ALIAS
#undef CTR
#undef HMAC256
#undef IMPLICIT
#endif
