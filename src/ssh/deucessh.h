#ifndef DSSH_H
#define DSSH_H

#include <inttypes.h>
#include <stdbool.h>

#include "deucessh-portable.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Header version. CMake also reads these components for the package version. */
#define DSSH_VERSION_MAJOR 1
#define DSSH_VERSION_MINOR 1
#define DSSH_VERSION_PATCH 0
#define DSSH_VERSION_STRING DSSH_ABI_STRING(DSSH_VERSION_MAJOR) "." \
	DSSH_ABI_STRING(DSSH_VERSION_MINOR) "." DSSH_ABI_STRING(DSSH_VERSION_PATCH)
/* Compare the headers in #if expressions. Use nonnegative integer constants. */
#define DSSH_VERSION_AT_LEAST(major, minor, patch) \
	(DSSH_VERSION_MAJOR > (major) || (DSSH_VERSION_MAJOR == (major) && \
	(DSSH_VERSION_MINOR > (minor) || (DSSH_VERSION_MINOR == (minor) && \
	DSSH_VERSION_PATCH >= (patch)))))

/* Return the linked library's "major.minor.patch" version. No initialization
 * is required. The library owns the string, which has static storage duration.
 * Changing the SSH identification string does not affect this value. */
DSSH_PUBLIC const char *dssh_version(void) DSSH_ABI(dssh_version);

/* Name of the built-in crypto backend ("Botan" or "OpenSSL") and its
 * runtime version for diagnostics. Both strings have static storage
 * duration. The version query returns NULL if the backend cannot supply it. */
DSSH_PUBLIC const char *dssh_crypto_backend(void) DSSH_ABI(dssh_crypto_backend);
DSSH_PUBLIC const char *dssh_crypto_backend_version(void) DSSH_ABI(dssh_crypto_backend_version);

/* Error codes returned by library functions.  Zero is success;
 * negative values are errors. */
#define DSSH_ERROR_NONE          0
#define DSSH_ERROR_PARSE         -1  /* Malformed packet or field */
#define DSSH_ERROR_INVALID       -2  /* Valid parse but invalid value (MAC mismatch, bad signature) */
#define DSSH_ERROR_ALLOC         -3  /* Memory allocation failure */
#define DSSH_ERROR_INIT          -4  /* Initialization or crypto failure */
#define DSSH_ERROR_TERMINATED    -5  /* Session terminated (peer disconnected) */
#define DSSH_ERROR_TOOLATE       -6  /* Operation no longer allowed in this state */
#define DSSH_ERROR_TOOMANY       -7  /* Configured capacity or registry limit exceeded */
#define DSSH_ERROR_TOOLONG       -8  /* Data exceeds buffer or protocol limit */
#define DSSH_ERROR_MUST_BE_NULL  -9  /* Linked list next pointer was not NULL */
#define DSSH_ERROR_NOMORE        -10 /* No queued item is available */
#define DSSH_ERROR_REKEY_NEEDED  -11 /* Must rekey before sending more packets */
#define DSSH_ERROR_REJECTED      -13 /* Channel open or request rejected by peer */
#define DSSH_ERROR_TIMEOUT       -14 /* Operation timed out waiting for peer */
#define DSSH_ERROR_CLOSED        -15 /* Receive callback only, orderly EOF before any bytes */

/* RFC 4253 section 11.1 disconnect reason codes. */
#define DSSH_DISCONNECT_HOST_NOT_ALLOWED_TO_CONNECT    UINT32_C(1)
#define DSSH_DISCONNECT_PROTOCOL_ERROR                 UINT32_C(2)
#define DSSH_DISCONNECT_KEY_EXCHANGE_FAILED            UINT32_C(3)
#define DSSH_DISCONNECT_RESERVED                       UINT32_C(4)
#define DSSH_DISCONNECT_MAC_ERROR                      UINT32_C(5)
#define DSSH_DISCONNECT_COMPRESSION_ERROR              UINT32_C(6)
#define DSSH_DISCONNECT_SERVICE_NOT_AVAILABLE          UINT32_C(7)
#define DSSH_DISCONNECT_PROTOCOL_VERSION_NOT_SUPPORTED UINT32_C(8)
#define DSSH_DISCONNECT_HOST_KEY_NOT_VERIFIABLE        UINT32_C(9)
#define DSSH_DISCONNECT_CONNECTION_LOST                UINT32_C(10)
#define DSSH_DISCONNECT_BY_APPLICATION                 UINT32_C(11)
#define DSSH_DISCONNECT_TOO_MANY_CONNECTIONS           UINT32_C(12)
#define DSSH_DISCONNECT_AUTH_CANCELLED_BY_USER         UINT32_C(13)
#define DSSH_DISCONNECT_NO_MORE_AUTH_METHODS_AVAILABLE UINT32_C(14)
#define DSSH_DISCONNECT_ILLEGAL_USER_NAME              UINT32_C(15)

