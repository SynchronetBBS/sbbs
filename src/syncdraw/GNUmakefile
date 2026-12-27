# Builds with CMakeLists.txt

SRC_ROOT        = ..
include ${SRC_ROOT}/build/Common.gmake

CMAKE_PROGRAMS	:= syncdraw fontutil buildfont
CMAKE_ARGS	= $(if $(USE_SDL),,-DWITHOUT_SDL=ON) \
	$(if $(NO_X),-DWITHOUT_X11=ON) \
	$(if $(WITHOUT_GDI),-DWITHOUT_GDI=ON) \
	$(if $(WITHOUT_QUARTZ),-DWITHOUT_QUARTZ=ON) \
	$(if $(WITHOUT_WAYLAND),-DWITHOUT_WAYLAND=ON) \
	$(if $(WITH_RETRO),,-DWITHOUT_RETRO=ON)
include ${SRC_ROOT}/build/cmake.gmake
