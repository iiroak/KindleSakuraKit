# SPDX-License-Identifier: GPL-3.0-only
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR armv7)
set(CMAKE_C_COMPILER armv7-unknown-linux-musleabihf-gcc)
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static -Wl,--gc-sections")
set(CMAKE_C_FLAGS_INIT "-ffunction-sections -fdata-sections")
set(SK_BUILD_SHARED OFF CACHE BOOL "")
set(BUILD_TESTING OFF CACHE BOOL "")