#define DSSH_LOG_MESSAGE_MAX  230
#define DSSH_LOG_LANGUAGE_MAX 64

/*
 * From most to least severe: CRITICAL, ERROR, WARNING, DEBUG. A session
 * delivers records at the selected level and all more severe levels.
 * The numeric values preserve the original ABI and do not sort by severity.
 * Use the named levels for filtering and the API result to determine the
 * outcome of an operation.  A single operation can produce several
 * records, and some errors are reported only by the return value.
 */
typedef enum {
	DSSH_LOG_ERROR    = 0, /* Unexpected operation failure */
	DSSH_LOG_WARNING  = 1, /* Handled abnormal condition, including interrupted sessions */
	DSSH_LOG_DEBUG    = 2, /* Normal activity, expected outcomes and context */
	DSSH_LOG_CRITICAL = 3  /* Confirmed application API or callback contract violation */
} dssh_log_level;

typedef enum {
	DSSH_LOG_LOCAL_ONLY,
	DSSH_LOG_SEND_DEBUG,
	DSSH_LOG_SEND_DEBUG_ALWAYS_DISPLAY
} dssh_log_action;

typedef enum {
	DSSH_LOG_SOURCE_LIBRARY,
	DSSH_LOG_SOURCE_PEER_DEBUG,
	DSSH_LOG_SOURCE_PEER_DISCONNECT
} dssh_log_source;

struct dssh_log_record {
	dssh_log_level  level;
	dssh_log_source source;
	int             error_code;
	uint32_t        ssh_reason_code;
	bool            always_display;
	bool            truncated;
	const uint8_t  *message;
	size_t          message_len;
	const uint8_t  *language;
	size_t          language_len;
};

/*
 * Optional per-session diagnostic callback.  The record and its strings
 * are immutable snapshots valid only for the duration of the callback.
 * The callback can run on an API caller, demux, or sender thread, and
 * callbacks for one session may overlap.  It MUST NOT call a dssh_*
 * function on the same session.
 *
 * A peer disconnect with reason DSSH_DISCONNECT_BY_APPLICATION and
 * session termination summaries use DSSH_LOG_DEBUG. Other peer disconnects
 * use DSSH_LOG_ERROR. A failed operation can have its own error record.
 * The threshold does not affect dssh_session_get_disconnect_reason().
 *
 * Returning DSSH_LOG_LOCAL_ONLY keeps the record local.  The two
 * DSSH_LOG_SEND_DEBUG values request best-effort forwarding to the peer;
 * they do not guarantee that a message will be sent.  The
 * DSSH_LOG_SEND_DEBUG_ALWAYS_DISPLAY variant sets SSH's always_display
 * hint.  Records received from the peer are never forwarded back.
 */
typedef dssh_log_action (*dssh_log_cb)(const struct dssh_log_record *record, void *cbdata);

/* Opaque session handle.  Created by session_init, freed by session_cleanup. */
typedef struct dssh_session_s *dssh_session;

enum dssh_direction {
	DSSH_CLIENT_TO_SERVER,
	DSSH_SERVER_TO_CLIENT
};

/*
 * I/O callback: send or receive exactly bufsz bytes.
 * Must block until all bytes are transferred or
 * dssh_session_is_terminated(sess) returns true.
 * Returns 0 on success, negative error code on failure.
 * Only rx may return DSSH_ERROR_CLOSED for orderly peer EOF before
 * receiving any byte of this request. For partial reads, resets and local
 * cancellation, return another negative error such as DSSH_ERROR_TERMINATED.
 * The library maps DSSH_ERROR_CLOSED to DSSH_ERROR_TERMINATED.
 * The callback is invoked with no library mutex held.  It may call only
 * dssh_session_is_terminated() for the session passed to the callback.
 * Every other dssh_* call is forbidden and, where an error return is
 * available, is rejected with DSSH_ERROR_INVALID.
 *
 * When dssh_session_is_terminated() returns true, the callback
 * MUST return a negative error code within a reasonable period.
 * Failure to do so will cause dssh_session_cleanup() to hang
 * on thread join.  Use the terminate callback
 * (dssh_session_set_terminate_cb) to be notified when the
 * session terminates, e.g. to close the underlying socket.
 */
