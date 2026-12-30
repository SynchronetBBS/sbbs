# Synchronet BBS: libsbbs, the servers, sbbscon, jsexec and the utilities.
#
#   cmake -S src/sbbs3 -B <build dir> -DCMAKE_BUILD_TYPE=Release
#   cmake --build <build dir> --parallel
#
# With Visual Studio, configure with "-A Win32": there's no 64-bit Windows port yet.
# With MinGW, only standalone-utils, scfg and umonitor build.

cmake_minimum_required(VERSION 3.22)

# As in the MSVC projects: static runtime for Debug, DLL runtime for Release
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<IF:$<CONFIG:Debug>,Debug,DLL>")
# For the libraries whose minimum CMake version predates the setting above
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

project(SBBS3 LANGUAGES C CXX)

# Don't add this directory to any target's include path: its mqtt_protocol.h
# would be used in place of Mosquitto's.

if(WIN32)
	enable_language(RC)
	if(NOT MINGW AND NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
		message(FATAL_ERROR "Synchronet for Windows is 32-bit only (use -A Win32)")
	endif()
endif()

get_property(MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT MULTI_CONFIG AND NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type (Debug or Release)" FORCE)
endif()

include(CheckIncludeFile)
include(CheckLibraryExists)
include(CheckSymbolExists)
include(../build/SynchronetCrypto.cmake)
include(../build/SynchronetMacros.cmake)
find_package(PkgConfig QUIET)

option(WITHOUT_MOSQUITTO "Build without Mosquitto (MQTT) support" OFF)
option(WITHOUT_SQLITE "Build without the SQLite JavaScript class" OFF)
option(BUILD_JSDOCS "Compile in the JavaScript documentation, and build jsdocdump" OFF)
option(MACOS_PORTABLE "Build for the oldest processors that macOS 13 supports" OFF)
set(SBBS_JS_LIBRARY "" CACHE FILEPATH
	"SpiderMonkey 1.8.5 library to use, instead of building the one in 3rdp")
set(SBBS_JS_INCLUDE_DIR "" CACHE PATH "Directory of jsapi.h, for SBBS_JS_LIBRARY")
set(SBBS_INSTALL_DIR "exec" CACHE STRING "Where to install, relative to the prefix")
set(SBBS_PREFIX "" CACHE STRING "Find sbbs.ini in the etc directory of this prefix")
set(SBBS_CODESIGN_IDENTITY "" CACHE STRING "Keychain identity to sign sbbs and jsexec with")
set(SBBS_CODESIGN_FLAGS "" CACHE STRING "Additional codesign options")
# For cmake.mk and build.bat
set(SBBS_EXE_DIR "" CACHE STRING "Put programs here, in their source directories")
set(SBBS_LIB_DIR "" CACHE STRING "Put shared libraries here, in the source directory")
set(SBBS_C_FLAGS "" CACHE STRING "C compiler options, except for xptls and DeuceSSH")
set(SBBS_CXX_FLAGS "" CACHE STRING "C++ compiler options, except for xptls and DeuceSSH")
set(SBBS_RPATH "" CACHE STRING "Library search paths of the programs built")

# C11 is the newest that CMake knows how to select for AppleClang 10
if("c_std_17" IN_LIST CMAKE_C_COMPILE_FEATURES)
	set(CMAKE_C_STANDARD 17)
else()
	set(CMAKE_C_STANDARD 11)
endif()
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Find libsbbs and the servers beside the program
if(APPLE)
	set(SBBS_ORIGIN "@loader_path")
else()
	set(SBBS_ORIGIN "$ORIGIN")
endif()
set(CMAKE_INSTALL_RPATH "${SBBS_ORIGIN}")
set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)
if(SBBS_RPATH)
	set(CMAKE_INSTALL_RPATH "${SBBS_RPATH}")
	set(CMAKE_BUILD_WITH_INSTALL_RPATH ON)
endif()

get_filename_component(3RDP_DIR ../../3rdp ABSOLUTE)

if(MSVC)
	# FD_SETSIZE changes fd_set, which crosses the sbbs.dll boundary: every
	# source file must agree on it (see ../Directory.Build.props).
	# NOMINMAX: no min and max macros from windows.h, which break std::min()
	add_compile_definitions(FD_SETSIZE=1024 NOMINMAX
		_CRT_SECURE_NO_DEPRECATE _CRT_NONSTDC_NO_DEPRECATE)
	# The same limit as ../Directory.Build.props, for the shared GitLab runner
	set(CL_MPCOUNT 4 CACHE STRING "Compiler processes per project")
	add_compile_options(/MP${CL_MPCOUNT} /arch:IA32)
	# Release builds keep a .pdb, for symbolizing crash dumps
	add_compile_options($<$<CONFIG:Release>:/Zi>)
	add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF>
		$<$<CONFIG:Release>:/OPT:ICF>)
