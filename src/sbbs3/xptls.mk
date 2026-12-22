include $(SRC_ROOT)/build/CMakeSubproject.gmake
# Botan minor releases can change the C++ ABI. Build both archives against
# the SDK selected on this host, even when hosts share a build directory.
ifeq ($(CRYPTO_BACKEND),Botan)
 ifdef USE_VENDORED_BOTAN
  SBBS_BOTAN_SUFFIX := -vendored
  SBBS_BOTAN_LIBDIR := $(abspath $(BOTAN_IDIR))/lib
 else
  SBBS_BOTAN_SUFFIX := -$(shell PKG_CONFIG_PATH="$(PKG_CONFIG_PATH)" pkg-config --modversion botan-3)
  SBBS_BOTAN_LIBDIR := $(shell PKG_CONFIG_PATH="$(PKG_CONFIG_PATH)" pkg-config --variable=libdir botan-3)
 endif
 # Other dependencies may add a different Botan installation to the linker's
 # search path. Resolve -lbotan-3 from the same SDK that supplied the headers.
 ifneq ($(SBBS_BOTAN_LIBDIR),)
  LDFLAGS := -L"$(SBBS_BOTAN_LIBDIR)" $(LDFLAGS)
 endif
endif
ifeq ($(XP_CRYPTO_BACKEND),OpenSSL)
 # Synchronet uses file-backed keys. Keep its archive separate from SyncTERM's build.
 XPTLS_BUILD := $(3RDPODIR)/xptls-OpenSSL-no-p11kit-build
 XPTLS_CMAKE_ARGS += -DXPTLS_ENABLE_P11KIT=OFF
else ifeq ($(XP_CRYPTO_BACKEND),Botan)
 XPTLS_BUILD := $(3RDPODIR)/xptls-Botan$(SBBS_BOTAN_SUFFIX)-build
endif
include $(SRC_ROOT)/build/xptls.gmake

CFLAGS += -I$(XPTLS_SRC)
ifeq ($(XP_CRYPTO_BACKEND),OpenSSL)
 XPTLS_LIBS = $(shell pkg-config --libs libssl libcrypto)
else ifeq ($(XP_CRYPTO_BACKEND),Botan)
 XPTLS_LIBS = $(filter-out -pthread,$(shell PKG_CONFIG_PATH="$(PKG_CONFIG_PATH)" pkg-config --static --libs botan-3))
endif

# Both providers may already have up-to-date archives. Relink the executable or library
# when this output directory switches from one archive to the other.
XPTLS_SELECTION := $(MTOBJODIR)/xptls-selection
$(XPTLS_SELECTION): FORCE | $(MTOBJODIR)
	@echo "$(XPTLS_LIB)" | cmp -s - $@ || echo "$(XPTLS_LIB)" > $@