typedef int (*dssh_transport_io_cb)(uint8_t *buf, size_t bufsz, dssh_session sess, void *cbdata);

/*
 * Line-oriented receive callback for version exchange.
 * Reads until CR-LF is found.  Sets *bytes_received to the number
 * of bytes including the CR-LF.  Returns 0 on success.
 * May return DSSH_ERROR_CLOSED only for orderly peer EOF before the
 * first byte of a new line, with *bytes_received set to zero.
 *
 * Optional: pass NULL to dssh_transport_set_callbacks() to use a
 * default implementation that reads one byte at a time via the rx
 * callback.
 * The callback restriction documented for dssh_transport_io_cb applies.
 */
typedef int (*dssh_transport_rxline_cb)(uint8_t *buf, size_t bufsz, size_t *bytes_received, dssh_session sess,
    void *cbdata);

/*
 * Called for non-SSH lines received before the version string.
 * buf is NUL-terminated, bufsz is the length without NUL.
 * Return 0 to continue, negative to abort.
 * The callback restriction documented for dssh_transport_io_cb applies.
 */
typedef int (*dssh_transport_extra_line_cb)(uint8_t *buf, size_t bufsz, void *cbdata);

/*
 * Scatter/gather TX iov entry.  Each entry is one complete wire packet
 * (pkt_length + encrypted payload + padding + MAC).
 */
struct dssh_tx_iov {
	const uint8_t *base;
	size_t         len;
};

/*
 * Optional scatter/gather TX callback.  When set, the library batches
 * pending fire-and-forget slot packets with the caller's data packet
 * into a single callback, enabling writev()-style sends.
 *
 * Returns 0 on success (all iovs sent) or negative on error.  On error
 * an unknown number of bytes may have been sent — the session will be
 * terminated.
 * The callback is invoked with no library mutex held.  The callback
 * restriction documented for dssh_transport_io_cb applies.
 */
typedef int (
    *dssh_transport_tx_gather_cb)(const struct dssh_tx_iov *iov, size_t iovcnt, dssh_session sess, void *cbdata);

/*
 * Optional callback for SSH_MSG_DEBUG (RFC 4253 s11.3).
 * always_display: the sender's hint about whether to show the message.
 * message/message_len: the debug text (UTF-8, not NUL-terminated).
 */
typedef void (*dssh_debug_cb)(bool always_display, const uint8_t *message, size_t message_len, void *cbdata);

/*
 * Optional callback for SSH_MSG_UNIMPLEMENTED (RFC 4253 s11.4).
 * rejected_seq: the sequence number of the packet the peer did not understand.
 */
typedef void (*dssh_unimplemented_cb)(uint32_t rejected_seq, void *cbdata);

/*
 * Optional callback invoked exactly once when the session
 * terminates (fatal error, peer disconnect, or explicit
 * dssh_session_terminate() call).  Intended for closing the
 * underlying socket or signaling an event loop so that
 * blocked I/O callbacks return promptly.
 *
 * The callback may be invoked from any thread, including from
 * within an I/O callback on the same session.  It must not
 * call any dssh_* function on this session except
 * dssh_session_is_terminated().
 *
 * Must be set before dssh_session_start().
 */
typedef void (*dssh_terminate_cb)(dssh_session sess, void *cbdata);

/*
 * Host key verification callback.  Mandatory for client sessions.
 * Called during KEX with the server's host key information.
 * Return DSSH_HOSTKEY_ACCEPT to proceed, DSSH_HOSTKEY_REJECT to abort.
 *
 * algo_name:    NUL-terminated key algorithm name (e.g. "rsa-sha2-256")
 * key_bits:     key strength in bits (e.g. 2048, 4096 for RSA; 256 for Ed25519).
 *               0 if the key algorithm module does not provide this.
 * sha256_hash:  SHA-256 fingerprint of the raw key blob (32 bytes).
 * key_blob:     raw SSH public key blob (wire format).
 * key_blob_len: length of key_blob in bytes.
 * cbdata:       application data passed to dssh_session_set_hostkey_verify_cb().
 */
