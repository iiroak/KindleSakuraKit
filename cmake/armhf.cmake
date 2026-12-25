# SPDX-License-Identifier: GPL-3.0-only
# Dynamic ARM hard-float library for a glibc LuaJIT process.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR armv7)
if(NOT DEFINED ENV{CC})
    set(CMAKE_C_COMPILER arm-linux-gnueabihf-gcc)
endif()
set(BUILD_TESTING OFF CACHE BOOL "")
set(SK_BUILD_SHARED ON CACHE BOOL "")
