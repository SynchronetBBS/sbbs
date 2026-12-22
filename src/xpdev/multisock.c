// Multi-socket versions ofthe socket API...

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <fcntl.h>          /* fcntl, FD_CLOEXEC */
#endif
#include "gen_defs.h"
#include "sockwrap.h"
#include "dirwrap.h"
#include "genwrap.h"	/* SLEEP */
#include "multisock.h"
#include "haproxy.h"
#include <stdarg.h>

static void free_pending(struct xpms_set *, void (*sock_destroy)(SOCKET, void *), void *cbdata);

struct xpms_set* xpms_create(unsigned int retries, unsigned int wait_secs,
                             int (*lprintf)(int level, const char *fmt, ...))
{
	struct xpms_set *ret = (struct xpms_set *)calloc(1, sizeof(struct xpms_set));

	if (ret == NULL)
		return ret;
	ret->retries = retries;
	ret->wait_secs = wait_secs;
	ret->lprintf = lprintf;
	return ret;
}

void xpms_close(struct xpms_set *xpms_set, void (*sock_destroy)(SOCKET, void *), void *cbdata)
{
	size_t i;

	if (!xpms_set)
		return;
	free_pending(xpms_set, sock_destroy, cbdata);
	for (i = 0; i < xpms_set->sock_count; i++) {
		if (xpms_set->socks[i].sock != INVALID_SOCKET) {
			if (xpms_set->lprintf != NULL)
				xpms_set->lprintf(LOG_INFO, "%04d %s closing socket %s port %d"
				                  , xpms_set->socks[i].sock, xpms_set->socks[i].prot?xpms_set->socks[i].prot:"unknown"
				                  , xpms_set->socks[i].address
				                  , xpms_set->socks[i].port);
			closesocket(xpms_set->socks[i].sock);
			if (sock_destroy)
				sock_destroy(xpms_set->socks[i].sock, cbdata);
		}
		xpms_set->socks[i].sock = INVALID_SOCKET;
	}
}

void xpms_destroy(struct xpms_set *xpms_set, void (*sock_destroy)(SOCKET, void *), void *cbdata)
{
	size_t i;

	if (!xpms_set)
		return;
	xpms_close(xpms_set, sock_destroy, cbdata);
	for (i = 0; i < xpms_set->sock_count; i++) {
		FREE_AND_NULL(xpms_set->socks[i].address);
		FREE_AND_NULL(xpms_set->socks[i].prot);
	}
	FREE_AND_NULL(xpms_set->socks);
	free(xpms_set);
}

/* A socket whose bind failed, waiting to be bound again by xpms_accept() */
struct xpms_pending
{
	SOCKET				sock;
	void				*cb_data;
	int					domain;
	int					type;
	int					protocol;
	union xp_sockaddr	addr;
	socklen_t			addrlen;
	char				*address;
	uint16_t			port;
	char				*prot;
	bool				(*bind_init)(bool);
	unsigned int		tries;
	uint64_t			next_try;	/* xp_timer64() */
};

/* Closes a socket that sock_init was called on, which xpms_close() won't */
static void close_unlisted(struct xpms_set *xpms_set, SOCKET sock)
{
	closesocket(sock);
	if (xpms_set->sock_destroy)
		xpms_set->sock_destroy(sock, xpms_set->sock_destroy_cbdata);
}

/* Creates a socket for a listener, with the caller's socket options.
 * For a privileged port, the socket is created with the same raised
 * privileges as its bind(): some stacks (e.g. macOS/BSD) check a bind against
 * the credentials the socket was created with, not the caller's current ones,
 * and refuse a non-root socket a specific address on a port another user's
 * socket holds the wildcard address of (e.g. a system sshd on *:22). */
static SOCKET new_listener_socket(struct xpms_set *xpms_set, int domain, int type, int protocol
                                  , uint16_t port, const char *prot
                                  , void (*sock_init)(SOCKET, void *), bool (*bind_init)(bool), void *cbdata)
{
	SOCKET sock;
	bool   privileged = bind_init != NULL && port < IPPORT_RESERVED && port > 0;

	if (privileged)
		bind_init(false);
	sock = socket(domain, type | XP_SOCK_CLOEXEC, protocol);
	if (privileged)
		bind_init(true);
	if (sock == INVALID_SOCKET)
		return INVALID_SOCKET;
#ifdef _WIN32
	/* Prevent spawned child processes (timed events, native externals, CGI)
	   from inheriting - and thereby leaking - this listen socket.  An
	   inherited listen socket keeps the port bound in the kernel after we
	   exit, so an orphaned child can hold every server's ports open.  See
	   GitLab #1151. */
	SetHandleInformation((HANDLE)sock, HANDLE_FLAG_INHERIT, 0);
#else
	/* Same hazard on POSIX, where a fork()ed child inherits every open
	   descriptor: an external that outlives a recycle keeps this port
	   bound and the rebind fails with EADDRINUSE.  GitLab #1174.
	   XP_SOCK_CLOEXEC above already did this, atomically, wherever the
	   platform offers the creation flag; this covers the platforms that
	   don't. */
	{
		int fdflags = fcntl(sock, F_GETFD);
		if (fdflags == -1
		    || fcntl(sock, F_SETFD, fdflags | FD_CLOEXEC) == -1) {
			if (xpms_set->lprintf)
				xpms_set->lprintf(LOG_WARNING, "%04d !%s ERROR %d setting close-on-exec on port %d: %s"
				                  , sock, prot, errno
				                  , port, strerror(errno));
		}
	}
#endif
	if (sock_init)
		sock_init(sock, cbdata);
	return sock;
}