else()
	add_compile_options(-fno-delete-null-pointer-checks -Wno-unused-result)
	if(APPLE AND MACOS_PORTABLE)
		if(CMAKE_OSX_ARCHITECTURES)
			set(CPU_FLAGS "SHELL:-Xarch_x86_64 -march=skylake" "SHELL:-Xarch_arm64 -mcpu=apple-m1")
		elseif(CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
			set(CPU_FLAGS -mcpu=apple-m1)
		else()
			set(CPU_FLAGS -march=skylake)
		endif()
		add_compile_options(${CPU_FLAGS})
		add_link_options(${CPU_FLAGS})
	endif()
	# For sbbs_srand()
	if(EXISTS /dev/random)
		add_compile_definitions(HAS_DEV_RANDOM RANDOM_DEV="/dev/random")
	endif()
endif()

###########################################################################
# TLS and SSH
###########################################################################

if(WIN32 AND NOT CMAKE_CROSSCOMPILING)
	# OpenSSL and SQLite come from vcpkg, as in the MSVC projects
	if(DEFINED ENV{VCPKG_ROOT})
		list(APPEND CMAKE_PREFIX_PATH "$ENV{VCPKG_ROOT}/installed/x86-windows")
	endif()
	list(APPEND CMAKE_PREFIX_PATH "C:/vcpkg/installed/x86-windows")
	if(NOT CRYPTO_BACKEND)
		find_package(OpenSSL 3.0 QUIET)
		if(OPENSSL_FOUND)
			set(CRYPTO_BACKEND OpenSSL CACHE STRING "Crypto backend: Botan or OpenSSL" FORCE)
		endif()
	endif()
endif()
if(WIN32 AND CRYPTO_BACKEND STREQUAL "OpenSSL")
	# synchronet_configure_crypto() needs pkg-config to accept OpenSSL
	find_package(OpenSSL 3.0 REQUIRED)
	set(XP_CRYPTO_BACKEND OpenSSL CACHE STRING "xptls crypto backend" FORCE)
	set(DEUCESSH_CRYPTO_BACKEND OpenSSL CACHE STRING "DeuceSSH crypto backend" FORCE)
else()
	synchronet_configure_crypto()
endif()

# Added before xpdev, so that it doesn't put xpdev's objects in its users
set(XPTLS_BUILD_XPDEV OFF CACHE BOOL "" FORCE)
set(XPTLS_ENABLE_P11KIT OFF CACHE BOOL "" FORCE) # Synchronet uses key files
add_subdirectory(../xptls xptls EXCLUDE_FROM_ALL)

if(NOT WITHOUT_DEUCESSH AND NOT XP_CRYPTO_BACKEND STREQUAL "none")
	set(DEUCESSH_BUILD_STATIC ON CACHE BOOL "" FORCE)
	set(DEUCESSH_BUILD_SHARED OFF CACHE BOOL "" FORCE)
	set(DEUCESSH_BUILD_TESTS OFF CACHE BOOL "" FORCE)
	add_subdirectory(../ssh deucessh EXCLUDE_FROM_ALL)
	set(SBBS_WITH_SSH TRUE)
endif()

if(NOT MSVC)
	# -fno-finite-math-only: without it, -ffast-math makes isnan() always false
	add_compile_options("$<$<CONFIG:Release>:-ffast-math;-fno-finite-math-only;-funroll-loops>")
	add_compile_options("$<$<CONFIG:Debug>:-Wall;-Wno-char-subscripts>")
	if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
		add_compile_options($<$<CONFIG:Debug>:-Wno-format-truncation>)
	endif()
endif()
add_compile_definitions($<$<CONFIG:Debug>:_DEBUG>)
string(APPEND CMAKE_C_FLAGS " ${SBBS_C_FLAGS}")
string(APPEND CMAKE_CXX_FLAGS " ${SBBS_CXX_FLAGS}")

###########################################################################
# Synchronet libraries
###########################################################################

# The same features as the GNU make and MSVC builds of these libraries
set(XPDEV_WINVER 0x0600 CACHE STRING "Minimum Windows version (WINVER)")
set(WITHOUT_SDL_AUDIO ON CACHE BOOL "Disable SDL Audio")
set(WITHOUT_RETRO ON CACHE BOOL "Disable the retro video mode")
if(WIN32 OR APPLE)
	set(WITHOUT_SDL ON CACHE BOOL "Disable SDL video support")
	set(WITHOUT_X11 ON CACHE BOOL "Disable X11 video support")
endif()
if(MINGW)
	# Not those of the system that this is built on
	set(WITHOUT_ALSA ON CACHE BOOL "Disable ALSA Audio")
	set(WITHOUT_PORTAUDIO ON CACHE BOOL "Disable PortAudio Audio")
	set(WITHOUT_PULSEAUDIO ON CACHE BOOL "Disable PulseAudio Audio")
	set(CMAKE_DISABLE_FIND_PACKAGE_Curses ON)
	set(CMAKE_DISABLE_FIND_PACKAGE_SQLite3 ON)
endif()

foreach(LIB xpdev encode hash smblib comio sftp uifc)
	add_subdirectory(../${LIB} ${LIB} EXCLUDE_FROM_ALL)
endforeach()
add_subdirectory(../conio ciolib EXCLUDE_FROM_ALL)
if(NOT WIN32)
	get_target_property(CIOLIB_SOURCE ciolib SOURCES)
	if("bitmap_con.c" IN_LIST CIOLIB_SOURCE)
		target_compile_definitions(ciolib PUBLIC HAS_VSTAT)
	endif()
	set(CMAKE_REQUIRED_DEFINITIONS -D_GNU_SOURCE)
	check_symbol_exists(vasprintf stdio.h SBBS_HAVE_VASPRINTF)
	unset(CMAKE_REQUIRED_DEFINITIONS)
	if(SBBS_HAVE_VASPRINTF)
		target_compile_definitions(ciolib PRIVATE HAVE_VASPRINTF)
	endif()
endif()

# Those are object libraries: a program linking one gets every object in it,
# and each server its own copy of what libsbbs already contains. Archive them,
# so only what's needed, and not already in libsbbs, is linked.
function(sbbs_archive LIB)
	add_library(sbbs_${LIB} STATIC)
	set_target_properties(sbbs_${LIB} PROPERTIES LINKER_LANGUAGE C)
	target_link_libraries(sbbs_${LIB} PUBLIC ${LIB})
endfunction()
foreach(LIB xpdev encode hash smblib comio sftp ciolib uifc)
	sbbs_archive(${LIB})
endforeach()
target_link_libraries(sbbs_encode PUBLIC sbbs_xpdev)
target_link_libraries(sbbs_hash PUBLIC sbbs_xpdev)
target_link_libraries(sbbs_smblib PUBLIC sbbs_encode sbbs_hash sbbs_xpdev)
target_link_libraries(sbbs_comio PUBLIC sbbs_xpdev)
target_link_libraries(sbbs_sftp PUBLIC sbbs_xpdev)
target_link_libraries(sbbs_ciolib PUBLIC sbbs_encode sbbs_hash sbbs_xpdev)
target_link_libraries(sbbs_uifc PUBLIC sbbs_ciolib sbbs_xpdev)

# sbbs.dll exports these libraries to the servers
if(WIN32)
	target_compile_definitions(smblib PRIVATE SMB_EXPORTS MD5_EXPORTS B64_EXPORTS)
	target_compile_definitions(hash PRIVATE MD5_EXPORTS)
	target_compile_definitions(encode PRIVATE B64_EXPORTS)
endif()

if(WIN32)
	# jsexec is a console program, so it uses ciolib without the GDI mode
	get_target_property(CIOLIB_DIR ciolib SOURCE_DIR)
	get_target_property(CIOLIB_SOURCE ciolib SOURCES)
	list(REMOVE_DUPLICATES CIOLIB_SOURCE)
	list(REMOVE_ITEM CIOLIB_SOURCE
		SDL_win32_main.c win32gdi.c bitmap_con.c scale.c xbr.c ciolib.rc)
	list(TRANSFORM CIOLIB_SOURCE PREPEND ${CIOLIB_DIR}/)
	add_library(sbbs_ciolib_console STATIC ${CIOLIB_SOURCE})
	target_include_directories(sbbs_ciolib_console PUBLIC ${CIOLIB_DIR})
	target_compile_definitions(sbbs_ciolib_console
		PUBLIC CIOLIB_KEY_EVENTS DISABLE_X11=1 PRIVATE NO_X)
	target_link_libraries(sbbs_ciolib_console PUBLIC sbbs_encode sbbs_hash sbbs_xpdev)
endif()

###########################################################################
# Third-party libraries
###########################################################################

add_library(sbbs_archive_lib INTERFACE)
add_library(sbbs_mqtt INTERFACE)
add_library(sbbs_sqlite INTERFACE)
add_library(sbbs_js_headers INTERFACE)
add_library(sbbs_js INTERFACE)
target_link_libraries(sbbs_js INTERFACE sbbs_js_headers)
target_compile_definitions(sbbs_js_headers INTERFACE JAVASCRIPT)

if(WIN32)
	set(3RDP_WIN32 ${3RDP_DIR}/win32.release)
	set(LIBARCHIVE_DIR ${3RDP_WIN32}/libarchive)
	if(CMAKE_SIZEOF_VOID_P EQUAL 8)
		set(LIBARCHIVE_DIR ${3RDP_DIR}/win64.release/libarchive)
	endif()
	target_include_directories(sbbs_archive_lib INTERFACE ${LIBARCHIVE_DIR}/include)
	target_link_libraries(sbbs_archive_lib INTERFACE ${LIBARCHIVE_DIR}/bin/archive.lib)
	if(NOT WITHOUT_MOSQUITTO)
		target_compile_definitions(sbbs_mqtt INTERFACE USE_MOSQUITTO)
		target_include_directories(sbbs_mqtt INTERFACE ${3RDP_WIN32}/mosquitto/include)
		target_link_libraries(sbbs_mqtt INTERFACE ${3RDP_WIN32}/mosquitto/bin/mosquitto.lib)
	endif()
	target_include_directories(sbbs_js_headers INTERFACE ${3RDP_WIN32}/mozjs/include)
	target_link_libraries(sbbs_js INTERFACE ${3RDP_WIN32}/mozjs/bin/mozjs.lib)
else()
	if(APPLE)
		# Homebrew and MacPorts don't link libarchive into their prefix
		list(APPEND CMAKE_PREFIX_PATH
			/opt/homebrew/opt/libarchive /usr/local/opt/libarchive)
	endif()
	if(PkgConfig_FOUND)
		pkg_check_modules(LIBARCHIVE IMPORTED_TARGET libarchive)
		if(NOT NSPR_INCLUDE_DIR)
			pkg_check_modules(NSPR IMPORTED_TARGET nspr)
		endif()
		if(NOT WITHOUT_MOSQUITTO)
			pkg_check_modules(MOSQUITTO IMPORTED_TARGET libmosquitto>=1.6.9)
		endif()
	endif()
	if(LIBARCHIVE_FOUND)
		target_link_libraries(sbbs_archive_lib INTERFACE PkgConfig::LIBARCHIVE)
	else()
		find_package(LibArchive REQUIRED)
		target_link_libraries(sbbs_archive_lib INTERFACE LibArchive::LibArchive)
	endif()
	if(MOSQUITTO_FOUND)
		target_compile_definitions(sbbs_mqtt INTERFACE USE_MOSQUITTO)
		target_link_libraries(sbbs_mqtt INTERFACE PkgConfig::MOSQUITTO)
	endif()
	if(NSPR_FOUND)
		add_library(sbbs_nspr ALIAS PkgConfig::NSPR)
	else()
		find_path(NSPR_INCLUDE_DIR prtypes.h PATH_SUFFIXES nspr nspr4 REQUIRED)
		add_library(sbbs_nspr INTERFACE)
		target_include_directories(sbbs_nspr INTERFACE ${NSPR_INCLUDE_DIR})
		foreach(LIB plds4 plc4 nspr4)
			find_library(NSPR_${LIB}_LIBRARY ${LIB} REQUIRED)
			target_link_libraries(sbbs_nspr INTERFACE ${NSPR_${LIB}_LIBRARY})
		endforeach()
	endif()
	target_include_directories(sbbs_js_headers INTERFACE
		$<TARGET_PROPERTY:sbbs_nspr,INTERFACE_INCLUDE_DIRECTORIES>)

	if(SBBS_JS_LIBRARY)
		target_include_directories(sbbs_js_headers INTERFACE ${SBBS_JS_INCLUDE_DIR})
		target_link_libraries(sbbs_js INTERFACE ${SBBS_JS_LIBRARY})
		if(EXISTS ${SBBS_JS_INCLUDE_DIR}/jsapi.h)
			file(STRINGS ${SBBS_JS_INCLUDE_DIR}/jsapi.h JS_IN_SCOPE
				REGEX "JS_ExecuteScriptInScope")
			if(JS_IN_SCOPE)
				target_compile_definitions(sbbs_js_headers INTERFACE
					SBBS_JS_EXECUTE_SCRIPT_IN_SCOPE)
			endif()
		endif()
	else()
		# SpiderMonkey 1.8.5 builds with its own makefile, in the directory
		# that the GNU make build of Synchronet uses.
		# Run it by name, not path: the makefile rebuilds the library if the
		# name, like the compiler, isn't the one that it was last built with.
		execute_process(COMMAND make --version
			OUTPUT_VARIABLE MAKE_VERSION ERROR_QUIET)
		if(MAKE_VERSION MATCHES "GNU Make")
			set(GNU_MAKE make)
		else()
			set(GNU_MAKE gmake)
		endif()
		# Naming the default compiler too would needlessly rebuild it when
		# alternating with the GNU make build
		get_filename_component(CC_NAME ${CMAKE_C_COMPILER} NAME)
		if(NOT CC_NAME STREQUAL "cc")
			set(3RDP_MAKE_VARS CC=${CMAKE_C_COMPILER} CXX=${CMAKE_CXX_COMPILER})
		else()
			set(3RDP_MAKE_VARS)
		endif()
		if(CMAKE_BUILD_TYPE STREQUAL "Debug")
			set(3RDP_MAKE_ARGS --no-print-directory DEBUG=1 ${3RDP_MAKE_VARS})
		else()
			set(3RDP_MAKE_ARGS --no-print-directory RELEASE=1 ${3RDP_MAKE_VARS})
		endif()
		execute_process(
			COMMAND ${GNU_MAKE} -s -C ${CMAKE_CURRENT_SOURCE_DIR}/../build ${3RDP_MAKE_ARGS}
			OUTPUT_VARIABLE GMAKE_DIRS OUTPUT_STRIP_TRAILING_WHITESPACE
			COMMAND_ERROR_IS_FATAL ANY)
		string(REGEX MATCH "[^\n]+$" 3RDP_ODIR "${GMAKE_DIRS}")
		set(MOZJS_DIR ${3RDP_DIR}/${3RDP_ODIR}/mozjs)
		add_custom_target(libmozjs
			COMMAND ${GNU_MAKE} ${3RDP_MAKE_ARGS} libmozjs
			WORKING_DIRECTORY ${3RDP_DIR}/build
			BYPRODUCTS ${MOZJS_DIR}/lib/libmozjs185-1.0.a
			COMMENT "Building SpiderMonkey 1.8.5" VERBATIM)
		file(MAKE_DIRECTORY ${MOZJS_DIR}/include/js)
		add_dependencies(sbbs_js_headers libmozjs)
		target_include_directories(sbbs_js_headers INTERFACE ${MOZJS_DIR}/include/js)
		# This SpiderMonkey has js-execute-script-in-scope.patch
		target_compile_definitions(sbbs_js_headers INTERFACE SBBS_JS_EXECUTE_SCRIPT_IN_SCOPE)
		target_link_libraries(sbbs_js INTERFACE ${MOZJS_DIR}/lib/libmozjs185-1.0.a)
	endif()
	target_link_libraries(sbbs_js INTERFACE sbbs_nspr)
endif()

if(NOT WITHOUT_SQLITE)
	find_package(SQLite3)
	if(SQLite3_FOUND)
		target_compile_definitions(sbbs_sqlite INTERFACE USE_SQLITE)
		target_link_libraries(sbbs_sqlite INTERFACE SQLite::SQLite3)
	endif()
endif()

###########################################################################
# Build information: only build_info.c reads the generated headers
###########################################################################

# Compiled in the build directory, without src/sbbs3 in the include path, since
# git_hash.h and git_branch.h from another build may be there
set(BUILD_INFO_DIR ${CMAKE_CURRENT_BINARY_DIR}/build_info)
configure_file(build_info.c ${BUILD_INFO_DIR}/build_info.c COPYONLY)
configure_file(build_info.h ${BUILD_INFO_DIR}/build_info.h COPYONLY)
add_custom_target(gitinfo
	COMMAND ${CMAKE_COMMAND}
		-DOUT=${BUILD_INFO_DIR}/git_hash.h
		-DBRANCH_OUT=${BUILD_INFO_DIR}/git_branch.h
		-DSRCDIR=${CMAKE_CURRENT_SOURCE_DIR}
		-P ${SYNCHRONET_BUILD_DIR}/gitinfo.cmake
	BYPRODUCTS ${BUILD_INFO_DIR}/git_hash.h ${BUILD_INFO_DIR}/git_branch.h
	COMMENT "Updating Git information" VERBATIM)
add_library(build_info STATIC ${BUILD_INFO_DIR}/build_info.c)
add_dependencies(build_info gitinfo)
target_compile_definitions(build_info PUBLIC SBBS_BUILD_INFO_OBJECT)
# Hidden, so each server reports its own revision and not that of libsbbs
set_target_properties(build_info PROPERTIES C_VISIBILITY_PRESET hidden)

if(SBBS_EXE_DIR)
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/${SBBS_EXE_DIR})
endif()
if(SBBS_LIB_DIR)
	set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/${SBBS_LIB_DIR})
