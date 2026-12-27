cmake_minimum_required(VERSION 3.22)

# Check each published interface independently of the headers that generate
# native export maps. Freeze new interfaces without editing earlier lists.
file(STRINGS "${ASSIGNMENTS}" assignments REGEX "^#define DSSH_ABI_SYMBOL_")
foreach(version IN ITEMS 1.0 1.1)
	file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/abi-${version}.txt" baseline)
	string(REPLACE "." "_" suffix "${version}")
	set(current "")
	foreach(assignment IN LISTS assignments)
		if(assignment MATCHES "^#define DSSH_ABI_SYMBOL_(dssh_[A-Za-z0-9_]+) +[A-Za-z0-9_]+_v${suffix}$")
			list(APPEND current "${CMAKE_MATCH_1}")
		endif()
	endforeach()

	list(SORT current)
	if(NOT current STREQUAL baseline)
		set(missing "${baseline}")
		set(added "${current}")
		list(REMOVE_ITEM missing ${current})
		list(REMOVE_ITEM added ${baseline})
		message(FATAL_ERROR "DeuceSSH ${version} ABI changed.\nRemoved or reassigned: ${missing}\nAdded to ${version}: ${added}")
	endif()
endforeach()
