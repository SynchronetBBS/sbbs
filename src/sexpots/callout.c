/* SEXPOTS callout listeners. The service loop retains exclusive modem I/O.
 * This thread authenticates clients and hands off a single data socket. */
#define _CRT_RAND_S
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "callout.h"
#include "dirwrap.h"
#include "threadwrap.h"
#include "genwrap.h"
#include "comio.h"

#define MAX_CLIENTS 16
#define TOKEN_BYTES 32
#define PAIR_MS 15000
#define DRAIN_MS 10000

struct client {
	SOCKET fd;
	in_addr_t addr;
	bool data;
	bool authenticated;
	enum { DRAIN_NONE, DRAIN_WAIT, DRAIN_DONE, DRAIN_FAILED } drain;
	uint64_t deadline;
	char line[128];
	size_t used;
};

static SOCKET listeners[2] = { INVALID_SOCKET, INVALID_SOCKET };
static char ctrl_dir[INI_MAX_VALUE_LEN];
static char interface_addr[INI_MAX_VALUE_LEN] = "127.0.0.1";
static int ports[] = { 15200, 15201 };
static char main_ini[MAX_PATH + 1];
static int (*read_status)(void);
static bool started;

/* Protected by lock. Only the service loop changes BUSY to IDLE or
 * PENDING to ACTIVE. Only the listener thread reads client commands. */
static pthread_mutex_t lock;
static bool stopping, stopped;
static enum { LINE_BUSY, LINE_IDLE, LINE_RESERVED, LINE_PENDING, LINE_ACTIVE } state;
static struct client* owner;
static SOCKET pending = INVALID_SOCKET;
static char token[2 * TOKEN_BYTES + 1];
static uint64_t expires;
static uint64_t drain_deadline;

static bool make_token(void)
{
	static const char hex[] = "0123456789abcdef";
	unsigned int words[TOKEN_BYTES / sizeof(unsigned int)];
#ifdef _WIN32
	for (size_t i = 0; i < sizeof(words) / sizeof(*words); i++)
		if (rand_s(&words[i]) != 0)
			return false;
#else
	FILE* fp = fopen("/dev/urandom", "rb");
	if (fp == NULL)
		return false;
	bool ok = fread(words, sizeof(words), 1, fp) == 1;
	fclose(fp);
	if (!ok)
		return false;
#endif
	const unsigned char* bytes = (const unsigned char*)words;
	for (size_t i = 0; i < sizeof(words); i++) {
		token[2 * i] = hex[bytes[i] >> 4];
		token[2 * i + 1] = hex[bytes[i] & 15];
	}
	return true;
}

static bool matches(const char* a, const char* b)
{
	size_t len = strlen(a);
	if (len == 0 || len != strlen(b))
		return false;
	volatile unsigned diff = 0;
	for (size_t i = 0; i < len; i++)
		diff |= a[i] ^ b[i];
	return diff == 0;
}

/* Read the current Synchronet system password, never a copy in sexpots.ini. */
static bool password_ok(const char* supplied)
{
	FILE* fp = fopen(main_ini, "r");
	if (fp == NULL)
		return false;
	char password[INI_MAX_VALUE_LEN];
	iniReadString(fp, ROOT_SECTION, "password", "", password);
	fclose(fp);
	bool valid = password[0] && strlen(password) <= 40
	    && (supplied == NULL || matches(password, supplied));
	memset(password, 0, sizeof(password));
	return valid;
}

static bool reply(SOCKET fd, const char* text)
{
	int len = (int)strlen(text);
	return send(fd, text, len, 0) == len;
}

/* Close only a socket that the service loop has not yet taken. After
 * handoff, clearing owner asks the service loop to hang up and reset. */
static void release_line(void)
{
	if (pending != INVALID_SOCKET) {
		reply(pending, "BUSY\r\n");
		closesocket(pending);
		pending = INVALID_SOCKET;
	}
	if (state == LINE_PENDING || state == LINE_RESERVED)
		state = LINE_IDLE;
	if (owner)
		owner->deadline = xp_timer64() + 60000;
	owner = NULL;
	memset(token, 0, sizeof(token));
}