endif()
if(CMAKE_GENERATOR MATCHES "Visual Studio")
	# Use these instead of those in .., when the build directory is in there
	file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/Directory.Build.props
		CONTENT "<Project/>\n" @ONLY)
	file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/Directory.Build.targets CONTENT [[
<Project>
  <ItemDefinitionGroup Condition="'$(CL_MPCount)' != ''">
    <ClCompile>
      <ProcessorNumber>$(CL_MPCount)</ProcessorNumber>
    </ClCompile>
  </ItemDefinitionGroup>
</Project>
]] @ONLY)
endif()
if(SBBS_PREFIX)
	set_source_files_properties(sbbs_ini.c PROPERTIES
		COMPILE_DEFINITIONS "PREFIX=\"${SBBS_PREFIX}\"")
endif()

###########################################################################
# libsbbs
###########################################################################

add_library(sbbs SHARED
	ansi_parser.cpp
	ansi_terminal.cpp
	answer.cpp
	ars.c
	atcodes.cpp
	bat_xfer.cpp
	boolsrch.c
	bulkmail.cpp
	chat.cpp
	chk_ar.cpp
	con_hi.cpp
	con_out.cpp
	dat_rec.c
	data.cpp
	data_ovl.cpp
	date_str.c
	download.cpp
	email.cpp
	exec.cpp
	execfile.cpp
	execfunc.cpp
	execmisc.cpp
	execmsg.cpp
	execnet.cpp
	fido.cpp
	file.cpp
	filedat.c
	findstr.c
	getctrl.c
	getkey.cpp
	getmail.c
	getmsg.cpp
	getnode.cpp
	getstats.c
	getstr.cpp
	ident.c
	inkey.cpp
	js_archive.cpp
	js_bbs.cpp
	js_client.cpp
	js_com.cpp
	js_console.cpp
	js_cryptcert.cpp
	js_cryptcon.cpp
	js_cryptkeyset.cpp
	js_file.cpp
	js_file_area.cpp
	js_filebase.cpp
	js_global.cpp
	js_internal.cpp
	js_mqtt.cpp
	js_msg_area.cpp
	js_msgbase.cpp
	js_queue.cpp
	js_request.cpp
	js_rtpool.cpp
	js_server.cpp
	js_socket.cpp
	js_sprintf.cpp
	js_sqlite.cpp
	js_system.cpp
	js_user.cpp
	js_xtrn_area.cpp
	jsdebug.c
	listfile.cpp
	load_cfg.c
	logfile.cpp
	login.cpp
	logon.cpp
	logout.cpp
	mail.cpp
	main.cpp
	mqtt.cpp
	mqtt_broker.cpp
	mqtt_client.cpp
	mqtt_protocol.cpp
	mqtt_topic.cpp
	msg_id.c
	msgdate.c
	msgtoqwk.cpp
	netmail.cpp
	newuser.cpp
	nopen.c
	pack_qwk.cpp
	pack_rep.cpp
	password_change.c
	petscii_term.cpp
	postmsg.cpp
	prntfile.cpp
	putmsg.cpp
	putnode.cpp
	qwk.cpp
	qwkjob.cpp
	qwktomsg.cpp
	readmail.cpp
	readmsgs.cpp
	readtext.c
	ringbuf.c
	sauce.c
	scandirs.cpp
	scansubs.cpp
	scfglib1.c
	scfglib2.c
	scfgsave.c
	sftp.cpp
	sockopts.c
	ssh_legacy.c
	ssh_node.cpp
	ssh_userkey.c
	str.cpp
	str_util.c
	systotals.c
	telgate.cpp
	telnet.c
	termaudio.c
	termaudio_cache.cpp
	terminal.cpp
	terminal_ssh.cpp
	text_defaults.c
	text_id.c
	text_sec.cpp
	tls_credentials.c
	tls_credentials_cache.cpp
	tmp_xfer.cpp
	trash.c
	un_qwk.cpp
	un_rep.cpp
	upload.cpp
	userdat.c
	useredit.cpp
	ver.cpp
	viewfile.cpp
	wordwrap.c
	writemsg.cpp
	xtrn.cpp
	xtrn_sec.cpp
)
target_compile_definitions(sbbs PRIVATE
	SBBS SBBS_EXPORTS SMB_EXPORTS MD5_EXPORTS RINGBUF_EVENT RINGBUF_MUTEX)
