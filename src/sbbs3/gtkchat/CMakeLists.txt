# Configure ../ (src/sbbs3), which defines sbbs_gtk_program() and the libraries

sbbs_gtk_program(gtkchat main.c callbacks.c chatfuncs.c interface.c support.c)
target_link_libraries(gtkchat PRIVATE sbbs_util)