void callout_available(bool idle)
{
	if (!started)
		return;
	pthread_mutex_lock(&lock);
	if (!idle) {
		release_line();
		state = LINE_BUSY;
	} else if (state == LINE_BUSY)
		state = LINE_IDLE;
	pthread_mutex_unlock(&lock);
}

SOCKET callout_take(void)
{
	if (!started)
		return INVALID_SOCKET;
	pthread_mutex_lock(&lock);
	SOCKET fd = pending;
	if (fd != INVALID_SOCKET) {
		pending = INVALID_SOCKET;
		drain_deadline = 0;
		state = LINE_ACTIVE;
	}
	pthread_mutex_unlock(&lock);
	return fd;
}

/* Called with lock held. Either socket can signal the end of output first.
 * Keep the owner until hangup so a timeout can still return ERROR. */
static void start_drain(void)
{
	if (!drain_deadline)
		drain_deadline = xp_timer64() + DRAIN_MS;
}

void callout_data_eof(void)
{
	pthread_mutex_lock(&lock);
	start_drain();
	pthread_mutex_unlock(&lock);
}

bool callout_active(void)
{
	pthread_mutex_lock(&lock);
	bool active = state == LINE_ACTIVE && owner != NULL
	    && (!drain_deadline || xp_timer64() < drain_deadline);
	pthread_mutex_unlock(&lock);
	return active;
}

/* FIN and DRAIN travel on different sockets. Latch the result for the
 * owning client even when the service loop finishes before the request. */
void callout_complete(bool drained)
{
	pthread_mutex_lock(&lock);
	if (owner) {
		if (owner->drain == DRAIN_WAIT) {
			if (!reply(owner->fd, drained ? "OK\r\n" : "ERROR\r\n"))
				shutdown(owner->fd, SHUT_RDWR);
			owner->drain = DRAIN_NONE;
		} else
			owner->drain = drained ? DRAIN_DONE : DRAIN_FAILED;
	}
	release_line();
	state = LINE_BUSY;
	pthread_mutex_unlock(&lock);
}

static bool acquire(struct client* client)
{
	if (state != LINE_IDLE || (read_status() & (COM_DCD | COM_RING)))
		return reply(client->fd, "BUSY\r\n");
	if (!make_token())
		return reply(client->fd, "ERROR\r\n");
	client->drain = DRAIN_NONE;
	owner = client;
	state = LINE_RESERVED;
	expires = xp_timer64() + PAIR_MS;
	char response[96];
	SAFEPRINTF(response, "OK %s\r\n", token);
	return reply(client->fd, response);
}

static bool command(struct client* client)
{
	char* line = client->line;
	if (!client->authenticated) {
		if (strncmp(line, "AUTH ", 5) != 0)
			return false;
		if (client->data) {
			if (state != LINE_RESERVED || xp_timer64() >= expires
			    || owner->addr != client->addr || !matches(token, line + 5))
				return false;
			memset(token, 0, sizeof(token));
			pending = client->fd;
			client->fd = INVALID_SOCKET;
			state = LINE_PENDING;
			return true;
		}
		if (!password_ok(line + 5))
			return false;
		client->authenticated = true;
		return acquire(client);
	}
	/* Only one outstanding request. Dropping control still aborts a drain. */
	if (client->drain == DRAIN_WAIT)
		return false;
	if (strcmp(line, "DRAIN") == 0) {
		if (client == owner && state == LINE_ACTIVE) {
			start_drain();
			client->drain = DRAIN_WAIT;
			return true;
		}
		bool done = client->drain == DRAIN_DONE;
		client->drain = DRAIN_NONE;
		return reply(client->fd, done ? "OK\r\n" : "ERROR\r\n");
	}
	if (strcmp(line, "ACQUIRE") == 0)
		return acquire(client);
	if (strcmp(line, "STATUS") == 0 || strcmp(line, "DCD") == 0) {
		int bits = read_status();
		if (strcmp(line, "DCD") == 0)
			return reply(client->fd, bits & COM_DCD ? "OK 1\r\n" : "OK 0\r\n");
		char response[128];
		const char* use = owner == client ? (state == LINE_ACTIVE ? "ACTIVE" : "RESERVED")
		    : state == LINE_IDLE && !(bits & (COM_DCD | COM_RING)) ? "IDLE" : "BUSY";
		safe_snprintf(response, sizeof(response), "OK STATE=%s DCD=%d CTS=%d DSR=%d RI=%d\r\n",
		    use, !!(bits & COM_DCD), !!(bits & COM_CTS), !!(bits & COM_DSR), !!(bits & COM_RING));
		return reply(client->fd, response);
	}
	if (strcmp(line, "HANGUP") == 0 && owner == client) {
		release_line();
		return reply(client->fd, "OK\r\n");
	}
	if (strcmp(line, "QUIT") == 0) {
		reply(client->fd, "OK\r\n");
		return false;
	}
	return reply(client->fd, "ERROR\r\n");
}