/* Binds (with the given retries) and listens. On failure, *bind_err is the
 * bind() error, with its description in bind_errstr, or 0 when the failure
 * was elsewhere; the socket is left open either way. */
static bool bind_listener(struct xpms_set *xpms_set, SOCKET sock, int type
                          , const struct sockaddr *addr, socklen_t addrlen, uint16_t port, const char *prot
                          , unsigned int retries, bool* terminated, bool (*bind_init)(bool)
                          , int *bind_err, char *bind_errstr, size_t errstr_size)
{
	int  result;
	char err[SOCKET_STRERROR_BUFLEN];

	*bind_err = 0;
	*bind_errstr = '\0';
	if (bind_init) {
		if (port < IPPORT_RESERVED && port > 0)
			bind_init(false);
	}
	/* Without retries, the caller reports the failure */
	result = retry_bind(sock, addr, addrlen, retries, xpms_set->wait_secs, prot, terminated
	                    , retries > 0 ? xpms_set->lprintf : NULL);
	/* Termination stops retry_bind() before bind(), leaving errno stale */
	if (result == -1 && (terminated == NULL || !*terminated)) {
		*bind_err = SOCKET_ERRNO;
		SOCKET_STRERROR(bind_errstr, errstr_size);
	}
	if (bind_init) {
		if (port < IPPORT_RESERVED && port > 0)
			bind_init(true);
	}
	if (result == -1)
		return false;

	if (type != SOCK_DGRAM) {
		if (listen(sock, SOMAXCONN) == -1) {
			if (xpms_set->lprintf)
				xpms_set->lprintf(LOG_WARNING, "%04d !%s ERROR %d listening on port %d: %s"
				                  , sock, prot, SOCKET_ERRNO
				                  , port, SOCKET_STRERROR(err, sizeof(err)));
			return false;
		}
	}
	return true;
}

static bool add_listener(struct xpms_set *xpms_set, SOCKET sock, int domain, int type, int protocol
                         , const char *addr, uint16_t port, const char *prot, void *cbdata)
{
	struct xpms_sockdef *new_socks;
	struct xpms_sockdef *def;

	new_socks = (struct xpms_sockdef *)realloc(xpms_set->socks, sizeof(struct xpms_sockdef) * (xpms_set->sock_count + 1));
	if (new_socks == NULL) {
		if (xpms_set->lprintf)
			xpms_set->lprintf(LOG_CRIT, "!%s ERROR out of memory adding to multisocket", prot);
		return false;
	}
	xpms_set->socks = new_socks;
	def = &xpms_set->socks[xpms_set->sock_count];
	memset(def, 0, sizeof(*def));
	def->address = strdup(addr);
	def->prot = strdup(prot);
	def->cb_data = cbdata;
	def->domain = domain;   /* Address/Protocol Family */
	def->type = type;
	def->protocol = protocol;
	def->port = port;
	def->sock = sock;
	xpms_set->sock_count++;
	return true;
}

static const char* sockaddr_str(const struct sockaddr *addr, socklen_t addrlen, char *buf, size_t size)
{
	union xp_sockaddr xaddr;

	memset(&xaddr, 0, sizeof xaddr);
	memcpy(&xaddr, addr, (size_t)addrlen < sizeof xaddr ? (size_t)addrlen : sizeof xaddr);
	inet_addrtop(&xaddr, buf, size);
	return buf;
}

/* Whether waiting may help a bind that failed with this error */
static bool bind_err_retryable(int bind_err)
{
	return bind_err != 0 && bind_err != EACCES && bind_err != EPERM;
}

static void log_bind_retry(struct xpms_set *xpms_set, const char *prot, const struct sockaddr *addr, socklen_t addrlen
                           , uint16_t port, int bind_err, const char *errstr, unsigned int retry)
{
	char addr_str[256];

	if (xpms_set->lprintf)
		xpms_set->lprintf(LOG_WARNING, "%s can't bind socket to %s port %hu (error %d: %s), will retry in %u seconds (%u of %u)"
		                  , prot, sockaddr_str(addr, addrlen, addr_str, sizeof addr_str), port, bind_err, errstr
		                  , xpms_set->wait_secs, retry, xpms_set->retries);
}

