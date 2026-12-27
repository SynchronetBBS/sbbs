cmake_minimum_required(VERSION 3.17)

project(SBJ C)

include(../sdk/xsdk.cmake)

add_executable(sbj sbj.c ../sdk/xsdk.c ../sdk/xsdkvars.c)
xsdk_libs(sbj xpdev)

add_executable(sbjclean sbjclean.c)
xsdk_libs(sbjclean xpdev)