/* Consume exactly one line. A client can pipeline the first AT command
 * behind the token without losing bytes to a buffered line reader. */
static bool read_command(struct client* client)
{
	while (client->used < sizeof(client->line) - 1) {
		char ch;
		int n = recv(client->fd, &ch, 1, 0);
		if (n == SOCKET_ERROR) {
			int err = SOCKET_ERRNO;
			return err == EWOULDBLOCK || err == EINTR;
		}
		if (n == 0 || ch == 0)
			return false;
		if (ch != '\n') {
			client->line[client->used++] = ch;
			continue;
		}
		if (client->used && client->line[client->used - 1] == '\r')
			client->used--;
		client->line[client->used] = 0;
		bool keep = command(client);
		memset(client->line, 0, sizeof(client->line));
		client->used = 0;
		client->deadline = xp_timer64() + 60000;
		return keep;
	}
	return false;
}

static bool nonblocking(SOCKET fd)
{
#ifdef _WIN32
	u_long on = 1;
#else
	int on = 1;
#endif
	return ioctlsocket(fd, FIONBIO, &on) == 0;
}

static void accept_client(struct client* clients, int index)
{
	union xp_sockaddr peer;
	socklen_t len = sizeof(peer);
	SOCKET fd = xp_accept(listeners[index], &peer, &len);
	if (fd == INVALID_SOCKET)
		return;
	for (int i = 0; i < MAX_CLIENTS; i++) {
		if (clients[i].fd != INVALID_SOCKET)
			continue;
		if (!nonblocking(fd))
			break;
		memset(&clients[i], 0, sizeof(clients[i]));
		clients[i].fd = fd;
		clients[i].data = index == 1;
		clients[i].addr = peer.in.sin_addr.s_addr;
		clients[i].deadline = xp_timer64() + 10000;
		return;
	}
	closesocket(fd);
}

static void serve(void* unused)
{
	struct client clients[MAX_CLIENTS];
	struct pollfd fds[MAX_CLIENTS + 2];
	(void)unused;
	for (int i = 0; i < MAX_CLIENTS; i++)
		clients[i].fd = INVALID_SOCKET;
	for (;;) {
		int count = 2;
		fds[0].fd = listeners[0];
		fds[1].fd = listeners[1];
		for (int i = 0; i < MAX_CLIENTS; i++)
			if (clients[i].fd != INVALID_SOCKET)
				fds[count++].fd = clients[i].fd;
		for (int i = 0; i < count; i++) {
			fds[i].events = POLLIN;
			fds[i].revents = 0;
		}
		int ready = poll(fds, count, 50);
		pthread_mutex_lock(&lock);
		if (stopping)
			break;
		uint64_t now = xp_timer64();
		if (state == LINE_RESERVED && now >= expires)
			release_line();
		int pos = 2;
		for (int i = 0; i < MAX_CLIENTS; i++) {
			struct client* c = &clients[i];
			if (c->fd == INVALID_SOCKET)
				continue;
			bool readable = fds[pos++].revents != 0;
			if ((c != owner && now >= c->deadline) || (readable && !read_command(c))) {
				if (c == owner)
					release_line();
				if (!c->authenticated)
					reply(c->fd, "ERROR\r\n");
				memset(c->line, 0, sizeof(c->line));
				closesocket(c->fd);
				c->fd = INVALID_SOCKET;
			}
		}
		for (int i = 0; i < 2; i++)
			if (ready > 0 && (fds[i].revents & POLLIN))
				accept_client(clients, i);
		pthread_mutex_unlock(&lock);
		if (ready < 0)
			SLEEP(50);
	}
	release_line();
	for (int i = 0; i < MAX_CLIENTS; i++)
		if (clients[i].fd != INVALID_SOCKET)
			closesocket(clients[i].fd);
	stopped = true;
	pthread_mutex_unlock(&lock);
}

