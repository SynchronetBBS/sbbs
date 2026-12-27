# D-Modem sources for SEXPOTS

Both builds use the same two pinned source archives. Build and
test commands are in [the SEXPOTS guide](../../docs/sexpots.txt).

GNU make and SEXPOTS' own CMake build both use
[CMake](dmodem/CMakeLists.txt) to unpack the archives and build only the
embedded modem and its dependencies. GNU make keeps this in the
configuration's 3rdp output tree, and CMake in its build directory.

SEXPOTS uses the bundled header and links the matching D-Modem and libre
static archives. GNU make links them by path and reads the remaining
platform and crypto dependencies from the private `libre.pc`. The install
step ships the modem inside SEXPOTS and leaves the private headers and
archives in the build tree.

The D-Modem fork uses `poll()` and `MSG_PEEK` when `POLLRDHUP` is
unavailable, `ptsname()` on OpenBSD and bounded integer conversions
on older libc++ without `<charconv>`. The libre fork selects the BSD
routing table implementation on NetBSD. On systems where C11 threads
require libstdthreads, libre detects it and includes it in `libre.pc`
so SEXPOTS and the SIP test caller link the native thread library.

D-Modem builds the local libre tree via `DMODEM_LIBRE_SOURCE_DIR`. The
wrapper maps Synchronet's `CRYPTO_BACKEND` to `DMODEM_CRYPTO=botan3` or
`DMODEM_CRYPTO=openssl`. For Botan, libre uses `botan::botan` when
available and falls back to `botan::botan-static` for a static-only SDK.
SEXPOTS' CMake build uses the same selection to decide whether to ship
`botan-3.dll`.
The minimized Botan build includes MD5 for SIP digest authentication
and GCM for libre. The MinGW build supplies the two clocks D-Modem
needs on toolchains without POSIX clocks.

* [RealDeuce/D-Modem, botan3](https://github.com/RealDeuce/D-Modem/commit/6a73ffce4fec0b29812119ba8f99872fe422759b)
  is AGPL-3.0-only or available under a commercial licence. See COPYING
  and LICENSING.md in the archive for terms and additional notices.
  The archive omits dsp/test, which contains proprietary interop fixtures.
* [RealDeuce/re, botan3-tls](https://github.com/RealDeuce/re/commit/67457b832874e19eb35c648b2e159f4f5ca523a9)
  is based on libre 4.14.0. Its BSD licence and copyright notice are in
  LICENSE.

To reproduce the archives from local Git checkouts, run these commands in `3rdp/dist`.

```sh
git -C "$DMODEM_REPO" archive --prefix=dmodem/ \
    6a73ffce4fec0b29812119ba8f99872fe422759b -- \
    CMakeLists.txt COPYING LICENSING.md README.md cmake core dsp include \
    link frontend platforms tools ':!dsp/test' | xz -T2 > dmodem.tar.xz
git -C "$LIBRE_REPO" archive --prefix=libre/ \
    67457b832874e19eb35c648b2e159f4f5ca523a9 | xz > libre.tar.xz
```

D-Modem inherits the application's MSVC runtime and adds its POSIX
compatibility headers after configuring libre. On Win32, `sip.cpp`
imports libre's namespace, so D-Modem suppresses its own `ssize_t`
typedef for that file alone.

Synchronet selects `DMODEM_EMBED_SIP_ONLY` and requires the fork's
`DMODEM_EMBED_HAS_SIP_CONTROL` API. The modem thread sets carrier before
writing CONNECT and clears it before NO CARRIER. SEXPOTS reads that
flag atomically without interpreting binary data as modem responses.
Whenever the modem is online and has no pending transmission, it publishes
the total number of DTE bytes it has consumed since startup. SEXPOTS
compares this position with its own count of successful writes so bytes
still waiting in the socket cannot be mistaken for a drained modem.
Hangup uses the modem thread's wake socket so the SIP registration
survives. Run both `test-sip` and `test-callout` when updating the archives.
