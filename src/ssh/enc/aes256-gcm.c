/* RFC 5647 and OpenSSH use the same authenticated packet transform. */
#include "deucessh-aead.h"
#include "deucessh-algorithms.h"
#include "aes256-gcm.h"

DSSH_PUBLIC int
dssh_register_aead_aes_256_gcm(void)
{
	static const struct dssh_aead_name names[] = {
		{DSSH_GCM_NAME, DSSH_AEAD_MAC_EXPLICIT},
		{DSSH_GCM_ALIAS, DSSH_AEAD_MAC_IMPLICIT},
	};
	static const struct dssh_aead_s module = {
		.names = names, .name_count = sizeof(names) / sizeof(*names),
		.bytes_per_key = UINT64_C(1) << 36,
		.key_size = DSSH_GCM_KEY, .iv_size = DSSH_GCM_IV,
		.blocksize = DSSH_GCM_BLOCK, .tag_size = DSSH_GCM_TAG,
		.init = dssh_gcm_init, .cleanup = dssh_gcm_cleanup,
		.encrypt = dssh_gcm_packet, .decrypt = dssh_gcm_packet,
	};
	return dssh_transport_register_aead(&module);
}
