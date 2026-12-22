#include "ssh_userkey.h"
#include "base64.h"
#include "xpendian.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

static bool field_matches(FILE *fp, int *ch, const uint8_t *bytes, size_t len)
{
	for (size_t i = 0; i < len; ++i) {
		if (*ch != bytes[i])
			return false;
		*ch = fgetc(fp);
	}
	return true;
}

bool ssh_userkey_authorized(FILE *fp, const uint8_t *blob, size_t len)
{
	uint32_t type_len;
	if (!fp || !blob || len <= sizeof(type_len) || len > (INT_MAX / 4) * 3U)
		return false;
	memcpy(&type_len, blob, sizeof(type_len));
	type_len = BE_INT32(type_len);
	const uint8_t *type = blob + sizeof(type_len);
	if (!type_len || type_len > 64 || type_len >= len - sizeof(type_len))
		return false;
	for (uint32_t i = 0; i < type_len; ++i)
		if (type[i] < 33 || type[i] > 126 || type[i] == ',')
			return false;

	size_t encoded_len = (len + 2) / 3 * 4;
	char *encoded = malloc(encoded_len + 1);
	if (!encoded)
		return false;
	bool matched = false;
	if (b64_encode(encoded, encoded_len + 1, (const char *)blob, len) == (ssize_t)encoded_len) {
		size_t unpadded = encoded_len;
		while (unpadded && encoded[unpadded - 1] == '=')
			--unpadded;
		int ch = fgetc(fp);
		while (ch != EOF) {
			while (ch == ' ' || ch == '\t')
				ch = fgetc(fp);
			if (field_matches(fp, &ch, type, type_len) && (ch == ' ' || ch == '\t')) {
				do {
					ch = fgetc(fp);
				} while (ch == ' ' || ch == '\t');
				if (field_matches(fp, &ch, (const uint8_t *)encoded, unpadded)
				    && (ch != '=' || field_matches(fp, &ch, (const uint8_t *)encoded + unpadded, encoded_len - unpadded))
				    && (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || (ch == EOF && !ferror(fp)))) {
					matched = true;
					break;
				}
			}
			/* Comments and other keys can be arbitrarily long. */
			while (ch != EOF && ch != '\n')
				ch = fgetc(fp);
			if (ch == '\n')
				ch = fgetc(fp);
		}
	}
	free(encoded);
	return matched;
}
