#include "xp_tls_internal.h"

#ifdef _MSC_VER
#undef __STDC_NO_ATOMICS__
#endif
#include <stdatomic.h>

/* For outgoing connections follow browser behavior on TLS 1.2 EMS
 * negotiation and use Chromium's 100 KiB certificate list limit. */
static struct xp_tls_policy builtin_policy(bool server)
{
	struct xp_tls_policy policy = {
		.min_version = XP_TLS_VERSION_1_2,
		.max_version = XP_TLS_VERSION_1_3,
		.max_certificate_chain_size = server ? 65536 : 102400,
		.require_ems = server,
		.server_cipher_preference = true,
		.middlebox_compatibility = true,
	};
	return policy;
}

/* The critical section only copies a small value. No provider or user
 * callback runs with the lock held. A zero entry selects builtin. */
static atomic_flag policy_lock = ATOMIC_FLAG_INIT;
static struct xp_tls_policy defaults[2];

static bool supported_version(enum xp_tls_version version)
{
	return version == XP_TLS_VERSION_1_2 || version == XP_TLS_VERSION_1_3;
}

bool xp_tls_policy_valid(const struct xp_tls_policy *policy)
{
	return policy != NULL && supported_version(policy->min_version)
	    && supported_version(policy->max_version)
	    && policy->min_version <= policy->max_version
	    && policy->max_certificate_chain_size > 0
	    && policy->max_certificate_chain_size <= 0xffffff;
}

struct xp_tls_policy xp_tls_get_default_policy(bool server)
{
	while (atomic_flag_test_and_set_explicit(&policy_lock, memory_order_acquire))
		;
	struct xp_tls_policy policy = defaults[server];
	atomic_flag_clear_explicit(&policy_lock, memory_order_release);
	return policy.min_version == XP_TLS_VERSION_UNKNOWN ? builtin_policy(server) : policy;
}

int xp_tls_set_default_policy(bool server, const struct xp_tls_policy *policy)
{
	if (policy && !xp_tls_policy_valid(policy))
		return XP_TLS_ERR;
	while (atomic_flag_test_and_set_explicit(&policy_lock, memory_order_acquire))
		;
	defaults[server] = policy ? *policy : builtin_policy(server);
	atomic_flag_clear_explicit(&policy_lock, memory_order_release);
	return XP_TLS_OK;
}

bool xp_tls_resolve_policy(struct xp_tls_policy *out, bool server,
	const struct xp_tls_policy *policy, enum xp_tls_version minimum,
	enum xp_tls_version maximum, enum xp_tls_version psk_version)
{
	*out = policy ? *policy : xp_tls_get_default_policy(server);
	if (!xp_tls_policy_valid(out)
	    || (minimum != XP_TLS_VERSION_UNKNOWN && !supported_version(minimum))
	    || (maximum != XP_TLS_VERSION_UNKNOWN && !supported_version(maximum)))
		return false;
	if (minimum > out->min_version)
		out->min_version = minimum;
	if (maximum != XP_TLS_VERSION_UNKNOWN && maximum < out->max_version)
		out->max_version = maximum;
	if (psk_version != XP_TLS_VERSION_UNKNOWN) {
		if (psk_version < out->min_version || psk_version > out->max_version)
			return false;
		out->min_version = out->max_version = psk_version;
	}
	return out->min_version <= out->max_version;
}
