# use_cmake.mk

# Sets USE_CMAKE, to build with CMakeLists.txt (see cmake.mk), unless NO_CMAKE
# is set, or an option that only the makefiles' own rules support

NO_CMAKE_OPTIONS := NO_CMAKE bcc win BUILD_DEPENDS STATIC
ifeq ($(strip $(foreach v,$(NO_CMAKE_OPTIONS),$($(v)))),)
 override USE_CMAKE := 1
else
 override USE_CMAKE :=
endif
