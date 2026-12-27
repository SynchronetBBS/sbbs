# Builds with CMakeLists.txt

SRC_ROOT        = ..
include ${SRC_ROOT}/build/Common.gmake

CMAKE_PROGRAMS	:= sexpots
CMAKE_TESTS	:= embed_cat test_callout_serial
CMAKE_ARGS	= -DCRYPTO_BACKEND=$(CRYPTO_BACKEND) \
	$(if $(USE_VENDORED_BOTAN),-DBotan_ROOT=$(abspath $(BOTAN_IDIR))) \
	$(if $(filter 1,$(WITH_DMODEM)),-DWITH_DMODEM=ON) \
	$(if $(WITHOUT_MOSQUITTO),-DWITHOUT_MOSQUITTO=ON)
CMAKE_DEPS	:= $(if $(filter 1,$(WITH_DMODEM)),$(if $(USE_VENDORED_BOTAN),botan))
include ${SRC_ROOT}/build/cmake.gmake

SEXPOTS		:= $(EXEODIR)/sexpots$(EXEFILE)

ifeq ($(WITH_DMODEM),1)
 .PHONY: test-sip test-callout
 test-sip: sexpots embed_cat
	python3 test_sip.py $(SEXPOTS) $(CMAKE_ODIR)/embed_cat
 test-callout: sexpots embed_cat
	python3 -B test_callout.py $(SEXPOTS) $(CMAKE_ODIR)/embed_cat
endif

# Unix pseudo-terminal tests
ifndef win
 .PHONY: test-callout-serial
 test-callout-serial: test_callout_serial
	python3 -B test_callout_serial.py $(CMAKE_ODIR)/test_callout_serial
endif
