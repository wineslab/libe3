# libe3 Version Configuration
#
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0
#
# Read version from VERSION file (inspired by Python's hatchling approach)

# ============================================================================
# Read Version from File
# ============================================================================

set(VERSION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

if(NOT EXISTS "${VERSION_FILE}")
    message(FATAL_ERROR "VERSION file not found at ${VERSION_FILE}")
endif()

file(READ "${VERSION_FILE}" VERSION_CONTENT)
string(STRIP "${VERSION_CONTENT}" LIBE3_VERSION)

# Parse version components
string(REGEX MATCH "^([0-9]+)\\.([0-9]+)\\.([0-9]+)" _ "${LIBE3_VERSION}")
if(NOT CMAKE_MATCH_0)
    message(FATAL_ERROR "Invalid version format in VERSION file: ${LIBE3_VERSION}")
endif()

set(LIBE3_VERSION_MAJOR ${CMAKE_MATCH_1})
set(LIBE3_VERSION_MINOR ${CMAKE_MATCH_2})
set(LIBE3_VERSION_PATCH ${CMAKE_MATCH_3})

message(STATUS "libe3 version from VERSION file: ${LIBE3_VERSION}")

# The shared libraries' SONAME carries the full version (liblibe3.so.0.7.2) while
# libe3 is below 1.0: a 0.x release may change the C ABI, for example by adding
# fields to e3_config_t. A program then loads only the release it was built
# against, and a mismatch fails at load time instead of reading a struct of the
# wrong size. From 1.0 on, the SONAME carries the major version only.
if(LIBE3_VERSION_MAJOR EQUAL 0)
    set(LIBE3_SOVERSION "${LIBE3_VERSION_MAJOR}.${LIBE3_VERSION_MINOR}.${LIBE3_VERSION_PATCH}")
else()
    set(LIBE3_SOVERSION "${LIBE3_VERSION_MAJOR}")
endif()

# ============================================================================
# Configure Version Header
# ============================================================================

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/libe3_version.hpp.in"
    "${CMAKE_CURRENT_BINARY_DIR}/include/libe3/version.hpp"
    @ONLY
)
