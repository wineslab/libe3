# Gives the asn1c runtime inside a static library names of its own.
# Run after the archive is built:
#   cmake -DARCHIVE=<lib.a> -DOBJECTS_FILE=<list> -DPREFIX=<prefix> -DWORK_DIR=<dir>
#         -DNM=<nm> -DOBJCOPY=<objcopy> -P libe3PrivateAsn1cRuntime.cmake
# OBJECTS_FILE lists the asn1c objects in the archive, one path per line. Every global symbol
# that they define gets PREFIX, in all members of the archive, so that the definitions and the
# calls still match.
#
# Hidden visibility acts only when an executable or a shared library is linked. Between the
# objects of one static link a hidden symbol is an ordinary global one, so the calls in the
# archive went to another asn1c runtime that came earlier on the link line.
#
# The names are read from the objects because they depend on the asn1c version. The symbols are
# renamed, not made local in one pre-linked object: that also makes local the hidden symbols that
# the C++ compiler shares between objects (DW.ref.__gxx_personality_v0), and lld then refuses
# the link.
#
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.16)

file(STRINGS "${OBJECTS_FILE}" objects)
execute_process(COMMAND "${NM}" -g --defined-only ${objects}
    OUTPUT_VARIABLE symbols ERROR_VARIABLE log RESULT_VARIABLE status)
if(NOT status EQUAL 0)
    message(FATAL_ERROR "${NM} failed on the asn1c objects of ${ARCHIVE}:\n${log}")
endif()

string(REGEX MATCHALL "[0-9a-fA-F]+ [A-Za-z] [^ \r\n]+" lines "${symbols}")
set(names "")
foreach(line IN LISTS lines)
    string(REGEX REPLACE "^[^ ]+ [^ ]+ " "" name "${line}")
    # A name that begins with two underscores is the compiler's and stays shared: clang's
    # AddressSanitizer registers the globals of a program once through such a symbol. Its
    # indicator of a duplicate global (__odr_asan...) belongs to one runtime symbol and follows it.
    if(NOT name MATCHES "^__" OR name MATCHES "^__odr_asan")
        list(APPEND names "${name}")
    endif()
endforeach()
list(REMOVE_DUPLICATES names)
if(NOT names)
    message(FATAL_ERROR "No asn1c symbols in the objects of ${ARCHIVE}")
endif()

set(map "")
foreach(name IN LISTS names)
    string(APPEND map "${name} ${PREFIX}${name}\n")
endforeach()
get_filename_component(archive_name "${ARCHIVE}" NAME)
set(map_file "${WORK_DIR}/${archive_name}.symbols")
file(WRITE "${map_file}" "${map}")

execute_process(COMMAND "${OBJCOPY}" "--redefine-syms=${map_file}" "${ARCHIVE}"
    ERROR_VARIABLE log RESULT_VARIABLE status)
if(NOT status EQUAL 0)
    # Otherwise the next build finds the archive up to date, with the public names in it.
    file(REMOVE "${ARCHIVE}")
    message(FATAL_ERROR "${OBJCOPY} failed on ${ARCHIVE}:\n${log}")
endif()