typedef enum {
	DSSH_HOSTKEY_ACCEPT,
	DSSH_HOSTKEY_REJECT
} dssh_hostkey_decision;

typedef dssh_hostkey_decision (*dssh_hostkey_verify_cb)(const char *algo_name, unsigned int key_bits,
    const uint8_t *sha256_hash, const uint8_t *key_blob, size_t key_blob_len, void *cbdata);

/*
 * Parse a big-endian uint32 from buf[0..bufsz-1] into *val.
 * Returns 4 (bytes consumed) on success, or a negative
 * DSSH_ERROR_* code on failure (DSSH_ERROR_INVALID if buf or
 * val is NULL, DSSH_ERROR_PARSE if bufsz < 4).
 */
DSSH_PUBLIC int64_t dssh_parse_uint32(const uint8_t *buf, size_t bufsz, uint32_t *val) DSSH_ABI(dssh_parse_uint32);

/* Generic, static-storage description of a DSSH_ERROR_* value. */
DSSH_PUBLIC const char *dssh_strerror(int error_code) DSSH_ABI(dssh_strerror);

/* Static description of a DSSH_DISCONNECT_* reason, with distinct messages
 * for zero (no peer disconnect) and unknown or private reason codes. */
DSSH_PUBLIC const char *dssh_disconnect_strerror(uint32_t reason) DSSH_ABI(dssh_disconnect_strerror);

/*
 * Serialize val as a big-endian uint32 into buf at offset *pos.
 * Advances *pos by 4.  Returns 0 on success, or a negative
 * DSSH_ERROR_* code on failure (DSSH_ERROR_INVALID if buf or
 * pos is NULL or the position object overlaps the four output bytes,
 * DSSH_ERROR_TOOLONG if the buffer has fewer than 4 bytes remaining
 * at *pos). The buffer and position are unchanged on failure.
 */
DSSH_PUBLIC int dssh_serialize_uint32(uint32_t val, uint8_t *buf, size_t bufsz, size_t *pos) DSSH_ABI(dssh_serialize_uint32);

/* Process-global setup is application-serialized: complete all registration,
 * global callback/version/context setters and builtin key replacement before
 * any session initialization begins. Synchronize builtin key utilities with
 * key replacement before that boundary. Separate sessions may then be created
 * concurrently. Calls rejected by callback-entry rules do not freeze setup;
 * every other session-init attempt freezes it before allocation, even if it
 * later returns NULL. A failed attempt never reopens setup.
 * Do not begin first-session initialization from a password callback while
 * mutable setup is active. Same-thread nested key replacement during a key-file
 * password callback is allowed; existing callback restrictions still apply.
 * After freeze, builtin key reads/exports may overlap with sessions and each
 * other; callers must coordinate destination files. Arbitrary module state
 * follows that module's concurrency contract. */
/*
 * Create a new session.  Allocates all internal state including
 * packet buffers sized to max_packet_size (pass 0 for the library
 * default of 33280 bytes).  Returns NULL on failure.
 */
DSSH_PUBLIC dssh_session dssh_session_init(bool client, size_t max_packet_size) DSSH_ABI(dssh_session_init);

/*
 * Signal a session to terminate.  Sets terminate flag and returns true
 * if the session was initialized, false if already terminated.
 * Does not wait for the worker to exit. Notification callbacks and
 * condition-variable wakeups run synchronously on the calling thread.
 * Failure of a required internal termination wake calls abort().
 */
DSSH_PUBLIC bool dssh_session_terminate(dssh_session sess) DSSH_ABI(dssh_session_terminate);

/*
 * Check whether a session has been terminated.
 */
DSSH_PUBLIC bool dssh_session_is_terminated(dssh_session sess) DSSH_ABI(dssh_session_is_terminated);

/* Snapshot the reason from a valid peer SSH_MSG_DISCONNECT, including
 * private codes. Available through termination until session cleanup.
 * Returns zero if none was received, for NULL or on forbidden I/O callback
 * entry. Local termination and outgoing disconnects do not set this value. */
DSSH_PUBLIC uint32_t dssh_session_get_disconnect_reason(dssh_session sess) DSSH_ABI(dssh_session_get_disconnect_reason);

