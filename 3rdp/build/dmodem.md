# D-Modem sources for SEXPOTS

Both builds use the same two pinned source archives and patch. Build and
test commands are in [the SEXPOTS guide](../../docs/sexpots.txt).

GNU make and MSBuild both use [CMake](dmodem/CMakeLists.txt) to unpack
the archives, apply the local patch and build only the embedded modem and
its dependencies. GNU make keeps this in the configuration's 3rdp output
tree. MSBuild uses a separate directory for each configuration and backend.

On Unix, the CMake step invoked by GNU make checks for `POLLRDHUP` in
`<poll.h>` using the target C++ compiler. If it is missing, D-Modem
checks for peer shutdown with `poll()` and `MSG_PEEK` so pending data
stays available to the reader.

D-Modem builds the local libre tree via `DMODEM_LIBRE_SOURCE_DIR`. The
wrapper maps Synchronet's `CRYPTO_BACKEND` to `DMODEM_CRYPTO=botan3` or
`DMODEM_CRYPTO=openssl`. With vendored Botan, the wrapper makes the
static CMake target available under the name libre uses for Botan.
For static Botan, the wrapper defines `BOTAN_DLL` as empty on libre so
its C FFI calls link directly. MSBuild uses the same target type to
decide whether to ship `botan-3.dll`.
The minimized Botan build includes MD5 for SIP digest authentication
and GCM for libre. The MinGW build supplies the two clocks D-Modem
needs on toolchains without POSIX clocks.

* [RealDeuce/D-Modem, botan3](https://github.com/RealDeuce/D-Modem/commit/9371565c1eb2d5d9cda79553ce5670d5d028e5a9)
  is AGPL-3.0-only or available under a commercial licence. See COPYING
  and LICENSING.md in the archive for terms and additional notices.
  The archive omits dsp/test, which contains proprietary interop fixtures.
* [RealDeuce/re, botan3-tls](https://github.com/RealDeuce/re/commit/7e12070962efa29bcf60d366e91c250de393f9fe)
  is based on libre 4.14.0. Its BSD licence and copyright notice are in
  LICENSE.

To reproduce the archives from local Git checkouts, run these commands in `3rdp/dist`.

```sh
git -C "$DMODEM_REPO" archive --prefix=dmodem/ \
    9371565c1eb2d5d9cda79553ce5670d5d028e5a9 -- \
    CMakeLists.txt COPYING LICENSING.md README.md cmake core dsp include \
    link frontend platforms tools ':!dsp/test' | xz -T2 > dmodem.tar.xz
git -C "$LIBRE_REPO" archive --prefix=libre/ \
    7e12070962efa29bcf60d366e91c250de393f9fe | xz > libre.tar.xz
```

The local patch lets D-Modem inherit the application's MSVC runtime.
It adds D-Modem's POSIX compatibility headers after configuring libre
so the two projects' Win32 definitions of `ssize_t` stay separate.
On MSVC, `sip.cpp` imports libre's namespace, so the CMake wrapper
suppresses D-Modem's `ssize_t` typedef for that file alone.

The patch also limits the embedded target to SIP and adds carrier, drain
and hangup operations to the C API. The modem thread sets carrier before
writing CONNECT and clears it before NO CARRIER. SEXPOTS can read that
flag atomically without interpreting binary data as modem responses.
The modem thread publishes the cumulative count of DTE bytes consumed
while online whenever the core reports no pending transmission. SEXPOTS
compares this position with its own count of successful writes, so data
still waiting in the local socket cannot be mistaken for a drained modem.
Hangup uses the modem thread's wake socket so the SIP registration
survives. Review the patch when updating the pinned sources and run
the two-call loopback test.
