# Configure ../ (src/sbbs3), which defines the libraries used here

add_executable(scfg
	scfg.c
	scfgchat.c
	scfgmsg.c
	scfgnet.c
	scfgnode.c
	scfgsrch.c
	scfgsrvr.c
	scfgsub.c
	scfgsys.c
	scfgxfr1.c
	scfgxfr2.c
	scfgxtrn.c
	../password_change.c
	../sbbs_ini.c
	../scfgsave.c
)
target_compile_definitions(scfg PRIVATE SCFG)
target_include_directories(scfg PRIVATE .. ../../comio)
target_link_libraries(scfg PRIVATE sbbs_util sbbs_uifc
	xptls_static ${BOTAN3_VENDORED_TARGET} sbbs_xpdev)
if(MSVC) # windres can't read it, as UTF-16
	target_sources(scfg PRIVATE scfg.rc)
endif()
if(WIN32)
	set_target_properties(scfg PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
if(WIN32 AND SBBS_EXE_DIR AND OPENSSL_INCLUDE_DIR)
	# It has its own output directory
	add_custom_command(TARGET scfg POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			${OPENSSL_INCLUDE_DIR}/../bin/libcrypto-3.dll $<TARGET_FILE_DIR:scfg>
		VERBATIM)
endif()
