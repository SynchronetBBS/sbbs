cmake_minimum_required(VERSION 3.22)

# Check the published names independently of the headers that generate the
# native export maps. Later ABI versions can add symbols without editing 1.0.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/abi-1.0.txt" baseline)
file(STRINGS "${ASSIGNMENTS}" assignments REGEX "^#define DSSH_ABI_SYMBOL_")
set(current "")
foreach(assignment IN LISTS assignments)
	if(assignment MATCHES "^#define DSSH_ABI_SYMBOL_(dssh_[A-Za-z0-9_]+) +[A-Za-z0-9_]+_v1_0$")
		list(APPEND current "${CMAKE_MATCH_1}")
	endif()
endforeach()

list(SORT current)
if(NOT current STREQUAL baseline)
	set(missing "${baseline}")
	set(added "${current}")
	list(REMOVE_ITEM missing ${current})
	list(REMOVE_ITEM added ${baseline})
	message(FATAL_ERROR "DeuceSSH 1.0 ABI changed.\nRemoved or reassigned: ${missing}\nAdded to 1.0: ${added}")
endif()