target_link_libraries(sbbs PRIVATE
	build_info sbbs_smblib sbbs_comio sbbs_js sbbs_sqlite sbbs_mqtt)
if(SBBS_WITH_SSH)
	target_link_libraries(sbbs PRIVATE deucessh_static)
	target_include_directories(sbbs PRIVATE ../ssh)
else()
	target_compile_definitions(sbbs PRIVATE WITHOUT_DEUCESSH)
endif()
target_link_libraries(sbbs PRIVATE
	xptls_static ${BOTAN3_VENDORED_TARGET} sbbs_sftp sbbs_archive_lib sbbs_xpdev)
# Puts these after libsbbs when linking its users: its copy is the one to use.
# So don't also list them as libraries of a program that uses the servers.
target_link_libraries(sbbs INTERFACE sbbs_xpdev)
if(NOT WIN32)
	target_link_libraries(sbbs INTERFACE sbbs_smblib)
	# forkpty()
	check_library_exists(util forkpty "" HAVE_LIBUTIL_FORKPTY)
	if(HAVE_LIBUTIL_FORKPTY)
		target_link_libraries(sbbs PRIVATE util)
	elseif(CMAKE_SYSTEM_NAME MATCHES "^(Haiku|SunOS)$")
		target_compile_definitions(sbbs PRIVATE NEEDS_FORKPTY)
	endif()
	if(CMAKE_SYSTEM_NAME STREQUAL "SunOS")
		target_link_libraries(sbbs PRIVATE nsl rt kstat)
	endif()