/*
 * Clean up and free all session resources.  Calls terminate if needed.
 * Before calling, stop and join all application threads using this session
 * or its channels. Serialize start, stop, and cleanup calls externally.
 * Cleanup waits for the library's worker threads; I/O callbacks must return
 * promptly after termination (see dssh_terminate_cb).
 * A failed join of the valid joinable demux is an unrecoverable internal
 * ownership failure and calls abort(); it does not return a retry request.
 * Failure to release a valid owned internal mutex likewise calls abort().
 * Calls during a callback on this session or while the caller owns a zero-copy
 * TX reservation request termination and defer destruction. The owner must
 * call cleanup again after the callback/reservation ends. I/O callback and
 * other callback restrictions still apply.
 */
DSSH_PUBLIC void dssh_session_cleanup(dssh_session sess) DSSH_ABI(dssh_session_cleanup);

/*
 * Securely scrub a memory buffer (e.g. a password).
 * Resists compiler optimization.  Does not require the application
 * to link against OpenSSL.  Do not realloc() password buffers --
 * the old allocation won't be scrubbed.
 */
DSSH_PUBLIC void dssh_cleanse(void *buf, size_t len) DSSH_ABI(dssh_cleanse);

/*
 * Per-session I/O callback data (passed to the global I/O callbacks).
 * Must be set before dssh_session_start(); returns DSSH_ERROR_TOOLATE
 * if the session has already started.
 */
DSSH_PUBLIC int dssh_session_set_cbdata(dssh_session sess, void *tx_cbdata, void *rx_cbdata, void *rx_line_cbdata,
    void *extra_line_cbdata) DSSH_ABI(dssh_session_set_cbdata);

/*
 * Optional notification callbacks.  Must be set before
 * dssh_session_start(); returns DSSH_ERROR_TOOLATE after start.
 */
DSSH_PUBLIC int dssh_session_set_debug_cb(dssh_session sess, dssh_debug_cb cb, void *cbdata) DSSH_ABI(dssh_session_set_debug_cb);
DSSH_PUBLIC int dssh_session_set_unimplemented_cb(dssh_session sess, dssh_unimplemented_cb cb, void *cbdata) DSSH_ABI(dssh_session_set_unimplemented_cb);
DSSH_PUBLIC int dssh_session_set_log_cb(dssh_session sess, dssh_log_cb cb, void *cbdata) DSSH_ABI(dssh_session_set_log_cb);

/* May be changed at any time. The default DSSH_LOG_ERROR includes
 * DSSH_LOG_CRITICAL. Select DSSH_LOG_CRITICAL for application faults alone. */
DSSH_PUBLIC int dssh_session_set_log_level(dssh_session sess, dssh_log_level level) DSSH_ABI(dssh_session_set_log_level);

/*
 * Optional callback for SSH_MSG_USERAUTH_BANNER (RFC 4252 s5.4).
 * message/message_len: the banner text (UTF-8, not NUL-terminated).
 * language/language_len: the language tag (may be empty).
 */
typedef void (*dssh_auth_banner_cb)(const uint8_t *message, size_t message_len, const uint8_t *language,
    size_t language_len, void *cbdata);

/*
 * Optional callback for SSH_MSG_GLOBAL_REQUEST (RFC 4254 s4).
 * name/name_len: the request name.
 * want_reply: whether the sender expects a response.
 * data/data_len: request-specific data following the name.
 * Return >= 0 to accept, < 0 to reject.
 */
typedef int (*dssh_global_request_cb)(const uint8_t *name, size_t name_len, bool want_reply, const uint8_t *data,
    size_t data_len, void *cbdata);
DSSH_PUBLIC int dssh_session_set_banner_cb(dssh_session sess, dssh_auth_banner_cb cb, void *cbdata) DSSH_ABI(dssh_session_set_banner_cb);
DSSH_PUBLIC int dssh_session_set_global_request_cb(dssh_session sess, dssh_global_request_cb cb, void *cbdata) DSSH_ABI(dssh_session_set_global_request_cb);
DSSH_PUBLIC int dssh_session_set_terminate_cb(dssh_session sess, dssh_terminate_cb cb, void *cbdata) DSSH_ABI(dssh_session_set_terminate_cb);

/*
 * Set the host key verification callback.  Mandatory for client sessions;
 * dssh_transport_handshake() returns DSSH_ERROR_INIT if not set on a
 * client session.  Ignored for server sessions.
 * Must be set before dssh_transport_handshake().
 */
