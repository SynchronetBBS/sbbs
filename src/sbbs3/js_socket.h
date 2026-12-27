#ifndef JS_SOCKET_H
#define JS_SOCKET_H

#include "xp_tls.h"
#include "gen_defs.h"
#include "sbbs_api.h"
#include "sockwrap.h"
#include "multisock.h"

typedef struct
{
	SOCKET sock;
	BOOL external;      /* externally created, don't close */
	BOOL debug;
	BOOL nonblocking;
	BOOL is_connected;
	bool connect_pending; /* Main-thread-only: retain the descriptor until completion. */
	BOOL network_byte_order;
	int last_error;
	char last_error_str[SOCKET_STRERROR_BUFLEN];
	int type;
	union xp_sockaddr remote_addr;
	xp_tls_t tls;
	struct js_tls_options *tls_options; /* Owned for JS-initiated handshakes. */
	BOOL tls_server;
	bool tls_preparing; /* Reading script-provided handshake options. */
	char *hostname;
	char *tls_trust;
	struct xpms_set *set;
	bool set_owned;     /* ListeningSocket created the set: closing destroys it */
	size_t unflushed;
	uint16_t local_port;
	js_callback_t *js_cb;
	int tls_minver;
	unsigned tls_policy_fields[2];
	struct xp_tls_policy tls_policy[2]; /* client, server */
	JSObject *tls_psk;
	bool tls_nameverify;
	bool tls_disable_certverify;
	bool tls_clientauth;
	bool tls_enhanced_certcheck;
	struct js_socket_tls_pending *tls_pending;
} js_socket_private_t;

/* Written to js_event_connect.sv[1] by the asynchronous connect thread */
struct js_connect_result {
	int error;		/* 0 on success */
	BOOL gai;		/* error is a getaddrinfo() result, not a socket error */
};

/* Collect completion; false suppresses a closed/discarded socket's callback. */
bool js_socket_finish_connect(JSContext *cx, struct js_event_list *event, bool discard);

bool js_socket_tls_readable(js_socket_private_t* p);
bool js_socket_tls_flush_pending(js_socket_private_t* p);
void js_socket_drain_tls_workers(JSRuntime *runtime);
void js_socket_cancel_tls(JSContext *cx, JSObject *obj);
JSBool js_socket_finish_tls(JSContext *cx, JSObject *obj);

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

#endif
