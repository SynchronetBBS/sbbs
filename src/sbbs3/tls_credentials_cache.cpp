#include <mutex>
#include <chrono>
#include <tuple>
#include "dirwrap.h"
#include "tls_credentials.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

extern "C" int lprintf(int level, const char *fmt, ...);

// The keyset writer publishes by rename. Two publications can have the same
// recycle semaphore timestamp, so also watch the identity of the active file.
using keyset_stamp = std::tuple<uint64_t, uint64_t, uint64_t, uint64_t>;
static keyset_stamp active_keyset_stamp(const scfg_t *cfg)
{
	char path[sizeof(cfg->ctrl_dir) + sizeof("tls.keys")];
	snprintf(path, sizeof(path), "%stls.keys", cfg->ctrl_dir);
#ifdef _WIN32
	HANDLE file = CreateFileA(path, FILE_READ_ATTRIBUTES,
	    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
	if (file == INVALID_HANDLE_VALUE)
		return {};
	BY_HANDLE_FILE_INFORMATION info;
	BOOL ok = GetFileInformationByHandle(file, &info);
	CloseHandle(file);
	if (!ok)
		return {};
	return {info.dwVolumeSerialNumber, (uint64_t(info.nFileIndexHigh) << 32) | info.nFileIndexLow,
	    (uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow,
	    (uint64_t(info.ftLastWriteTime.dwHighDateTime) << 32) | info.ftLastWriteTime.dwLowDateTime};
#else
	struct stat st;
	if (stat(path, &st) != 0)
		return {};
	uint64_t modified = uint64_t(st.st_mtime) * 1000000000;
#if defined(__APPLE__)
	modified += st.st_mtimespec.tv_nsec;
#elif defined(_POSIX_VERSION) && _POSIX_VERSION >= 200809L
	modified += st.st_mtim.tv_nsec;
#endif
	return {st.st_dev, st.st_ino, st.st_size, modified};
#endif
}

// Shared by the handshake workers in this process. Each connection takes
// its own reference before releasing the lock, including during a recycle.
static std::mutex identity_mutex;
static struct cached_identity {
	xp_tls_server_credentials_t current = nullptr;
	char directory[sizeof(scfg_t::ctrl_dir)]{};
	keyset_stamp stamp;
	~cached_identity() { xp_tls_server_credentials_release(current); }
} identity;
static bool reload = true;
static int load_status;
static std::chrono::steady_clock::time_point retry_after;
static char recycle_file[sizeof(scfg_t::ctrl_dir) + sizeof("recycle")];
static time_t recycle_time;

// Standalone JS hosts have no server thread polling the recycle semaphore.
void sbbs_watch_tls_recycle_file(const scfg_t *cfg)
{
	std::lock_guard<std::mutex> lock(identity_mutex);
	snprintf(recycle_file, sizeof(recycle_file), "%srecycle", cfg->ctrl_dir);
}

int sbbs_acquire_tls_credentials(xp_tls_server_credentials_t *out, scfg_t *cfg)
{
	if (out == nullptr)
		return XP_CRYPTO_ERR_INVALID;
	*out = nullptr;
	if (cfg == nullptr)
		return XP_CRYPTO_ERR_INVALID;
	std::lock_guard<std::mutex> lock(identity_mutex);
	if (recycle_file[0]) {
		time_t stamp = fdate(recycle_file);
		if (stamp != recycle_time) {
			recycle_time = stamp;
			reload = true;
		}
	}
	if (strcmp(identity.directory, cfg->ctrl_dir) != 0) {
		xp_tls_server_credentials_release(identity.current);
		identity.current = nullptr;
		SAFECOPY(identity.directory, cfg->ctrl_dir);
		reload = true;
	}
	// Sample before loading so a concurrent replacement is seen on the next acquisition.
	const auto stamp = active_keyset_stamp(cfg);
	const bool retry = !identity.current || load_status == XP_CRYPTO_ERR_BUSY;
	if (reload || stamp != identity.stamp || (retry && std::chrono::steady_clock::now() >= retry_after)) {
		identity.stamp = stamp;
		load_status = sbbs_refresh_tls_credentials(&identity.current, cfg);
		reload = false;
		if (load_status == XP_CRYPTO_ERR_BUSY)
			retry_after = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
		else if (!identity.current)
			retry_after = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		if (load_status != XP_CRYPTO_OK && identity.current)
			lprintf(LOG_WARNING, "TLS credential reload failed (%s); retaining current identity",
			    xp_crypto_status_string(load_status));
	}
	if (!identity.current)
		return load_status;
	xp_tls_server_credentials_retain(identity.current);
	*out = identity.current;
	return XP_CRYPTO_OK;
}

void sbbs_invalidate_tls_credentials(const scfg_t *cfg)
{
	std::lock_guard<std::mutex> lock(identity_mutex);
	if (strcmp(identity.directory, cfg->ctrl_dir) == 0)
		reload = true;
}