static void log_bind_failure(struct xpms_set *xpms_set, const char *prot, const struct sockaddr *addr, socklen_t addrlen
                             , uint16_t port, int bind_err, const char *errstr)
{
	char addr_str[256];

	if (xpms_set->lprintf)
		xpms_set->lprintf(LOG_CRIT, "!%s ERROR %d binding socket to %s port %hu: %s"
		                  , prot, bind_err, sockaddr_str(addr, addrlen, addr_str, sizeof addr_str), port, errstr);
}

static bool add_pending(struct xpms_set *xpms_set, SOCKET sock, int domain, int type, int protocol
                        , const struct sockaddr *addr, socklen_t addrlen, const char *address, uint16_t port
                        , const char *prot, bool (*bind_init)(bool), void *cbdata)
{
	struct xpms_pending *new_pending;
	struct xpms_pending *pend;

	if ((size_t)addrlen > sizeof(pend->addr))
		return false;
	new_pending = (struct xpms_pending *)realloc(xpms_set->pending, sizeof(struct xpms_pending) * (xpms_set->pending_count + 1));
	if (new_pending == NULL)
		return false;
	xpms_set->pending = new_pending;
	pend = &xpms_set->pending[xpms_set->pending_count];
	memset(pend, 0, sizeof(*pend));
	pend->sock = sock;
	memcpy(&pend->addr, addr, addrlen);
	pend->addrlen = addrlen;
	pend->address = strdup(address);
	pend->prot = strdup(prot);
	pend->cb_data = cbdata;
	pend->domain = domain;
	pend->type = type;
	pend->protocol = protocol;
	pend->port = port;
	pend->bind_init = bind_init;
	pend->next_try = xp_timer64() + (uint64_t)xpms_set->wait_secs * 1000;
	xpms_set->pending_count++;
	return true;
}

/* Removes pending entry i; its socket is the caller's */
static void remove_pending(struct xpms_set *xpms_set, size_t i)
{
	FREE_AND_NULL(xpms_set->pending[i].address);
	FREE_AND_NULL(xpms_set->pending[i].prot);
	xpms_set->pending_count--;
	memmove(&xpms_set->pending[i], &xpms_set->pending[i + 1]
	        , sizeof(struct xpms_pending) * (xpms_set->pending_count - i));
}

static void free_pending(struct xpms_set *xpms_set, void (*sock_destroy)(SOCKET, void *), void *cbdata)
{
	while (xpms_set->pending_count > 0) {
		closesocket(xpms_set->pending[0].sock);
		if (sock_destroy)
			sock_destroy(xpms_set->pending[0].sock, cbdata);
		remove_pending(xpms_set, 0);
	}
	FREE_AND_NULL(xpms_set->pending);
}

/* Tries again each pending bind that is due */
static void retry_pending(struct xpms_set *xpms_set)
{
	size_t               i;
	uint64_t             now = xp_timer64();
	struct xpms_pending *pend;
	int                  bind_err;
	char                 err[SOCKET_STRERROR_BUFLEN];

	for (i = 0; i < xpms_set->pending_count;) {
		pend = &xpms_set->pending[i];
		if (pend->next_try > now) {
			i++;
			continue;
		}
		pend->tries++;
		if (bind_listener(xpms_set, pend->sock, pend->type, &pend->addr.addr, pend->addrlen, pend->port, pend->prot
		                  , /* retries: */ 0, NULL, pend->bind_init, &bind_err, err, sizeof err)) {
			if (add_listener(xpms_set, pend->sock, pend->domain, pend->type, pend->protocol
			                 , pend->address, pend->port, pend->prot, pend->cb_data)) {
				if (xpms_set->lprintf)
					xpms_set->lprintf(LOG_INFO, "%s listening on socket %s port %hu", pend->prot, pend->address, pend->port);
			}
			else
				close_unlisted(xpms_set, pend->sock);
			remove_pending(xpms_set, i);
			continue;
		}
		if (bind_err_retryable(bind_err) && pend->tries < xpms_set->retries) {
			log_bind_retry(xpms_set, pend->prot, &pend->addr.addr, pend->addrlen, pend->port, bind_err, err, pend->tries + 1);
			pend->next_try = now + (uint64_t)xpms_set->wait_secs * 1000;
			i++;
			continue;
		}
		if (bind_err != 0)
			log_bind_failure(xpms_set, pend->prot, &pend->addr.addr, pend->addrlen, pend->port, bind_err, err);
		close_unlisted(xpms_set, pend->sock);
		remove_pending(xpms_set, i);
	}
}