DSSH_PUBLIC int dssh_session_set_hostkey_verify_cb(dssh_session sess, dssh_hostkey_verify_cb cb, void *cbdata) DSSH_ABI(dssh_session_set_hostkey_verify_cb);

/*
 * Set the session inactivity timeout in milliseconds.
 * Applies to internal waits for peer responses (channel open
 * confirmation, channel request replies, setup messages, and
 * rekey completion).  Default is 75000 (75 seconds, matching
 * the standard BSD TCP connect timeout).  Values <= 0 disable
 * the timeout (wait indefinitely).
 * Must be set before dssh_session_start(); returns
 * DSSH_ERROR_TOOLATE after start.
 */
DSSH_PUBLIC int dssh_session_set_timeout(dssh_session sess, int timeout_ms) DSSH_ABI(dssh_session_set_timeout);

/*
 * Set the time-based auto-rekey threshold in seconds.  Pass 0 to
 * disable the time trigger entirely (the default).
 *
 * Time-based rekey has no cryptographic justification on its own;
 * the per-cipher byte limit (dssh_enc_s::bytes_per_key, RFC 4344
 * s3.2) and packet limit (DSSH_REKEY_SOFT_LIMIT = 2^28 packets,
 * RFC 4344 s3.1) cover key-material wear.
 * RFC 4253 s9 calls time rekey RECOMMENDED, not required.  In
 * practice it causes interop issues with peers that refuse mid-
 * stream KEXINIT (Cryptlib-based servers like Mystic BBS reject
 * it outright with CRYPT_ERROR_BADDATA), so DeuceSSH leaves it
 * off by default.  Apps that want it on can pass a positive
 * value here -- DSSH_REKEY_SECONDS (3600) matches the historical
 * RFC suggestion.
 *
 * May be called at any point in the session.
 */
DSSH_PUBLIC int dssh_session_set_rekey_seconds(dssh_session sess, uint32_t seconds) DSSH_ABI(dssh_session_set_rekey_seconds);

/*
 * Per-session algorithm whitelist filters.  Each setter constrains
 * a single category to the listed names, in the listed order
 * (filter order becomes negotiation preference order).  count == 0
 * or names == NULL clears any previous filter on that category,
 * restoring the default order. Both filters must permit an explicit
 * AEAD name such as AEAD_AES_256_GCM. Only the cipher filter controls
 * an implicit-MAC name such as aes256-gcm@openssh.com.
 *
 * Names not registered globally are silently skipped.  Names
 * containing commas are rejected with DSSH_ERROR_INVALID.  The
 * library copies the strings; the caller's array and strings need
 * not outlive the call.
 *
 * Must be called before dssh_session_start(); returns
 * DSSH_ERROR_TOOLATE after start.
 */
DSSH_PUBLIC int dssh_session_set_kex_filter(dssh_session sess,
    const char * const *names, size_t count) DSSH_ABI(dssh_session_set_kex_filter);
DSSH_PUBLIC int dssh_session_set_key_algo_filter(dssh_session sess,
    const char * const *names, size_t count) DSSH_ABI(dssh_session_set_key_algo_filter);
DSSH_PUBLIC int dssh_session_set_enc_filter(dssh_session sess,
    const char * const *names, size_t count) DSSH_ABI(dssh_session_set_enc_filter);
DSSH_PUBLIC int dssh_session_set_mac_filter(dssh_session sess,
    const char * const *names, size_t count) DSSH_ABI(dssh_session_set_mac_filter);
DSSH_PUBLIC int dssh_session_set_comp_filter(dssh_session sess,
    const char * const *names, size_t count) DSSH_ABI(dssh_session_set_comp_filter);

/*
 * Set the SSH version identification strings (RFC 4253 s4.2).
 * Must be called before any session is initialized.
 *
 * software_version: e.g. "MySSH_1.0".  Must be non-empty printable
 *                   US-ASCII (0x21--0x7E), excluding the minus sign
 *                   ('-'); spaces are not allowed.  Pass NULL to
 *                   keep the library's built-in default.
 * comment:          optional (pass NULL to omit).  Printable US-ASCII
 *                   (0x20--0x7E); spaces are allowed in comments.
 *
 * The resulting version line "SSH-2.0-<version> <comment>\r\n"
 * must fit in 255 bytes per RFC 4253.
 *
 * If not called, defaults to the library's built-in version string.
 * Returns 0 on success, DSSH_ERROR_TOOLONG if the combined string
 * exceeds 255 bytes, DSSH_ERROR_INVALID if characters are out of
 * range or software_version contains '-', DSSH_ERROR_PARSE if
 * either non-NULL string is empty, or DSSH_ERROR_TOOLATE if a session has
 * already been initialized.
 *
 * The strings are not copied -- caller must ensure they remain
 * valid and immutable for the lifetime of the global configuration.
 */
