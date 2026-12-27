cmake_minimum_required(VERSION 3.17)

project(TBD C)

include(../sdk/xsdk.cmake)

add_executable(tbd tbd.c tbd2.c tbd_pack.c ../sdk/xsdk.c ../sdk/xsdkvars.c)
xsdk_libs(tbd xpdev)

add_executable(reroll reroll.c)
xsdk_libs(reroll xpdev)
