#include "mqtt_client.h"
#include "tls_policy.h"

#include <climits>

#include "sockwrap.h"
#include "threadwrap.h"

#include "scfgdefs.h"
#include "userdat.h"
#include "sbbsdefs.h"

namespace mqtt5 {

Client::Client()
	: m_sock(INVALID_SOCKET)
	, m_tls_sess(nullptr)
	, m_connected(false)
	, m_last_error(0)
	, m_next_pid(1)
	, m_will_qos(0)
	, m_will_retain(false)
	, m_has_will(false)
	, m_keepalive(0)
	, m_last_send(0)
{
}

void Client::set_will(const char *topic, const void *payload, size_t len,
                      int qos, bool retain)
{
	if (topic && *topic) {
		m_will_topic = topic;
		if (payload && len > 0)
			m_will_payload.assign(static_cast<const uint8_t *>(payload),
			                     static_cast<const uint8_t *>(payload) + len);
		else
			m_will_payload.clear();
		m_will_qos = qos;
		m_will_retain = retain;
		m_has_will = true;
	} else {
		m_has_will = false;
	}
}

Client::~Client()
{
	disconnect();
}

const char *Client::error_str() const
{
	switch (m_last_error) {
	case 0: return "Success";
	case -1: return "Socket error";
	case -2: return "TLS error";
	case -3: return "Protocol error";
	case -4: return "Timeout";
	case -5: return "Auth rejected";
	default: return "Unknown error";
	}
}

bool Client::send_packet(const std::vector<uint8_t> &pkt)
{
	size_t offset = 0;
	while (offset < pkt.size()) {
		const size_t remaining = pkt.size() - offset;
		size_t sent;
		if (m_tls_sess) {
			if (xp_tls_push_timeout(m_tls_sess, pkt.data() + offset,
			    remaining, &sent, 10000) != XP_TLS_OK || sent == 0 || sent > remaining)
				return false;
		} else {
			// Winsock takes an int length, even on 64-bit builds.
			const int chunk = remaining > INT_MAX ? INT_MAX : static_cast<int>(remaining);
			auto n = sendsocket(m_sock, (const char *)pkt.data() + offset, chunk);
			if (n <= 0 || n > chunk)
				return false;
			sent = static_cast<size_t>(n);
		}
		offset += sent;
	}
	if (m_tls_sess && xp_tls_flush_timeout(m_tls_sess, 10000) != XP_TLS_OK)
		return false;
	m_last_send = time(NULL);
	return true;
}

int Client::recv_data(int timeout_ms)
{
	if (m_sock == INVALID_SOCKET)
		return -1;

	uint8_t buf[65536];
	size_t count;
	if (m_tls_sess) {
		int status = xp_tls_pop_timeout(m_tls_sess, buf, sizeof(buf), &count, timeout_ms);
		if (status == XP_TLS_TIMEOUT)
			return 0;
		if (status != XP_TLS_OK || count == 0)
			return -1;
	} else {
		if (!socket_readable(m_sock, timeout_ms))
			return 0;
		int n = recv(m_sock, (char *)buf, sizeof(buf), 0);
		if (n <= 0)
			return -1;
		count = n;
	}
	m_recv_buf.insert(m_recv_buf.end(), buf, buf + count);
	return 1;
}

int Client::pump(int timeout_ms)
{
	if (m_connected && m_keepalive > 0) {
		time_t now = time(NULL);
		if (now - m_last_send >= m_keepalive / 2) {
			uint8_t pingreq[] = { PINGREQ << 4, 0 };
			send_packet(std::vector<uint8_t>(pingreq, pingreq + 2));
		}
	}

	int rc = recv_data(timeout_ms);
	if (rc < 0) {
		m_last_error = -1;
		return -1;
	}

	while (m_recv_buf.size() >= 2) {
		uint8_t type, flags;
		uint32_t remaining;
		int hdr_len = read_fixed_header(m_recv_buf.data(), m_recv_buf.size(),
		                                type, flags, remaining);
		if (hdr_len == 0) break;
		if (hdr_len < 0) {
			m_last_error = -3;
			return -1;
		}
		size_t total = hdr_len + remaining;
		if (m_recv_buf.size() < total) break;

		handle_packet(type, flags, m_recv_buf.data() + hdr_len, remaining);
		m_recv_buf.erase(m_recv_buf.begin(), m_recv_buf.begin() + total);
	}
	return 0;
}

void Client::handle_packet(uint8_t type, uint8_t flags, const uint8_t *data, size_t len)
{
	switch (type) {
	case PUBLISH: {
		Reader r(data, len);
		std::shared_ptr<Message> msg;
		uint16_t pid;
		if (!parse_publish(r, flags, msg, pid))
			break;
		ReceivedMessage rm;
		rm.topic = msg->topic;
		rm.payload = msg->payload;
		rm.mid = pid;
		rm.qos = msg->qos();
		rm.retain = msg->retain();
		m_queue.push_back(rm);
		if (msg->qos() == 1)
			send_packet(build_ack(PUBACK, pid, 0));
		else if (msg->qos() == 2) {
			send_packet(build_ack(PUBREC, pid, 0));
		}
		break;
	}
	case PUBACK: {
		Reader r(data, len);
		uint16_t pid;
		uint8_t reason;
		Properties props;
		if (parse_ack(r, pid, reason, props))
			m_acked_pids.insert(pid);
		break;
	}
	case PUBCOMP: {
		Reader r(data, len);
		uint16_t pid;
		uint8_t reason;
		Properties props;
		if (parse_ack(r, pid, reason, props))
			m_acked_pids.insert(pid);
		break;
	}
	case PUBREC: {
		Reader r(data, len);
		uint16_t pid;
		uint8_t reason;
		Properties props;
		if (parse_ack(r, pid, reason, props))
			send_packet(build_ack(PUBREL, pid, 0));
		break;
	}
	case PUBREL: {
		Reader r(data, len);
		uint16_t pid;
		uint8_t reason;
		Properties props;
		if (parse_ack(r, pid, reason, props))
			send_packet(build_ack(PUBCOMP, pid, 0));
		break;
	}
	case SUBACK: {
		Reader r(data, len);
		uint16_t pid;
		if (r.read_u16(pid))
			m_acked_pids.insert(pid);
		break;
	}
	case PINGRESP:
		break;
	default:
		break;
	}
}

static int key_password(void *context, void *out, size_t capacity, size_t *len)
{
	const char *password = static_cast<const char *>(context);
	*len = strlen(password);
	if (out != nullptr) {
		if (*len > capacity)
			return XP_CRYPTO_ERR_BUFFER_TOO_SMALL;
		memcpy(out, password, *len);
	}
	return XP_CRYPTO_OK;
}

int Client::connect(const char *host, uint16_t port, const char *client_id,
                    const char *username, const char *password,
                    int keepalive, int protocol_version,
                    int tls_mode, const char *psk, const char *psk_identity,
                    const char *cafile, const char *certfile,
                    const char *keyfile, const char *keypass,
                    scfg_t *scfg,
                    int (*lprintf)(int level, const char *fmt, ...))
{
	if (protocol_version != 5) {
		m_last_error = -3;
		return -1;
	}

	disconnect();

	char portstr[16];
	struct addrinfo hints = {};
	struct addrinfo *res = NULL, *cur;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_flags = AI_ADDRCONFIG | AI_NUMERICSERV;
	snprintf(portstr, sizeof(portstr), "%hu", port);
	if (getaddrinfo(host, portstr, &hints, &res) != 0 || res == NULL) {
		m_last_error = -1;
		return -1;
	}

	for (cur = res; cur; cur = cur->ai_next) {
		m_sock = socket(cur->ai_family, cur->ai_socktype, cur->ai_protocol);
		if (m_sock == INVALID_SOCKET)
			continue;
		if (::connect(m_sock, cur->ai_addr, cur->ai_addrlen) == 0)
			break;
		closesocket(m_sock);
		m_sock = INVALID_SOCKET;
	}
	freeaddrinfo(res);

	if (m_sock == INVALID_SOCKET) {
		m_last_error = -1;
		return -1;
	}

	int nodelay = 1;
	setsockopt(m_sock, IPPROTO_TCP, TCP_NODELAY, (char *)&nodelay, sizeof(nodelay));

	if (tls_mode != MQTT_TLS_DISABLED) {
		xp_tls_policy policy;
		char policy_error[256];
		if (!sbbs_get_tls_policy(scfg, false, host, &policy, policy_error, sizeof policy_error)) {
			if (lprintf)
				lprintf(LOG_ERR, "MQTT client: %s", policy_error);
			disconnect();
			m_last_error = -2;
			return -1;
		}
		xp_tls_client_config config = {};
		config.server_name = host;
		config.policy = &policy;
		user_t user = {};
		std::vector<uint8_t> key;
		bool valid = true;
		if (tls_mode == MQTT_TLS_CERT) {
			config.trusted_cert_file = cafile && *cafile ? cafile : nullptr;
			config.server_auth = config.trusted_cert_file
			    ? XP_TLS_SERVER_AUTH_CERTIFICATE : XP_TLS_SERVER_AUTH_WEB_PKI;
			config.client_cert_file = certfile && *certfile ? certfile : nullptr;
			config.client_key_file = keyfile && *keyfile ? keyfile : nullptr;
			if (keypass && *keypass) {
				config.private_key_password = key_password;
				config.private_key_password_arg = const_cast<char *>(keypass);
			}
		} else {
			config.psk_version = XP_TLS_VERSION_1_2;
			config.psk_policy = XP_TLS_PSK_POLICY_TLS12_COMPATIBILITY;
			if (tls_mode == MQTT_TLS_SBBS) {
				user.number = 1;
				valid = scfg && getuserdat(scfg, &user) == USER_SUCCESS
				    && user.number == 1 && user_is_sysop(&user);
				config.psk_identity = strlwr(user.alias);
				config.psk = strlwr(user.pass);
				config.psk_len = strlen(user.pass);
			} else if (tls_mode == MQTT_TLS_PSK) {
				size_t len = psk ? strlen(psk) : 0;
				valid = len > 0 && len % 2 == 0;
				for (size_t i = 0; valid && i < len; i += 2) {
					valid = IS_HEXDIGIT(psk[i]) && IS_HEXDIGIT(psk[i + 1]);
					if (valid)
						key.push_back((HEX_CHAR_TO_INT(psk[i]) << 4) | HEX_CHAR_TO_INT(psk[i + 1]));
				}
				config.psk_identity = psk_identity;
				config.psk = key.data();
				config.psk_len = key.size();
			} else
				valid = false;
			valid = valid && config.psk_identity && *config.psk_identity && config.psk_len;
		}
		if (valid)
			m_tls_sess = xp_tls_client_open_config(m_sock, &config);
		if (!m_tls_sess) {
			if (lprintf)
				lprintf(LOG_ERR, "MQTT client: %s", valid ? xp_tls_last_err() : "Invalid TLS configuration");
			disconnect();
			m_last_error = -2;
			return -1;
		}
	}

	// Build and send CONNECT
	Writer w;
	w.write_utf8("MQTT");
	w.write_byte(5); // protocol version
	uint8_t connect_flags = 0x02; // clean start
	if (username && *username) connect_flags |= 0x80;
	if (password && *password) connect_flags |= 0x40;
	if (m_has_will) {
		connect_flags |= 0x04; // will flag
		connect_flags |= (m_will_qos & 3) << 3;
		if (m_will_retain)
			connect_flags |= 0x20;
	}
	w.write_byte(connect_flags);
	w.write_u16(keepalive);

	Properties connect_props;
	w.write_properties(connect_props);
	w.write_utf8(client_id ? client_id : "");
	if (m_has_will) {
		Properties will_props;
		w.write_properties(will_props);
		w.write_utf8(m_will_topic);
		w.write_u16(static_cast<uint16_t>(m_will_payload.size()));
		w.write_bytes(m_will_payload.data(), m_will_payload.size());
	}
	if (username && *username)
		w.write_utf8(username);
	if (password && *password)
		w.write_utf8(password);

	auto pkt = frame_packet((CONNECT << 4), w.take());
	if (!send_packet(pkt)) {
		if (lprintf)
			lprintf(LOG_ERR, "MQTT client: failed to send CONNECT packet");
		disconnect();
		m_last_error = -1;
		return -1;
	}

	// Wait for CONNACK
	for (int elapsed = 0; elapsed < 10000; elapsed += 100) {
		int rc = recv_data(100);
		if (rc < 0) {
			if (lprintf)
				lprintf(LOG_ERR, "MQTT client: connection lost waiting for CONNACK");
			disconnect();
			m_last_error = -1;
			return -1;
		}
		if (m_recv_buf.size() >= 2) {
			uint8_t type, flags;
			uint32_t remaining;
			int hdr_len = read_fixed_header(m_recv_buf.data(), m_recv_buf.size(),
			                                type, flags, remaining);
			if (hdr_len > 0 && m_recv_buf.size() >= (size_t)(hdr_len + remaining)) {
				if ((type) == CONNACK) {
					Reader r(m_recv_buf.data() + hdr_len, remaining);
					uint8_t ack_flags, reason;
					r.read_byte(ack_flags);
					r.read_byte(reason);
					m_recv_buf.erase(m_recv_buf.begin(),
					                 m_recv_buf.begin() + hdr_len + remaining);
					if (reason != 0) {
						disconnect();
						m_last_error = -5;
						return -1;
					}
					m_connected = true;
					m_keepalive = keepalive;
					m_last_error = 0;
					return 0;
				}
				m_recv_buf.erase(m_recv_buf.begin(),
				                 m_recv_buf.begin() + hdr_len + remaining);
			}
		}
	}
	disconnect();
	m_last_error = -4;
	return -1;
}

void Client::disconnect()
{
	if (m_connected) {
		auto pkt = build_disconnect(0);
		send_packet(pkt);
		m_connected = false;
	}
	if (m_tls_sess) {
		xp_tls_close(m_tls_sess, false);
		m_tls_sess = nullptr;
	}
	if (m_sock != INVALID_SOCKET) {
		closesocket(m_sock);
		m_sock = INVALID_SOCKET;
	}
	m_recv_buf.clear();
	m_queue.clear();
}

int Client::publish(const char *topic, const void *payload, size_t len,
                    int qos, bool retain, const Properties *props)
{
	if (!m_connected) {
		m_last_error = -1;
		return -1;
	}

	auto msg = std::make_shared<Message>();
	msg->type = PUBLISH;
	msg->flags = (qos << 1) | (retain ? 1 : 0);
	msg->topic = topic;
	if (payload && len > 0)
		msg->payload.assign((const uint8_t *)payload, (const uint8_t *)payload + len);
	if (props)
		msg->props = *props;

	uint16_t pid = 0;
	if (qos > 0)
		pid = m_next_pid++;
	if (m_next_pid == 0) m_next_pid = 1;

	auto pkt = build_publish(*msg, pid, false, qos);
	if (!send_packet(pkt)) {
		m_last_error = -1;
		return -1;
	}

	if (qos > 0) {
		for (int elapsed = 0; elapsed < 5000; elapsed += 50) {
			if (pump(50) < 0)
				return -1;
			if (m_acked_pids.count(pid)) {
				m_acked_pids.erase(pid);
				break;
			}
		}
	}

	m_last_error = 0;
	return 0;
}

int Client::subscribe(const char *topic, int qos)
{
	if (!m_connected) {
		m_last_error = -1;
		return -1;
	}

	uint16_t pid = m_next_pid++;
	if (m_next_pid == 0) m_next_pid = 1;

	Writer w;
	w.write_u16(pid);
	Properties props;
	w.write_properties(props);
	w.write_utf8(topic);
	w.write_byte(qos);

	auto pkt = frame_packet((SUBSCRIBE << 4) | 0x02, w.take());
	if (!send_packet(pkt)) {
		m_last_error = -1;
		return -1;
	}

	for (int elapsed = 0; elapsed < 5000; elapsed += 50) {
		if (pump(50) < 0)
			return -1;
		if (m_acked_pids.count(pid)) {
			m_acked_pids.erase(pid);
			break;
		}
	}

	m_last_error = 0;
	return 0;
}

ReceivedMessage *Client::read(int timeout_ms)
{
	if (!m_queue.empty()) {
		m_last_read = m_queue.front();
		m_queue.pop_front();
		return &m_last_read;
	}

	int remaining = timeout_ms;
	while (remaining > 0) {
		int chunk = remaining > 100 ? 100 : remaining;
		if (pump(chunk) < 0)
			return NULL;
		if (!m_queue.empty()) {
			m_last_read = m_queue.front();
			m_queue.pop_front();
			return &m_last_read;
		}
		remaining -= chunk;
	}
	return NULL;
}

bool Client::data_waiting()
{
	pump(0);
	return !m_queue.empty();
}

int Client::read_level()
{
	pump(0);
	return (int)m_queue.size();
}

} // namespace mqtt5
