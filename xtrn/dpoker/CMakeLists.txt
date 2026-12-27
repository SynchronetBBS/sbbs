cmake_minimum_required(VERSION 3.17)

project(DPoker C)

include(../sdk/xsdk.cmake)

add_executable(dpoker dpoker.c ../sdk/xsdk.c ../sdk/xsdkvars.c)
xsdk_libs(dpoker xpdev)

add_executable(dpconfig dpconfig.c)
xsdk_libs(dpconfig xpdev encode hash conio uifc)