void callout_stop(void)
{
	if (started) {
		pthread_mutex_lock(&lock);
		stopping = true;
		while (!stopped) {
			pthread_mutex_unlock(&lock);
			SLEEP(10);
			pthread_mutex_lock(&lock);
		}
		pthread_mutex_unlock(&lock);
		pthread_mutex_destroy(&lock);
		started = false;
	}
	for (int i = 0; i < 2; i++) {
		if (listeners[i] != INVALID_SOCKET)
			closesocket(listeners[i]);
		listeners[i] = INVALID_SOCKET;
	}
}

bool callout_configure(str_list_t ini)
{
	static bool enabled;
	enabled = iniGetBool(ini, "Callout", "Enabled", enabled);
	iniGetExistingString(ini, "Callout", "CtrlDirectory", "", ctrl_dir);
	iniGetExistingString(ini, "Callout", "Interface", "127.0.0.1", interface_addr);
	ports[0] = iniGetInteger(ini, "Callout", "StatusPort", ports[0]);
	ports[1] = iniGetInteger(ini, "Callout", "DataPort", ports[1]);
	return enabled;
}

const char* callout_start(int (*status)(void))
{
	const char* ctrl = *ctrl_dir ? ctrl_dir : getenv("SBBSCTRL");
	if (!ctrl || !*ctrl || strlen(ctrl) + sizeof("/main.ini") > sizeof(main_ini))
		return "Set [Callout] CtrlDirectory or SBBSCTRL";
	SAFECOPY(main_ini, ctrl);
	backslash(main_ini);
	strcat(main_ini, "main.ini");
	if (!password_ok(NULL))
		return "Cannot read a valid system password from main.ini";

	if (ports[0] < 1 || ports[0] > 65535 || ports[1] < 1 || ports[1] > 65535 || ports[0] == ports[1])
		return "Callout ports must be distinct and in 1..65535";
	struct sockaddr_in addr = {0};
	addr.sin_family = AF_INET;
	if (inet_pton(AF_INET, interface_addr, &addr.sin_addr) != 1)
		return "Callout Interface must be an IPv4 address";
	for (int i = 0; i < 2; i++) {
		addr.sin_port = htons((ushort)ports[i]);
		SOCKET fd = listeners[i] = socket(AF_INET, SOCK_STREAM | XP_SOCK_CLOEXEC, 0);
		if (fd == INVALID_SOCKET || !nonblocking(fd))
			return "Cannot create callout listener";
		int on = 1;
#ifdef _WIN32
		setsockopt(fd, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char*)&on, sizeof(on));
#else
		setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
#endif
		if (bind(fd, (struct sockaddr*)&addr, sizeof(addr)) != 0 || listen(fd, 8) != 0)
			return "Cannot open callout status and data listeners";
	}
	read_status = status;
	if (pthread_mutex_init(&lock, NULL) != 0)
		return "Cannot initialize callout lock";
	if (_beginthread(serve, 0, NULL) == (uintptr_t)-1) {
		pthread_mutex_destroy(&lock);
		return "Cannot start callout listener";
	}
	started = true;
	return NULL;
}