/* timeout (ms), shortened to reach the next pending bind retry */
static unsigned int pending_timeout(struct xpms_set *xpms_set, unsigned int timeout)
{
	size_t   i;
	uint64_t now = xp_timer64();
	uint64_t next;
	uint64_t wait_ms;

	if (xpms_set->pending_count < 1)
		return timeout;
	next = xpms_set->pending[0].next_try;
	for (i = 1; i < xpms_set->pending_count; i++) {
		if (xpms_set->pending[i].next_try < next)
			next = xpms_set->pending[i].next_try;
	}
	wait_ms = next > now ? next - now : 0;
	return wait_ms < timeout ? (unsigned int)wait_ms : timeout;
}

/* Returns the number of sockets now listening; *deferred gets the number of
   failed binds left for xpms_accept() to retry */
static unsigned int add_sockets(struct xpms_set *xpms_set, int domain, int type,
                                int protocol, const char *addr, uint16_t port, const char *prot, bool* terminated,
                                void (*sock_init)(SOCKET, void *), bool (*bind_init)(bool), void *cbdata
                                , unsigned int *deferred)
{
	struct addrinfo  hints;
	struct addrinfo *res = NULL;
	struct addrinfo *cur;
	unsigned int     added = 0;
	int              ret;
	int              bind_err;
	char             port_str[6];
	char             err[SOCKET_STRERROR_BUFLEN];
	SOCKET           sock;
	bool             defer;
	unsigned int     bind_retries;

#ifndef _WIN32
	struct addrinfo      dummy;
	struct sockaddr_un   un_addr;
#endif

	*deferred = 0;
	defer = xpms_set->defer_failed_binds && xpms_set->retries > 0;
	bind_retries = defer ? 0 : xpms_set->retries;
#ifndef _WIN32
	if (domain == AF_UNIX) {
		memset(&dummy, 0, sizeof(dummy));
		memset(&un_addr, 0, sizeof(un_addr));
		dummy.ai_family = AF_UNIX;
		dummy.ai_socktype = type;
		dummy.ai_addr = (struct sockaddr *)&un_addr;
		un_addr.sun_family = AF_UNIX;

		if (strlen(addr) >= sizeof(un_addr.sun_path)) {
			if (xpms_set->lprintf)
				xpms_set->lprintf(LOG_ERR, "!%s ERROR %s is too long for a portable AF_UNIX socket", prot, addr);
			return 0;
		}
		strcpy(un_addr.sun_path, addr);
#ifdef SUN_LEN
		dummy.ai_addrlen = SUN_LEN(&un_addr);
#else
		dummy.ai_addrlen = offsetof(struct sockaddr_un, sun_path) + strlen(addr) + 1;
#endif
		if (fexist(addr))
			unlink(addr);
		res = &dummy;
	}
#endif
	if (res == NULL) {
		memset(&hints, 0, sizeof(hints));
		hints.ai_flags = AI_PASSIVE;
		hints.ai_family = domain;
		hints.ai_socktype = type;
		hints.ai_protocol = protocol;
		hints.ai_flags |= AI_NUMERICSERV;
#ifdef AI_ADDRCONFIG
		hints.ai_flags |= AI_ADDRCONFIG;
#endif
		sprintf(port_str, "%hu", port);
		if ((ret = getaddrinfo(addr, port_str, &hints, &res)) != 0) {
			if (xpms_set->lprintf)
				xpms_set->lprintf(LOG_CRIT, "!%s ERROR %d calling getaddrinfo() on %s", prot, ret, addr);
			return 0;
		}
	}

	for (cur = res; cur; cur = cur->ai_next) {
		sock = new_listener_socket(xpms_set, cur->ai_family, cur->ai_socktype, protocol, port, prot, sock_init, bind_init, cbdata);
		if (sock == INVALID_SOCKET)
			continue;
		if (bind_listener(xpms_set, sock, cur->ai_socktype, cur->ai_addr, cur->ai_addrlen, port, prot
		                  , bind_retries, terminated, bind_init, &bind_err, err, sizeof err)) {
			if (add_listener(xpms_set, sock, cur->ai_family, cur->ai_socktype, protocol, addr, port, prot, cbdata))
				added++;
			else
				close_unlisted(xpms_set, sock);
			continue;
		}
		if (defer && bind_err_retryable(bind_err)
		    && add_pending(xpms_set, sock, cur->ai_family, cur->ai_socktype, protocol, cur->ai_addr, cur->ai_addrlen
		                   , addr, port, prot, bind_init, cbdata)) {
			log_bind_retry(xpms_set, prot, cur->ai_addr, cur->ai_addrlen, port, bind_err, err, 1);
			(*deferred)++;
			continue;
		}
		/* Only with retries has retry_bind() logged the failure (#1533) */
		if (bind_retries == 0 && bind_err != 0)
			log_bind_failure(xpms_set, prot, cur->ai_addr, cur->ai_addrlen, port, bind_err, err);
		close_unlisted(xpms_set, sock);
	}

#ifndef _WIN32
	if (res != &dummy)
#endif
	freeaddrinfo(res);
	return added;
}

