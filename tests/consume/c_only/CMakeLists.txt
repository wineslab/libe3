# Out-of-tree check of the installed static E2SM-DAPP codec from a C-only project.
#
# The codec's asn1c runtime needs libm. A C++ project gets -lm from its compiler
# driver, which hides a missing declaration, so this project enables C only, as
# flexric does. --as-needed (the default on Ubuntu) drops the consumer's own -lm,
# which comes before the archive, so the link works only when the package names libm.
#
# LIBE3_CONSUME_MODE selects the route, as in the parent directory: cmake takes
# libe3::e2sm_dapp, pkgconfig takes `pkg-config --static --libs libe3_e2sm_dapp`.
#
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.16)
project(libe3_consume_c_only LANGUAGES C)

set(LIBE3_CONSUME_MODE "cmake" CACHE STRING "How to consume libe3: cmake or pkgconfig")

add_executable(consume_e2sm_dapp_c_only main.c ../e2sm_dapp_c.c)

if(LIBE3_CONSUME_MODE STREQUAL "cmake")
    find_package(libe3 CONFIG REQUIRED COMPONENTS e2sm_dapp)
    set(codec libe3::e2sm_dapp)
elseif(LIBE3_CONSUME_MODE STREQUAL "pkgconfig")
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(CODEC REQUIRED libe3_e2sm_dapp)
    target_include_directories(consume_e2sm_dapp_c_only PRIVATE ${CODEC_STATIC_INCLUDE_DIRS})
    target_compile_options(consume_e2sm_dapp_c_only PRIVATE ${CODEC_STATIC_CFLAGS_OTHER})
    # -llibe3_e2sm_dapp would take the shared library, which is in the same directory.
    find_library(CODEC_ARCHIVE "${CMAKE_STATIC_LIBRARY_PREFIX}libe3_e2sm_dapp${CMAKE_STATIC_LIBRARY_SUFFIX}"
        PATHS ${CODEC_STATIC_LIBRARY_DIRS} NO_DEFAULT_PATH REQUIRED)
    set(codec ${CODEC_STATIC_LIBRARIES})
    list(TRANSFORM codec REPLACE "^libe3_e2sm_dapp$" "${CODEC_ARCHIVE}")
else()
    message(FATAL_ERROR "LIBE3_CONSUME_MODE must be 'cmake' or 'pkgconfig'")
endif()

# The codec is C++ inside, so a C program also links the C++ runtime.
target_link_libraries(consume_e2sm_dapp_c_only PRIVATE -Wl,--as-needed m ${codec} stdc++)
