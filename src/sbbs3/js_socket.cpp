/* Synchronet JavaScript "Socket" Object */

/****************************************************************************
 * @format.tab-size 4		(Plain Text/Source Code File Header)			*
 * @format.use-tabs true	(see http://www.synchro.net/ptsc_hdr.html)		*
 *																			*
 * Copyright Rob Swindell - http://www.synchro.net/copyright.html			*
 *																			*
 * This program is free software; you can redistribute it and/or			*
 * modify it under the terms of the GNU General Public License				*
 * as published by the Free Software Foundation; either version 2			*
 * of the License, or (at your option) any later version.					*
 * See the GNU General Public License for more details: gpl.txt or			*
 * http://www.fsf.org/copyleft/gpl.html										*
 *																			*
 * For Synchronet coding style and modification guidelines, see				*
 * http://www.synchro.net/source.html										*
 *																			*
 * Note: If this box doesn't appear square, then you need to fix your tabs.	*
 ****************************************************************************/

#include "sbbs_api.h"
#include "jsdocreg.h"

#ifdef BUILD_JSDOCS
static const char js_connsocket_desc[] = "Class used for outgoing TCP/IP socket communications";
static const char js_connsocket_desc_ctor[] = "To create a new ConnectedSocket object: `load('sockdefs.js'); var s = new "
	                           "ConnectedSocket(`*`hostname`*`, `*`port`*`, {domain:`*`domain`*`, proto:`*`proto`*` "
	                           ",type:`*`type`*`, protocol:`*`protocol`*`, timeout:`*`timeout`*`, bindport:`*`port`*`, "
	                           "bindaddrs:`*`bindaddrs`*`})`\\\nwhere *domain* (optional) = `PF_UNSPEC` (default) for "
	                           "IPv4 or IPv6, `PF_INET` for IPv4, or `PF_INET6` for IPv6\\\n"
	                           "*proto* (optional) = `IPPROTO_IP` (default)\\\n"
	                           "*type* (optional) = `SOCK_STREAM` for TCP (default) or `SOCK_DGRAM` for UDP\\\n"
	                           "*protocol* (optional) = the name of the protocol or service the socket is to be used "
	                           "for\\\n*timeout* (optional) = 10 (default) the number of seconds to wait for each "
	                           "connect() call to complete.\\\n*bindport* (optional) = the name or number of the source "
	                           "port to bind to\\\n*bindaddrs* (optional) = the name or number of the source addresses to "
	                           "bind to.  The first of each IPv4 or IPv6 type is used for that family.";
static const char js_listensocket_desc[] = "Class used for incoming TCP/IP socket communications";
static const char js_listensocket_desc_ctor[] = "To create a new ListeningSocket object: `load('sockdefs.js'); var s = new "
	                           "ListeningSocket(`*`interface`*`, `*`port`*` ,`*`protocol`*`, {domain:`*`domain`*`, "
	                           "type:`*`type`*`, proto:`*`proto`*`, retry_count:`*`retry_count`*`, "
	                           "retry_delay:`*`retry_delay`*`})`\\\nwhere *interface* = A array or strings or a single "
	                           "string of hostnames or address optionally including a :port suffix\\\n"
	                           "*port* = a port to use when the interface doesn't specify one\\\n"
	                           "*protocol* = protocol name, used for socket options and logging.\\\n"
	                           "*domain* (optional) = `PF_UNSPEC` (default) for IPv4 or IPv6, `AF_INET` for IPv4, or "
	                           "`AF_INET6` for IPv6\\\n*proto* (optional) = `IPPROTO_IP` (default)\\\n"
	                           "*type* (optional) = `SOCK_STREAM` for TCP (default) or `SOCK_DGRAM` for UDP\\\n"
	                           "*retry_count* (optional) = `0` (default) number of times to retry binding\\\n"
	                           "and *retry_delay* (optional) = `15` (default) seconds to wait before a retry";
static const char js_socket_desc[] = "Class used for TCP/IP socket communications";
static const char js_socket_desc_ctor[] = "To create a new Socket object: `load('sockdefs.js'); var s = new Socket(`*`type`*`, "
	                           "`*`protocol`*` ,`*`ipv6`*`=false)`\\\nwhere *type* = `SOCK_STREAM` for TCP (default) or "
	                           "`SOCK_DGRAM` for UDP\\\nand *protocol* (optional) = the name of the protocol or service "
	                           "the socket is to be used for\\\nThe arguments are matched by type and may be given in any "
	                           "order.\\\nTo create a socket from an existing socket descriptor: "
	                           "`var s = new Socket(true, `*`descriptor`*`)`\\\n"
	                           "where *descriptor* is the numerical value of an existing valid socket descriptor";
#endif
#include "js_socket.h"
#include "tls_policy.h"
#include "js_request.h"
#include "multisock.h"
#include "tls_credentials.h"
#include "xp_ca_file.h"
#include <condition_variable>
#include <mutex>
#include <new>


#ifdef JAVASCRIPT