bool xpms_add(struct xpms_set *xpms_set, int domain, int type,
              int protocol, const char *addr, uint16_t port, const char *prot, bool* terminated,
              void (*sock_init)(SOCKET, void *), bool (*bind_init)(bool), void *cbdata)
{
	unsigned int deferred;

	return add_sockets(xpms_set, domain, type, protocol, addr, port, prot, terminated
	                   , sock_init, bind_init, cbdata, &deferred) > 0 || deferred > 0;
}

bool xpms_add_list(struct xpms_set *xpms_set, int domain, int type,
                   int protocol, str_list_t list, uint16_t default_port, const char *prot, bool* terminated,
                   void (*sock_init)(SOCKET, void *), bool (*bind_init)(bool), void *cbdata)
{
	char **      iface;
	char *       host;
	char *       host_str;
	char *       p, *p2;
	bool         one_good = false;
	unsigned int deferred;

	for (iface = list; iface && *iface; iface++) {
		WORD port = default_port;

		host = strdup(*iface);

		host_str = host;
		p = strrchr(host, ':');
		/*
		 * If there isn't a [, and the first and last colons aren't the same
		 * it's assumed to be an IPv6 address
		 */
		if (strchr(host, '[') == NULL && p != NULL && strchr(host, ':') != p)
			p = NULL;
		if (host[0] == '[') {
			host_str++;
			p2 = strrchr(host, ']');
			if (p2)
				*p2 = 0;
			if (p2 > p)
				p = NULL;
		}
		if (p != NULL) {
			*(p++) = 0;
			sscanf(p, "%hu", &port);
		}
		if (add_sockets(xpms_set, domain, type, protocol, host_str, port, prot, terminated, sock_init, bind_init, cbdata, &deferred) > 0) {
			if (xpms_set->lprintf)
				xpms_set->lprintf(LOG_INFO, "%s listening on socket %s port %hu", prot, host_str, port);
			one_good = true;
		}
		if (deferred > 0)
			one_good = true;
		free(host);
	}
	return one_good;
}

bool xpms_add_chararray_list(struct xpms_set *xpms_set, int domain, int type,
                             int protocol, const char *list, uint16_t default_port, const char *prot, bool* terminated,
                             void (*sock_init)(SOCKET, void *), bool (*bind_init)(bool), void *cbdata)
{
	str_list_t slist;
	bool       ret;

	slist = strListSplitCopy(NULL, list, ", \t\r\n");
	if (slist == NULL)
		return false;
	ret = xpms_add_list(xpms_set, domain, type, protocol, slist, default_port, prot, terminated,
	                    sock_init, bind_init, cbdata);
	strListFree(&slist);
	return ret;
}

/* Convert a binary variable into a hex string - used for printing in the debug log */
static void btox(char *hexstr, const char *srcbuf, size_t srcbuflen, size_t hexstrlen, int (*lprintf)(int level, const char *fmt, ...))
{
	size_t i;

	if (hexstrlen < srcbuflen * 2 + 1) {
		lprintf(LOG_WARNING, "btox hexstr buffer too small [%d] - not all data will be processed", hexstrlen);
		srcbuflen = hexstrlen / 2 - 1;
	}

	*hexstr = '\0';
	for (i = 0; i < srcbuflen; i++) {
		sprintf(hexstr + strlen(hexstr), "%02x", (unsigned char)srcbuf[i]);
	}
}

static bool read_socket(SOCKET sock, char *buffer, size_t len, int (*lprintf)(int level, const char *fmt, ...))
{
	size_t        i;
	int           rd;
	unsigned char ch;
	char          err[SOCKET_STRERROR_BUFLEN];

	for (i = 0; i < len; i++) {
		if (socket_readable(sock, 1000)) {
			rd = recv(sock, &ch, 1, 0);
			if (rd == 0) {
				lprintf(LOG_WARNING, "%04d multisock read_socket() - remote closed the connection", sock);
				return false;

			} else if (rd == 1) {
				buffer[i] = ch;

			} else {
				lprintf(LOG_WARNING, "%04d multisock read_socket() - failed to read from socket. Got [%d] with error [%s]", sock, rd, SOCKET_STRERROR(err, sizeof(err)));
				return false;
			}

		} else {
			lprintf(LOG_WARNING, "%04d multisock read_socket() - No data?", sock);
			return false;

		}
	}

	return true;
}

static bool read_socket_line(SOCKET sock, char *buffer, size_t buflen, int (*lprintf)(int level, const char *fmt, ...))
{
	size_t i;

	for (i = 0; i < buflen - 1; i++) {
		if (read_socket(sock, &buffer[i], 1, lprintf)) {
			switch (buffer[i]) {
				case 0:
					return false;
				case '\n':
					buffer[i + 1] = 0;
					return true;
			}

		} else {
			buffer[i] = 0;
			return false;
		}
	}

	buffer[i] = 0;
	return false;
}

