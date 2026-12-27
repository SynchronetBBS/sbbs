# Configure ../ (src/sbbs3), which defines the libraries used here

add_executable(syncview syncview.c ../sauce.c ../../syncterm/ansi_filter.c
	../../syncterm/ripper.c)
target_compile_definitions(syncview PRIVATE SYNCVIEW)
target_include_directories(syncview PRIVATE .. ../../syncterm)
target_link_libraries(syncview PRIVATE sbbs_ciolib sbbs_xpdev)
set_target_properties(syncview PROPERTIES WIN32_EXECUTABLE TRUE)
