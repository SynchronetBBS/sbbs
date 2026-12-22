#include <deucessh.h>
#include <deucessh-conn.h>
#include <deucessh-crypto.h>
#include <deucessh-algorithms.h>
#include <deucessh-aead.h>

#include <string.h>

#if !DSSH_VERSION_AT_LEAST(DSSH_VERSION_MAJOR, DSSH_VERSION_MINOR, DSSH_VERSION_PATCH) \
    || DSSH_VERSION_AT_LEAST(DSSH_VERSION_MAJOR, DSSH_VERSION_MINOR, DSSH_VERSION_PATCH + 1) \
    || DSSH_VERSION_AT_LEAST(DSSH_VERSION_MAJOR, DSSH_VERSION_MINOR + 1, 0) \
    || DSSH_VERSION_AT_LEAST(DSSH_VERSION_MAJOR + 1, 0, 0) \
    || !DSSH_VERSION_AT_LEAST(0, 99, 99)
#error Incorrect header version comparison
#endif

/* The same ordinary C17 calls exercise static, shared and installed targets. */
#ifdef DSSH_ABI_CONSUMER_DSO
#define consumer_entry dssh_abi_consumer_check
#ifdef _WIN32
__declspec(dllexport)
#endif
#else
#define consumer_entry main
#endif
int consumer_entry(void);
int
consumer_entry(void)
{
	static const uint8_t expected[32] = {
		0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea,
		0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
		0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c,
		0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad
	};
	static const uint8_t input[] = { 'a', 'b', 'c' };
	uint8_t digest[32];
	const char *version = dssh_version();
	const char *backend = dssh_crypto_backend();
	const char *runtime = dssh_crypto_backend_version();
	if (version == NULL || strcmp(version, DSSH_VERSION_STRING) != 0
	    || backend == NULL || (strcmp(backend, "Botan") != 0 && strcmp(backend, "OpenSSL") != 0)
	    || runtime == NULL || *runtime == 0
	    || strcmp(dssh_disconnect_strerror(DSSH_DISCONNECT_PROTOCOL_ERROR), "Protocol error") != 0)
		return 1;
	dssh_channel channel;
	if (dssh_chan_open_ex(NULL, NULL, &channel) != DSSH_ERROR_INVALID || channel != NULL
	    || dssh_chan_open_with_tx_buffer_ex(NULL, NULL, 0, &channel) != DSSH_ERROR_INVALID || channel != NULL
	    || dssh_chan_zc_open_ex(NULL, NULL, NULL, NULL, &channel) != DSSH_ERROR_INVALID || channel != NULL
	    || dssh_chan_accept_ex(NULL, NULL, 0, &channel) != DSSH_ERROR_INVALID || channel != NULL)
		return 1;
	if (dssh_chan_set_close_linger(NULL, 0) != DSSH_ERROR_INVALID
	    || dssh_chan_poll(NULL, DSSH_POLL_WRITE, 0) != DSSH_ERROR_INVALID
	    || dssh_chan_write(NULL, 0, input, sizeof(input)) != DSSH_ERROR_INVALID)
		return 1;
	if (dssh_hash_oneshot("SHA-256", input, sizeof(input), digest, sizeof(digest)) != 0)
		return 1;
	if (memcmp(digest, expected, sizeof(expected)) != 0 || dssh_register_ssh_ed25519() != 0
	    || dssh_transport_register_aead(NULL) != DSSH_ERROR_INVALID
	    || dssh_session_set_channel_open_cb(NULL, NULL, NULL) != DSSH_ERROR_INVALID
	    || dssh_register_aead_aes_256_gcm() != 0)
		return 1;
	char fingerprint[DSSH_SHA256_FINGERPRINT_SIZE];
	if (dssh_format_sha256_fingerprint(digest, sizeof(digest), fingerprint, sizeof(fingerprint)) != 0
	    || strcmp(fingerprint, "SHA256:ungWv48Bz+pBQUDeXa4iI7ADYaOWF3qctBD/YfIAFa0") != 0)
		return 1;
	dssh_session sess = dssh_session_init(true, 0);
	if (sess == NULL)
		return 1;
	int ret = 0;
	if (dssh_transport_get_local_version(sess) != NULL || dssh_session_get_disconnect_reason(sess) != 0)
		ret = DSSH_ERROR_INIT;
	if (ret == 0)
		ret = dssh_session_generate_client_key(sess, "ssh-ed25519", 256);
	if (ret == 0 && dssh_session_get_client_key_pub_str(sess, "ssh-ed25519", NULL, 0) <= 0)
		ret = DSSH_ERROR_INIT;
	dssh_session_cleanup(sess);
	return ret != 0;
}