endif()

###########################################################################
# Servers
###########################################################################

function(sbbs_server NAME)
	add_library(${NAME} SHARED ${ARGN})
	string(TOUPPER ${NAME} EXPORTS)
	target_compile_definitions(${NAME} PRIVATE ${EXPORTS}_EXPORTS
		RINGBUF_EVENT RINGBUF_MUTEX)
	# libsbbs first: use its copy of what's in both
	target_link_libraries(${NAME} PRIVATE sbbs build_info
		sbbs_js_headers xptls_static ${BOTAN3_VENDORED_TARGET})
	foreach(LIB comio sftp smblib)
		target_include_directories(${NAME} PRIVATE ../${LIB})
	endforeach()
	if(WIN32)
		target_link_libraries(${NAME} PRIVATE sbbs_js sbbs_encode sbbs_hash)
	else()
		target_compile_definitions(${NAME} PRIVATE SBBS SBBS_EXPORTS)
	endif()
endfunction()

sbbs_server(ftpsrvr ftpsrvr.cpp)
sbbs_server(mailsrvr mailsrvr.cpp mxlookup.c mime.c mail_dkim.c nopen.c ars.c)
sbbs_server(services services.cpp sbbs_ini.c)
sbbs_server(websrvr websrvr.cpp ars.c ringbuf.c)
target_link_libraries(services PRIVATE sbbs_sqlite)
if(WIN32)
	target_sources(ftpsrvr PRIVATE nopen.c)
	target_sources(services PRIVATE nopen.c)
	target_compile_definitions(mailsrvr PRIVATE SMB_IMPORTS MD5_IMPORTS)
endif()
set(SBBS_SERVERS ftpsrvr mailsrvr services websrvr)
if(WIN32 AND SBBS_LIB_DIR)
	# With their import libraries, for the Borland projects
	set_target_properties(sbbs ${SBBS_SERVERS} PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/${SBBS_LIB_DIR}
		ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/${SBBS_LIB_DIR})
endif()

###########################################################################
# Console and script interpreters
###########################################################################

add_executable(sbbscon sbbscon.c sbbs_ini.c)
# On Windows, sbbs.lib belongs to sbbs.dll, as does sbbs.pdb in its directory
set_target_properties(sbbscon PROPERTIES OUTPUT_NAME sbbs
	ARCHIVE_OUTPUT_NAME sbbscon)
if(NOT SBBS_LIB_DIR)
	set_target_properties(sbbscon PROPERTIES PDB_NAME sbbscon)
endif()
target_link_libraries(sbbscon PRIVATE sbbs ${SBBS_SERVERS} sbbs_mqtt)
target_include_directories(sbbscon PRIVATE ../comio ../sftp)
if(WIN32)
	target_sources(sbbscon PRIVATE
		getctrl.c nopen.c ringbuf.c ver.cpp ../conio/ciolib.rc)
	target_link_libraries(sbbscon PRIVATE
		build_info xptls_static sbbs_archive_lib sbbs_smblib)
	if(NOT SBBS_WITH_SSH)
		target_compile_definitions(sbbscon PRIVATE WITHOUT_DEUCESSH)
	endif()