static int js_socket_flush(js_socket_private_t *p, bool wait = false);
static void js_socket_tls_release(struct js_socket_tls_pending *pending);
static void do_js_close(JSContext *cx, js_socket_private_t *p, bool finalize);
void sock_close_cb(SOCKET sock, void *cb_data);
static bool js_DefineSocketOptionsArray(JSContext *cx, JSObject *obj, int type);
static JSBool js_accept(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_bind(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_close(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_connect(JSContext *cx, uintN argc, jsval *arglist);
static void js_finalize_socket(JSContext *cx, JSObject *obj);
static JSBool js_ioctlsocket(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_listen(JSContext *cx, uintN argc, jsval *arglist);
static js_callback_t * js_get_callback(JSContext *cx);
static js_callback_t * js_find_callback(JSContext *cx);
static JSBool js_getsockopt(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_peek(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_poll(JSContext *cx, uintN argc, jsval *arglist);
static ushort js_port(JSContext* cx, jsval val, int type);
static JSBool js_recv(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_recvbin(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_recvfrom(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_recvline(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_send(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_sendbin(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_sendfile(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_sendline(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_sendto(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_setsockopt(JSContext *cx, uintN argc, jsval *arglist);
static int js_sock_read_check(js_socket_private_t *p, time_t start, int32 timeout, int i);
static JSBool js_socket_constructor(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_socket_enumerate(JSContext *cx, JSObject *obj);
static bool js_socket_peek_byte(js_socket_private_t *p);
static JSBool js_socket_get(JSContext *cx, JSObject *obj, jsid id, jsval *vp);
static int js_socket_recv(js_socket_private_t *p, void *buf, int len, int flags, int timeout);
static JSBool js_socket_resolve(JSContext *cx, JSObject *obj, jsid id);
static off_t js_socket_sendfilesocket(js_socket_private_t *p, int file);
static ssize_t js_socket_sendsocket(js_socket_private_t *p, const void *msg, size_t len, int flush);
static JSBool js_socket_set(JSContext *cx, JSObject *obj, jsid id, JSBool strict, jsval *vp);
static JSBool js_install_event(JSContext *cx, uintN argc, jsval *arglist, bool once);
static JSBool js_on(JSContext *cx, uintN argc, jsval *arglist);
static JSBool js_once(JSContext *cx, uintN argc, jsval *arglist);

static void store_socket_error(js_socket_private_t* p, int error_num, const char* error_str)
{
	p->last_error = error_num;
	if (error_str != NULL)
		strlcpy(p->last_error_str, error_str, sizeof p->last_error_str);
	else
		socket_strerror(error_num, p->last_error_str, sizeof p->last_error_str);
}

typedef int (*lprintf_fn)(int level, const char* fmt, ...);

// The script host's logger (e.g. the mail server's), or the terminal server's if the host set none
static lprintf_fn cb_lprintf(js_callback_t *cb)
{
	if (cb != NULL && cb->lprintf != NULL)
		return cb->lprintf;
	return lprintf;
}

static lprintf_fn sock_lprintf(js_socket_private_t *p)
{
	return cb_lprintf(p == NULL ? NULL : p->js_cb);
}

struct js_tls_psk {
	char *identity;
	size_t identity_len;
	char *key;
	size_t key_len;
};

struct js_tls_options {
	xp_tls_policy policy;
	xp_tls_server_config server;
	xp_tls_client_config client;
	char *hostname;
	char *trust_file;
	bool server_mode;
	bool client_auth;
	js_tls_psk *psks;
	size_t count;
};

static void free_tls_options(js_tls_options *options)
{
	if (!options)
		return;
	for (size_t i = 0; i < options->count; ++i) {
		js_tls_psk *entry = &options->psks[i];
		free(entry->identity);
		if (entry->key)
			xp_ca_scrub_memory(entry->key, entry->key_len);
		free(entry->key);
	}
	free(options->psks);
	free(options->hostname);
	free(options->trust_file);
	free(options);
}

/* The worker owns the descriptor and session until completion. close() only
 * shuts down its descriptor to interrupt a handshake. The two
 * references also keep shutdown/GC independent of the worker's lifetime. */
struct js_socket_tls_pending {
	pthread_mutex_t mutex;
	unsigned refs;
	SOCKET sock;
	SOCKET notify;
	int status;
	bool cancelled;
	lprintf_fn logger;
	scfg_t *cfg; // Owned snapshot used to load the local identity.
	js_tls_options *tls_options;
	xp_tls_t tls;
	char error[256];
};

static void js_socket_tls_release(js_socket_tls_pending *pending)
{
	pthread_mutex_lock(&pending->mutex);
	bool last = --pending->refs == 0;
	pthread_mutex_unlock(&pending->mutex);
	if (!last)
		return;
	xp_tls_close(pending->tls, false);
	free_tls_options(pending->tls_options);
	if (pending->cfg)
		xp_ca_scrub_memory(pending->cfg->sys_pass, sizeof pending->cfg->sys_pass);
	free(pending->cfg);
	if (pending->sock != INVALID_SOCKET)
		close_socket(pending->sock);
	closesocket(pending->notify);
	pthread_mutex_destroy(&pending->mutex);
	free(pending);
}

/* The registry keeps a worker visible to its runtime until native cleanup
 * finishes, even if close() or GC has already discarded the JS event. */
struct tls_worker {
	JSRuntime *runtime;
	js_socket_tls_pending *pending;
	tls_worker *next;
};
static std::mutex tls_workers_mutex;
static std::condition_variable tls_workers_changed;
static tls_worker *tls_workers;

static tls_worker *js_socket_register_tls_worker(JSRuntime *runtime, js_socket_tls_pending *pending)
{
	std::lock_guard<std::mutex> lock(tls_workers_mutex);
	auto *worker = new(std::nothrow) tls_worker{runtime, pending, tls_workers};
	if (worker)
		tls_workers = worker;
	return worker;
}

static void js_socket_complete_tls_worker(tls_worker *worker)
{
	js_socket_tls_pending *pending;
	{
		std::lock_guard<std::mutex> lock(tls_workers_mutex);
		pending = worker->pending;
		worker->pending = nullptr;
	}
	js_socket_tls_release(pending);
	{
		std::lock_guard<std::mutex> lock(tls_workers_mutex);
		tls_worker **entry = &tls_workers;
		while (*entry != worker)
			entry = &(*entry)->next;
		*entry = worker->next;
		delete worker;
		tls_workers_changed.notify_all();
	}
}

void js_socket_drain_tls_workers(JSRuntime *runtime)
{
	std::unique_lock<std::mutex> lock(tls_workers_mutex);
	for (tls_worker *w = tls_workers; w; w = w->next) {
		if (w->runtime != runtime || !w->pending)
			continue;
		pthread_mutex_lock(&w->pending->mutex);
		w->pending->cancelled = true;
		if (w->pending->sock != INVALID_SOCKET)
			shutdown(w->pending->sock, SHUT_RDWR);
		pthread_mutex_unlock(&w->pending->mutex);
	}
	tls_workers_changed.wait(lock, [runtime]() {
		for (tls_worker *w = tls_workers; w; w = w->next)
			if (w->runtime == runtime)
				return false;
		return true;
	});
}

static void js_socket_cancel_tls_private(js_socket_private_t *p)
{
	if (!p || !p->tls_pending)
		return;
	js_socket_tls_pending *pending = p->tls_pending;
	p->tls_pending = NULL;
	pthread_mutex_lock(&pending->mutex);
	pending->cancelled = true;
	shutdown(pending->sock, SHUT_RDWR);
	pthread_mutex_unlock(&pending->mutex);
	js_socket_tls_release(pending);
}

void js_socket_cancel_tls(JSContext *cx, JSObject *obj)
{
	js_socket_cancel_tls_private((js_socket_private_t *)JS_GetPrivate(cx, obj));
}

static int js_socket_flush(js_socket_private_t *p, bool wait)
{
	if (!p->unflushed)
		return XP_TLS_OK;
	int status = xp_tls_flush_timeout(p->tls, p->nonblocking && !wait ? 0 : 30000);
	if (status != XP_TLS_TIMEOUT)
		p->unflushed = 0;
	if (status < 0)
		store_socket_error(p, status, xp_tls_errstr(p->tls));
	else if (status == XP_TLS_TIMEOUT && (wait || !p->nonblocking))
		store_socket_error(p, ETIMEDOUT, NULL);
	return status;
}

/* Retries the output that a non-blocking TLS send left in the session; true while some remains.
 * The event loop calls this only for sockets with a read event: a script that sends on a
 * non-blocking TLS socket without one keeps the remainder until its next send.
 * close() does not wait for it either: whatever a stalled peer has not taken is discarded. */
bool js_socket_tls_flush_pending(js_socket_private_t* p)
{
	if (p == NULL || !p->tls || !p->nonblocking || p->unflushed == 0)
		return false;
	if (!socket_writable(p->sock, 0))
		return true;
	return js_socket_flush(p) == XP_TLS_TIMEOUT;
}

static void
remove_js_socket_event(JSContext *cx, js_callback_t *cb, SOCKET sock)
{
	struct js_event_list *ev;
	struct js_event_list *nev;

	if (!cb->events_supported) {
		return;
	}

	for (ev = cb->events; ev; ev = nev) {
		nev = ev->next;
		if (ev->type == JS_EVENT_SOCKET_READABLE || ev->type == JS_EVENT_SOCKET_READABLE_ONCE
		    || ev->type == JS_EVENT_SOCKET_WRITABLE || ev->type == JS_EVENT_SOCKET_WRITABLE_ONCE) {
			if (ev->data.sock == sock) {
				if (ev->next)
					ev->next->prev = ev->prev;
				if (ev->prev)
					ev->prev->next = ev->next;
				else
					cb->events = ev->next;
				JS_RemoveObjectRoot(cx, &ev->cx);
				JS_RemoveObjectRoot(cx, &ev->cbobj);
				free(ev);
			}
		}
		else if (ev->type == JS_EVENT_SOCKET_TLS) {
			if (ev->data.connect.sock == sock) {
				if (ev->next)
					ev->next->prev = ev->prev;
				if (ev->prev)
					ev->prev->next = ev->next;
				else
					cb->events = ev->next;
				closesocket(ev->data.connect.sv[0]);
				JS_RemoveObjectRoot(cx, &ev->cx);
				JS_RemoveObjectRoot(cx, &ev->cbobj);
				free(ev);
			}
		}
	}
}

static void do_js_close(JSContext *cx, js_socket_private_t *p, bool finalize)
{
	size_t i;

	if (p->tls_pending) {
		// coverity[MISSING_LOCK:SUPPRESS] only this (the JS) thread writes sock
		SOCKET sock = p->tls_pending->sock;
		// Cancellation precedes closing the notification endpoint.
		js_socket_cancel_tls_private(p);
		if (p->js_cb)
			remove_js_socket_event(cx, p->js_cb, sock);
	}
	if (p->tls_options) {
		xp_tls_close(p->tls, false);
		free_tls_options(p->tls_options);
		p->tls_options = nullptr;
	}
	p->tls = nullptr;
	p->unflushed = 0;

	// Delete any event handlers for the socket
	if (p->js_cb) {
		if (p->set) {
			for (i = 0; i < p->set->sock_count; i++) {
				if (p->set->socks[i].sock != INVALID_SOCKET)
					remove_js_socket_event(cx, p->js_cb, p->set->socks[i].sock);
			}
		}
		else {
			if (p->sock != INVALID_SOCKET)
				remove_js_socket_event(cx, p->js_cb, p->sock);
		}
	}

	/* A ListeningSocket's listeners are its set's; it has no p->sock to close.
	 * A set the host shares with the script (server.socket) is the host's. */
	if (p->set != NULL && p->set_owned) {
		xpms_destroy(p->set, sock_close_cb, NULL);
		p->set = NULL;
	}

	if (p->connect_pending) {
		/* The connect worker still uses the descriptor saved in its event.
		 * JS close() is immediate; the event collector performs native close. */
		p->sock = INVALID_SOCKET;
		p->is_connected = false;
		return;
	}
	if (p->sock == INVALID_SOCKET) {
		p->is_connected = false;
		return;
	}
	if (p->external == false) {
		close_socket(p->sock);
		store_socket_error(p, SOCKET_ERRNO, NULL);
	}
	else {
		if (!finalize)
			shutdown(p->sock, SHUT_RDWR);
	}

	// This is a lie for external sockets... don't tell anyone.
	p->sock = INVALID_SOCKET;
	p->is_connected = false;
}

static bool js_socket_peek_byte(js_socket_private_t *p)
{
	char byte;
	size_t copied;
	return xp_tls_peek_timeout(p->tls, &byte, 1, &copied, 0) == XP_TLS_OK && copied == 1;
}

bool js_socket_tls_readable(js_socket_private_t* p)
{
	return p && p->tls && xp_tls_has_pending(p->tls);
}

/* Has the script this socket belongs to been told to terminate (e.g. a server shutdown)? */
static bool js_socket_terminated(js_socket_private_t *p)
{
	return p->js_cb != NULL && p->js_cb->terminated != NULL && *p->js_cb->terminated;
}

/* Like socket_readable(sock, timeout * 1000), but gives up early if the script is terminated (#1255) */
static bool js_socket_readable(js_socket_private_t *p, int timeout)
{
	time_t start = time(NULL);

	do {
		if (js_socket_terminated(p))
			return false;
		if (socket_readable(p->sock, timeout > 0 ? 1000 : 0))
			return true;
	} while (timeout > 0 && time(NULL) - start < timeout);
	return false;
}

static int js_socket_recv(js_socket_private_t *p, void *buf, int len, int flags, int timeout)
{
	int       total = 0;
	int       ret;
	time_t    now = time(NULL);
	int       status;

	if (len < 0)
		return -1;
	if (len == 0)
		return total;
	do {
		if (p->tls) {
			size_t n = 0;
			int64_t seconds = (int64_t)timeout - (time(NULL) - now);
			int ms = 0;
			if (!p->nonblocking && seconds > 0)
				ms = (int)(seconds > 300 ? 300 : seconds) * 1000;
			status = (flags & MSG_PEEK) ? xp_tls_peek_timeout(p->tls, buf, len, &n, ms)
			                            : xp_tls_pop_timeout(p->tls, buf, len, &n, ms);
			if (status == XP_TLS_OK) {
				if (n > static_cast<size_t>(len))
					return total ? total : -1;
				ret = static_cast<int>(n);
			}
			else if (status == XP_TLS_TIMEOUT) {
				store_socket_error(p, status, "TLS receive timed out");
				return total;
			}
			else {
				store_socket_error(p, status, status == XP_TLS_ERR_CLOSED ? "TLS connection closed" : xp_tls_errstr(p->tls));
				p->is_connected = false;
				return total ? total : -1;
			}
		}
		else {
			if (p->sock == INVALID_SOCKET)
				return total ? total : -1;
			if (!js_socket_readable(p, timeout))
				return total;
			auto received = recv(p->sock, static_cast<char *>(buf), len, flags);
			if (received < 0 || received > len)
				return total ? total : -1;
			ret = static_cast<int>(received);
		}
		// Each read is bounded by the remaining part of the original int length.
		total += ret;
		if ((!(flags & MSG_WAITALL)) || p->nonblocking)
			// coverity[INTEGER_OVERFLOW:SUPPRESS] total never exceeds the original len
			return total;
		if (ret == len)
			return total;
		len -= ret;
		buf = ((uint8_t *)buf) + ret;

		if (!socket_check(p->sock, NULL, NULL, 0)) {
			if (total > 0)
				return total;
			return -1;
		}
		if (time(NULL) - now >= timeout)
			return total;
	} while (len);
	return total;
}

static ssize_t js_socket_sendsocket(js_socket_private_t *p, const void *msg, size_t len, int flush)
{
	ssize_t total = 0;

	if (p->tls) {
		int timeout = p->nonblocking ? 0 : 30000;
		while (len > 0) {
			size_t n = 0;
			int ret = xp_tls_push_timeout(p->tls, msg, len, &n, timeout);
			if (ret == XP_TLS_TIMEOUT)
				return total;
			if (ret != XP_TLS_OK || !n) {
				store_socket_error(p, ret < 0 ? ret : XP_TLS_ERR, xp_tls_errstr(p->tls));
				return total ? total : -1;
			}
			total += n;
			len -= n;
			msg = static_cast<const char *>(msg) + n;
			p->unflushed += n;
			if (p->nonblocking)
				break;
		}
		if (flush && js_socket_flush(p) < 0 && !total)
			return -1;
		return total;
	}
	ssize_t ret = sendsocket(p->sock, static_cast<const char *>(msg), len);
	if (ret == SOCKET_ERROR) {
		int error = SOCKET_ERRNO;
		if (error == EWOULDBLOCK || error == EAGAIN)
			return 0;
		store_socket_error(p, error, NULL);
	}
	return ret;
}

static off_t js_socket_sendfilesocket(js_socket_private_t *p, int file)
{
	char  buf[1024 * 16];
	off_t total = 0;

	for (;;) {
		ssize_t rd = read(file, buf, sizeof(buf));
		if (rd < 0) {
			store_socket_error(p, errno, NULL);
			return -1;
		}
		if (rd == 0)
			break;
		ssize_t sent = 0;
		uint64_t deadline = xp_timer64() + 30000;
		while (sent < rd) {
			ssize_t wr = js_socket_sendsocket(p, buf + sent, rd - sent, false);
			if (wr < 0)
				return -1;
			if (wr == 0) {
				if (js_socket_terminated(p) || xp_timer64() >= deadline) {
					store_socket_error(p, ETIMEDOUT, NULL);
					return -1;
				}
				// TLS may still have data in its own output queue.
				if (socket_writable(p->sock, 100))
					SLEEP(1);
				continue;
			}
			sent += wr;
			deadline = xp_timer64() + 30000;
		}
		total += rd;
	}

	if (p->tls && js_socket_flush(p, true) != XP_TLS_OK)
		return -1;
	return total;
}

static void dbprintf(bool error, js_socket_private_t* p, const char* fmt, ...)
{
	va_list argptr;
	char    sbuf[1024];

	if (p == NULL || (!p->debug /*&& !error */))
		return;

	va_start(argptr, fmt);
	vsnprintf(sbuf, sizeof(sbuf), fmt, argptr);
	sbuf[sizeof(sbuf) - 1] = 0;
	va_end(argptr);
	sock_lprintf(p)(LOG_DEBUG, "%04d Socket %s%s", p->sock, error ? "ERROR: ":"", sbuf);
}

/* Socket Destructor */

static void js_finalize_socket(JSContext *cx, JSObject *obj)
{
	js_socket_private_t* p;

	if ((p = (js_socket_private_t*)JS_GetPrivate(cx, obj)) == NULL)
		return;

	if (p->tls_psk)
		JS_RemoveObjectRoot(cx, &p->tls_psk);

	do_js_close(cx, p, true);

	free(p->hostname);
	free(p->tls_trust);
	free(p);

	JS_SetPrivate(cx, obj, NULL);
}


/* Socket Object Methods */

extern JSClass js_socket_class;
static JSBool
js_close(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	js_socket_private_t* p;
	jsrefcount           rc;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	do_js_close(cx, p, false);
	dbprintf(false, p, "closed");
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static ushort js_port(JSContext* cx, jsval val, int type)
{
	char*           cp;
	JSString*       str;
	int32           i = 0;
	struct servent* serv;
	jsrefcount      rc;

	if (JSVAL_IS_NUMBER(val)) {
		JS_ValueToInt32(cx, val, &i);
		return (ushort)i;
	}
	if (JSVAL_IS_STRING(val)) {
		str = JS_ValueToString(cx, val);
		JSSTRING_TO_ASTRING(cx, str, cp, 16, NULL);
		if (cp != NULL) {
			if (IS_DIGIT(*cp))
				return (ushort)strtol(cp, NULL, 0);
			rc = JS_SUSPENDREQUEST(cx);
			serv = getservbyname(cp, type == SOCK_STREAM ? "tcp":"udp");
			JS_RESUMEREQUEST(cx, rc);
			if (serv != NULL)
				return htons(serv->s_port);
		}
	}
	return 0;
}

SOCKET js_socket(JSContext *cx, jsval val)
{
	void*    vp;
	JSClass* cl;
	SOCKET   sock = INVALID_SOCKET;

	if (JSVAL_IS_OBJECT(val) && !JSVAL_IS_NULL(val) && (cl = JS_GetClass(cx, JSVAL_TO_OBJECT(val))) != NULL) {
		if (cl->flags & JSCLASS_HAS_PRIVATE)
			if ((vp = JS_GetInstancePrivate(cx, JSVAL_TO_OBJECT(val), &js_socket_class, NULL)) != NULL)
				sock = *(SOCKET*)vp;
	} else if (!JSVAL_NULL_OR_VOID(val)) {
		int32 i;
		if (JS_ValueToInt32(cx, val, &i))
			sock = i;
	}

	return sock;
}

#ifdef PREFER_POLL
size_t js_socket_numsocks(JSContext *cx, jsval val)
{
	js_socket_private_t *p;
	JSClass*             cl;
	SOCKET               sock = INVALID_SOCKET;
	size_t               i;
	int32_t              intval;
	size_t               ret = 0;

	if (JSVAL_IS_OBJECT(val) && !JSVAL_IS_NULL(val) && (cl = JS_GetClass(cx, JSVAL_TO_OBJECT(val))) != NULL) {
		if (cl->flags & JSCLASS_HAS_PRIVATE) {
			if ((p = (js_socket_private_t *)JS_GetInstancePrivate(cx, JSVAL_TO_OBJECT(val), &js_socket_class, NULL)) != NULL) {
				if (p->set) {
					for (i = 0; i < p->set->sock_count; i++) {
						if (p->set->socks[i].sock == INVALID_SOCKET)
							continue;
						ret++;
					}
				}
				else {
					sock = p->sock;
					if (sock != INVALID_SOCKET)
						ret = 1;
				}
			}
		}
	} else if (!JSVAL_NULL_OR_VOID(val)) {
		if (JS_ValueToInt32(cx, val, &intval)) {
			if (intval != INVALID_SOCKET)
				ret = 1;
		}
	}
	return ret;
}

size_t js_socket_add(JSContext *cx, jsval val, struct pollfd *fds, short events)
{
	js_socket_private_t *p;
	JSClass*             cl;
	SOCKET               sock = INVALID_SOCKET;
	size_t               i;
	int32_t              intval;
	size_t               ret = 0;

	if (JSVAL_IS_OBJECT(val) && !JSVAL_IS_NULL(val) && (cl = JS_GetClass(cx, JSVAL_TO_OBJECT(val))) != NULL) {
		if (cl->flags & JSCLASS_HAS_PRIVATE) {
			if ((p = (js_socket_private_t *)JS_GetInstancePrivate(cx, JSVAL_TO_OBJECT(val), &js_socket_class, NULL)) != NULL) {
				if (p->set) {
					for (i = 0; i < p->set->sock_count; i++) {
						if (p->set->socks[i].sock == INVALID_SOCKET)
							continue;
						fds[ret].events = events;
						fds[ret++].fd = p->set->socks[i].sock;
					}
				}
				else {
					sock = p->sock;
					if (sock != INVALID_SOCKET) {
						fds[ret].events = events;
						fds[ret++].fd = sock;
					}
				}
			}
		}
	} else if (!JSVAL_NULL_OR_VOID(val)) {
		if (JS_ValueToInt32(cx, val, &intval)) {
			sock = intval;
			if (sock != INVALID_SOCKET) {
				fds[ret].events = events;
				fds[ret++].fd = sock;
			}
		}
	}
	return ret;
}
#else
SOCKET js_socket_add(JSContext *cx, jsval val, fd_set *fds)
{
	js_socket_private_t *p;
	JSClass*             cl;
	SOCKET               sock = INVALID_SOCKET;
	size_t               i;
	int32_t              intval;

	if (JSVAL_IS_OBJECT(val) && !JSVAL_IS_NULL(val) && (cl = JS_GetClass(cx, JSVAL_TO_OBJECT(val))) != NULL) {
		if (cl->flags & JSCLASS_HAS_PRIVATE) {
			if ((p = (js_socket_private_t *)JS_GetInstancePrivate(cx, JSVAL_TO_OBJECT(val), &js_socket_class, NULL)) != NULL) {
				if (p->set) {
					for (i = 0; i < p->set->sock_count; i++) {
						if (p->set->socks[i].sock == INVALID_SOCKET)
							continue;
						FD_SET(p->set->socks[i].sock, fds);
						if (p->set->socks[i].sock > sock)
							sock = p->set->socks[i].sock;
					}
				}
				else {
					sock = p->sock;
					if (sock != INVALID_SOCKET)
						FD_SET(p->sock, fds);
				}
			}
		}
	} else if (!JSVAL_NULL_OR_VOID(val)) {
		if (JS_ValueToInt32(cx, val, &intval)) {
			sock = intval;
			FD_SET(sock, fds);
		}
	}
	return sock;
}

bool js_socket_isset(JSContext *cx, jsval val, fd_set *fds)
{
	js_socket_private_t *p;
	JSClass*             cl;
	size_t               i;
	int                  intval;

	if (JSVAL_IS_OBJECT(val) && !JSVAL_IS_NULL(val) && (cl = JS_GetClass(cx, JSVAL_TO_OBJECT(val))) != NULL) {
		if (cl->flags & JSCLASS_HAS_PRIVATE) {
			if ((p = (js_socket_private_t *)JS_GetInstancePrivate(cx, JSVAL_TO_OBJECT(val), &js_socket_class, NULL)) != NULL) {
				if (p->set) {
					for (i = 0; i < p->set->sock_count; i++) {
						if (p->set->socks[i].sock == INVALID_SOCKET)
							continue;
						if (FD_ISSET(p->set->socks[i].sock, fds))
							return true;
					}
				}
				else {
					if (p->sock == INVALID_SOCKET)
						return true;
					else {
						if (FD_ISSET(p->sock, fds))
							return true;
					}
				}
			}
		}
	} else if (!JSVAL_NULL_OR_VOID(val)) {
		if (JS_ValueToInt32(cx, val, &intval)) {
			if (FD_ISSET(intval, fds))
				return true;
		}
	}
	return false;
}

void js_timeval(JSContext* cx, jsval val, struct timeval* tv)
{
	jsdouble jsd;

	if (JSVAL_IS_INT(val))
		tv->tv_sec = JSVAL_TO_INT(val);
	else if (JSVAL_IS_DOUBLE(val)) {
		if (JS_ValueToNumber(cx, val, &jsd)) {
			tv->tv_sec = (int)jsd;
			tv->tv_usec = (int)(jsd * 1000000.0) % 1000000;
		}
	}
}
#endif

int js_polltimeout(JSContext* cx, jsval val)
{
	jsdouble jsd;

	if (JSVAL_IS_INT(val))
		return JSVAL_TO_INT(val) * 1000;

	if (JSVAL_IS_DOUBLE(val)) {
		if (JS_ValueToNumber(cx, val, &jsd))
			return (int)(jsd * 1000);
	}

	return 0;
}

static JSBool
js_bind(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	js_socket_private_t* p;
	ushort               port = 0;
	union xp_sockaddr    addr;
	jsrefcount           rc;
	char *               cstr = NULL;
	char                 portstr[6];
	struct addrinfo      hints, *res, *tres;
	int                  ret;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	memset(&addr, 0, sizeof(addr));
	memset(&hints, 0, sizeof(hints));

	if (argc)
		port = js_port(cx, argv[0], p->type);
	if (argc > 1 && !JSVAL_NULL_OR_VOID(argv[1])) {
		JSVALUE_TO_ASTRING(cx, argv[1], cstr, INET6_ADDRSTRLEN, NULL);
	}

	hints.ai_flags = AI_ADDRCONFIG | AI_NUMERICHOST | AI_NUMERICSERV | AI_PASSIVE;
	hints.ai_socktype = p->type;

	/* We need servname to be non-NULL so we can use a NULL hostname */
	snprintf(portstr, sizeof(portstr), "%hu", port);

	rc = JS_SUSPENDREQUEST(cx);
	if ((ret = getaddrinfo(cstr, portstr, &hints, &res)) != 0) {
		JS_RESUMEREQUEST(cx, rc);
		dbprintf(true, p, "getaddrinfo(%s, %s) failed with error %d", cstr, portstr, ret);
		store_socket_error(p, ret, gai_strerror(ret));
		return JS_TRUE;
	}
	for (tres = res; tres; tres = tres->ai_next) {
		if (bind(p->sock, tres->ai_addr, tres->ai_addrlen) != 0) {
			if (tres->ai_next == NULL) {
				store_socket_error(p, SOCKET_ERRNO, NULL);
				dbprintf(true, p, "bind failed with error %d", SOCKET_ERRNO);
				freeaddrinfo(res);
				JS_RESUMEREQUEST(cx, rc);
				return JS_TRUE;
			}
		}
		else
			break;
	}
	freeaddrinfo(res);

	dbprintf(false, p, "bound to port %u", port);
	JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_listen(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	js_socket_private_t* p;
	int32                backlog = 1;
	jsrefcount           rc;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &backlog))
			return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	if (listen(p->sock, backlog) != 0) {
		store_socket_error(p, SOCKET_ERRNO, NULL);
		dbprintf(true, p, "listen failed with error %d", SOCKET_ERRNO);
		JS_SET_RVAL(cx, arglist, JSVAL_FALSE);
		JS_RESUMEREQUEST(cx, rc);
		return JS_TRUE;
	}

	dbprintf(false, p, "listening, backlog=%d", backlog);
	JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_accept(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	js_socket_private_t* p;
	js_socket_private_t* new_p;
	JSObject*            sockobj;
	SOCKET               new_socket;
	socklen_t            addrlen;
	jsrefcount           rc;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	addrlen = sizeof(p->remote_addr);

	rc = JS_SUSPENDREQUEST(cx);
	if (p->set) {
		if ((new_socket = xpms_accept(p->set, &(p->remote_addr), &addrlen, XPMS_FOREVER, XPMS_FLAGS_NONE, NULL)) == INVALID_SOCKET) {
			store_socket_error(p, SOCKET_ERRNO, NULL);
			dbprintf(true, p, "accept failed with error %d", SOCKET_ERRNO);
			JS_RESUMEREQUEST(cx, rc);
			return JS_TRUE;
		}
		call_socket_open_callback(true);
	}
	else {
		if ((new_socket = accept_socket(p->sock, &(p->remote_addr), &addrlen)) == INVALID_SOCKET) {
			store_socket_error(p, SOCKET_ERRNO, NULL);
			dbprintf(true, p, "accept failed with error %d", SOCKET_ERRNO);
			JS_RESUMEREQUEST(cx, rc);
			return JS_TRUE;
		}
	}

	if ((sockobj = js_CreateSocketObject(cx, obj, "new_socket", new_socket, nullptr)) == NULL) {
		closesocket(new_socket);
		JS_RESUMEREQUEST(cx, rc);
		JS_ReportError(cx, "Error creating new socket object");
		return JS_FALSE;
	}
	if ((new_p = (js_socket_private_t*)JS_GetPrivate(cx, sockobj)) == NULL) {
		JS_RESUMEREQUEST(cx, rc);
		return JS_FALSE;
	}

	new_p->type = p->type;
	if (new_p->type == 0)
		new_p->type = SOCK_STREAM;
	new_p->debug = p->debug;
	new_p->nonblocking = p->nonblocking;
	new_p->external = false;      /* let destructor close socket */
	new_p->is_connected = true;

	dbprintf(false, p, "accepted connection");
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(sockobj));
	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

struct js_connect_event_args {
	SOCKET sv[2];
	SOCKET sock;
	int socktype;
	char *host;
	bool nonblocking;
	ushort port;
};

static void
set_socket_nonblocking(SOCKET sock, bool nonblocking)
{
#if defined(_WIN32)
	u_long val = nonblocking;
#else
	int    val = nonblocking;
#endif

	ioctlsocket(sock, FIONBIO, &val);
}

static void
js_connect_event_thread(void *args)
{
	struct js_connect_event_args *a = static_cast<js_connect_event_args *>(args);
	struct addrinfo               hints, *res = NULL, *cur;
	int                           result;
	struct js_connect_result      cr = {0, FALSE};

	SetThreadName("sbbs/jsConnect");
	memset(&hints, 0, sizeof(hints));
	hints.ai_socktype = a->socktype;
	hints.ai_flags = AI_ADDRCONFIG;
	result = getaddrinfo(a->host, NULL, &hints, &res);
	if (result != 0) {
		cr.error = result;
		cr.gai = TRUE;
		goto done;
	}
	/* always set to blocking here */
	set_socket_nonblocking(a->sock, false);
	result = SOCKET_ERROR;
	for (cur = res; cur != NULL; cur = cur->ai_next) {
		inet_setaddrport((xp_sockaddr *)cur->ai_addr, a->port);

		result = connect(a->sock, cur->ai_addr, cur->ai_addrlen);
		if (result == 0)
			break;
		cr.error = SOCKET_ERRNO;
	}
	if (result == 0)
		cr.error = 0;
	/* Restore original setting here */
	set_socket_nonblocking(a->sock, a->nonblocking);

done:
	send(a->sv[1], (char *)&cr, sizeof cr, 0);
	closesocket(a->sv[1]);
	if (res != NULL)
		freeaddrinfo(res);
	free(a->host);
	free(a);
}

/* Called only on the JS thread. The result/EOF acknowledges that the worker
 * has stopped using event->data.connect.sock, so it is now safe to close it.
 * During teardown this may wait for the system resolver/connect timeout. */
bool js_socket_finish_connect(JSContext *cx, struct js_event_list *event, bool discard)
{
	js_socket_private_t *p = (js_socket_private_t *)JS_GetPrivate(cx, event->cx);
	struct js_connect_result result;
	size_t received = 0;
	jsrefcount rc = JS_SUSPENDREQUEST(cx);
	while (received < sizeof result) {
		int rd = recv(event->data.connect.sv[0], (char *)&result + received, sizeof result - received, 0);
		if (rd == SOCKET_ERROR && SOCKET_ERRNO == EINTR)
			continue;
		if (rd <= 0 || (size_t)rd > sizeof result - received)
			break;
		received += rd;
	}
	closesocket(event->data.connect.sv[0]);
	JS_RESUMEREQUEST(cx, rc);
	if (!p)
		return false; // The event root normally guarantees its private data.
	p->connect_pending = false;
	bool closed = p->sock == INVALID_SOCKET;
	if (discard || closed) {
		rc = JS_SUSPENDREQUEST(cx);
		if (!p->external)
			close_socket(event->data.connect.sock);
		else if (closed)
			shutdown(event->data.connect.sock, SHUT_RDWR);
		JS_RESUMEREQUEST(cx, rc);
		p->sock = INVALID_SOCKET;
		p->is_connected = false;
		return false;
	}
	if (received != sizeof result) {
		result.error = ECONNABORTED;
		result.gai = FALSE;
	}
	p->is_connected = result.error == 0;
	if (p->is_connected) {
		socklen_t length = sizeof p->remote_addr;
		rc = JS_SUSPENDREQUEST(cx);
		if (getpeername(event->data.connect.sock, &p->remote_addr.addr, &length) == -1) {
			p->is_connected = false;
			result.error = SOCKET_ERRNO;
			result.gai = FALSE;
		}
		JS_RESUMEREQUEST(cx, rc);
	}
	if (!p->is_connected) {
		memset(&p->remote_addr, 0, sizeof p->remote_addr);
		p->remote_addr.addr.sa_family = AF_UNSPEC;
		store_socket_error(p, result.error, result.gai ? gai_strerror(result.error) : NULL);
	}
	return true;
}

static JSBool
js_connect_event(JSContext *cx, uintN argc, jsval *arglist, js_socket_private_t *p, ushort port, JSObject *obj)
{
	SOCKET                        sv[2];
	struct js_event_list *        ev;
	JSFunction *                  ecb;
	js_callback_t *               cb = js_get_callback(cx);
	struct js_connect_event_args *args;
	jsval *                       argv = JS_ARGV(cx, arglist);

	if (p->sock == INVALID_SOCKET) {
		JS_ReportError(cx, "invalid socket");
		return JS_FALSE;
	}

	if (cb == NULL) {
		return JS_FALSE;
	}

	if (!cb->events_supported) {
		JS_ReportError(cx, "events not supported");
		return JS_FALSE;
	}

	ecb = JS_ValueToFunction(cx, argv[2]);
	if (ecb == NULL) {
		return JS_FALSE;
	}

	// Create socket pair...
#ifdef _WIN32
	if (socketpair(AF_INET, SOCK_STREAM, 0, sv) == -1) {
#else
	if (socketpair(PF_UNIX, SOCK_STREAM, 0, sv) == -1) {
#endif
		JS_ReportError(cx, "Error %d creating socket pair", SOCKET_ERRNO);
		return JS_FALSE;
	}

	// Thread arguments
	args = static_cast<js_connect_event_args *>(malloc(sizeof(*args)));
	if (args == NULL) {
		JS_ReportError(cx, "error allocating %lu bytes", sizeof(*args));
		closesocket(sv[0]);
		closesocket(sv[1]);
		return JS_FALSE;
	}
	args->sv[0] = sv[0];
	args->sv[1] = sv[1];
	args->sock = p->sock;
	args->socktype = p->type;
	args->host = strdup(p->hostname);
	args->port = port;
	args->nonblocking = p->nonblocking;
	if (args->host == NULL) {
		JS_ReportError(cx, "error duplicating hostname");
		closesocket(sv[0]);
		closesocket(sv[1]);
		free(args);
		return JS_FALSE;
	}

	// Create event
	ev = static_cast<js_event_list *>(malloc(sizeof(*ev)));
	if (ev == NULL) {
		JS_ReportError(cx, "error allocating %lu bytes", sizeof(*ev));
		closesocket(sv[0]);
		closesocket(sv[1]);
		free(args->host);
		free(args);
		return JS_FALSE;
	}
	ev->prev = NULL;
	ev->next = cb->events;
	if (ev->next)
		ev->next->prev = ev;
	ev->type = JS_EVENT_SOCKET_CONNECT;
	ev->cx = obj;
	JS_AddObjectRoot(cx, &ev->cx);
	ev->cb = ecb;
	ev->cbobj = JSVAL_TO_OBJECT(argv[2]);
	JS_AddObjectRoot(cx, &ev->cbobj);
	ev->data.connect.sv[0] = sv[0];
	ev->data.connect.sv[1] = sv[1];
	ev->data.connect.sock = p->sock;
	ev->id = cb->next_eid++;
	p->js_cb = cb;
	cb->events = ev;

	if (_beginthread(js_connect_event_thread, 0 /* Can be smaller... */, args) == static_cast<uintptr_t>(-1)) {
		cb->events = ev->next;
		if (ev->next)
			ev->next->prev = NULL;
		JS_RemoveObjectRoot(cx, &ev->cx);
		JS_RemoveObjectRoot(cx, &ev->cbobj);
		closesocket(sv[0]);
		closesocket(sv[1]);
		free(args->host);
		free(args);
		free(ev);
		JS_ReportError(cx, "Unable to start connection worker");
		return JS_FALSE;
	}

	// Only the JS thread reads/writes this flag; the worker has its own args.
	p->connect_pending = true;
	p->is_connected = false;
	JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
	return JS_TRUE;
}

static JSBool
js_connect(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	int                  result;
	ushort               port;
	JSString*            str;
	js_socket_private_t* p;
	jsrefcount           rc;
	char                 ip_str[256];
	struct addrinfo      hints, *res, *cur;
	int                  timeout = 10000; /* Default time-out */

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	if (p->connect_pending) {
		JS_ReportError(cx, "Socket connection pending");
		return JS_FALSE;
	}

	str = JS_ValueToString(cx, argv[0]);
	free(p->hostname);
	JSSTRING_TO_MSTRING(cx, str, p->hostname, NULL);
	port = js_port(cx, argv[1], p->type);
	rc = JS_SUSPENDREQUEST(cx);

	if (argc > 2 && JSVAL_IS_OBJECT(argv[2]) && !JSVAL_IS_NULL(argv[2]) && JS_ObjectIsFunction(cx, JSVAL_TO_OBJECT(argv[2]))) {
		JSBool bgr = js_connect_event(cx, argc, arglist, p, port, obj);
		JS_RESUMEREQUEST(cx, rc);
		return bgr;
	}

	dbprintf(false, p, "resolving hostname: %s", p->hostname);

	memset(&hints, 0, sizeof(hints));
	hints.ai_socktype = p->type;
	hints.ai_flags = AI_ADDRCONFIG;
	result = getaddrinfo(p->hostname, NULL, &hints, &res);
	if (result != 0) {
		JS_SET_RVAL(cx, arglist, JSVAL_FALSE);
		store_socket_error(p, result, gai_strerror(result));
		dbprintf(true, p, "getaddrinfo(%s) failed with error %d", p->hostname, result);
		JS_RESUMEREQUEST(cx, rc);
		return JS_TRUE;
	}
	/* always set to nonblocking here */
	set_socket_nonblocking(p->sock, true);
	result = SOCKET_ERROR;
	for (cur = res; cur != NULL; cur = cur->ai_next) {
		if (argc > 2 && !JSVAL_NULL_OR_VOID(argv[2]))  /* time-out value specified */
			timeout = js_polltimeout(cx, argv[2]);

		inet_addrtop((xp_sockaddr *)cur->ai_addr, ip_str, sizeof(ip_str));
		dbprintf(false, p, "connecting to %s on port %u at %s", ip_str, port, p->hostname);
		inet_setaddrport((xp_sockaddr *)cur->ai_addr, port);

		result = connect(p->sock, cur->ai_addr, cur->ai_addrlen);

		if (result == SOCKET_ERROR) {
			result = SOCKET_ERRNO;
			if (result == EWOULDBLOCK || result == EINPROGRESS) {
				result = ETIMEDOUT;
				if (socket_writable(p->sock, timeout)) {
					int       so_error = -1;
					socklen_t optlen = sizeof(so_error);
					if (getsockopt(p->sock, SOL_SOCKET, SO_ERROR, (char*)&so_error, &optlen) == 0 && so_error == 0)
						result = 0; /* success */
					else
						result = so_error;
				}
			}
		}
		if (result == 0)
			break;
	}
	/* Restore original setting here */
	set_socket_nonblocking(p->sock, p->nonblocking);

	if (result != 0) {
		freeaddrinfo(res);
		store_socket_error(p, result, NULL);
		dbprintf(true, p, "connect failed with error %d", result);
		JS_SET_RVAL(cx, arglist, JSVAL_FALSE);
		JS_RESUMEREQUEST(cx, rc);
		return JS_TRUE;
	}
	memcpy(&p->remote_addr, cur->ai_addr, cur->ai_addrlen);
	freeaddrinfo(res);

	p->is_connected = true;
	JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
	dbprintf(false, p, "connected to %s on port %u at %s", ip_str, port, p->hostname);
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_send(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	char*                cp = NULL;
	size_t               len;
	JSString*            str;
	js_socket_private_t* p;
	jsrefcount           rc;
	int                  ret;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	str = JS_ValueToString(cx, argv[0]);
	JSSTRING_TO_MSTRING(cx, str, cp, &len);
	HANDLE_PENDING(cx, cp);
	if (cp == NULL)
		return JS_TRUE;

	rc = JS_SUSPENDREQUEST(cx);
	ret = js_socket_sendsocket(p, cp, len, true);
	if (ret >= 0) {
		dbprintf(false, p, "sent %d of %lu bytes", ret, len);
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(ret));
	} else {
		dbprintf(true, p, "send of %lu bytes failed", len);
	}
	free(cp);
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_sendline(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	char*                cp = NULL;
	size_t               len;
	JSString*            str;
	js_socket_private_t* p;
	jsrefcount           rc;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	str = JS_ValueToString(cx, argv[0]);
	JSSTRING_TO_MSTRING(cx, str, cp, &len);
	HANDLE_PENDING(cx, cp);
	if (cp == NULL)
		return JS_TRUE;

	rc = JS_SUSPENDREQUEST(cx);
	if (js_socket_sendsocket(p, cp, len, false) == static_cast<ssize_t>(len) && js_socket_sendsocket(p, "\r\n", 2, true) == 2) {
		dbprintf(false, p, "sent %lu bytes", len + 2);
		JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
	} else {
		dbprintf(true, p, "send of %lu bytes failed", len + 2);
	}
	free(cp);
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_sendto(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	char*                cp = NULL;
	size_t               len;
	ushort               port;
	JSString*            data_str;
	JSString*            ip_str;
	js_socket_private_t* p;
	jsrefcount           rc;
	struct addrinfo      hints, *res, *cur;
	int                  result;
	char                 ip_addr[INET6_ADDRSTRLEN];

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	/* data */
	data_str = JS_ValueToString(cx, argv[0]);
	JSSTRING_TO_MSTRING(cx, data_str, cp, &len);
	HANDLE_PENDING(cx, cp);
	if (cp == NULL)
		return JS_TRUE;

	/* address */
	ip_str = JS_ValueToString(cx, argv[1]);
	free(p->hostname);
	JSSTRING_TO_MSTRING(cx, ip_str, p->hostname, NULL);
	if (JS_IsExceptionPending(cx)) {
		free(cp);
		return JS_FALSE;
	}
	if (p->hostname == NULL) {
		free(cp);
		return JS_TRUE;
	}
	port = js_port(cx, argv[2], p->type);
	rc = JS_SUSPENDREQUEST(cx);

	memset(&hints, 0, sizeof(hints));
	hints.ai_socktype = p->type;
	hints.ai_flags = AI_ADDRCONFIG;
	dbprintf(false, p, "resolving hostname: %s", p->hostname);

	if ((result = getaddrinfo(p->hostname, NULL, &hints, &res)) != 0) {
		store_socket_error(p, result, gai_strerror(result));
		dbprintf(true, p, "getaddrinfo(%s) failed with error %d", p->hostname, result);
		JS_SET_RVAL(cx, arglist, JSVAL_FALSE);
		free(cp);
		JS_RESUMEREQUEST(cx, rc);
		return JS_TRUE;
	}

	for (cur = res; cur; cur = cur->ai_next) {
		inet_addrtop((xp_sockaddr *)cur->ai_addr, ip_addr, sizeof(ip_addr));
		dbprintf(false, p, "sending %lu bytes to %s port %u at %s"
		         , len, ip_addr, port, p->hostname);
		inet_setaddrport((xp_sockaddr *)cur->ai_addr, port);
		if (sendto(p->sock, cp, len, 0 /* flags */, cur->ai_addr, cur->ai_addrlen) == (int)len) {
			dbprintf(false, p, "sent %lu bytes", len);
			JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
		} else {
			store_socket_error(p, SOCKET_ERRNO, NULL);
			dbprintf(true, p, "send of %lu bytes failed to %s", len, ip_addr);
		}
	}
	free(cp);
	freeaddrinfo(res);
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}


static JSBool
js_sendfile(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	char*                fname = NULL;
	off_t                len;
	int                  file;
	js_socket_private_t* p;
	jsrefcount           rc;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	JSVALUE_TO_MSTRING(cx, argv[0], fname, NULL);
	HANDLE_PENDING(cx, fname);
	if (fname == NULL) {
		JS_ReportError(cx, "Failure reading filename");
		return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	if ((file = nopen(fname, O_RDONLY | O_BINARY)) == -1) {
		store_socket_error(p, errno, NULL);
		free(fname);
		JS_RESUMEREQUEST(cx, rc);
		return JS_TRUE;
	}

	len = js_socket_sendfilesocket(p, file);
	close(file);
	if (len > 0) {
		dbprintf(false, p, "sent %" PRIdOFF " bytes", len);
		JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
	} else {
		dbprintf(true, p, "send of %s failed", fname);
	}
	free(fname);

	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_sendbin(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	BYTE                 b;
	WORD                 w;
	DWORD                l;
	int32                val = 0;
	ssize_t              wr = 0;
	int32                size = sizeof(DWORD);
	js_socket_private_t* p;
	jsrefcount           rc;

	JS_SET_RVAL(cx, arglist, JSVAL_FALSE);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	if (argc && !JSVAL_NULL_OR_VOID(argv[0]))
		JS_ValueToInt32(cx, argv[0], &val);
	if (argc > 1 && !JSVAL_NULL_OR_VOID(argv[1]))
		JS_ValueToInt32(cx, argv[1], &size);

	rc = JS_SUSPENDREQUEST(cx);
	switch (size) {
		case sizeof(BYTE):
			b = (BYTE)val;
			wr = js_socket_sendsocket(p, &b, size, true);
			break;
		case sizeof(WORD):
			w = (WORD)val;
			if (p->network_byte_order)
				w = htons(w);
			wr = js_socket_sendsocket(p, (BYTE*)&w, size, true);
			break;
		case sizeof(DWORD):
			l = val;
			if (p->network_byte_order)
				l = htonl(l);
			wr = js_socket_sendsocket(p, (BYTE*)&l, size, true);
			break;
		default:
			/* unknown size */
			dbprintf(true, p, "unsupported binary write size: %d", size);
			break;
	}
	if (wr > 0 && wr == size) {
		dbprintf(false, p, "sent %u bytes (binary)", size);
		JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
	} else {
		dbprintf(true, p, "send of %u bytes (binary) failed", size);
	}

	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}


static JSBool
js_recv(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	char*                buf;
	int32                len = 512;
	int32                timeout = 120;
	JSString*            str;
	jsrefcount           rc;
	js_socket_private_t* p;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &len))
			return JS_FALSE;
		if (len < 0) {
			JS_ReportError(cx, "Socket receive length must be non-negative");
			return JS_FALSE;
		}
	}
	if (argc > 1 && !JSVAL_NULL_OR_VOID(argv[1]) && !JS_ValueToInt32(cx, argv[1], &timeout))
		return JS_FALSE;

	if ((buf = (char*)malloc(static_cast<size_t>(len) + 1)) == NULL) {
		JS_ReportOutOfMemory(cx);
		return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	len = js_socket_recv(p, buf, len, 0, timeout);
	JS_RESUMEREQUEST(cx, rc);
	if (len < 0) {
		if (!p->tls)
			store_socket_error(p, SOCKET_ERRNO, NULL);
		JS_SET_RVAL(cx, arglist, JSVAL_NULL);
		free(buf);
		return JS_TRUE;
	}
	buf[len] = 0;

	str = JS_NewStringCopyN(cx, buf, len);
	if (str == NULL) {
		free(buf);
		return JS_FALSE;
	}

	JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(str));
	rc = JS_SUSPENDREQUEST(cx);
	dbprintf(false, p, "received %u bytes", len);
	JS_RESUMEREQUEST(cx, rc);

	free(buf);
	return JS_TRUE;
}

static JSBool
js_recvfrom(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	char*                buf;
	char                 ip_addr[INET6_ADDRSTRLEN];
	char                 port[32];
	int                  rd = 0;
	int32                len = 512;
	uintN                n;
	bool                 binary = false;
	BYTE                 b;
	WORD                 w;
	DWORD                l;
	jsval                data_val = JSVAL_NULL;
	JSString*            str;
	JSObject*            retobj;
	union xp_sockaddr    addr;
	socklen_t            addrlen;
	jsrefcount           rc;
	js_socket_private_t* p;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	JS_SET_RVAL(cx, arglist, JSVAL_NULL);

	for (n = 0; n < argc; n++) {
		if (JSVAL_IS_BOOLEAN(argv[n])) {
			binary = JSVAL_TO_BOOLEAN(argv[n]);
			if (binary)
				len = sizeof(DWORD);
		} else if (!JSVAL_NULL_OR_VOID(argv[n]))
			JS_ValueToInt32(cx, argv[n], &len);
	}
	if (len < 0) {
		JS_ReportError(cx, "Socket receive length must be non-negative");
		return JS_FALSE;
	}

	addrlen = sizeof(addr.addr);

	if (binary) {    /* Binary/Integer Data */

		rc = JS_SUSPENDREQUEST(cx);
		switch (len) {
			case sizeof(BYTE):
				if ((rd = recvfrom(p->sock, (char *)&b, len, 0, &addr.addr, &addrlen)) == len)
					data_val = INT_TO_JSVAL(b);
				break;
			case sizeof(WORD):
				if ((rd = recvfrom(p->sock, (char *)&w, len, 0, &addr.addr, &addrlen)) == len) {
					if (p->network_byte_order)
						w = ntohs(w);
					data_val = INT_TO_JSVAL(w);
				}
				break;
			default:
				len = sizeof(DWORD);
			// fall through
			case sizeof(DWORD):
				if ((rd = recvfrom(p->sock, (char *)&l, len, 0, &addr.addr, &addrlen)) == len) {
					if (p->network_byte_order)
						l = ntohl(l);
					data_val = UINT_TO_JSVAL(l);
				}
				break;
		}

		JS_RESUMEREQUEST(cx, rc);

		if (rd != len) {
			store_socket_error(p, SOCKET_ERRNO, NULL);
			return JS_TRUE;
		}

	} else {        /* String Data */

		if ((buf = (char*)malloc(static_cast<size_t>(len) + 1)) == NULL) {
			JS_ReportError(cx, "Error allocating %u bytes", len + 1);
			return JS_FALSE;
		}

		rc = JS_SUSPENDREQUEST(cx);
		len = recvfrom(p->sock, buf, len, 0, &addr.addr, &addrlen);
		JS_RESUMEREQUEST(cx, rc);
		if (len < 0) {
			store_socket_error(p, SOCKET_ERRNO, NULL);
			free(buf);
			return JS_TRUE;
		}
		buf[len] = 0;

		str = JS_NewStringCopyN(cx, buf, len);
		free(buf);

		if (str == NULL)
			return JS_FALSE;

		data_val = STRING_TO_JSVAL(str);
	}


	if ((retobj = JS_NewObject(cx, NULL, NULL, obj)) == NULL) {
		JS_ReportError(cx, "JS_NewObject failed");
		return JS_FALSE;
	}

	JS_DefineProperty(cx, retobj, "data"
	                  , data_val
	                  , NULL, NULL, JSPROP_ENUMERATE);

	snprintf(port, sizeof(port), "%u", inet_addrport(&addr));
	if ((str = JS_NewStringCopyZ(cx, port)) == NULL)
		return JS_FALSE;
	JS_DefineProperty(cx, retobj, "port"
	                  , STRING_TO_JSVAL(str)
	                  , NULL, NULL, JSPROP_ENUMERATE);

	inet_addrtop(&addr, ip_addr, sizeof(ip_addr));
	if ((str = JS_NewStringCopyZ(cx, ip_addr)) == NULL)
		return JS_FALSE;
	JS_DefineProperty(cx, retobj, "ip_address"
	                  , STRING_TO_JSVAL(str)
	                  , NULL, NULL, JSPROP_ENUMERATE);

	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(retobj));

	rc = JS_SUSPENDREQUEST(cx);
	dbprintf(false, p, "received %u bytes from %s:%s", len, ip_addr, port);
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}


static JSBool
js_peek(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	char*                buf;
	int32                len = 512;
	JSString*            str;
	jsrefcount           rc;
	js_socket_private_t* p;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	if (argc && !JSVAL_NULL_OR_VOID(argv[0])) {
		if (!JS_ValueToInt32(cx, argv[0], &len))
			return JS_FALSE;
		if (len < 0) {
			JS_ReportError(cx, "Socket receive length must be non-negative");
			return JS_FALSE;
		}
	}

	if ((buf = (char*)malloc(static_cast<size_t>(len) + 1)) == NULL) {
		JS_ReportOutOfMemory(cx);
		return JS_FALSE;
	}
	rc = JS_SUSPENDREQUEST(cx);
	len = js_socket_recv(p, buf, len, MSG_PEEK, 120);
	JS_RESUMEREQUEST(cx, rc);
	if (len < 0) {
		if (!p->tls)
			store_socket_error(p, SOCKET_ERRNO, NULL);
		JS_SET_RVAL(cx, arglist, JSVAL_NULL);
		free(buf);
		return JS_TRUE;
	}
	buf[len] = 0;

	str = JS_NewStringCopyN(cx, buf, len);
	free(buf);
	if (str == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(str));
	rc = JS_SUSPENDREQUEST(cx);
	dbprintf(false, p, "received %u bytes, lasterror=%d"
	         , len, SOCKET_ERRNO);
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

/* Returns 0 if there is rx data waiting */
/* Returns 1 if the 'timeout' period has elapsed (with no data waiting) */
/* Returns 2 if the socket has been disconnected (regardless of any data waiting) */
/* Returns 3 if there was no rx data waiting and the 'timeout' period has not yet elapsed */
static int
js_sock_read_check(js_socket_private_t *p, time_t start, int32 timeout, int i)
{
	bool rd;

	if (js_socket_terminated(p)) { /* e.g. server shutdown: don't wait out the caller's timeout (#1255) */
		dbprintf(false, p, "recvline aborted: script terminated (received: %d)", i);
		return 2;
	}
	if (!socket_check(p->sock, &rd, NULL, 1000)) {
		store_socket_error(p, SOCKET_ERRNO, NULL);
		return 2;
	}

	if (!rd) {
		if (time(NULL) - start > timeout) {
			dbprintf(false, p, "recvline timeout (received: %d)", i);
			return 1;
		}
		return 3;
	}
	return 0;
}

/* This method is to return null on error/timeout, not void/undefined */
static JSBool
js_recvline(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	char                 ch;
	char*                buf;
	int                  i, got;
	int32                len = 512;
	time_t               start;
	int32                timeout = 30; /* seconds */
	JSString*            str;
	js_socket_private_t* p;
	jsrefcount           rc;

	JS_SET_RVAL(cx, arglist, JSVAL_NULL);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	if (argc && !JSVAL_NULL_OR_VOID(argv[0]))
		JS_ValueToInt32(cx, argv[0], &len);
	if (len < 0) {
		JS_ReportError(cx, "Socket receive length must be non-negative");
		return JS_FALSE;
	}

	if ((buf = (char*)malloc(static_cast<size_t>(len) + 1)) == NULL) {
		JS_ReportError(cx, "Error allocating %u bytes", len + 1);
		return JS_FALSE;
	}

	if (argc > 1 && !JSVAL_NULL_OR_VOID(argv[1]))
		JS_ValueToInt32(cx, argv[1], &timeout);

	start = time(NULL);
	rc = JS_SUSPENDREQUEST(cx);
	for (i = 0; i < len;) {
		if (!p->tls) {
			switch (js_sock_read_check(p, start, timeout, i)) {
				case 1: // time-out */
				case 2: // disconnected
					if (i) {     // some data was received before the error/disconnection
						len = 0;  // so break the loop
						continue;
					}
					// no data received, so just return null
					JS_RESUMEREQUEST(cx, rc);
					free(buf);
					return JS_TRUE;
				case 3: // no data and no time-out... yet
					continue;
			}
		}

		if ((got = js_socket_recv(p, &ch, 1, 0, i?1:timeout)) != 1) {
			if (!p->tls)
				store_socket_error(p, SOCKET_ERRNO, NULL);
			if (i == 0) {           // no data received
				JS_RESUMEREQUEST(cx, rc);
				free(buf);          // so return null (not an empty string)
				return JS_TRUE;
			}
			break;
		}

		if (ch == '\n' /* && i>=1 */) /* Mar-9-2003: terminate on sole LF */
			break;

		buf[i++] = ch;
	}
	if (i > 0 && buf[i - 1] == '\r')
		buf[i - 1] = 0;
	else
		buf[i] = 0;

	JS_RESUMEREQUEST(cx, rc);
	str = JS_NewStringCopyZ(cx, buf);
	free(buf);
	if (str == NULL)
		return JS_FALSE;

	JS_SET_RVAL(cx, arglist, STRING_TO_JSVAL(str));
	rc = JS_SUSPENDREQUEST(cx);
	dbprintf(false, p, "received %u bytes (recvline) lasterror=%d"
	         , i, SOCKET_ERRNO);
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

static JSBool
js_recvbin(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	BYTE                 b;
	WORD                 w;
	DWORD                l;
	int32                size = sizeof(DWORD);
	int                  rd = 0;
	js_socket_private_t* p;
	jsrefcount           rc;

	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(-1));

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	if (argc && !JSVAL_NULL_OR_VOID(argv[0]))
		JS_ValueToInt32(cx, argv[0], &size);

	rc = JS_SUSPENDREQUEST(cx);
	switch (size) {
		case sizeof(BYTE):
			if ((rd = js_socket_recv(p, &b, size, MSG_WAITALL, 120)) == size)
				JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(b));
			break;
		case sizeof(WORD):
			if ((rd = js_socket_recv(p, (BYTE*)&w, size, MSG_WAITALL, 120)) == size) {
				if (p->network_byte_order)
					w = ntohs(w);
				JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(w));
			}
			break;
		case sizeof(DWORD):
			if ((rd = js_socket_recv(p, (BYTE*)&l, size, MSG_WAITALL, 120)) == size) {
				if (p->network_byte_order)
					l = ntohl(l);
				JS_SET_RVAL(cx, arglist, UINT_TO_JSVAL(l));
			}
			break;
	}

	if (rd != size && !p->tls)
		store_socket_error(p, SOCKET_ERRNO, NULL);

	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}


static JSBool
js_getsockopt(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	int                  opt;
	int                  level = 0;
	int                  val = 0;
	js_socket_private_t* p;
	LINGER               linger;
	void*                vp = &val;
	socklen_t            len = sizeof(val);
	jsrefcount           rc;
	char *               cstr;

	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(-1));

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	rc = JS_SUSPENDREQUEST(cx);
	JSVALUE_TO_ASTRING(cx, argv[0], cstr, 64, NULL);
	if ((opt = getSocketOptionByName(cstr, &level)) == -1) {
		JS_RESUMEREQUEST(cx, rc);
		return JS_TRUE;
	}

	if (opt == SO_LINGER) {
		vp = &linger;
		len = sizeof(linger);
	}
	if (getsockopt(p->sock, level, opt, static_cast<char *>(vp), &len) == 0) {
		if (opt == SO_LINGER) {
			if (linger.l_onoff == TRUE)
				val = linger.l_linger;
			else
				val = 0;
		}
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(val));
	} else {
		store_socket_error(p, SOCKET_ERRNO, NULL);
		dbprintf(true, p, "error %d getting option %d"
		         , SOCKET_ERRNO, opt);
	}

	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}


static JSBool
js_setsockopt(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	int                  opt;
	int                  level;
	int32                val = 1;
	js_socket_private_t* p;
	LINGER               linger;
	void*                vp = &val;
	socklen_t            len = sizeof(val);
	jsrefcount           rc;
	char *               optname;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}
	if (p->sock == INVALID_SOCKET)
		return JS_TRUE;

	JSVALUE_TO_ASTRING(cx, argv[0], optname, 64, NULL);
	rc = JS_SUSPENDREQUEST(cx);
	opt = getSocketOptionByName(optname, &level);
	if (argc > 1 && !JSVAL_NULL_OR_VOID(argv[1])) {
		JS_RESUMEREQUEST(cx, rc);
		JS_ValueToInt32(cx, argv[1], &val);
		rc = JS_SUSPENDREQUEST(cx);
	}

	if (opt == SO_LINGER) {
		if (val) {
			linger.l_onoff = true;
			linger.l_linger = (ushort)val;
		} else {
			ZERO_VAR(linger);
		}
		vp = &linger;
		len = sizeof(linger);
	}

	JS_SET_RVAL(cx, arglist, BOOLEAN_TO_JSVAL(
					setsockopt(p->sock, level, opt, static_cast<const char*>(vp), len) == 0));
	store_socket_error(p, SOCKET_ERRNO, NULL);

	JS_RESUMEREQUEST(cx, rc);
	return JS_TRUE;
}

static JSBool
js_ioctlsocket(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	int32                cmd = 0;
	int32                arg = 0;
	js_socket_private_t* p;
	jsrefcount           rc;

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	if (argc && !JSVAL_NULL_OR_VOID(argv[0]))
		JS_ValueToInt32(cx, argv[0], &cmd);
	if (argc > 1 && !JSVAL_NULL_OR_VOID(argv[1]))
		JS_ValueToInt32(cx, argv[1], &arg);

	rc = JS_SUSPENDREQUEST(cx);
	if (ioctlsocket(p->sock, cmd, (ulong*)&arg) == 0) {
		JS_RESUMEREQUEST(cx, rc);
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(arg));
	}
	else {
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(-1));
		JS_RESUMEREQUEST(cx, rc);
	}

	store_socket_error(p, SOCKET_ERRNO, NULL);

	return JS_TRUE;
}

static JSBool
js_poll(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	jsval *              argv = JS_ARGV(cx, arglist);
	js_socket_private_t* p;
	bool                 poll_for_write = false;
	bool                 tls_readable;
	uintN                argn;
	int                  result;
	jsrefcount           rc;
#ifdef PREFER_POLL
	int                  timeout = 0;
	struct pollfd *      fds;
	nfds_t               nfds;
	jsval                objval = OBJECT_TO_JSVAL(obj);
#else
	size_t               i;
	SOCKET               high = 0;
	fd_set               socket_set;
	fd_set*              rd_set = NULL;
	fd_set*              wr_set = NULL;
	struct  timeval      tv = {0, 0};
#endif

	JS_SET_RVAL(cx, arglist, JSVAL_VOID);

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	if (p->sock == INVALID_SOCKET && p->set == NULL) {
		dbprintf(true, p, "INVALID SOCKET in call to poll");
		JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(-1));
		return JS_TRUE;
	}

	for (argn = 0; argn < argc; argn++) {
		if (JSVAL_IS_BOOLEAN(argv[argn]))
			poll_for_write = JSVAL_TO_BOOLEAN(argv[argn]);
		else if (JSVAL_IS_NUMBER(argv[argn])) {
#ifdef PREFER_POLL
			timeout = js_polltimeout(cx, argv[argn]);
#else
			js_timeval(cx, argv[argn], &tv);
#endif
		}
	}
	tls_readable = !poll_for_write && js_socket_tls_readable(p);

	rc = JS_SUSPENDREQUEST(cx);
#ifdef PREFER_POLL
	if (tls_readable) {
		result = 1;
	}
	else {
		nfds = js_socket_numsocks(cx, objval);
		fds = static_cast<pollfd *>(calloc(nfds, sizeof(*fds)));
		if (fds == NULL) {
			JS_RESUMEREQUEST(cx, rc);
			JS_ReportError(cx, "Error allocating %d elements of %lu bytes at %s:%d"
			               , nfds, sizeof(*fds), getfname(__FILE__), __LINE__);
			return JS_FALSE;
		}
		nfds = js_socket_add(cx, objval, fds, poll_for_write ? POLLOUT : POLLIN);
		result = poll(fds, nfds, timeout);
		free(fds);
	}
#else
	FD_ZERO(&socket_set);
	if (p->set) {
		for (i = 0; i < p->set->sock_count; i++) {
			FD_SET(p->set->socks[i].sock, &socket_set);
			if (p->set->socks[i].sock > high)
				high = p->set->socks[i].sock;
		}
	}
	else {
		high = p->sock;
		FD_SET(p->sock, &socket_set);
	}
	if (poll_for_write)
		wr_set = &socket_set;
	else
		rd_set = &socket_set;

	if (tls_readable)
		result = 1;
	else
		result = select(high + 1, rd_set, wr_set, NULL, &tv);
#endif

	store_socket_error(p, SOCKET_ERRNO, NULL);

	dbprintf(false, p, "poll: select/poll returned %d (errno %d)"
	         , result, p->last_error);

	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(result));
	JS_RESUMEREQUEST(cx, rc);

	return JS_TRUE;
}

/* The script's callback struct, or NULL if this context has no "js" object (no error reported) */
static js_callback_t *
js_find_callback(JSContext *cx)
{
	JSObject* scope = JS_GetScopeChain(cx);
	jsval     val = JSVAL_NULL;

	while (scope != NULL && (!JS_LookupProperty(cx, scope, "js", &val) || JSVAL_NULL_OR_VOID(val) || !JSVAL_IS_OBJECT(val)))
		scope = JS_GetParent(cx, scope);
	if (scope == NULL || JSVAL_TO_OBJECT(val) == NULL)
		return NULL;
	return static_cast<js_callback_t *>(JS_GetPrivate(cx, JSVAL_TO_OBJECT(val)));
}

static js_callback_t *
js_get_callback(JSContext *cx)
{
	JSObject* scope = JS_GetScopeChain(cx);
	JSObject* pscope;
	jsval     val = JSVAL_NULL;
	JSObject *pjs_obj;

	pscope = scope;
	while ((!JS_LookupProperty(cx, pscope, "js", &val) || JSVAL_NULL_OR_VOID(val) || !JSVAL_IS_OBJECT(val)) && pscope != NULL) {
		pscope = JS_GetParent(cx, pscope);
		if (pscope == NULL) {
			JS_ReportError(cx, "Walked to global, no js object!");
			return NULL;
		}
	}
	pjs_obj = JSVAL_TO_OBJECT(val);
	if (pjs_obj == NULL)
		return NULL;
	return static_cast<js_callback_t *>(JS_GetPrivate(cx, pjs_obj));
}

static void
js_install_one_socket_event(JSContext *cx, JSObject *obj, JSFunction *ecb, JSObject *ecbobj, js_callback_t *cb, js_socket_private_t *p, SOCKET sock, enum js_event_type et)
{
	struct js_event_list *ev;

	ev = static_cast<js_event_list *>(malloc(sizeof(*ev)));
	if (ev == NULL) {
		JS_ReportError(cx, "error allocating %lu bytes", sizeof(*ev));
		return;
	}
	ev->prev = NULL;
	ev->next = cb->events;
	if (ev->next)
		ev->next->prev = ev;
	ev->type = et;
	ev->cx = obj;
	JS_AddObjectRoot(cx, &ev->cx);
	ev->cb = ecb;
	ev->cbobj = ecbobj;
	JS_AddObjectRoot(cx, &ev->cbobj);
	ev->data.sock = sock;
	ev->id = cb->next_eid;
	p->js_cb = cb;
	cb->events = ev;
}

static JSBool
js_install_event(JSContext *cx, uintN argc, jsval *arglist, bool once)
{
	jsval *              argv = JS_ARGV(cx, arglist);
	js_callback_t*       cb;
	JSObject *           obj = JS_THIS_OBJECT(cx, arglist);
	JSFunction *         ecb;
	js_socket_private_t* p;
	size_t               i;
	char                 operation[16];
	enum js_event_type   et;
	size_t               slen;

	if ((p = (js_socket_private_t*)js_GetClassPrivate(cx, obj, &js_socket_class)) == NULL) {
		return JS_FALSE;
	}

	/*
	 * NOTE: If you allow a thisObj here, you'll need to deal with js_GetClassPrivate
	 *       in js_internal.c where the object is assumed to be a socket.
	 */
	if (argc != 2) {
		JS_ReportError(cx, "js.on() and js.once() require exactly two parameters");
		return JS_FALSE;
	}
	ecb = JS_ValueToFunction(cx, argv[1]);
	if (ecb == NULL) {
		return JS_FALSE;
	}
	JSVALUE_TO_STRBUF(cx, argv[0], operation, sizeof(operation), &slen);
	HANDLE_PENDING(cx, NULL);
	if (strcmp(operation, "read") == 0) {
		if (once)
			et = JS_EVENT_SOCKET_READABLE_ONCE;
		else
			et = JS_EVENT_SOCKET_READABLE;
	}
	else if (strcmp(operation, "write") == 0) {
		if (once)
			et = JS_EVENT_SOCKET_WRITABLE_ONCE;
		else
			et = JS_EVENT_SOCKET_WRITABLE;
	}
	else {
		JS_ReportError(cx, "event parameter must be 'read' or 'write'");
		return JS_FALSE;
	}

	cb = js_get_callback(cx);
	if (cb == NULL) {
		return JS_FALSE;
	}
	if (!cb->events_supported) {
		JS_ReportError(cx, "events not supported");
		return JS_FALSE;
	}


	if (p->set) {
		for (i = 0; i < p->set->sock_count; i++) {
			if (p->set->socks[i].sock != INVALID_SOCKET)
				js_install_one_socket_event(cx, obj, ecb, JSVAL_TO_OBJECT(argv[1]), cb, p, p->set->socks[i].sock, et);
		}
	}
	else {
		if (p->sock != INVALID_SOCKET)
			js_install_one_socket_event(cx, obj, ecb, JSVAL_TO_OBJECT(argv[1]), cb, p, p->sock, et);
	}
	JS_SET_RVAL(cx, arglist, INT_TO_JSVAL(cb->next_eid));
	cb->next_eid++;

	if (JS_IsExceptionPending(cx))
		return JS_FALSE;
	return JS_TRUE;
}

static JSBool
js_clear_socket_event(JSContext *cx, uintN argc, jsval *arglist, bool once)
{
	jsval *            argv = JS_ARGV(cx, arglist);
	enum js_event_type et;
	char               operation[16];
	size_t             slen;
	js_callback_t*     cb;

	if (argc != 2) {
		JS_ReportError(cx, "js.clearOn() and js.clearOnce() require exactly two parameters");
		return JS_FALSE;
	}
	JSVALUE_TO_STRBUF(cx, argv[0], operation, sizeof(operation), &slen);
	HANDLE_PENDING(cx, NULL);
	if (strcmp(operation, "read") == 0) {
		if (once)
			et = JS_EVENT_SOCKET_READABLE_ONCE;
		else
			et = JS_EVENT_SOCKET_READABLE;
	}
	else if (strcmp(operation, "write") == 0) {
		if (once)
			et = JS_EVENT_SOCKET_WRITABLE_ONCE;
		else
			et = JS_EVENT_SOCKET_WRITABLE;
	}
	else {
		JS_SET_RVAL(cx, arglist, JSVAL_VOID);
		return JS_TRUE;
	}

	cb = js_get_callback(cx);
	if (cb == NULL) {
		return JS_FALSE;
	}
	return js_clear_event(cx, arglist, cb, et, 1);
}

static JSBool
js_once(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_install_event(cx, argc, arglist, true);
}

static JSBool
js_clearOnce(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_clear_socket_event(cx, argc, arglist, true);
}

static JSBool
js_on(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_install_event(cx, argc, arglist, false);
}

static JSBool
js_clearOn(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_clear_socket_event(cx, argc, arglist, false);
}

/* Socket Object Properties */
enum {
	SOCK_PROP_LAST_ERROR
	, SOCK_PROP_ERROR_STR
	, SOCK_PROP_IS_CONNECTED
	, SOCK_PROP_IS_WRITEABLE
	, SOCK_PROP_DATA_WAITING
	, SOCK_PROP_NREAD
	, SOCK_PROP_DEBUG
	, SOCK_PROP_DESCRIPTOR
	, SOCK_PROP_NONBLOCKING
	, SOCK_PROP_LOCAL_IP
	, SOCK_PROP_LOCAL_PORT
	, SOCK_PROP_REMOTE_IP
	, SOCK_PROP_REMOTE_PORT
	, SOCK_PROP_TYPE
	, SOCK_PROP_FAMILY
	, SOCK_PROP_NETWORK_ORDER
	, SOCK_PROP_SSL_SESSION
	, SOCK_PROP_SSL_SERVER
	, SOCK_PROP_TLS_POLICY
	, SOCK_PROP_TLS_SERVER_POLICY
	, SOCK_PROP_TLS_MINVER
	, SOCK_PROP_TLS_PSK
	, SOCK_PROP_TLS_PSK_ID
	, SOCK_PROP_TLS_REMOTE_CERT
	, SOCK_PROP_TLS_TRUST
	, SOCK_PROP_TLS_NAMEVERIFY
	, SOCK_PROP_TLS_CERTVERIFY
	, SOCK_PROP_TLS_CLIENTAUTH
	, SOCK_PROP_TLS_ENHANCED_CERTCHECK

};

#ifdef BUILD_JSDOCS
static jsSyncPropertySpec js_socket_doc_properties[] = {
/*		 name,				tinyid,	flags,					ver	*/
	{   "option_list",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	31301
	    , JSDOCSTR("Array of socket option names supported by the current platform") JSDOCTYPE(JSDOC_TYPE_ARRAY)},
	{0}
};
#endif

static int lookup_server_psk(void *arg, const void *identity, size_t length, void *key, size_t *key_len)
{
	const auto *options = static_cast<const js_tls_options *>(arg);
	for (size_t i = 0; i < options->count; ++i) {
		const js_tls_psk &entry = options->psks[i];
		if (entry.identity_len == length && memcmp(entry.identity, identity, length) == 0) {
			if (entry.key_len > *key_len)
				return -1;
			memcpy(key, entry.key, entry.key_len);
			*key_len = entry.key_len;
			return 0;
		}
	}
	return -1;
}

static JSBool snapshot_psks(JSContext *cx, JSObject *obj, js_tls_options *options)
{
	if (!obj)
		return JS_TRUE;
	if (!JS_AddObjectRoot(cx, &obj))
		return JS_FALSE;
	JSIdArray *ids = JS_Enumerate(cx, obj);
	JSBool ok = ids != NULL;
	if (ok && ids->length) {
		options->psks = static_cast<js_tls_psk *>(calloc(ids->length, sizeof(js_tls_psk)));
		if (!options->psks) {
			JS_ReportOutOfMemory(cx);
			ok = JS_FALSE;
		}
	}
	for (jsint i = 0; ok && i < ids->length; ++i) {
		jsval name, value;
		js_tls_psk &entry = options->psks[options->count++];
		if (!JS_IdToValue(cx, ids->vector[i], &name)) {
			ok = JS_FALSE;
			break;
		}
		JSVALUE_TO_MSTRING(cx, name, entry.identity, &entry.identity_len);
		if (entry.identity && !JS_IsExceptionPending(cx) && JS_GetPropertyById(cx, obj, ids->vector[i], &value)) {
			JSVALUE_TO_MSTRING(cx, value, entry.key, &entry.key_len);
		}
		if (!entry.identity_len || !entry.key_len || !entry.key || JS_IsExceptionPending(cx)) {
			if (!JS_IsExceptionPending(cx))
				JS_ReportError(cx, "TLS PSK identities and keys must be non-empty byte strings");
			ok = JS_FALSE;
		}
	}
	if (ids)
		JS_DestroyIdArray(cx, ids);
	JS_RemoveObjectRoot(cx, &obj);
	return ok;
}

static int policy_value(const xp_tls_policy& policy, int field)
{
	switch (field) {
		case POLICY_MIN: return policy.min_version == XP_TLS_VERSION_1_2 ? 102 : 103;
		case POLICY_MAX: return policy.max_version == XP_TLS_VERSION_1_2 ? 102 : 103;
		case POLICY_CHAIN: return policy.max_certificate_chain_size;
		case POLICY_EMS: return policy.require_ems;
		case POLICY_MIDDLEBOX: return policy.middlebox_compatibility;
		case POLICY_SERVER_PREFERENCE: return policy.server_cipher_preference;
	}
	return 0;
}

// Only explicitly assigned fields survive a change of destination. In
// particular a script can set tls_policy before calling connect().
static bool socket_policy(JSContext *cx, js_socket_private_t *p, bool server, xp_tls_policy& policy)
{
	// coverity[MISSING_LOCK:SUPPRESS] only this (the JS) thread writes tls_options
	auto *options = p->tls_pending ? p->tls_pending->tls_options : p->tls_options;
	if (options && options->server_mode == server) {
		policy = options->policy;
		return true;
	}
	auto *cfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	char error[256];
	jsrefcount rc = JS_SUSPENDREQUEST(cx);
	bool ok = sbbs_get_tls_policy(cfg, server, server ? nullptr : p->hostname, &policy, error, sizeof error);
	JS_RESUMEREQUEST(cx, rc);
	if (!ok) {
		JS_ReportError(cx, "%s", error);
		return false;
	}
	for (int i = 0; i < POLICY_COUNT; ++i)
		if (p->tls_policy_fields[server] & (1U << i))
			sbbs_tls_set_policy_field(&policy, i, policy_value(p->tls_policy[server], i));
	if (!xp_tls_policy_valid(&policy)) {
		JS_ReportError(cx, "Socket TLS policy conflicts with sockopts.ini");
		return false;
	}
	return true;
}

static JSBool get_socket_policy(JSContext *cx, js_socket_private_t *p, bool server, jsval *vp)
{
	xp_tls_policy policy;
	if (!socket_policy(cx, p, server, policy))
		return JS_FALSE;
	JSObject *result = JS_NewObject(cx, nullptr, nullptr, nullptr);
	if (!result)
		return JS_FALSE;
	*vp = OBJECT_TO_JSVAL(result);
	for (int i = 0; i < (server ? POLICY_COUNT : POLICY_SERVER_PREFERENCE); ++i) {
		int value = policy_value(policy, i);
		jsval val = i >= POLICY_EMS ? BOOLEAN_TO_JSVAL(value) : INT_TO_JSVAL(value);
		if (!JS_DefineProperty(cx, result, sbbs_tls_policy_names[i], val, nullptr, nullptr, JSPROP_ENUMERATE))
			return JS_FALSE;
	}
	return JS_TRUE;
}

static JSBool set_socket_policy(JSContext *cx, js_socket_private_t *p, bool server, jsval value)
{
	if (p->tls) {
		JS_ReportError(cx, "Cannot change policy during a TLS session");
		return JS_FALSE;
	}
	if (JSVAL_IS_NULL(value)) {
		p->tls_policy_fields[server] = 0;
		return JS_TRUE;
	}
	if (!JSVAL_IS_OBJECT(value) || JS_IsArrayObject(cx, JSVAL_TO_OBJECT(value))) {
		JS_ReportError(cx, "Expected a TLS policy object or null");
		return JS_FALSE;
	}
	xp_tls_policy policy;
	if (!socket_policy(cx, p, server, policy))
		return JS_FALSE;
	unsigned fields = p->tls_policy_fields[server];
	JSObject *obj = JSVAL_TO_OBJECT(value);
	// Property enumeration and getters can run arbitrary script.
	p->tls_preparing = true;
	JSIdArray *ids = JS_Enumerate(cx, obj);
	bool ok = ids != nullptr;
	for (jsint i = 0; ok && i < ids->length; i++) {
		jsval key, val;
		ok = JS_IdToValue(cx, ids->vector[i], &key)
		    && JSVAL_IS_STRING(key) && JS_GetPropertyById(cx, obj, ids->vector[i], &val);
		if (!ok)
			break;
		JSAutoByteString name(cx, JSVAL_TO_STRING(key));
		if (!name.ptr() || strlen(name.ptr()) != JS_GetStringLength(JSVAL_TO_STRING(key))) {
			ok = false;
			break;
		}
		int field = sbbs_tls_policy_field_index(name.ptr(), server);
		if (field >= POLICY_EMS)
			ok = JSVAL_IS_BOOLEAN(val) && sbbs_tls_set_policy_field(&policy, field, JSVAL_TO_BOOLEAN(val));
		else
			ok = field >= 0 && JSVAL_IS_INT(val) && sbbs_tls_set_policy_field(&policy, field, JSVAL_TO_INT(val));
		if (ok)
			fields |= 1U << field;
		else
			JS_ReportError(cx, "Invalid TLS policy setting: %s", name.ptr());
	}
	if (ids)
		JS_DestroyIdArray(cx, ids);
	p->tls_preparing = false;
	if (!ok || !xp_tls_policy_valid(&policy)) {
		if (!JS_IsExceptionPending(cx))
			JS_ReportError(cx, "Invalid TLS policy or version range");
		return JS_FALSE;
	}
	p->tls_policy[server] = policy;
	p->tls_policy_fields[server] = fields;
	return JS_TRUE;
}

static js_tls_options *prepare_tls_options(JSContext *cx, js_socket_private_t *p, bool server_mode, int timeout)
{
	auto *options = static_cast<js_tls_options *>(calloc(1, sizeof(js_tls_options)));
	if (!options) {
		JS_ReportOutOfMemory(cx);
		return nullptr;
	}
	options->server_mode = server_mode;
	options->client_auth = p->tls_clientauth;
	SOCKET original = p->sock;
	p->tls_preparing = true;
	JSBool ok = snapshot_psks(cx, p->tls_psk, options);
	p->tls_preparing = false;
	if (ok && (p->sock != original || original == INVALID_SOCKET)) {
		JS_ReportError(cx, "Socket closed while reading TLS options");
		ok = JS_FALSE;
	}
	if (!ok) {
		free_tls_options(options);
		return nullptr;
	}
	if (!socket_policy(cx, p, server_mode, options->policy)) {
		free_tls_options(options);
		return nullptr;
	}
	if (p->tls_minver == 103)
		options->policy.min_version = XP_TLS_VERSION_1_3;
	if (!xp_tls_policy_valid(&options->policy)) {
		JS_ReportError(cx, "tls_minver exceeds the TLS policy maximum");
		free_tls_options(options);
		return nullptr;
	}
	if (server_mode) {
		options->server.policy = &options->policy;
		options->server.handshake_timeout_ms = timeout * 1000;
		if (options->client_auth)
			options->server.client_auth = XP_TLS_CLIENT_AUTH_REQUEST_UNVERIFIED;
		if (options->count) {
			options->server.psk_lookup = lookup_server_psk;
			options->server.psk_lookup_arg = options;
			options->server.psk_policy = XP_TLS_PSK_POLICY_TLS12_COMPATIBILITY;
		}
	} else {
		if (p->hostname && !(options->hostname = strdup(p->hostname))) {
			JS_ReportOutOfMemory(cx);
			free_tls_options(options);
			return nullptr;
		}
		auto& config = options->client;
		config.server_name = options->hostname;
		config.policy = &options->policy;
		config.handshake_timeout_ms = timeout * 1000;
		if (p->tls_trust)
			config.server_auth = XP_TLS_SERVER_AUTH_WEB_PKI;
		else if (!options->count) {
			if (p->tls_nameverify)
				config.leaf_checks |= XP_TLS_CHECK_NAME;
			if (!p->tls_disable_certverify)
				config.leaf_checks |= XP_TLS_CHECK_VALIDITY;
			if (p->tls_enhanced_certcheck)
				config.leaf_checks |= XP_TLS_CHECK_SERVER_USAGE;
		}
		if (p->tls_trust && strcmp(p->tls_trust, "system") != 0) {
			options->trust_file = strdup(p->tls_trust);
			if (!options->trust_file) {
				free_tls_options(options);
				JS_ReportOutOfMemory(cx);
				return nullptr;
			}
			config.server_auth = XP_TLS_SERVER_AUTH_CERTIFICATE;
			config.trusted_cert_file = options->trust_file;
		}
		if (options->count) {
			const js_tls_psk &entry = options->psks[0];
			if (p->tls_trust || options->count != 1 || strlen(entry.identity) != entry.identity_len) {
				JS_ReportError(cx, "A TLS PSK client requires one NUL-free identity and no certificate trust setting");
				free_tls_options(options);
				return nullptr;
			}
			config.psk_identity = entry.identity;
			config.psk = entry.key;
			config.psk_len = entry.key_len;
			config.psk_version = options->policy.min_version;
			config.psk_policy = XP_TLS_PSK_POLICY_TLS12_COMPATIBILITY;
		}
	}
	return options;
}

static xp_tls_t open_socket_tls(SOCKET sock, scfg_t *cfg, js_tls_options *options, char *error, size_t size)
{
	xp_tls_server_credentials_t credentials = nullptr;
	xp_tls_client_identity identity{};
	xp_tls_client_config client = options->client;
	if (options->server_mode || (options->client_auth && !options->count)) {
		int status = sbbs_acquire_tls_credentials(&credentials, cfg);
		if (status == XP_CRYPTO_OK && !options->server_mode) {
			status = xp_tls_credentials_client_identity(credentials, &identity);
			client.client_identity = &identity;
		}
		if (status != XP_CRYPTO_OK && !(options->server_mode && options->count && status == XP_CRYPTO_ERR_NOT_FOUND)) {
			snprintf(error, size, "Loading TLS credentials: %s", xp_crypto_status_string(status));
			xp_tls_server_credentials_release(credentials);
			return nullptr;
		}
	}
	int nodelay = 1;
	setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, (char *)&nodelay, sizeof(nodelay));
	xp_tls_t tls = options->server_mode ? xp_tls_server_open(sock, credentials, &options->server)
	                                    : xp_tls_client_open_config(sock, &client);
	xp_tls_server_credentials_release(credentials);
	if (!tls)
		snprintf(error, size, "%s", xp_tls_last_err());
	return tls;
}

static void js_socket_tls_thread(void *arg)
{
	tls_worker *worker = static_cast<tls_worker *>(arg);
	js_socket_tls_pending *pending = worker->pending;
	SetThreadName("sbbs/jsTLS");
	pthread_mutex_lock(&pending->mutex);
	bool cancelled = pending->cancelled;
	pthread_mutex_unlock(&pending->mutex);
	if (!cancelled)
		pending->tls = open_socket_tls(pending->sock, pending->cfg, pending->tls_options,
		    pending->error, sizeof pending->error);
	pthread_mutex_lock(&pending->mutex);
	pending->status = pending->tls ? XP_TLS_OK : XP_TLS_ERR;
	/* The event endpoint remains open until cancellation has set this flag. */
	if (!pending->cancelled) {
		int sent;
		do {
			sent = send(pending->notify, "x", 1, 0);
		} while (sent == SOCKET_ERROR && SOCKET_ERRNO == EINTR);
		if (sent != 1) {
			pending->logger(LOG_ERR, "%04d TLS !ERROR %d sending handshake notification"
			                , pending->sock, SOCKET_ERRNO);
			// EOF still wakes the JS thread to collect the status
			shutdown(pending->notify, SHUT_WR);
		}
	}
	pthread_mutex_unlock(&pending->mutex);
	js_socket_complete_tls_worker(worker);
}

JSBool js_socket_finish_tls(JSContext *cx, JSObject *obj)
{
	js_socket_private_t *p = (js_socket_private_t *)JS_GetPrivate(cx, obj);
	if (!p || !p->tls_pending)
		return JS_FALSE;
	js_socket_tls_pending *pending = p->tls_pending;
	p->tls_pending = NULL;
	pthread_mutex_lock(&pending->mutex);
	int status = pending->status;
	if (status == XP_TLS_OK) {
		p->sock = pending->sock;
		pending->sock = INVALID_SOCKET;
		p->tls = pending->tls;
		pending->tls = nullptr;
		p->tls_options = pending->tls_options;
		pending->tls_options = nullptr;
		p->is_connected = true;
		p->tls_server = p->tls_options->server_mode;
	} else {
		store_socket_error(p, status, pending->error);
		pending->logger(LOG_WARNING, "%04d TLS: %s", pending->sock, pending->error);
	}
	pthread_mutex_unlock(&pending->mutex);
	js_socket_tls_release(pending);
	if (p->tls && !JS_SetReservedSlot(cx, obj, 0, JSVAL_VOID)) {
		do_js_close(cx, p, false);
		return JS_FALSE;
	}
	return JS_TRUE;
}

static JSBool js_start_tls(JSContext *cx, uintN argc, jsval *arglist, bool server_mode)
{
	JSObject *obj = JS_THIS_OBJECT(cx, arglist);
	jsval *argv = JS_ARGV(cx, arglist);
	js_socket_private_t *p = (js_socket_private_t *)js_GetClassPrivate(cx, obj, &js_socket_class);
	js_callback_t *cb = js_get_callback(cx);
	if (!p || !cb)
		return JS_FALSE;
	if (!cb->events_supported || p->sock == INVALID_SOCKET || !p->is_connected
	    || p->external || p->set || p->type != SOCK_STREAM || p->tls || p->tls_preparing || p->tls_pending) {
		JS_ReportError(cx, "TLS negotiation requires an owned, connected plaintext socket and callback support");
		return JS_FALSE;
	}
	for (js_event_list *event = cb->events; event; event = event->next) {
		if ((event->type == JS_EVENT_SOCKET_READABLE || event->type == JS_EVENT_SOCKET_READABLE_ONCE
		    || event->type == JS_EVENT_SOCKET_WRITABLE || event->type == JS_EVENT_SOCKET_WRITABLE_ONCE)
		    && event->data.sock == p->sock) {
			JS_ReportError(cx, "Remove socket event handlers before TLS negotiation");
			return JS_FALSE;
		}
	}
	if (argc < 1) {
		JS_ReportError(cx, "TLS negotiation requires a callback");
		return JS_FALSE;
	}
	JSFunction *callback = JS_ValueToFunction(cx, argv[0]);
	if (!callback)
		return JS_FALSE;
	int32 timeout = 10;
	if (argc > 1 && !JSVAL_NULL_OR_VOID(argv[1]) && !JS_ValueToInt32(cx, argv[1], &timeout))
		return JS_FALSE;
	if (timeout < 5 || timeout > 300) {
		JS_ReportError(cx, "TLS handshake timeout must be between 5 and 300 seconds");
		return JS_FALSE;
	}
	SOCKET sv[2];
#ifdef _WIN32
	if (socketpair(AF_INET, SOCK_STREAM, 0, sv) == -1) {
#else
	if (socketpair(PF_UNIX, SOCK_STREAM, 0, sv) == -1) {
#endif
		JS_ReportError(cx, "Error %d creating TLS notification socket pair", SOCKET_ERRNO);
		return JS_FALSE;
	}
	js_socket_tls_pending *pending = (js_socket_tls_pending *)calloc(1, sizeof *pending);
	js_event_list *ev = (js_event_list *)calloc(1, sizeof *ev);
	if (!pending || !ev || pthread_mutex_init(&pending->mutex, NULL)) {
		free(pending);
		free(ev);
		closesocket(sv[0]);
		closesocket(sv[1]);
		JS_ReportOutOfMemory(cx);
		return JS_FALSE;
	}
	scfg_t *cfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (server_mode || p->tls_clientauth) {
		pending->cfg = cfg ? static_cast<scfg_t *>(calloc(1, sizeof *pending->cfg)) : nullptr;
		if (!pending->cfg) {
			pthread_mutex_destroy(&pending->mutex);
			free(pending);
			free(ev);
			closesocket(sv[0]);
			closesocket(sv[1]);
			JS_ReportError(cx, "Cannot snapshot TLS identity configuration");
			return JS_FALSE;
		}
		/* The worker may outlive its caller's config. Copy no host pointers. */
		SAFECOPY(pending->cfg->ctrl_dir, cfg->ctrl_dir);
		SAFECOPY(pending->cfg->sys_pass, cfg->sys_pass);
		SAFECOPY(pending->cfg->sys_name, cfg->sys_name);
		SAFECOPY(pending->cfg->sys_inetaddr, cfg->sys_inetaddr);
		pending->cfg->create_self_signed_cert = cfg->create_self_signed_cert;
	}
	p->js_cb = cb;
	pending->tls_options = prepare_tls_options(cx, p, server_mode, timeout);
	if (!pending->tls_options) {
		if (pending->cfg)
			xp_ca_scrub_memory(pending->cfg->sys_pass, sizeof pending->cfg->sys_pass);
		free(pending->cfg);
		pthread_mutex_destroy(&pending->mutex);
		free(pending);
		free(ev);
		closesocket(sv[0]);
		closesocket(sv[1]);
		do_js_close(cx, p, false);
		JS_SET_RVAL(cx, arglist, JSVAL_FALSE);
		return !JS_IsExceptionPending(cx);
	}
	pending->refs = 2;
	pending->sock = p->sock;
	pending->notify = sv[1];
	pending->logger = sock_lprintf(p);
	p->tls_pending = pending;
	p->sock = INVALID_SOCKET;
	p->is_connected = false;
	ev->next = cb->events;
	if (ev->next)
		ev->next->prev = ev;
	ev->type = JS_EVENT_SOCKET_TLS;
	ev->cx = obj;
	ev->cb = callback;
	ev->cbobj = JSVAL_TO_OBJECT(argv[0]);
	JS_AddObjectRoot(cx, &ev->cx);
	JS_AddObjectRoot(cx, &ev->cbobj);
	ev->data.connect.sv[0] = sv[0];
	ev->data.connect.sv[1] = sv[1];
	ev->data.connect.sock = pending->sock;
	ev->id = cb->next_eid++;
	cb->events = ev;
	tls_worker *worker = js_socket_register_tls_worker(JS_GetRuntime(cx), pending);
	if (!worker) {
		js_socket_tls_release(pending); // No worker reference.
		do_js_close(cx, p, false);
		JS_ReportError(cx, "Unable to register TLS handshake worker");
		return JS_FALSE;
	}
	if (_beginthread(js_socket_tls_thread, 0, worker) == static_cast<uintptr_t>(-1)) {
		js_socket_complete_tls_worker(worker); // No worker was started.
		do_js_close(cx, p, false);
		JS_ReportError(cx, "Unable to start TLS handshake thread");
		return JS_FALSE;
	}
	JS_SET_RVAL(cx, arglist, JSVAL_TRUE);
	return JS_TRUE;
}

static JSBool js_accept_tls(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_start_tls(cx, argc, arglist, true);
}

static JSBool js_connect_tls(JSContext *cx, uintN argc, jsval *arglist)
{
	return js_start_tls(cx, argc, arglist, false);
}

static JSBool js_socket_set(JSContext *cx, JSObject *obj, jsid id, JSBool strict, jsval *vp)
{
	jsint                tiny;
	js_socket_private_t* p;
	jsrefcount           rc;
	JSBool               b;
	int32                i;
	JSObject*            pskobj;

	if ((p = (js_socket_private_t*)JS_GetPrivate(cx, obj)) == NULL) {
		// Prototype access
		return JS_TRUE;
	}

	if (p->tls_pending || p->tls_preparing) {
		JS_ReportError(cx, "TLS handshake in progress");
		return JS_FALSE;
	}
	if (!JSID_IS_INT(id))
		return JS_TRUE;
	tiny = JSID_TO_INT(id);

	rc = JS_SUSPENDREQUEST(cx);
	dbprintf(false, p, "setting property %d", tiny);
	JS_RESUMEREQUEST(cx, rc);

	switch (tiny) {
		case SOCK_PROP_DEBUG:
			JS_ValueToBoolean(cx, *vp, &(p->debug));
			break;
		case SOCK_PROP_DESCRIPTOR:
			if (p->tls) {
				JS_ReportError(cx, "Cannot replace the descriptor of an active TLS socket");
				return JS_FALSE;
			}
			if (p->connect_pending) {
				JS_ReportError(cx, "Socket connection pending");
				return JS_FALSE;
			}
			if (JS_ValueToInt32(cx, *vp, &i))
				p->sock = i;
			p->is_connected = true;
			break;
		case SOCK_PROP_LAST_ERROR:
			if (JS_ValueToInt32(cx, *vp, &i))
				p->last_error = i;
			break;
		case SOCK_PROP_NONBLOCKING:
			JS_ValueToBoolean(cx, *vp, &(p->nonblocking));
			rc = JS_SUSPENDREQUEST(cx);
			set_socket_nonblocking(p->sock, p->nonblocking);
			JS_RESUMEREQUEST(cx, rc);
			break;
		case SOCK_PROP_NETWORK_ORDER:
			JS_ValueToBoolean(cx, *vp, &(p->network_byte_order));
			break;
		case SOCK_PROP_IS_WRITEABLE:
			JS_ValueToBoolean(cx, *vp, &b);
			if (!b)
				shutdown(p->sock, SHUT_WR);
			break;
		case SOCK_PROP_SSL_SERVER:
		case SOCK_PROP_SSL_SESSION:
			JS_ValueToBoolean(cx, *vp, &b);
			if (b && !p->tls) {
				bool server_mode = tiny == SOCK_PROP_SSL_SERVER;
				js_tls_options *options = prepare_tls_options(cx, p, server_mode, 30);
				if (!options)
					return JS_FALSE;
				auto *cfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
				char error[256];
				rc = JS_SUSPENDREQUEST(cx);
				p->tls = open_socket_tls(p->sock, cfg, options, error, sizeof error);
				JS_RESUMEREQUEST(cx, rc);
				if (!p->tls) {
					sock_lprintf(p)(LOG_WARNING, "%04d TLS: %s", p->sock, error);
					free_tls_options(options);
					do_js_close(cx, p, false);
					store_socket_error(p, XP_TLS_ERR, error);
					break;
				}
				p->tls_options = options;
				p->tls_server = server_mode;
				if (!JS_SetReservedSlot(cx, obj, 0, JSVAL_VOID)) {
					do_js_close(cx, p, false);
					return JS_FALSE;
				}
			}
			else if (!b && p->tls)
				do_js_close(cx, p, false);
			break;
		case SOCK_PROP_TLS_POLICY:
		case SOCK_PROP_TLS_SERVER_POLICY:
			return set_socket_policy(cx, p, tiny == SOCK_PROP_TLS_SERVER_POLICY, *vp);
		case SOCK_PROP_TLS_MINVER:
			if (JS_ValueToInt32(cx, *vp, &i)) {
				switch (i) {
					case 100:
					case 101:
					case 102:
					case 103:
						p->tls_minver = i;
						break;
				}
			}
			break;
		case SOCK_PROP_TLS_PSK:
			if (JS_ValueToObject(cx, *vp, &pskobj)) {
				if (p->tls_psk) {
					JS_RemoveObjectRoot(cx, &p->tls_psk);
					p->tls_psk = NULL;
				}
				p->tls_psk = pskobj;
				JS_AddObjectRoot(cx, &p->tls_psk);
			}
			break;
		case SOCK_PROP_TLS_TRUST: {
			char *trust = nullptr;
			if (!JSVAL_NULL_OR_VOID(*vp)) {
				size_t len;
				if (!JSVAL_IS_STRING(*vp)) {
					JS_ReportError(cx, "TLS trust must be a PEM file path or 'system'");
					return JS_FALSE;
				}
				JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(*vp), trust, &len);
				HANDLE_PENDING(cx, trust);
				if (!trust)
					return JS_FALSE;
				if (!len || strlen(trust) != len) {
					free(trust);
					JS_ReportError(cx, "Invalid TLS trust setting");
					return JS_FALSE;
				}
			}
			free(p->tls_trust);
			p->tls_trust = trust;
			break;
		}
		case SOCK_PROP_TLS_NAMEVERIFY:
			JS_ValueToBoolean(cx, *vp, &b);
			p->tls_nameverify = b;
			break;
		case SOCK_PROP_TLS_CERTVERIFY:
			JS_ValueToBoolean(cx, *vp, &b);
			p->tls_disable_certverify = !b;
			break;
		case SOCK_PROP_TLS_CLIENTAUTH:
			if (!p->tls) {
				JS_ValueToBoolean(cx, *vp, &b);
				p->tls_clientauth = b;
			}
			else {
				JS_ReportError(cx, "Cannot change TLS client auth after connection");
				return JS_FALSE;
			}
			break;
		case SOCK_PROP_TLS_ENHANCED_CERTCHECK:
			JS_ValueToBoolean(cx, *vp, &b);
			p->tls_enhanced_certcheck = b;
			break;
	}

	return JS_TRUE;
}

static JSBool js_socket_get(JSContext *cx, JSObject *obj, jsid id, jsval *vp)
{
	jsint                tiny;
	ulong                cnt;
	bool                 rd;
	bool                 wr;
	js_socket_private_t* p;
	JSString*            js_str;
	union xp_sockaddr    addr;
	socklen_t            len = sizeof(addr);
	char                 str[256];

	if ((p = (js_socket_private_t*)JS_GetPrivate(cx, obj)) == NULL) {
		// Protoype access
		return JS_TRUE;
	}

	if (!JSID_IS_INT(id))
		return JS_TRUE;
	tiny = JSID_TO_INT(id);

	switch (tiny) {
		case SOCK_PROP_LAST_ERROR:
			*vp = INT_TO_JSVAL(p->last_error);
			break;
		case SOCK_PROP_ERROR_STR:
			if ((js_str = JS_NewStringCopyZ(cx, p->last_error_str)) == NULL)
				return JS_FALSE;
			*vp = STRING_TO_JSVAL(js_str);
			break;
		case SOCK_PROP_IS_CONNECTED:
			if (!p->is_connected)
				*vp = JSVAL_FALSE;
			else
				*vp = BOOLEAN_TO_JSVAL(socket_check(p->sock, NULL, NULL, 0));
			break;
		case SOCK_PROP_IS_WRITEABLE:
			if (p->sock == INVALID_SOCKET && p->set)
				wr = false;
			else
				socket_check(p->sock, NULL, &wr, 0);
			*vp = BOOLEAN_TO_JSVAL(wr);
			break;
		case SOCK_PROP_DATA_WAITING:
			if (p->sock == INVALID_SOCKET && p->set)
				rd = false;
			else {
				if (p->tls)
					rd = js_socket_peek_byte(p);
				else
					socket_check(p->sock, &rd, NULL, 0);
			}
			*vp = BOOLEAN_TO_JSVAL(rd);
			break;
		case SOCK_PROP_NREAD:
			if (p->sock == INVALID_SOCKET && p->set) {
				*vp = JSVAL_ZERO;
				break;
			}
			cnt = 0;
			if (p->tls) {
				if (js_socket_peek_byte(p))
					*vp = DOUBLE_TO_JSVAL((double)1);
				else
					*vp = JSVAL_ZERO;
			}
			else if (ioctlsocket(p->sock, FIONREAD, &cnt) == 0) {
				*vp = DOUBLE_TO_JSVAL((double)cnt);
			}
			else
				*vp = JSVAL_ZERO;
			break;
		case SOCK_PROP_DEBUG:
			*vp = INT_TO_JSVAL(p->debug);
			break;
		case SOCK_PROP_DESCRIPTOR:
			*vp = INT_TO_JSVAL(p->sock);
			break;
		case SOCK_PROP_NONBLOCKING:
			*vp = BOOLEAN_TO_JSVAL(p->nonblocking);
			break;
		case SOCK_PROP_LOCAL_IP:
			if (p->sock != INVALID_SOCKET) {
				if (getsockname(p->sock, (struct sockaddr *)&addr, &len) != 0)
					return JS_FALSE;
				inet_addrtop(&addr, str, sizeof(str));
				if ((js_str = JS_NewStringCopyZ(cx, str)) == NULL)
					return JS_FALSE;
				*vp = STRING_TO_JSVAL(js_str);
			}
			else
				*vp = JSVAL_VOID;
			break;
		case SOCK_PROP_LOCAL_PORT:
			if (p->local_port != 0) {
				*vp = INT_TO_JSVAL(p->local_port);
			} else if (p->sock != INVALID_SOCKET) {
				if (getsockname(p->sock, &addr.addr, &len) != 0)
					return JS_FALSE;
				*vp = INT_TO_JSVAL(inet_addrport(&addr));
			}
			else
				*vp = JSVAL_VOID;
			break;
		case SOCK_PROP_REMOTE_IP:
			if (p->is_connected) {
				inet_addrtop(&p->remote_addr, str, sizeof(str));
				if ((js_str = JS_NewStringCopyZ(cx, str)) == NULL)
					return JS_FALSE;
				*vp = STRING_TO_JSVAL(js_str);
			}
			else
				*vp = JSVAL_VOID;
			break;
		case SOCK_PROP_REMOTE_PORT:
			if (p->is_connected)
				*vp = INT_TO_JSVAL(inet_addrport(&p->remote_addr));
			else
				*vp = JSVAL_VOID;
			break;
		case SOCK_PROP_TYPE:
			*vp = INT_TO_JSVAL(p->type);
			break;
		case SOCK_PROP_FAMILY:
			if (p->sock != INVALID_SOCKET) {
				if (getsockname(p->sock, &addr.addr, &len) != 0)
					return JS_FALSE;
				*vp = INT_TO_JSVAL(addr.addr.sa_family);
			}
			else
				*vp = JSVAL_VOID;
			break;
		case SOCK_PROP_NETWORK_ORDER:
			*vp = BOOLEAN_TO_JSVAL(p->network_byte_order);
			break;
		case SOCK_PROP_SSL_SESSION:
			*vp = BOOLEAN_TO_JSVAL(p->tls && p->is_connected);
			break;
		case SOCK_PROP_SSL_SERVER:
			*vp = BOOLEAN_TO_JSVAL(p->tls && p->is_connected && p->tls_server);
			break;
		case SOCK_PROP_TLS_POLICY:
		case SOCK_PROP_TLS_SERVER_POLICY:
			return get_socket_policy(cx, p, tiny == SOCK_PROP_TLS_SERVER_POLICY, vp);
		case SOCK_PROP_TLS_MINVER:
			*vp = INT_TO_JSVAL(p->tls_minver);
			break;
		case SOCK_PROP_TLS_PSK:
			if (p->tls_psk == NULL)
				*vp = JSVAL_VOID;
			else
				*vp = OBJECT_TO_JSVAL(p->tls_psk);
			break;
		case SOCK_PROP_TLS_REMOTE_CERT:
			*vp = JSVAL_VOID;
			if (!p->tls || !xp_tls_peer_certificate_count(p->tls))
				break;
			if (!JS_GetReservedSlot(cx, obj, 0, vp))
				return JS_FALSE;
			if (JSVAL_IS_VOID(*vp)) {
				JSObject *cert = js_CreateTlsPeerCertificate(cx, p->tls);
				if (!cert)
					return JS_FALSE;
				*vp = OBJECT_TO_JSVAL(cert);
				return JS_SetReservedSlot(cx, obj, 0, *vp);
			}
			break;
		case SOCK_PROP_TLS_PSK_ID:
			if (p->tls) {
				*vp = JSVAL_VOID;
				size_t len = 0;
				if (!xp_tls_used_psk(p->tls) || xp_tls_psk_identity(p->tls, NULL, &len) != XP_CRYPTO_OK)
					break;
				char *id = static_cast<char *>(malloc(len));
				if (!id) {
					JS_ReportOutOfMemory(cx);
					return JS_FALSE;
				}
				int status = xp_tls_psk_identity(p->tls, id, &len);
				js_str = status == XP_CRYPTO_OK ? JS_NewStringCopyN(cx, id, len) : nullptr;
				free(id);
				if (!js_str)
					return JS_FALSE;
				*vp = STRING_TO_JSVAL(js_str);
			}
			else
				*vp = JSVAL_VOID;
			break;
		case SOCK_PROP_TLS_TRUST:
			*vp = JSVAL_VOID;
			if (p->tls_trust) {
				js_str = JS_NewStringCopyZ(cx, p->tls_trust);
				if (!js_str)
					return JS_FALSE;
				*vp = STRING_TO_JSVAL(js_str);
			}
			break;
		case SOCK_PROP_TLS_NAMEVERIFY:
			*vp = BOOLEAN_TO_JSVAL(p->tls_nameverify);
			break;
		case SOCK_PROP_TLS_CERTVERIFY:
			*vp = BOOLEAN_TO_JSVAL(!p->tls_disable_certverify);
			break;
		case SOCK_PROP_TLS_CLIENTAUTH:
			*vp = BOOLEAN_TO_JSVAL(p->tls_clientauth);
			break;
		case SOCK_PROP_TLS_ENHANCED_CERTCHECK:
			*vp = BOOLEAN_TO_JSVAL(p->tls_enhanced_certcheck);
			break;
	}

	return true;
}

#define SOCK_PROP_FLAGS JSPROP_ENUMERATE | JSPROP_READONLY

static jsSyncPropertySpec js_socket_properties[] = {
/*		 name				,tinyid					,flags,				ver	*/

	{   "error", SOCK_PROP_LAST_ERROR, SOCK_PROP_FLAGS,   311
		, JSDOCSTR("Error status for the last socket operation that failed") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "last_error", SOCK_PROP_LAST_ERROR, JSPROP_READONLY,   310 , NULL JSDOCTYPE(JSDOC_TYPE_NUMBER)},           /* alias */
	{   "error_str", SOCK_PROP_ERROR_STR, SOCK_PROP_FLAGS,   318
		, JSDOCSTR("Error description for the last socket operation that failed") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "is_connected", SOCK_PROP_IS_CONNECTED, SOCK_PROP_FLAGS,   310
		, JSDOCSTR("`true` if socket is in a connected state") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "is_writeable", SOCK_PROP_IS_WRITEABLE, JSPROP_ENUMERATE,  311
		, JSDOCSTR("`true` if socket can accept written data - Setting to false will shutdown the write end "
		           "of the socket.") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "is_writable", SOCK_PROP_IS_WRITEABLE, JSPROP_ENUMERATE,  312
		, JSDOCSTR("Alias for is_writeable") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},        /* alias */
	{   "data_waiting", SOCK_PROP_DATA_WAITING, SOCK_PROP_FLAGS,   310
		, JSDOCSTR("`true` if data is waiting to be read from socket") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "nread", SOCK_PROP_NREAD, SOCK_PROP_FLAGS,   310
		, JSDOCSTR("Number of bytes waiting to be read - TLS sockets will never return more than 1") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "debug", SOCK_PROP_DEBUG, JSPROP_ENUMERATE,  310
		, JSDOCSTR("Enable debug logging") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "descriptor", SOCK_PROP_DESCRIPTOR, JSPROP_ENUMERATE,  310
		, JSDOCSTR("Socket descriptor (advanced uses only)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "nonblocking", SOCK_PROP_NONBLOCKING, JSPROP_ENUMERATE,  310
		, JSDOCSTR("Use non-blocking operation (default is `false`)") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "local_ip_address", SOCK_PROP_LOCAL_IP, SOCK_PROP_FLAGS,   310
		, JSDOCSTR("Local IP address (string in dotted-decimal format)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "local_port", SOCK_PROP_LOCAL_PORT, SOCK_PROP_FLAGS,   310
		, JSDOCSTR("Local TCP or UDP port number") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "remote_ip_address", SOCK_PROP_REMOTE_IP, SOCK_PROP_FLAGS,   310
		, JSDOCSTR("Remote IP address (string in dotted-decimal format)") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "remote_port", SOCK_PROP_REMOTE_PORT, SOCK_PROP_FLAGS,   310
		, JSDOCSTR("Remote TCP or UDP port number") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "type", SOCK_PROP_TYPE, SOCK_PROP_FLAGS,   310
		, JSDOCSTR("Socket type, `SOCK_STREAM` (TCP) or `SOCK_DGRAM` (UDP)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "family", SOCK_PROP_FAMILY, SOCK_PROP_FLAGS,   318
		, JSDOCSTR("Socket protocol family, `PF_INET` (IPv4) or `PF_INET6` (IPv6)") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "network_byte_order", SOCK_PROP_NETWORK_ORDER, JSPROP_ENUMERATE,  311
		, JSDOCSTR("`true` if binary data is to be sent in Network Byte Order (big end first), default is "
		           "`true`") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "ssl_session", SOCK_PROP_SSL_SESSION, JSPROP_ENUMERATE,  316
		, JSDOCSTR("Set to `true` to enable SSL as a client on the socket") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "ssl_server", SOCK_PROP_SSL_SERVER, JSPROP_ENUMERATE,  316
		, JSDOCSTR("Set to `true` to enable SSL as a server on the socket") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "tls_policy", SOCK_PROP_TLS_POLICY, JSPROP_ENUMERATE,  32101
		, JSDOCSTR("Client TLS policy snapshot. Assign an object before ssl_session or connectTLS to update min_version or max_version (102 or 103), require_ems, middlebox_compatibility or max_certificate_chain_size (bytes). Assign null to clear overrides. Defaults from [tls_client] and matching [tls_client:host] sections in sockopts.ini.") JSDOCTYPE(JSDOC_TYPE_OBJECT)},
	{   "tls_server_policy", SOCK_PROP_TLS_SERVER_POLICY, JSPROP_ENUMERATE,  32101
		, JSDOCSTR("Server TLS policy snapshot for ssl_server or acceptTLS. Same fields as tls_policy plus server_cipher_preference. Defaults from [tls_server] in sockopts.ini.") JSDOCTYPE(JSDOC_TYPE_OBJECT)},
	{   "tls_minver", SOCK_PROP_TLS_MINVER, JSPROP_ENUMERATE,  320
		, JSDOCSTR("Minimum TLS version, 102 (TLS 1.2, default) or 103 (TLS 1.3). An additional floor for both policies. Outbound PSK uses the effective minimum as its exact version.") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "tls_psk", SOCK_PROP_TLS_PSK, JSPROP_ENUMERATE,  32002
		, JSDOCSTR("Set to an object with id: key pairs for TLS PSK auth, must be set before enabling TLS") JSDOCTYPE(JSDOC_TYPE_OBJECT)},
	{   "tls_psk_id", SOCK_PROP_TLS_PSK_ID, JSPROP_ENUMERATE | JSPROP_READONLY,  32002
		, JSDOCSTR("If TLS PSK is used, indicates which entry in *tls_psk* was used by the remote") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "tls_remote_cert", SOCK_PROP_TLS_REMOTE_CERT, JSPROP_ENUMERATE | JSPROP_READONLY,  32101
		, JSDOCSTR("Certificate presented by the peer on the current TLS session, with its chain when supplied") JSDOCTYPE(JSDOC_TYPE_OBJECT)},
	{   "tls_trust", SOCK_PROP_TLS_TRUST, JSPROP_ENUMERATE,  32101
		, JSDOCSTR("With application-managed trust (default), the script must authenticate the peer before exchanging application data. Certificate dates are checked by default. Set tls_nameverify for a hostname check, or set tls_trust to 'system' or a trusted CA PEM file to require both hostname and chain verification in the handshake.") JSDOCTYPE(JSDOC_TYPE_STRING)},
	{   "tls_nameverify", SOCK_PROP_TLS_NAMEVERIFY, JSPROP_ENUMERATE,  32101
		, JSDOCSTR("Enables/Disables TLS server name verification, must be set before enabling TLS") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "tls_certverify", SOCK_PROP_TLS_CERTVERIFY, JSPROP_ENUMERATE,  32101
		, JSDOCSTR("Check the validity dates of the server certificate when using application-managed trust (default true)") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "tls_client_auth", SOCK_PROP_TLS_CLIENTAUTH, JSPROP_ENUMERATE,  32101
		, JSDOCSTR("Enables/Disables TLS client authentication, must be set before enabling TLS") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{   "tls_enhanced_certcheck", SOCK_PROP_TLS_ENHANCED_CERTCHECK, JSPROP_ENUMERATE,  32101
		, JSDOCSTR("Check that the peer certificate permits TLS server authentication when using application-managed trust") JSDOCTYPE(JSDOC_TYPE_BOOLEAN)},
	{0}
};

static jsSyncMethodSpec js_socket_functions[] = {
	{"connectTLS", js_connect_tls, 1, JSTYPE_BOOLEAN, JSDOCSTR("function callback [,number timeout=10]")
	 , JSDOCSTR("Negotiate outbound client TLS asynchronously on an owned connected plaintext socket. "
	     "Calls callback with this set to the socket; ssl_session indicates success and tls_remote_cert exposes the peer certificate. "
	     "The socket is unavailable until completion. close() cancels without invoking callback. Timeout is in seconds (5-300).")
	 , 32101},
	{"acceptTLS", js_accept_tls, 1, JSTYPE_BOOLEAN, JSDOCSTR("function callback [,number timeout=10]")
	 , JSDOCSTR("Negotiate inbound TLS asynchronously on an owned connected socket. "
	     "Calls callback with this set to the socket; ssl_session indicates success. "
	     "The socket is unavailable until completion. close() cancels the handshake. "
	     "Timeout is in seconds (5-300).")
	 , 32101},
	{"close",       js_close,       0,  JSTYPE_VOID,    ""
	 , JSDOCSTR("Close the socket immediately for JavaScript. If connect(callback) is pending, native closure is deferred until the worker completes and its callback is suppressed.")
	 , 310},
	{"bind",        js_bind,        0,  JSTYPE_BOOLEAN, JSDOCSTR("[number|string port] [,string ip_address]")
	 , JSDOCSTR("Bind socket to a TCP or UDP *port* (number or service name), optionally specifying a "
		        "network interface (via *ip_address*)")
	 , 311},
	{"connect",     js_connect,     2,  JSTYPE_BOOLEAN, JSDOCSTR("string host, number|string port [,number|function timeout_or_callback=10]")
	 , JSDOCSTR("Connect to a remote port (number or service name) on the specified host (IP address or "
		        "host name), default *timeout* value is *10* (seconds).  Instead of a timeout, you can "
		        "pass a *callback* which runs with this set to the Socket when the connection completes. A "
		        "pending connection prevents another connect or descriptor replacement. close() suppresses "
		        "the callback; native closure waits for worker completion, including during event teardown.")
	 , 311},
	{"listen",      js_listen,      0,  JSTYPE_BOOLEAN, JSDOCSTR("")
	 , JSDOCSTR("Place socket in a state to listen for incoming connections (use before an accept)")
	 , 310},
	{"accept",      js_accept,      0,  JSTYPE_OBJECT,  JSDOCSTR("")
	 , JSDOCSTR("Accept an incoming connection, returns a new *Socket* object representing the new "
	            "connection")
	 , 310},
	{"write",       js_send,        1,  JSTYPE_ALIAS , NULL, NULL, 310},
	{"send",        js_send,        1,  JSTYPE_NUMBER,  JSDOCSTR("string data")
	 , JSDOCSTR("Send a string (AKA write). Returns the number of bytes accepted, zero when a nonblocking socket would block, or undefined on error before any bytes were accepted.  "
		        "Versions before 3.17 returned a bool true if all bytes were sent and false otherwise.")
	 , 310},
	{"writeln",     js_sendline,        1,  JSTYPE_ALIAS , NULL, NULL, 317},
	{"sendline",    js_sendline,        1,  JSTYPE_BOOLEAN, JSDOCSTR("string data")
	 , JSDOCSTR("Send a string (AKA write) with a carriage return line feed appended")
	 , 317},
	{"sendto",      js_sendto,      3,  JSTYPE_BOOLEAN, JSDOCSTR("string data, string address, number|string port")
	 , JSDOCSTR("Send data to a specific host (IP address or host name) and port (number or service name), for UDP sockets")
	 , 310},
	{"sendfile",    js_sendfile,    1,  JSTYPE_BOOLEAN, JSDOCSTR("string path/filename")
	 , JSDOCSTR("Send an entire file over the socket")
	 , 310},
	{"writeBin",    js_sendbin,     1,  JSTYPE_ALIAS , NULL, NULL, 31011},
	{"sendBin",     js_sendbin,     1,  JSTYPE_BOOLEAN, JSDOCSTR("number value [,number bytes=4]")
	 , JSDOCSTR("Send a binary integer over the socket, default number of bytes is 4 (32-bits)")
	 , 311},
	{"read",        js_recv,        1,  JSTYPE_ALIAS , NULL, NULL, 310},
	{"recv",        js_recv,        1,  JSTYPE_STRING,  JSDOCSTR("[number maxlen=512, [number timeout_sec=120]]")
	 , JSDOCSTR("Receive a string, default maxlen is 512 characters (AKA read)")
	 , 310},
	{"peek",        js_peek,        0,  JSTYPE_STRING,  JSDOCSTR("[number maxlen=512]")
	 , JSDOCSTR("Return up to maxlen bytes (default 512) without consuming them. TLS reads may return multiple bytes.")
	 , 310},
	{"readline",    js_recvline,    0,  JSTYPE_ALIAS , NULL, NULL, 310},
	{"readln",      js_recvline,    0,  JSTYPE_ALIAS , NULL, NULL, 31007},
	{"recvline",    js_recvline,    0,  JSTYPE_STRING,  JSDOCSTR("[number maxlen=512] [,number timeout=30]")
	 , JSDOCSTR("Receive a line-feed terminated string, default maxlen is 512 characters, default timeout is 30 seconds (AKA readline and readln)")
	 , 310},
	{"recvfrom",    js_recvfrom,    0,  JSTYPE_OBJECT,  JSDOCSTR("[bool binary=false] [,number maxlen=512] or [bool binary=true] [,number int_size=4]")
	 , JSDOCSTR("Receive data (string or integer) from a socket (typically UDP)\n"
		        "\nreturns object with *ip_address* and *port* of sender along with *data* properties\n"
		        "\n*binary* defaults to `false`, *maxlen* defaults to 512 chars, *int_size* defaults to 4 "
		        "bytes (32-bits)"
		        "\\\nA boolean argument is *binary* and must precede the length.")
	 , 311},
	{"readBin",     js_recvbin,     0,  JSTYPE_ALIAS , NULL, NULL, 31011},
	{"recvBin",     js_recvbin,     0,  JSTYPE_NUMBER,  JSDOCSTR("[number bytes=4]")
	 , JSDOCSTR("Receive a binary integer from the socket, default number of bytes is 4 (32-bits)")
	 , 311},
	{"getoption",   js_getsockopt,  1,  JSTYPE_NUMBER,  JSDOCSTR("string option")
	 , JSDOCSTR("Get socket option value, option may be socket option name (see `sockopts` in "
		        "`sockdefs.js`) or number")
	 , 310},
	{"setoption",   js_setsockopt,  2,  JSTYPE_BOOLEAN, JSDOCSTR("string option, number value")
	 , JSDOCSTR("Set socket option value, option may be socket option name (see `sockopts` in "
		        "`sockdefs.js`) or number")
	 , 310},
	{"ioctl",       js_ioctlsocket, 1,  JSTYPE_NUMBER,  JSDOCSTR("number command [,number argument=0]")
	 , JSDOCSTR("Send socket IOCTL (advanced)")
	 , 310},
	{"poll",        js_poll,        1,  JSTYPE_NUMBER,  JSDOCSTR("[number timeout=0] [,bool write=false]")
	 , JSDOCSTR("Poll socket for read or write ability (default is *read*), default timeout value is 0.0 "
		        "seconds (immediate timeout) returns -1 on error, 0 if the timeout passes without the "
		        "event triggering, and 1 if the socket is ready"
		        "\\\nArguments are matched by type and may be given in any order.")
	 , 310},
	{"on",      js_on,      2,  JSTYPE_NUMBER,  JSDOCSTR("string event, function callback")
	 , JSDOCSTR("Execute callback whenever socket is readable or writable, as specified by *event* (`'read'` or `'write'`).  Returns an id to be passed to "
	            "`js.clearOn()`")
	 , 31900},
	{"once",    js_once,    2,  JSTYPE_NUMBER,  JSDOCSTR("string event, function callback")
	 , JSDOCSTR("Execute callback next time socket is readable or writable, as specified by *event* (`'read'` or `'write'`).  Returns an id to be passed to "
	            "`js.clearOnce()`")
	 , 31900},
	{"clearOn", js_clearOn, 2,  JSTYPE_NUMBER,  JSDOCSTR("string event, number id")
	 , JSDOCSTR("Remove callback installed by Socket.on() for *event* (`'read'` or `'write'`)")
	 , 31900},
	{"clearOnce",   js_clearOnce,   2,  JSTYPE_NUMBER,  JSDOCSTR("string event, number id")
	 , JSDOCSTR("Remove callback installed by Socket.once() for *event* (`'read'` or `'write'`)")
	 , 31900},
	{0}
};

static JSBool js_socket_resolve(JSContext *cx, JSObject *obj, jsid id)
{
	char*  name = NULL;
	JSBool ret;

	if (id != JSID_VOID && id != JSID_EMPTY) {
		jsval idval;

		JS_IdToValue(cx, id, &idval);
		if (JSVAL_IS_STRING(idval)) {
			JSSTRING_TO_MSTRING(cx, JSVAL_TO_STRING(idval), name, NULL);
			HANDLE_PENDING(cx, name);
		}
	}

	ret = js_SyncResolve(cx, obj, name, js_socket_properties, js_socket_functions, NULL, 0);
	free(name);
	return ret;
}

static JSBool js_socket_enumerate(JSContext *cx, JSObject *obj)
{
	return js_socket_resolve(cx, obj, JSID_VOID);
}

JSClass js_socket_class = {
	"Socket"                /* name			*/
	, JSCLASS_HAS_PRIVATE | JSCLASS_HAS_RESERVED_SLOTS(1)    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_socket_get          /* getProperty	*/
	, js_socket_set          /* setProperty	*/
	, js_socket_enumerate    /* enumerate	*/
	, js_socket_resolve      /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, js_finalize_socket     /* finalize		*/
};

JSClass js_connected_socket_class = {
	"ConnectedSocket"               /* name			*/
	, JSCLASS_HAS_PRIVATE | JSCLASS_HAS_RESERVED_SLOTS(1)    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_socket_get          /* getProperty	*/
	, js_socket_set          /* setProperty	*/
	, js_socket_enumerate    /* enumerate	*/
	, js_socket_resolve      /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, js_finalize_socket     /* finalize		*/
};

JSClass js_listening_socket_class = {
	"ListeningSocket"               /* name			*/
	, JSCLASS_HAS_PRIVATE | JSCLASS_HAS_RESERVED_SLOTS(1)    /* flags		*/
	, JS_PropertyStub        /* addProperty	*/
	, JS_PropertyStub        /* delProperty	*/
	, js_socket_get          /* getProperty	*/
	, js_socket_set          /* setProperty	*/
	, js_socket_enumerate    /* enumerate	*/
	, js_socket_resolve      /* resolve		*/
	, JS_ConvertStub         /* convert		*/
	, js_finalize_socket     /* finalize		*/
};

static bool js_DefineSocketOptionsArray(JSContext *cx, JSObject *obj, int type)
{
	size_t           i;
	size_t           count = 0;
	jsval            val;
	JSObject*        array;
	socket_option_t* options;

	if ((options = getSocketOptionList()) == NULL)
		return false;

	if ((array = JS_NewArrayObject(cx, 0, NULL)) == NULL)
		return false;

	if (!JS_DefineProperty(cx, obj, "option_list", OBJECT_TO_JSVAL(array)
	                       , NULL, NULL, JSPROP_ENUMERATE))
		return false;

	for (i = 0; options[i].name != NULL; i++) {
		if (options[i].type && options[i].type != type)
			continue;
		val = STRING_TO_JSVAL(JS_NewStringCopyZ(cx, options[i].name));
		JS_SetElement(cx, array, count++, &val);
	}
	return true;
}

/* Socket Constructor (creates socket descriptor) */

JSObject* js_CreateSocketObjectWithoutParent(JSContext* cx, SOCKET sock, xp_tls_t session)
{
	JSObject*            obj;
	js_socket_private_t* p;
	int                  type = SOCK_STREAM;
	socklen_t            len;

	obj = JS_NewObject(cx, &js_socket_class, NULL, NULL);

	if (obj == NULL)
		return NULL;

	len = sizeof(type);
	getsockopt(sock, SOL_SOCKET, SO_TYPE, (char *)&type, &len);

	if (!js_DefineSocketOptionsArray(cx, obj, type))
		return NULL;

	if ((p = (js_socket_private_t*)malloc(sizeof(js_socket_private_t))) == NULL)
		return NULL;
	memset(p, 0, sizeof(js_socket_private_t));
	p->js_cb = js_find_callback(cx); /* so blocking reads can notice the script's termination (#1255) */

	p->sock = sock;
	p->external = true;
	p->network_byte_order = true;
	p->tls = session;
	p->tls_server = session != nullptr;
	p->unflushed = 0;
	p->tls_minver = 102;

	if (p->sock != INVALID_SOCKET) {
		len = sizeof(p->remote_addr);
		if (getpeername(p->sock, &p->remote_addr.addr, &len) == 0)
			p->is_connected = true;
	}

	if (!JS_SetPrivate(cx, obj, p)) {
		dbprintf(true, p, "JS_SetPrivate failed");
		return NULL;
	}

	dbprintf(false, p, "object created");

	return obj;
}

static bool
handle_addrs(char *host, struct sockaddr_in *addr4, socklen_t *addr4len, struct sockaddr_in6 *addr6, socklen_t *addr6len)
{
	in_addr_t         ia;
	union xp_sockaddr ia6;
	char *            p, *p2;
	struct addrinfo   hints;
	struct addrinfo * res = NULL;
	struct addrinfo * cur;
	int               i;

	// First, clean up for host:port style...
	p = strrchr(host, ':');
	/*
	 * If there isn't a [, and the first and last colons aren't the same
	 * it's assumed to be an IPv6 address
	 */
	if (host[0] != '[' && p != NULL && strchr(host, ':') != p)
		p = NULL;
	if (host[0] == '[') {
		host++;
		p2 = strrchr(host, ']');
		if (p2)
			*p2 = 0;
		if (p2 > p)
			p = NULL;
	}
	if (p != NULL)
		*p = 0;

	ia = parseIPv4Address(host);
	if (ia != INADDR_NONE) {
		if (*addr4len == 0) {
			addr4->sin_addr.s_addr = ia;
			*addr4len = sizeof(struct sockaddr_in);
		}
		return true;
	}

	if (inet_ptoaddr(host, &ia6, sizeof(ia6)) != NULL) {
		if (*addr6len == 0) {
			addr6->sin6_addr = ia6.in6.sin6_addr;
			*addr6len = sizeof(struct sockaddr_in6);
		}
		return true;
	}

	// So it's a hostname... resolve it into addr4 and addr6 if possible.
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = PF_UNSPEC;
	hints.ai_flags = AI_ADDRCONFIG | AI_PASSIVE;
	if ((i = getaddrinfo(host, NULL, &hints, &res)) != 0)
		return false;
	for (cur = res; cur && (*addr4len == 0 || *addr6len == 0); cur = cur->ai_next) {
		switch (cur->ai_family) {
			case AF_INET:
				if (*addr4len == 0) {
					addr4->sin_addr = ((struct sockaddr_in *)cur->ai_addr)->sin_addr;
					*addr4len = sizeof(struct sockaddr_in);
				}
				break;
			case AF_INET6:
				if (*addr6len == 0) {
					addr6->sin6_addr = ((struct sockaddr_in6 *)cur->ai_addr)->sin6_addr;
					*addr6len = sizeof(struct sockaddr_in6);
				}
				break;
		}
	}
	freeaddrinfo(res);

	return true;
}

static JSBool
js_connected_socket_constructor(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj;
	JSObject *           ao;
	jsval *              argv = JS_ARGV(cx, arglist);
	int32                type = SOCK_STREAM; /* default = TCP */
	int32                domain = PF_UNSPEC; /* default = IPvAny */
	int32                proto = IPPROTO_IP;
	char*                protocol = NULL;
	uintN                i;
	js_socket_private_t* p = NULL;
	jsval                v;
	struct addrinfo      hints;
	struct addrinfo *    res = NULL;
	struct addrinfo *    cur;
	char *               host = NULL;
	uint16_t             port;
	char                 pstr[6];
	jsrefcount           rc;
	scfg_t *             scfg;
	char                 error[256];
	uint16_t             bindport = 0;
	struct sockaddr_in   addr4;
	struct sockaddr_in6  addr6;
	socklen_t            addr4len;
	socklen_t            addr6len;
	struct sockaddr *    addr;
	socklen_t *          addrlen;
	bool                 sockbind = false;
	jsuint               count;
	int32                timeout = 10;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "Unable to get private runtime");
		return JS_FALSE;
	}

	if (argc < 2) {
		JS_ReportError(cx, "At least two arguments required (hostname and port)");
		return JS_FALSE;
	}
	// Optional arguments in an object...
	if (argc > 2 && !JSVAL_NULL_OR_VOID(argv[2])) {
		if (!JS_ValueToObject(cx, argv[2], &obj)) {
			JS_ReportError(cx, "Invalid third argument");
			return JS_FALSE;
		}
		if (JS_GetProperty(cx, obj, "domain", &v) && !JSVAL_IS_VOID(v)) {
			if (!JS_ValueToInt32(cx, v, &domain)) {
				JS_ReportError(cx, "Invalid domain property");
				return JS_FALSE;
			}
		}
		if (JS_GetProperty(cx, obj, "type", &v) && !JSVAL_IS_VOID(v)) {
			if (!JS_ValueToInt32(cx, v, &type)) {
				JS_ReportError(cx, "Invalid type property");
				return JS_FALSE;
			}
		}
		if (JS_GetProperty(cx, obj, "proto", &v) && !JSVAL_IS_VOID(v)) {
			if (!JS_ValueToInt32(cx, v, &proto)) {
				JS_ReportError(cx, "Invalid proto property");
				return JS_FALSE;
			}
		}
		if (JS_GetProperty(cx, obj, "timeout", &v) && !JSVAL_IS_VOID(v)) {
			if (!JS_ValueToInt32(cx, v, &timeout)) {
				JS_ReportError(cx, "Invalid timeout property");
				return JS_FALSE;
			}
		}
		if (JS_GetProperty(cx, obj, "protocol", &v) && !JSVAL_IS_VOID(v)) {
			JSVALUE_TO_MSTRING(cx, v, protocol, NULL);
			HANDLE_PENDING(cx, protocol);
		}
		if (JS_GetProperty(cx, obj, "bindport", &v) && !JSVAL_IS_VOID(v)) {
			bindport = js_port(cx, v, type);
			memset(&addr4, 0, sizeof(addr4));
			addr4.sin_family = AF_INET;
			addr4.sin_addr.s_addr = INADDR_ANY;
			addr4len = sizeof(addr4);
			addr4.sin_port = htons(bindport);
			memset(&addr6, 0, sizeof(addr6));
			addr6.sin6_family = AF_INET6;
			addr6.sin6_addr = in6addr_any;
			addr6len = sizeof(addr6);
			addr6.sin6_port = htons(bindport);
			sockbind = true;
		}
		if (JS_GetProperty(cx, obj, "bindaddrs", &v) && !JSVAL_IS_VOID(v)) {
			if (!sockbind) {
				memset(&addr4, 0, sizeof(addr4));
				addr4.sin_family = AF_INET;
				addr4.sin_addr.s_addr = INADDR_ANY;
				addr4.sin_port = htons(bindport);
				memset(&addr6, 0, sizeof(addr6));
				addr6.sin6_family = AF_INET6;
				addr6.sin6_addr = in6addr_any;
				addr6.sin6_port = htons(bindport);
				sockbind = true;
			}
			addr4len = 0;
			addr6len = 0;
			if (JSVAL_IS_OBJECT(v)) {
				ao = JSVAL_TO_OBJECT(v);
				if (ao == NULL || !JS_IsArrayObject(cx, ao)) {
					JS_ReportError(cx, "Invalid bindaddrs list");
					goto fail;
				}
				if (!JS_GetArrayLength(cx, ao, &count)) {
					JS_ReportError(cx, "Unable to get bindaddrs length");
					goto fail;
				}
				for (i = 0; i < count; i++) {
					if (!JS_GetElement(cx, ao, i, &v)) {
						JS_ReportError(cx, "Invalid bindaddrs entry");
						goto fail;
					}
					JSVALUE_TO_MSTRING(cx, v, host, NULL);
					HANDLE_PENDING(cx, host);
					rc = JS_SUSPENDREQUEST(cx);
					if (!handle_addrs(host, &addr4, &addr4len, &addr6, &addr6len)) {
						JS_RESUMEREQUEST(cx, rc);
						JS_ReportError(cx, "Unparsable bindaddrs entry");
						goto fail;
					}
					FREE_AND_NULL(host);
					JS_RESUMEREQUEST(cx, rc);
				}
			}
			else {
				JSVALUE_TO_MSTRING(cx, v, host, NULL);
				HANDLE_PENDING(cx, host);
				rc = JS_SUSPENDREQUEST(cx);
				if (!handle_addrs(host, &addr4, &addr4len, &addr6, &addr6len)) {
					JS_RESUMEREQUEST(cx, rc);
					JS_ReportError(cx, "Unparsable bindaddrs entry");
					goto fail;
				}
				FREE_AND_NULL(host);
				JS_RESUMEREQUEST(cx, rc);
			}
		}
	}
	JSVALUE_TO_MSTRING(cx, argv[0], host, NULL);
	HANDLE_PENDING(cx, host);
	port = js_port(cx, argv[1], type);
	if (port == 0) {
		JS_ReportError(cx, "Invalid port");
		goto fail;
	}

	obj = JS_NewObject(cx, &js_socket_class, NULL, NULL);
	if (obj == nullptr)
		goto fail;
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(obj));

	if ((p = (js_socket_private_t*)malloc(sizeof(js_socket_private_t))) == NULL) {
		JS_ReportError(cx, "malloc failed");
		goto fail;
	}
	memset(p, 0, sizeof(js_socket_private_t));
	p->js_cb = js_find_callback(cx); /* so blocking reads can notice the script's termination (#1255) */
	p->sock = INVALID_SOCKET;

	rc = JS_SUSPENDREQUEST(cx);
	snprintf(pstr, sizeof(pstr), "%hu", port);
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = domain;
	hints.ai_socktype = type;
	hints.ai_protocol = proto;
	hints.ai_flags = AI_ADDRCONFIG | AI_NUMERICSERV;
	if ((i = getaddrinfo(host, pstr, &hints, &res)) != 0) {
		JS_RESUMEREQUEST(cx, rc);
		JS_ReportError(cx, gai_strerror(i));
		goto fail;
	}
	for (cur = res; cur && p->sock == INVALID_SOCKET; cur = cur->ai_next) {
		if (p->sock == INVALID_SOCKET) {
			p->sock = socket(cur->ai_family, cur->ai_socktype, cur->ai_protocol);
			if (p->sock == INVALID_SOCKET)
				continue;
			if (set_socket_options(scfg, p->sock, protocol, error, sizeof(error))) {
				freeaddrinfo(res);
				JS_RESUMEREQUEST(cx, rc);
				JS_ReportError(cx, error);
				goto fail;
			}
			if (sockbind) {
				addr = NULL;
				switch (cur->ai_family) {
					case PF_INET:
						addr = (struct sockaddr *)&addr4;
						addrlen = &addr4len;
						break;
					case PF_INET6:
						addr = (struct sockaddr *)&addr6;
						addrlen = &addr6len;
						break;
				}
				if (addr == NULL)
					continue;
				if (*addrlen == 0)
					continue;
				if (bind(p->sock, addr, *addrlen) != 0) {
					sock_lprintf(p)(LOG_WARNING, "Unable to bind to local address");
					closesocket(p->sock);
					p->sock = INVALID_SOCKET;
					continue;
				}
			}
			/* Set to non-blocking for the connect */
			set_socket_nonblocking(p->sock, true);
		}

		if (connect(p->sock, cur->ai_addr, cur->ai_addrlen)) {
			switch (SOCKET_ERRNO) {
				case EINPROGRESS:
				case EINTR:
				case EAGAIN:
#if (EAGAIN != EWOULDBLOCK)
				case EWOULDBLOCK:
#endif
					for (; p->sock != INVALID_SOCKET;) {
						// TODO: Do clever timeout stuff here.
						if (socket_writable(p->sock, timeout * 1000)) {
							if (!socket_recvdone(p->sock, 0))
								goto connected;
							closesocket(p->sock);
							p->sock = INVALID_SOCKET;
							continue;
						}
						else {
							closesocket(p->sock);
							p->sock = INVALID_SOCKET;
							continue;
						}
					}

connected:
					memcpy(&p->remote_addr, cur->ai_addr, cur->ai_addrlen);
					break;
				default:
					closesocket(p->sock);
					p->sock = INVALID_SOCKET;
					continue;
			}
		}
	}
	freeaddrinfo(res);
	JS_RESUMEREQUEST(cx, rc);

	if (p->sock == INVALID_SOCKET) {
		JS_ReportError(cx, "Unable to connect to %s:%u", host, port);
		goto fail;
	}
	set_socket_nonblocking(p->sock, p->nonblocking);
	call_socket_open_callback(true);
	free(protocol);
	p->hostname = host;
	p->type = type;
	p->network_byte_order = true;
	p->unflushed = 0;
	p->is_connected = true;
	p->tls_minver = 102;

	if (!JS_SetPrivate(cx, obj, p)) {
		JS_ReportError(cx, "JS_SetPrivate failed");
		closesocket(p->sock);
		free(p);
		return JS_FALSE;
	}


	if (!js_DefineSocketOptionsArray(cx, obj, type)) {
		JS_ReportError(cx, "js_DefineSocketOptionsArray failed");
		JS_SetPrivate(cx, obj, NULL); // or the finalizer would use and free p again
		closesocket(p->sock);
		free(p);
		return JS_FALSE;
	}

	dbprintf(false, p, "object constructed");
	return JS_TRUE;

fail:
	if (p != nullptr) {
		if (p->sock != INVALID_SOCKET)
			closesocket(p->sock);
		free(p);
	}
	free(protocol);
	free(host);
	return JS_FALSE;
}

struct ls_cb_data {
	char *protocol;
	scfg_t *scfg;
	lprintf_fn lprintf;
};

static void
ls_cb(SOCKET sock, void *cbptr)
{
	struct ls_cb_data *cb = static_cast<ls_cb_data *>(cbptr);
	char               error[256];

	call_socket_open_callback(true);
	if (set_socket_options(cb->scfg, sock, cb->protocol, error, sizeof(error)))
		cb->lprintf(LOG_ERR, "%04d !ERROR %s", sock, error);
}

void sock_close_cb(SOCKET sock, void *cb_data)
{
	call_socket_open_callback(false);
}

static JSBool
js_listening_socket_constructor(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj;
	jsval *              argv = JS_ARGV(cx, arglist);
	int32                type = SOCK_STREAM; /* default = TCP */
	int32                domain = PF_UNSPEC; /* default = IPvAny */
	int32                proto = IPPROTO_IP;
	int                  retry_count = 0;
	int                  retry_delay = 15;
	char*                protocol = NULL;
	char *               interface = NULL;
	js_socket_private_t* p = NULL;
	jsval                v;
	uint16_t             port;
	jsrefcount           rc;
	scfg_t *             scfg;
	struct xpms_set *    set = NULL;
	struct ls_cb_data    cb;
	jsuint               count;
	int                  i;

	scfg = static_cast<scfg_t *>(JS_GetRuntimePrivate(JS_GetRuntime(cx)));
	if (scfg == NULL) {
		JS_ReportError(cx, "Unable to get private runtime");
		goto fail;
	}
	cb.scfg = scfg;
	cb.lprintf = cb_lprintf(js_find_callback(cx));
	if (argc < 3) {
		JS_ReportError(cx, "At least three arguments required (interfaces, port, and protocol)");
		goto fail;
	}
	if (argc > 3 && !JSVAL_NULL_OR_VOID(argv[3])) {
		if (!JS_ValueToObject(cx, argv[3], &obj)) {
			JS_ReportError(cx, "Invalid fourth argument");
			goto fail;
		}
		if (JS_GetProperty(cx, obj, "domain", &v) && !JSVAL_IS_VOID(v)) {
			if (!JS_ValueToInt32(cx, v, &domain)) {
				JS_ReportError(cx, "Invalid domain property");
				goto fail;
			}
		}
		if (JS_GetProperty(cx, obj, "type", &v) && !JSVAL_IS_VOID(v)) {
			if (!JS_ValueToInt32(cx, v, &type)) {
				JS_ReportError(cx, "Invalid type property");
				goto fail;
			}
		}
		if (JS_GetProperty(cx, obj, "proto", &v) && !JSVAL_IS_VOID(v)) {
			if (!JS_ValueToInt32(cx, v, &proto)) {
				JS_ReportError(cx, "Invalid proto property");
				goto fail;
			}
		}
		if (JS_GetProperty(cx, obj, "retry_count", &v) && !JSVAL_IS_VOID(v)) {
			if (!JS_ValueToInt32(cx, v, &retry_count)) {
				JS_ReportError(cx, "Invalid retry_count property");
				goto fail;
			}
		}
		if (JS_GetProperty(cx, obj, "retry_delay", &v) && !JSVAL_IS_VOID(v)) {
			if (!JS_ValueToInt32(cx, v, &retry_delay)) {
				JS_ReportError(cx, "Invalid retry_delay property");
				goto fail;
			}
		}
	}
	obj = NULL;
	port = js_port(cx, argv[1], type);
	JSVALUE_TO_MSTRING(cx, argv[2], protocol, NULL);
	HANDLE_PENDING(cx, protocol);
	cb.protocol = protocol;
	if (JSVAL_IS_OBJECT(argv[0])) {
		obj = JSVAL_TO_OBJECT(argv[0]);
		if (obj == NULL || !JS_IsArrayObject(cx, obj)) {
			JS_ReportError(cx, "Invalid interface list");
			goto fail;
		}
	}
	set = xpms_create(retry_count, retry_delay, cb.lprintf);
	if (set == NULL) {
		JS_ReportError(cx, "Unable to create socket set");
		goto fail;
	}
	set->sock_destroy = sock_close_cb;
	if (obj == NULL) {
		JSVALUE_TO_MSTRING(cx, argv[0], interface, NULL);
		HANDLE_PENDING(cx, interface);
		rc = JS_SUSPENDREQUEST(cx);
		if (!xpms_add(set, domain, type, proto, interface, port, protocol, NULL, ls_cb, NULL, &cb)) {
			free(interface);
			JS_RESUMEREQUEST(cx, rc);
			JS_ReportError(cx, "Unable to add host to socket set");
			goto fail;
		}
		free(interface);
		JS_RESUMEREQUEST(cx, rc);
	}
	else {
		if (!JS_GetArrayLength(cx, obj, &count)) {
			JS_ReportError(cx, "zero-length array");
			goto fail;
		}
		for (i = 0; (jsuint)i < count; i++) {
			if (!JS_GetElement(cx, obj, i, &v)) {
				cb.lprintf(LOG_WARNING, "Unable to get element %d from interface array", i);
				continue;
			}
			JSVALUE_TO_MSTRING(cx, v, interface, NULL);
			HANDLE_PENDING(cx, interface);
			rc = JS_SUSPENDREQUEST(cx);
			if (!xpms_add(set, domain, type, proto, interface, port, protocol, NULL, ls_cb, NULL, &cb)) {
				free(interface);
				JS_RESUMEREQUEST(cx, rc);
				JS_ReportError(cx, "Unable to add host to socket set");
				goto fail;
			}
			free(interface);
			JS_RESUMEREQUEST(cx, rc);
		}
	}

	obj = JS_NewObject(cx, &js_socket_class, NULL, NULL);
	if (obj == nullptr)
		goto fail;
	free(protocol); /* The set keeps its own copy for each listener */
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(obj));

	if ((p = (js_socket_private_t*)malloc(sizeof(js_socket_private_t))) == NULL) {
		JS_ReportError(cx, "malloc failed");
		xpms_destroy(set, sock_close_cb, nullptr);
		return JS_FALSE;
	}
	memset(p, 0, sizeof(js_socket_private_t));
	p->js_cb = js_find_callback(cx); /* so blocking reads can notice the script's termination (#1255) */
	p->type = type;
	p->set = set;
	p->set_owned = true;
	p->sock = INVALID_SOCKET;
	p->external = true;
	p->network_byte_order = true;
	p->unflushed = 0;
	p->local_port = port;
	p->tls_minver = 102;

	if (!JS_SetPrivate(cx, obj, p)) {
		JS_ReportError(cx, "JS_SetPrivate failed");
		xpms_destroy(set, sock_close_cb, nullptr);
		free(p);
		return JS_FALSE;
	}

	if (!js_DefineSocketOptionsArray(cx, obj, type)) {
		JS_ReportError(cx, "js_DefineSocketOptionsArray failed");
		JS_SetPrivate(cx, obj, NULL); // or the finalizer would use and free p again
		xpms_destroy(set, sock_close_cb, nullptr);
		free(p);
		return JS_FALSE;
	}


	dbprintf(false, p, "object constructed");

	return JS_TRUE;

fail:
	xpms_destroy(set, sock_close_cb, nullptr);
	free(protocol);
	return JS_FALSE;
}

static JSBool
js_socket_constructor(JSContext *cx, uintN argc, jsval *arglist)
{
	JSObject *           obj;
	jsval *              argv = JS_ARGV(cx, arglist);
	int32                type = SOCK_STREAM; /* default = TCP */
	int                  domain = AF_INET; /* default = IPv4 */
	uintN                i;
	js_socket_private_t* p;
	char*                protocol = NULL;
	bool                 from_descriptor = false;

	i = 0;
	if (JSVAL_IS_BOOLEAN(argv[i]) && argc > 1) {
		from_descriptor = JSVAL_TO_BOOLEAN(argv[i]);
		i++;
		if (from_descriptor) {
			uint32 sock;
			if (!JS_ValueToECMAUint32(cx, argv[i], &sock)) {
				JS_ReportError(cx, "Failed to convert socket descriptor to uint32");
				return JS_FALSE;
			}
			obj = js_CreateSocketObjectWithoutParent(cx, sock, nullptr);
			if (obj == NULL) {
				JS_ReportError(cx, "Failed to create external socket object");
				return JS_FALSE;
			}
			JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(obj));
			FREE_AND_NULL(protocol);
			return JS_TRUE;
		}
	}

	for (; i < argc; i++) {
		if (JSVAL_IS_NUMBER(argv[i])) {
			JS_ValueToInt32(cx, argv[i], &type);
		}
		else if (JSVAL_IS_BOOLEAN(argv[i])) {
			if (argv[i] == JSVAL_TRUE)
				domain = AF_INET6;
		}
		else if (JSVAL_IS_STRING(argv[i])) {
			if (protocol == NULL) {
				JSVALUE_TO_MSTRING(cx, argv[i], protocol, NULL);
				HANDLE_PENDING(cx, protocol);
			}
		}
	}

	obj = JS_NewObject(cx, &js_socket_class, NULL, NULL);
	if (obj == nullptr) {
		free(protocol);
		return JS_FALSE;
	}
	JS_SET_RVAL(cx, arglist, OBJECT_TO_JSVAL(obj));

	if ((p = (js_socket_private_t*)malloc(sizeof(js_socket_private_t))) == NULL) {
		JS_ReportError(cx, "malloc failed");
		free(protocol);
		return JS_FALSE;
	}
	memset(p, 0, sizeof(js_socket_private_t));
	p->js_cb = js_find_callback(cx); /* so blocking reads can notice the script's termination (#1255) */

	if ((p->sock = open_socket(domain, type, protocol)) == INVALID_SOCKET) {
		JS_ReportError(cx, "open_socket failed with error %d", SOCKET_ERRNO);
		free(protocol);
		free(p);
		return JS_FALSE;
	}
	free(protocol);
	p->type = type;
	p->network_byte_order = true;
	p->unflushed = 0;
	p->tls_minver = 102;

	if (!JS_SetPrivate(cx, obj, p)) {
		JS_ReportError(cx, "JS_SetPrivate failed");
		closesocket(p->sock);
		free(p);
		return JS_FALSE;
	}


	if (!js_DefineSocketOptionsArray(cx, obj, type)) {
		JS_ReportError(cx, "js_DefineSocketOptionsArray failed");
		JS_SetPrivate(cx, obj, NULL); // or the finalizer would use and free p again
		closesocket(p->sock);
		free(p);
		return JS_FALSE;
	}

	dbprintf(false, p, "object constructed");
	return JS_TRUE;
}

JSObject* js_CreateSocketClass(JSContext* cx, JSObject* parent)
{
	JSObject* sockobj;
	JSObject* sockproto;
	JSObject* csockobj;
	JSObject* lsockobj;
	jsval     val;
	JSObject* constructor;

	sockobj = JS_InitClass(cx, parent, NULL
	                       , &js_socket_class
	                       , js_socket_constructor
	                       , 0 /* number of constructor args */
	                       , NULL /* props, specified in constructor */
	                       , NULL /* funcs, specified in constructor */
	                       , NULL, NULL);
	if (sockobj == NULL)
		return sockobj;
	if (JS_GetProperty(cx, parent, js_socket_class.name, &val) && !JSVAL_NULL_OR_VOID(val)) {
		JS_ValueToObject(cx, val, &constructor);
		JS_DefineProperty(cx, constructor, "AF_INET", INT_TO_JSVAL(AF_INET), NULL, NULL
		                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		JS_DefineProperty(cx, constructor, "AF_INET6", INT_TO_JSVAL(AF_INET6), NULL, NULL
		                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		JS_DefineProperty(cx, constructor, "IPPROTO_IP", INT_TO_JSVAL(IPPROTO_IP), NULL, NULL
		                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		JS_DefineProperty(cx, constructor, "PF_INET", INT_TO_JSVAL(PF_INET), NULL, NULL
		                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		JS_DefineProperty(cx, constructor, "PF_INET6", INT_TO_JSVAL(PF_INET6), NULL, NULL
		                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		JS_DefineProperty(cx, constructor, "PF_UNSPEC", INT_TO_JSVAL(PF_UNSPEC), NULL, NULL
		                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		JS_DefineProperty(cx, constructor, "SOCK_DGRAM", INT_TO_JSVAL(SOCK_DGRAM), NULL, NULL
		                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
		JS_DefineProperty(cx, constructor, "SOCK_STREAM", INT_TO_JSVAL(SOCK_STREAM), NULL, NULL
		                  , JSPROP_PERMANENT | JSPROP_ENUMERATE | JSPROP_READONLY);
	}
	sockproto = JS_GetPrototype(cx, sockobj);
	csockobj = JS_InitClass(cx, parent, sockproto
	                        , &js_connected_socket_class
	                        , js_connected_socket_constructor
	                        , 2 /* number of constructor args */
	                        , NULL /* props, specified in constructor */
	                        , NULL /* funcs, specified in constructor */
	                        , NULL, NULL);
	(void)csockobj;
	lsockobj = JS_InitClass(cx, parent, sockproto
	                        , &js_listening_socket_class
	                        , js_listening_socket_constructor
	                        , 2 /* number of constructor args */
	                        , NULL /* props, specified in constructor */
	                        , NULL /* funcs, specified in constructor */
	                        , NULL, NULL);
	(void)lsockobj;

	return sockobj;
}

JSObject* js_CreateSocketObject(JSContext* cx, JSObject* parent, const char *name, SOCKET sock, xp_tls_t session)
{
	JSObject* obj;

	obj = js_CreateSocketObjectWithoutParent(cx, sock, session);
	if (obj == NULL)
		return NULL;
	JS_DefineProperty(cx, parent, name, OBJECT_TO_JSVAL(obj), NULL, NULL, JSPROP_ENUMERATE | JSPROP_READONLY);

	return obj;
}

JSObject* js_CreateSocketObjectFromSet(JSContext* cx, JSObject* parent, const char *name, struct xpms_set *set)
{
	JSObject*            obj;
	js_socket_private_t* p;
	int                  type = SOCK_STREAM;
	socklen_t            len;

	obj = JS_DefineObject(cx, parent, name, &js_socket_class, NULL
	                      , JSPROP_ENUMERATE | JSPROP_READONLY);

	if (obj == NULL)
		return NULL;

	if (set->sock_count < 1)
		return NULL;

	len = sizeof(type);
	getsockopt(set->socks[0].sock, SOL_SOCKET, SO_TYPE, (char *)&type, &len);

	if (!js_DefineSocketOptionsArray(cx, obj, type))
		return NULL;

	if ((p = (js_socket_private_t*)malloc(sizeof(js_socket_private_t))) == NULL)
		return NULL;
	memset(p, 0, sizeof(js_socket_private_t));
	p->js_cb = js_find_callback(cx); /* so blocking reads can notice the script's termination (#1255) */

	p->set = set;
	p->sock = INVALID_SOCKET;
	p->external = true;
	p->network_byte_order = true;
	p->unflushed = 0;
	p->tls_minver = 102;

	if (!JS_SetPrivate(cx, obj, p)) {
		dbprintf(true, p, "JS_SetPrivate failed");
		return NULL;
	}

	dbprintf(false, p, "object created");

	return obj;
}

#ifdef BUILD_JSDOCS
static jsSyncPropertySpec js_socket_class_doc_properties[] = {
/*		 name,	tinyid,	flags,	ver	*/
	{   "AF_INET",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	318
	    , JSDOCSTR("IPv4 address family") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "AF_INET6",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	318
	    , JSDOCSTR("IPv6 address family") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "IPPROTO_IP",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	32002
	    , JSDOCSTR("Default protocol for the socket type") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "PF_INET",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	318
	    , JSDOCSTR("IPv4 protocol family, for the *domain* argument") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "PF_INET6",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	318
	    , JSDOCSTR("IPv6 protocol family, for the *domain* argument") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "PF_UNSPEC",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	32002
	    , JSDOCSTR("IPv4 or IPv6, for the *domain* argument") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "SOCK_DGRAM",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	32002
	    , JSDOCSTR("Datagram (UDP) socket type") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{   "SOCK_STREAM",	0,	JSPROP_ENUMERATE | JSPROP_READONLY,	32002
	    , JSDOCSTR("Stream (TCP) socket type") JSDOCTYPE(JSDOC_TYPE_NUMBER)},
	{0}
};

void js_register_socket_docs(jsdoc_registry_t* reg)
{
	{
		jsdoc_object_t obj = {"Socket", js_socket_desc, 310, js_socket_properties, js_socket_functions, NULL, js_socket_desc_ctor, NULL, 0, js_socket_doc_properties};
		obj.kind = JSDOC_KIND_CLASS;

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"Socket (class)", NULL, 0, NULL, NULL, NULL, NULL, NULL, 0, js_socket_class_doc_properties};

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"ConnectedSocket", js_connsocket_desc, 317, NULL, NULL, NULL, js_connsocket_desc_ctor, NULL, 0};
		obj.kind = JSDOC_KIND_CLASS;

		jsdoc_registry_add(reg, &obj);
	}
	{
		jsdoc_object_t obj = {"ListeningSocket", js_listensocket_desc, 317, NULL, NULL, NULL, js_listensocket_desc_ctor, NULL, 0};
		obj.kind = JSDOC_KIND_CLASS;

		jsdoc_registry_add(reg, &obj);
	}
}
#endif

#endif  /* JAVSCRIPT */
