# Configure ../ (src/sbbs3), which defines the libraries used here

add_executable(umonitor umonitor.c chat.c spyon.c ../sbbs_ini.c)
target_include_directories(umonitor PRIVATE .. ../../comio)
target_link_libraries(umonitor PRIVATE sbbs_util sbbs_uifc sbbs_xpdev)