endif()
if(NOT WIN32)
	target_compile_definitions(sbbscon PRIVATE SBBS SBBS_EXPORTS)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	check_include_file(sys/capability.h HAVE_SYS_CAPABILITY_H)
	if(HAVE_SYS_CAPABILITY_H)
		target_compile_definitions(sbbscon PRIVATE USE_LINUX_CAPS)
		target_link_libraries(sbbscon PRIVATE cap)
	endif()
	check_include_file(systemd/sd-daemon.h HAVE_SYSTEMD_SD_DAEMON_H)
	if(HAVE_SYSTEMD_SD_DAEMON_H)
		target_compile_definitions(sbbscon PRIVATE USE_SYSTEMD)
		target_link_libraries(sbbscon PRIVATE systemd)
	endif()
endif()

if(WIN32)
	add_executable(ntsvcs ntsvcs.c sbbs_ini.c getctrl.c nopen.c ntsvcs.rc)
	set_target_properties(ntsvcs PROPERTIES OUTPUT_NAME sbbsNTsvcs)
	target_link_libraries(ntsvcs PRIVATE
		sbbs ${SBBS_SERVERS} build_info sbbs_smblib sbbs_xpdev)
	# As with jsexec: SpiderMonkey needs more than 2 GB of address space
	target_link_options(sbbscon PRIVATE /LARGEADDRESSAWARE)
	target_link_options(ntsvcs PRIVATE /LARGEADDRESSAWARE)
endif()
if(CMAKE_GENERATOR MATCHES "Visual Studio" AND SBBS_LIB_DIR)
	# For NTVDM: needs the Windows XP toolset
	include_external_msproject(sbbsexec ${CMAKE_CURRENT_SOURCE_DIR}/sbbsexec.vcxproj)
endif()

add_executable(jsexec jsexec.cpp js_uifc.cpp js_conio.cpp)
target_compile_definitions(jsexec PRIVATE RINGBUF_EVENT RINGBUF_MUTEX)
target_include_directories(jsexec PRIVATE ../comio ../sftp ../xptls)
target_link_libraries(jsexec PRIVATE sbbs build_info sbbs_js sbbs_mqtt sbbs_sqlite sbbs_smblib)
if(WIN32)
	target_sources(jsexec PRIVATE getctrl.c jsdebug.c)
	target_link_options(jsexec PRIVATE setargv.obj /LARGEADDRESSAWARE)
	# Not sbbs_uifc, which uses the GDI ciolib
	target_link_libraries(jsexec PRIVATE uifc sbbs_ciolib_console)
else()
	# SBBS declares lprintf(), so that the one here replaces the one in libsbbs
	target_compile_definitions(jsexec PRIVATE SBBS SBBS_EXPORTS)
	target_link_libraries(jsexec PRIVATE sbbs_uifc sbbs_ciolib)
endif()
target_link_libraries(jsexec PRIVATE sbbs_xpdev)

if(NOT WIN32)
	add_executable(jsdoor EXCLUDE_FROM_ALL
		ars.c
		boolsrch.c
		dat_rec.c
		date_str.c
		filedat.c
		findstr.c
		getctrl.c
		getmail.c
		getstats.c
		js_archive.cpp
		js_client.cpp
		js_com.cpp
		js_conio.cpp
		js_cryptcert.cpp
		js_cryptcon.cpp
		js_cryptkeyset.cpp
		js_file.cpp
		js_global.cpp
		js_internal.cpp
		js_queue.cpp
		js_request.cpp
		js_rtpool.cpp
		js_server.cpp
		js_socket.cpp
		js_sprintf.cpp
		js_sqlite.cpp
		js_uifc.cpp
		jsdebug.c
		jsdoor.cpp
		load_cfg.c
		msgdate.c
		nopen.c
		readtext.c
		sauce.c
		scfglib1.c
		scfglib2.c
		scfgsave.c
		sockopts.c
		str_util.c
		text_defaults.c
		text_id.c
		tls_credentials.c
		tls_credentials_cache.cpp
		trash.c
		userdat.c
		wordwrap.c
	)
	target_compile_definitions(jsdoor PRIVATE
		SBBS SBBS_EXPORTS RINGBUF_EVENT RINGBUF_MUTEX)
	target_link_libraries(jsdoor PRIVATE build_info sbbs_js sbbs_sqlite sbbs_mqtt
		xptls_static ${BOTAN3_VENDORED_TARGET} sbbs_uifc sbbs_ciolib sbbs_smblib
		sbbs_comio sbbs_sftp sbbs_archive_lib sbbs_xpdev)
	# SpiderMonkey, linked statically here, holds pointers in 47 bits, and a PIE
	# loads above that on Linux kernels with 48+ bit virtual addresses.
	if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
		target_link_options(jsdoor PRIVATE -no-pie)
	endif()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "NetBSD")
	# SpiderMonkey's JIT needs writable and executable memory
	foreach(TARGET sbbs sbbscon jsexec jsdoor)
		add_custom_command(TARGET ${TARGET} POST_BUILD
			COMMAND paxctl +m $<TARGET_FILE:${TARGET}>)
	endforeach()
endif()

if(BUILD_JSDOCS)
	# Not jsdoor: it doesn't have all of the objects that are documented
	target_compile_definitions(sbbs PRIVATE BUILD_JSDOCS)
	target_sources(sbbs PRIVATE js_conio.cpp js_uifc.cpp jsdocreg.cpp)
	if(WIN32)
		# As for jsexec: the GDI ciolib has a WinMain()
		target_link_libraries(sbbs PRIVATE uifc sbbs_ciolib_console)
	else()
		target_link_libraries(sbbs PRIVATE sbbs_uifc sbbs_ciolib)
	endif()
	foreach(TARGET mailsrvr services websrvr jsexec)
		target_compile_definitions(${TARGET} PRIVATE BUILD_JSDOCS)
	endforeach()
	add_executable(jsdocdump jsdocdump.cpp jsdocsig.cpp)
	target_link_libraries(jsdocdump PRIVATE sbbs mailsrvr services websrvr)
	add_executable(jsdocreg_test EXCLUDE_FROM_ALL jsdocreg_test.cpp jsdocsig.cpp)
	target_link_libraries(jsdocreg_test PRIVATE sbbs)
	foreach(TARGET jsdocdump jsdocreg_test)
		target_compile_definitions(${TARGET} PRIVATE BUILD_JSDOCS)
		target_include_directories(${TARGET} PRIVATE ../comio ../sftp ../xptls)
		target_link_libraries(${TARGET} PRIVATE build_info sbbs_js sbbs_smblib sbbs_xpdev)
	endforeach()
endif()

###########################################################################
# Utilities
###########################################################################