DSSH_PUBLIC int dssh_transport_set_version(const char *software_version, const char *comment) DSSH_ABI(dssh_transport_set_version);

/*
 * Set the global I/O callbacks and optional extra-line callback.
 * Must be called before any session is initialized.
 * All sessions share the same callback functions; per-session
 * differentiation is via the cbdata pointers set above.
 * rx_line may be NULL — a default that reads one byte at a time
 * via the rx callback is used.
 */
DSSH_PUBLIC int dssh_transport_set_callbacks(dssh_transport_io_cb tx, dssh_transport_io_cb rx,
    dssh_transport_rxline_cb rx_line, dssh_transport_extra_line_cb extra_line_cb) DSSH_ABI(dssh_transport_set_callbacks);

/*
 * Set an optional scatter/gather TX callback.  When set, the library
 * batches multiple pending packets into a single callback instead of
 * calling the per-packet TX callback for each one.  Must be called
 * before dssh_session_init().  Pass NULL to disable (default).
 */
DSSH_PUBLIC int dssh_transport_set_tx_gather(dssh_transport_tx_gather_cb cb) DSSH_ABI(dssh_transport_set_tx_gather);

/*
 * Perform the SSH transport handshake (version exchange, KEXINIT,
 * key exchange, NEWKEYS).  Single-threaded, call before session_start.
 */
DSSH_PUBLIC int dssh_transport_handshake(dssh_session sess) DSSH_ABI(dssh_transport_handshake);

/*
 * Send SSH_MSG_DISCONNECT and set the terminate flag. reason_code must be
 * nonzero; future/private uint32_t reason values are accepted. A failed send
 * returns its error and still terminates the session.
 */
DSSH_PUBLIC int dssh_transport_disconnect(dssh_session sess, uint32_t reason_code, const char *description) DSSH_ABI(dssh_transport_disconnect);

/* Session-owned SSH identification lines without CRLF. Serialize queries
 * with the handshake and cleanup. The local line is NULL until sent, the
 * remote line is empty until received. Both return NULL for NULL sessions
 * or forbidden I/O callback entry. */
DSSH_PUBLIC const char *dssh_transport_get_local_version(dssh_session sess) DSSH_ABI(dssh_transport_get_local_version);
DSSH_PUBLIC const char *dssh_transport_get_remote_version(dssh_session sess) DSSH_ABI(dssh_transport_get_remote_version);

/* Query negotiated algorithm names (NULL if not yet negotiated). */
DSSH_PUBLIC const char *dssh_transport_get_kex_name(dssh_session sess) DSSH_ABI(dssh_transport_get_kex_name);
DSSH_PUBLIC const char *dssh_transport_get_hostkey_name(dssh_session sess) DSSH_ABI(dssh_transport_get_hostkey_name);
/* Snapshot the latest negotiated selection for this wire direction.
 * Return NULL for a NULL session, unknown direction, forbidden I/O callback
 * entry or an unavailable selection. During rekey, a new selection can be
 * visible before its keys become active. Separate calls are separate snapshots.
 * Names are borrowed from process-lifetime registered definitions; callers
 * must coordinate handle use with session cleanup. */
DSSH_PUBLIC const char *dssh_transport_get_enc_name(dssh_session sess,
    enum dssh_direction direction) DSSH_ABI(dssh_transport_get_enc_name);
/* Returns "<implicit>" for an AEAD cipher with an implicit MAC. */
DSSH_PUBLIC const char *dssh_transport_get_mac_name(dssh_session sess,
    enum dssh_direction direction) DSSH_ABI(dssh_transport_get_mac_name);
DSSH_PUBLIC const char *dssh_transport_get_comp_name(dssh_session sess,
    enum dssh_direction direction) DSSH_ABI(dssh_transport_get_comp_name);

#ifdef __cplusplus
}
#endif

#endif   // ifndef DSSH_H
