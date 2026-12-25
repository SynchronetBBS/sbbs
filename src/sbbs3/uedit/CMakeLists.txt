# Configure ../ (src/sbbs3), which defines the libraries used here

add_executable(uedit uedit.c ../sbbs_ini.c)
target_compile_definitions(uedit PRIVATE HAS_CURSES)
target_include_directories(uedit PRIVATE .. ../../comio)
target_link_libraries(uedit PRIVATE sbbs_util sbbs_uifc sbbs_xpdev)