# The sources shared by the programs that don't use libsbbs. As an archive,
# each program gets only the objects it needs.
add_library(sbbs_util STATIC
	ars.c
	dat_rec.c
	date_str.c
	filedat.c
	findstr.c
	getctrl.c
	getmail.c
	getstats.c
	load_cfg.c
	msg_id.c
	msgdate.c
	nopen.c
	readtext.c
	rechocfg.c
	sauce.c
	scfglib1.c
	scfglib2.c
	scfgsave.c
	str_util.c
	text_defaults.c
	text_id.c
	trash.c
	userdat.c
)
# SBBS_EXPORTS: on Windows, these are defined here and not in sbbs.dll
target_compile_definitions(sbbs_util PUBLIC SBBS_EXPORTS)
target_include_directories(sbbs_util PRIVATE
	$<TARGET_PROPERTY:sbbs_archive_lib,INTERFACE_INCLUDE_DIRECTORIES>)
target_link_libraries(sbbs_util PUBLIC build_info sbbs_smblib sbbs_xpdev)

set(SBBS_UTILS
	ans2asc
	asc2ans
	baja
	chksmb
	dupefind
	fixsmb
	fmsgdump
	makeuser
	node
	pktdump
	qwknodes
	sbbsecho
	smbutil
	trashman
	unbaja
	upgrade_to_v319
	upgrade_to_v320
)
if(MINGW OR NOT WIN32)
	list(APPEND SBBS_UTILS readsauce)
endif()
foreach(UTIL ${SBBS_UTILS})
	add_executable(${UTIL} ${UTIL}.c)
	target_link_libraries(${UTIL} PRIVATE sbbs_util)
endforeach()
# Generates text.h and others from ctrl/text.dat, so it can't use sbbs_util:
# those sources may need the new version of what it generates
add_executable(textgen EXCLUDE_FROM_ALL textgen.c getctrl.c str_util.c)
target_compile_definitions(textgen PRIVATE SBBS_EXPORTS)
target_link_libraries(textgen PRIVATE sbbs_smblib)

# Those that use filedat.c
foreach(UTIL sbbsecho upgrade_to_v319)
	target_link_libraries(${UTIL} PRIVATE sbbs_archive_lib)
endforeach()
# These include sbbs.h, but don't use JavaScript
foreach(UTIL upgrade_to_v319 upgrade_to_v320)
	target_link_libraries(${UTIL} PRIVATE sbbs_js_headers)
	target_include_directories(${UTIL} PRIVATE ../comio ../sftp ../xptls
		$<TARGET_PROPERTY:sbbs_archive_lib,INTERFACE_INCLUDE_DIRECTORIES>)
endforeach()

if(MSVC)
	set_target_properties(textgen PROPERTIES EXCLUDE_FROM_ALL OFF)
	# Expand wildcards in the command line
	foreach(UTIL chksmb fixsmb fmsgdump pktdump smbutil trashman unbaja)
		target_link_options(${UTIL} PRIVATE setargv.obj)
	endforeach()
endif()

add_executable(sexyz sexyz.c xmodem.c zmodem.c ringbuf.c telnet.c)
target_compile_definitions(sexyz PRIVATE RINGBUF_EVENT RINGBUF_MUTEX)
target_link_libraries(sexyz PRIVATE sbbs_util)

add_executable(slog slog.c nopen.c)
target_compile_definitions(slog PRIVATE SBBS_EXPORTS)
target_include_directories(slog PRIVATE ../comio ../sftp ../xptls)
target_link_libraries(slog PRIVATE sbbs sbbs_js_headers sbbs_smblib sbbs_xpdev)