SOCKET xpms_accept(struct xpms_set *xpms_set, union xp_sockaddr * addr,
                   socklen_t * addrlen, unsigned int timeout, uint32_t flags, void **cb_data)
{
#ifdef PREFER_POLL
	struct pollfd * fds;
	int             poll_timeout;
	nfds_t          scnt = 0;
#else
	fd_set          read_fs;
	struct timeval  tv;
	struct timeval *tvp;
	SOCKET          max_sock = 0;
#endif
	size_t          i;
	SOCKET          ret;
	char            hapstr[128];
	char            haphex[256];
	char *          p, *tok;
	long            l;
	void *          vp;
	bool            haproxy;

	if (xpms_set->pending_count > 0) {
		retry_pending(xpms_set);
		timeout = pending_timeout(xpms_set, timeout);
	}
	if (xpms_set->sock_count < 1) {
		/* Nothing to accept on (yet): wait instead of returning at once */
		if (timeout != XPMS_FOREVER)
			SLEEP(timeout);
		return INVALID_SOCKET;
	}

#ifdef PREFER_POLL
	fds = calloc(xpms_set->sock_count, sizeof(*fds));
	if (fds == NULL)
		return INVALID_SOCKET;
	for (i = 0; i < xpms_set->sock_count; i++) {
		if (xpms_set->socks[i].sock == INVALID_SOCKET)
			continue;
		fds[scnt].fd = xpms_set->socks[i].sock;
		fds[scnt].events = POLLIN;
		scnt++;
	}

	if (timeout == XPMS_FOREVER)
		poll_timeout = -1;
	else if (timeout > INT_MAX)
		poll_timeout = INT_MAX;
	else
		poll_timeout = timeout;

	switch (poll(fds, scnt, poll_timeout)) {
		case 0:
			free(fds);
			return INVALID_SOCKET;
		case -1:
			free(fds);
			return SOCKET_ERROR;
		default:
			scnt = 0;
			for (i = 0; i < xpms_set->sock_count; i++) {
				if (xpms_set->socks[i].sock == INVALID_SOCKET)
					continue;
				if (fds[scnt].revents & ~(POLLIN)) {
					scnt++;
					close_unlisted(xpms_set, xpms_set->socks[i].sock);
					xpms_set->lprintf(LOG_ERR, "%04d * Listening socket went bad", xpms_set->socks[i].sock);
					xpms_set->socks[i].sock = INVALID_SOCKET;
					continue;
				}
				if (fds[scnt++].revents & POLLIN) {
#else
	FD_ZERO(&read_fs);
	for (i = 0; i < xpms_set->sock_count; i++) {
		if (xpms_set->socks[i].sock == INVALID_SOCKET)
			continue;
		FD_SET(xpms_set->socks[i].sock, &read_fs);
		if (xpms_set->socks[i].sock >= max_sock)
			max_sock = xpms_set->socks[i].sock + 1;
	}

	if (timeout == XPMS_FOREVER)
		tvp = NULL;
	else {
		tv.tv_sec = timeout / 1000;
		tv.tv_usec = (timeout % 1000) * 1000;
		tvp = &tv;
	}
	switch (select(max_sock, &read_fs, NULL, NULL, tvp)) {
		case 0:
			return INVALID_SOCKET;
		case -1:
			return SOCKET_ERROR;
		default:
			for (i = 0; i < xpms_set->sock_count; i++) {
				if (xpms_set->socks[i].sock == INVALID_SOCKET)
					continue;
				if (FD_ISSET(xpms_set->socks[i].sock, &read_fs)) {
#endif
					if (cb_data)
						*cb_data = xpms_set->socks[i].cb_data;
					ret = xp_accept(xpms_set->socks[i].sock, addr, addrlen);
					if (ret == INVALID_SOCKET) {
						goto error_return;
					}
#ifdef _WIN32
					/* Likewise, don't let spawned children inherit this
					   accepted client socket (see GitLab #1151). */
					SetHandleInformation((HANDLE)ret, HANDLE_FLAG_INHERIT, 0);
#endif

					// Set host_ip from haproxy protocol, if its used
					// http://www.haproxy.org/download/1.8/doc/proxy-protocol.txt
					haproxy = (flags & XPMS_ACCEPT_FLAG_HAPROXY) != 0;
					if (haproxy && xpms_set->proxy_trusted != NULL && !xpms_set->proxy_trusted(addr)) {
						char peer[INET6_ADDRSTRLEN];
						xpms_set->lprintf(LOG_DEBUG, "%04d Not a trusted proxy, no PROXY protocol header expected: %s"
						                  , ret, inet_addrtop(addr, peer, sizeof peer));
						haproxy = false;
					}
					if (haproxy) {
						memset(addr, 0, sizeof(*addr));
						xpms_set->lprintf(LOG_DEBUG, "%04d Working out client address from HAProxy PROTO", ret);

						// Read the first line
						// In normal proxy usage, we shouldnt fail here - but if there is a badly implemented HAPROXY PROTO
						// or the user attempts to connect direct to the BBS (not via the proxy) there could be anything
						// received (IAC sequences, SSH setup, or just badness)
						if (!read_socket_line(ret, hapstr, 108, xpms_set->lprintf)) {
							btox(haphex, hapstr, strlen(hapstr), sizeof(haphex), xpms_set->lprintf);
							xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY looking for version - failed [%s]", ret, haphex);
							closesocket(ret);
							goto error_return;
						}

						btox(haphex, hapstr, strlen(hapstr) > 16 ? 16 : strlen(hapstr), sizeof(haphex), xpms_set->lprintf);
						xpms_set->lprintf(LOG_DEBUG, "%04d * HAPROXY looking for version - 1st %d bytes received [%s] of (%d)", ret, strlen(hapstr) > 16 ? 16 : strlen(hapstr), haphex, strlen(hapstr));

						// v1 of the protocol uses plain text, starting with "PROXY "
						// eg: "PROXY TCP4 255.255.255.255 255.255.255.255 65535 65535\r\n"
						if (strncmp((char *)hapstr, "PROXY ", 6) == 0) {
							xpms_set->lprintf(LOG_DEBUG, "%04d * HAPROXY PROTO v1", ret);

							tok = &hapstr[6];
							// IPV4
							if (strncmp(tok, "TCP4 ", 5) == 0) {
								tok += 5;
								xpms_set->lprintf(LOG_DEBUG, "%04d * HAPROXY Proto TCP4", ret, hapstr);
								addr->addr.sa_family = AF_INET;
								if (addrlen)
									*addrlen = sizeof(struct sockaddr_in);
								vp = &addr->in.sin_addr;
								// IPV6
							} else if (strncmp(tok, "TCP6 ", 5) == 0) {
								tok += 5;
								xpms_set->lprintf(LOG_DEBUG, "%04d * HAPROXY Proto TCP6", ret, hapstr);
								addr->addr.sa_family = AF_INET6;
								if (addrlen)
									*addrlen = sizeof(struct sockaddr_in6);
								vp = &addr->in6.sin6_addr;
								// Unknown?
							} else {
								xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY Unknown Protocol", ret);
								closesocket(ret);
								goto error_return;
							}

							// Look for the space between the next IP
							p = strchr(tok, ' ');
							if (p == NULL) {
								xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY Couldnt find IP address", ret);
								closesocket(ret);
								goto error_return;
							}
							*p = 0;
							if (inet_pton(addr->addr.sa_family, tok, vp) != 1) {
								xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY Unable to parse %s address [%s]", ret, addr->addr.sa_family == AF_INET ? "IPv4" : "IPv6", tok);
								closesocket(ret);
								goto error_return;
							}
							tok = p + 1;
							// Look for the space before the port number
							p = strchr(tok, ' ');
							if (p == NULL) {
								xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY Couldnt find port", ret);
								closesocket(ret);
								goto error_return;
							}
							tok = p + 1;
							l = strtol(tok, NULL, 10);
							if (l <= 0 || l > UINT16_MAX) {
								xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY Source port out of range", ret);
								closesocket(ret);
								goto error_return;
							}
							switch (addr->addr.sa_family) {
								case AF_INET:
									addr->in.sin_port = htons((unsigned short)l);
									break;
								case AF_INET6:
									addr->in6.sin6_port = htons((unsigned short)l);
									break;
							}

							// v2 is in binary with the first 12 bytes "\x0D\x0A\x0D\x0A\x00\x0D\x0A\x51\x55\x49\x54\x0A"
							// we'll compare the 1st 6 bytes here, since we are determining if we are v1 or v2.
						} else if (strcmp((char *)hapstr, "\r\n") == 0) {
							xpms_set->lprintf(LOG_DEBUG, "%04d * HAPROXY PROTO v2", ret);

							// OK, just for sanity, our next 10 chars should be v2...
							memset(hapstr, 0, 10);
							if (read_socket(ret, hapstr, 10, xpms_set->lprintf) == false || memcmp(hapstr, "\x0D\x0A\x00\x0D\x0A\x51\x55\x49\x54\x0A", 10) != 0) {
								btox(haphex, hapstr, 10, sizeof(haphex), xpms_set->lprintf);
								xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY Something went wrong - incomplete v2 setup [%s]", ret, haphex);
								closesocket(ret);
								goto error_return;
							}

							// Command and Version
							if (read_socket(ret, hapstr, 1, xpms_set->lprintf) == false) {
								btox(haphex, hapstr, 1, sizeof(haphex), xpms_set->lprintf);
								xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY looking for Version/Command - failed [%s]", ret, haphex);
								closesocket(ret);
								goto error_return;
							}
							xpms_set->lprintf(LOG_DEBUG, "%04d * HAPROXY Version [%x]", ret, (hapstr[0] >> 4) & 0x0f); //Should be 2

							// Check the version
							switch ((hapstr[0] >> 4) & 0x0f) {
								case 0x02:
									break;
								default:
									xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY invalid version [%x]", ret, (hapstr[0] >> 4) & 0x0f);
									closesocket(ret);
									goto error_return;
							}

							xpms_set->lprintf(LOG_DEBUG, "%04d * HAPROXY Command [%x]", ret, hapstr[0] & 0x0f); //0=Local/1=Proxy

							// Check the command
							switch (hapstr[0] & 0x0f) {
								case HAPROXY_LOCAL:
									xpms_set->lprintf(LOG_INFO, "%04d * HAPROXY health check - we are alive!", ret);
									closesocket(ret);
									goto error_return;
								case HAPROXY_PROXY:
									break;
								default:
									xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY invalid command [%x]", ret, hapstr[0] & 0x0f);
									closesocket(ret);
									goto error_return;
							}

							// Protocol and Family
							if (read_socket(ret, hapstr, 1, xpms_set->lprintf) == false) {
								btox(haphex, hapstr, 1, sizeof(haphex), xpms_set->lprintf);
								xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY looking for Protocol/Family - failed [%s]", ret, haphex);
								closesocket(ret);
								goto error_return;
							}
							xpms_set->lprintf(LOG_DEBUG, "%04d * HAPROXY Protocol [%x]", ret, hapstr[0] & 0x0f); //0=Unspec/1=AF_INET/2=AF_INET6/3=AF_UNIX
							l = (hapstr[0] >> 4) & 0x0f;
							xpms_set->lprintf(LOG_DEBUG, "%04d * HAPROXY Family [%x]", ret, l); //0=UNSPEC/1=STREAM/2=DGRAM

							// Address Length - 2 bytes
							if (read_socket(ret, hapstr, 2, xpms_set->lprintf) == false) {
								btox(haphex, hapstr, 2, sizeof(haphex), xpms_set->lprintf);
								xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY looking for address length - failed [%s]", ret, haphex);
								closesocket(ret);
								goto error_return;
							}
							i = ntohs(*(uint16_t*)hapstr);
							xpms_set->lprintf(LOG_DEBUG, "%04d * HAPROXY Address Length [%d]", ret, i);

							switch (l) {
								// IPv4 - AF_INET
								case HAPROXY_AFINET:
									if (i != 12) {
										xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY Something went wrong - IPv4 address length is incorrect", ret);
										closesocket(ret);
										goto error_return;
									}
									addr->in.sin_family = AF_INET;
									if (read_socket(ret, hapstr, i, xpms_set->lprintf) == false) {
										xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY looking for IPv4 address - failed", ret);
										closesocket(ret);
										goto error_return;
									}
									memcpy(&addr->in.sin_addr.s_addr, hapstr, 4);
									memcpy(&addr->in.sin_port, &hapstr[8], 2);
									if (addrlen)
										*addrlen = sizeof(struct sockaddr_in);

									break;

								// IPv6 - AF_INET6
								case HAPROXY_AFINET6:
									if (i != 36) {
										xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY Something went wrong - IPv6 address length is incorrect.", ret);
										closesocket(ret);
										goto error_return;
									}
									addr->in6.sin6_family = AF_INET6;
									if (read_socket(ret, hapstr, i, xpms_set->lprintf) == false) {
										xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY looking for IPv6 address - failed", ret);
										closesocket(ret);
										goto error_return;
									}
									memcpy(&addr->in6.sin6_addr.s6_addr, hapstr, 16);
									memcpy(&addr->in6.sin6_port, &hapstr[32], 2);
									if (addrlen)
										*addrlen = sizeof(struct sockaddr_in6);

									break;

								default:
									xpms_set->lprintf(LOG_ERR, "%04d * HAPROXY Unknown Family [%x]", ret, l);
									closesocket(ret);
									goto error_return;
							}

						} else {
							xpms_set->lprintf(LOG_ERR, "%04d Unknown HAProxy Initialisation - is HAProxy used?", ret);
							closesocket(ret);
							goto error_return;
						}

						hapstr[0] = 0;
						inet_addrtop(addr, hapstr, sizeof(hapstr));
						xpms_set->lprintf(LOG_INFO, "%04d * HAPROXY Source [%s]", ret, hapstr);

#ifdef PREFER_POLL
						free(fds);
#endif
						return ret;
					} else {
#ifdef PREFER_POLL
						free(fds);
#endif
						return ret;
					}
				}
			}
	}

error_return:
#ifdef PREFER_POLL
	free(fds);
#endif
	return INVALID_SOCKET;
}
