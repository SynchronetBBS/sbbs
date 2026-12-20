#include <limits.h>
#include <string.h>

#include "base64.h"
#include "deucessh.h"

DSSH_PUBLIC int
dssh_base64_encode(const uint8_t *in, size_t len, char *out, size_t outlen)
{
	if (in == NULL || out == NULL)
		return DSSH_ERROR_INVALID;

	/* Check the arithmetic and the API's int result before encoding. */
	if (len > SIZE_MAX - 2)
		return DSSH_ERROR_TOOLONG;
	size_t groups = (len + 2) / 3;
	if (groups > (SIZE_MAX - 1) / 4)
		return DSSH_ERROR_TOOLONG;
	size_t encoded_len = 4 * groups;
	if (encoded_len > INT_MAX || outlen < encoded_len + 1)
		return DSSH_ERROR_TOOLONG;
	return dssh_base64_encode_inner(in, len, out, encoded_len);
}

DSSH_PUBLIC int
dssh_format_sha256_fingerprint(const uint8_t *digest, size_t digest_len,
    char *out, size_t outlen)
{
	if (digest == NULL || digest_len != 32 || out == NULL)
		return DSSH_ERROR_INVALID;
	if (outlen < DSSH_SHA256_FINGERPRINT_SIZE)
		return DSSH_ERROR_TOOLONG;

	/* 32 bytes encode to 44 characters with one trailing '='. Keep the
	 * padded form separate so the caller needs only the final 51 bytes. */
	char encoded[45];
	int ret = dssh_base64_encode_inner(digest, digest_len, encoded, sizeof(encoded) - 1);
	if (ret < 0)
		return ret;
	if (ret != 44 || encoded[43] != '=')
		return DSSH_ERROR_INIT;
	memcpy(out, "SHA256:", 7);
	memcpy(out + 7, encoded, 43);
	out[50] = '\0';
	return 0;
}
