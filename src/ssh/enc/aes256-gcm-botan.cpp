#include <botan/aead.h>
#include <botan/exceptn.h>
#include <cstring>
#include <memory>

#include "aes256-gcm.h"

namespace {
struct GcmContext {
	std::unique_ptr<Botan::AEAD_Mode> cipher;
	Botan::secure_vector<uint8_t> tail;
	size_t granularity;
	uint8_t iv[DSSH_GCM_IV];
	bool encrypt;
};
}

extern "C" DSSH_PRIVATE int
dssh_gcm_init(const uint8_t *key, const uint8_t *iv, bool encrypt, struct dssh_enc_ctx **out)
{
	try {
		auto ctx = std::make_unique<GcmContext>();
		ctx->cipher = Botan::AEAD_Mode::create_or_throw("AES-256/GCM",
		    encrypt ? Botan::Cipher_Dir::Encryption : Botan::Cipher_Dir::Decryption);
		ctx->granularity = ctx->cipher->update_granularity();
		if (ctx->cipher->tag_size() != DSSH_GCM_TAG || ctx->granularity == 0
		    || ctx->granularity > SIZE_MAX - DSSH_GCM_TAG)
			return DSSH_ERROR_INIT;
		ctx->tail.reserve(ctx->granularity + DSSH_GCM_TAG);
		ctx->cipher->set_key(key, DSSH_GCM_KEY);
		std::memcpy(ctx->iv, iv, sizeof(ctx->iv));
		ctx->encrypt = encrypt;
		*out = reinterpret_cast<dssh_enc_ctx *>(ctx.release());
		return 0;
	}
	catch (const std::bad_alloc&) {
		return DSSH_ERROR_ALLOC;
	}
	catch (...) {
		return DSSH_ERROR_INIT;
	}
}

extern "C" DSSH_PRIVATE int
dssh_gcm_packet(uint8_t *wire, size_t len, uint32_t seq, struct dssh_enc_ctx *opaque)
{
	(void)seq; /* RFC 5647 uses its own invocation counter. */
	if (len < 4 + DSSH_GCM_TAG)
		return DSSH_ERROR_INVALID;
	auto *ctx = reinterpret_cast<GcmContext *>(opaque);
	try {
		auto& cipher = *ctx->cipher;
		cipher.set_associated_data(wire, 4);
		cipher.start(ctx->iv, sizeof(ctx->iv));
		/* Process full groups in place. Only finish() needs a resizable
		 * buffer, retained for the partial group and authentication tag. */
		const size_t length = len - 4 - DSSH_GCM_TAG;
		const size_t bulk = length - length % ctx->granularity;
		uint8_t *data = wire + 4;
		if (bulk != 0 && cipher.process(data, bulk) != bulk)
			return DSSH_ERROR_INIT;
		auto& tail = ctx->tail;
		tail.assign(data + bulk, wire + len - (ctx->encrypt ? DSSH_GCM_TAG : 0));
		cipher.finish(tail);
		if (tail.size() != length - bulk + (ctx->encrypt ? DSSH_GCM_TAG : 0))
			return DSSH_ERROR_INIT;
		if (!tail.empty()) {
			std::memcpy(data + bulk, tail.data(), tail.size());
			if (!ctx->encrypt)
				dssh_secure_zero(tail.data(), tail.size());
		}
		dssh_gcm_advance(ctx->iv);
		return 0;
	}
	catch (const Botan::Invalid_Authentication_Tag&) {
		return DSSH_ERROR_INVALID;
	}
	catch (const std::bad_alloc&) {
		return DSSH_ERROR_ALLOC;
	}
	catch (...) {
		return DSSH_ERROR_INIT;
	}
}

extern "C" DSSH_PRIVATE void
dssh_gcm_cleanup(struct dssh_enc_ctx *ctx)
{
	delete reinterpret_cast<GcmContext *>(ctx);
}