add_executable(echocfg echocfg.c)
target_link_libraries(echocfg PRIVATE sbbs_util sbbs_uifc)
if(WIN32)
	target_sources(echocfg PRIVATE ../conio/ciolib.rc)
	set_target_properties(echocfg PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

if(WIN32)
	# Runs the EX_CONIO programs of external()
	add_executable(cioxtrn WIN32 ../cioxtrn/cioxtrn.c ../doors/termgfx/keymode.c)
	target_link_libraries(cioxtrn PRIVATE sbbs_ciolib_console)
endif()

add_subdirectory(scfg)
set(SBBS_PROGRAMS ${SBBS_UTILS} sexyz slog echocfg scfg sbbscon jsexec)
if(WIN32)
	list(APPEND SBBS_PROGRAMS cioxtrn ntsvcs)
else()
	add_subdirectory(uedit)
	list(APPEND SBBS_PROGRAMS uedit)
endif()
if(MINGW OR NOT WIN32)
	add_subdirectory(umonitor)
	list(APPEND SBBS_PROGRAMS umonitor)
endif()
if(MINGW OR NOT WIN32)
	add_subdirectory(syncview EXCLUDE_FROM_ALL)
endif()
if(MINGW)
	set_target_properties(sbbs ${SBBS_SERVERS} sbbscon jsexec ntsvcs slog
		upgrade_to_v319 upgrade_to_v320 PROPERTIES EXCLUDE_FROM_ALL ON)
endif()
if(SBBS_EXE_DIR)
	foreach(PROGRAM scfg syncview uedit umonitor)
		if(NOT TARGET ${PROGRAM})
			continue()
		endif()
		set_target_properties(${PROGRAM} PROPERTIES RUNTIME_OUTPUT_DIRECTORY
			${CMAKE_CURRENT_SOURCE_DIR}/${PROGRAM}/${SBBS_EXE_DIR})
	endforeach()
endif()

###########################################################################
# GTK programs: not part of "all", so that it doesn't need GTK
###########################################################################

function(sbbs_gtk_program NAME)
	add_executable(${NAME} ${ARGN})
	target_include_directories(${NAME} PRIVATE .. ../../comio)
	target_link_libraries(${NAME} PRIVATE sbbs_xpdev PkgConfig::GTK3)
	# GtkBuilder finds the signal handlers by name
	set_target_properties(${NAME} PROPERTIES ENABLE_EXPORTS ON)
	if(SBBS_EXE_DIR)
		set_target_properties(${NAME} PROPERTIES
			RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/${SBBS_EXE_DIR}
			INSTALL_RPATH "${SBBS_RPATH};${SBBS_ORIGIN}/../../${SBBS_LIB_DIR}")
	endif()
endfunction()

# Those with a .glade file, which goes beside the program
function(sbbs_glade_program NAME)
	sbbs_gtk_program(${NAME} ${NAME}.c ${NAME}_glade.c ${ARGN})
	target_compile_definitions(${NAME} PRIVATE SBBS SBBS_EXPORTS)
	target_link_libraries(${NAME} PRIVATE sbbs sbbs_js_headers sbbs_smblib)
	get_target_property(DIR ${NAME} RUNTIME_OUTPUT_DIRECTORY)
	if(NOT DIR)
		set(DIR ${CMAKE_CURRENT_BINARY_DIR})
	endif()
	file(RELATIVE_PATH GLADE ${DIR} ${CMAKE_CURRENT_SOURCE_DIR}/${NAME}.glade)
	add_custom_command(TARGET ${NAME} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E create_symlink ${GLADE} ${DIR}/${NAME}.glade)
endfunction()

if(NOT WIN32)
	set(SBBS_GTK_PROGRAMS gtkchat gtkmonitor gtkuseredit gtkuserlist)
	if(PkgConfig_FOUND)
		pkg_check_modules(GTK3 QUIET IMPORTED_TARGET gtk+-3.0)
	endif()
	foreach(PROGRAM ${SBBS_GTK_PROGRAMS})
		if(GTK3_FOUND)
			add_subdirectory(${PROGRAM} EXCLUDE_FROM_ALL)
		else()
			# Without its makefile, the next make looks for GTK again
			add_custom_target(${PROGRAM}
				COMMAND ${CMAKE_COMMAND} -E echo "${PROGRAM} needs the GTK 3 development files (gtk+-3.0)"
				COMMAND ${CMAKE_COMMAND} -E remove ${CMAKE_BINARY_DIR}/Makefile
				COMMAND ${CMAKE_COMMAND} -E false VERBATIM)
		endif()
	endforeach()
	add_custom_target(gtkutils DEPENDS ${SBBS_GTK_PROGRAMS})
endif()

if(SBBS_CODESIGN_IDENTITY)
	separate_arguments(CODESIGN_ARGS UNIX_COMMAND "${SBBS_CODESIGN_FLAGS}")
	foreach(PROGRAM sbbscon jsexec)
		add_custom_command(TARGET ${PROGRAM} POST_BUILD
			COMMAND codesign --force --sign "${SBBS_CODESIGN_IDENTITY}" ${CODESIGN_ARGS}
				$<TARGET_FILE:${PROGRAM}> VERBATIM)
	endforeach()
endif()

# The groups of targets of the GNU make build
add_custom_target(dlls DEPENDS sbbs ${SBBS_SERVERS})
add_custom_target(console DEPENDS sbbscon jsexec)
# Those of utils that build without SpiderMonkey
set(STANDALONE_UTILS ${SBBS_UTILS} sexyz echocfg)
list(REMOVE_ITEM STANDALONE_UTILS upgrade_to_v319 upgrade_to_v320)
add_custom_target(standalone-utils DEPENDS ${STANDALONE_UTILS})
add_custom_target(utils DEPENDS ${SBBS_UTILS} sexyz echocfg slog)

if(WIN32)
	set(SBBS_RUNTIME_DLLS
		${3RDP_WIN32}/libarchive/bin/archive.dll
		${3RDP_WIN32}/mozjs/bin/mozjs185-1.0.dll
		${3RDP_WIN32}/nspr/bin/nspr4.dll
		${3RDP_WIN32}/zlib/bin/zlib1.dll)
	if(NOT WITHOUT_MOSQUITTO)
		list(APPEND SBBS_RUNTIME_DLLS ${3RDP_WIN32}/mosquitto/bin/mosquitto.dll)
	endif()
	get_filename_component(VCPKG_BIN "${OPENSSL_INCLUDE_DIR}/../bin" ABSOLUTE)
	foreach(DLL libcrypto-3 libssl-3 sqlite3)
		if(EXISTS ${VCPKG_BIN}/${DLL}.dll)
			list(APPEND SBBS_RUNTIME_DLLS ${VCPKG_BIN}/${DLL}.dll)
		endif()
	endforeach()
	add_custom_command(TARGET sbbs POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			${SBBS_RUNTIME_DLLS} $<TARGET_FILE_DIR:sbbs>
		VERBATIM)
	install(FILES ${SBBS_RUNTIME_DLLS} DESTINATION ${SBBS_INSTALL_DIR})
endif()

###########################################################################
# Installation: programs and libraries go in the same directory
###########################################################################

install(TARGETS ${SBBS_PROGRAMS} sbbs ${SBBS_SERVERS}
	RUNTIME DESTINATION ${SBBS_INSTALL_DIR}
	LIBRARY DESTINATION ${SBBS_INSTALL_DIR}
	ARCHIVE DESTINATION ${SBBS_INSTALL_DIR} EXCLUDE_FROM_ALL)

###########################################################################
# The Visual Studio solution
###########################################################################

if(CMAKE_GENERATOR MATCHES "Visual Studio")
	set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT sbbscon)
	set_target_properties(${SBBS_PROGRAMS} textgen PROPERTIES
		VS_DEBUGGER_WORKING_DIRECTORY $<TARGET_FILE_DIR:sbbs>)
	set_target_properties(sbbs ${SBBS_SERVERS} PROPERTIES
		VS_DEBUGGER_COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/ctrl/sbbsctrl.exe
		VS_DEBUGGER_WORKING_DIRECTORY $<TARGET_FILE_DIR:sbbs>)

	# Not the programs or servers: "msbuild /t:" needs the folder's name too
	set_property(GLOBAL PROPERTY USE_FOLDERS ON)
	set_property(GLOBAL PROPERTY PREDEFINED_TARGETS_FOLDER CMake)
	set_target_properties(gitinfo dlls console utils standalone-utils PROPERTIES
		FOLDER CMake)
	set(SBBS_LIBRARIES xpdev encode hash smblib comio sftp ciolib uifc)
	foreach(LIB ${SBBS_LIBRARIES} build_info sbbs_util sbbs_ciolib_console
			xptls_static deucessh_static)
		if(TARGET ${LIB})
			set_target_properties(${LIB} PROPERTIES FOLDER Libraries)
		endif()
	endforeach()

	foreach(TARGET sbbs scfg ${SBBS_LIBRARIES})
		if(TARGET sbbs_${TARGET})
			set_target_properties(sbbs_${TARGET} PROPERTIES FOLDER Libraries)
		endif()
		get_target_property(DIR ${TARGET} SOURCE_DIR)
		file(GLOB HEADERS ${DIR}/*.h ${DIR}/*.hpp)
		target_sources(${TARGET} PRIVATE ${HEADERS})
	endforeach()
endif()
