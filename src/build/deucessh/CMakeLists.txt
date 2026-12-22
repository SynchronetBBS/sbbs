cmake_minimum_required(VERSION 3.22)
project(SbbsDeuceSSH LANGUAGES C CXX)

# MSBuild supplies the same SDK root it uses for xptls.
if(DEUCESSH_CRYPTO_BACKEND STREQUAL "Botan")
	add_library(sbbs_botan UNKNOWN IMPORTED GLOBAL)
	set_target_properties(sbbs_botan PROPERTIES
		IMPORTED_LOCATION "${BotanRoot}/lib/botan-3.lib"
		INTERFACE_INCLUDE_DIRECTORIES "${BotanRoot}/include/botan-3")
	set(BOTAN3_VENDORED_TARGET sbbs_botan)
endif()
set(DEUCESSH_BUILD_SHARED OFF CACHE BOOL "")
set(DEUCESSH_BUILD_TESTS OFF CACHE BOOL "")
add_subdirectory(../../ssh deucessh)
