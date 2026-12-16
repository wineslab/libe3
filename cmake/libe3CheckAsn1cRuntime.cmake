# Runs libe3_asn1c_check_runtime() on an excerpt of an asn1c APER runtime (constr_SEQUENCE_aper.c).
# FORM selects the excerpt: `pin` (the defect as e4ee5e4 writes it), `old` (the defect as asn1c up to
# 844f9caa writes it) or `fixed` (the pin with scripts/asn1c-patches applied). Run by CTest as a script:
#   cmake -DSOURCE_DIR=<libe3> -DWORK_DIR=<dir> -DFORM=<pin|old|fixed> -P libe3CheckAsn1cRuntime.cmake
#
# SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
# SPDX-License-Identifier: Apache-2.0

set(PROJECT_SOURCE_DIR "${SOURCE_DIR}")
include("${SOURCE_DIR}/cmake/libe3Asn1c.cmake")

set(excerpt_pin [[
    for(;;) {
        int present = per_get_few_bits(epmd, 1);
        if(present < 0) return 0;
        if(present == 0) continue;
        if(aper_open_type_skip(ctx, pd)) return -1;
        break;
    }
    return 0;
]])
set(excerpt_old [[
        for(;;) {
            ASN_DEBUG("Getting overflow extensions");
            switch(per_get_few_bits(&epmd, 1)) {
            case -1:
                break;
            case 0:
                continue;
            default:
                if(aper_open_type_skip(opt_codec_ctx, pd)) {
                    FREEMEM(epres);
                    ASN__DECODE_STARVED;
                }
            }
            break;
        }
]])
set(excerpt_fixed [[
    for(;;) {
        int present = per_get_few_bits(epmd, 1);
        if(present < 0) return 0;
        if(present == 0) continue;
        if(aper_open_type_skip(ctx, pd)) return -1;
    }
    return 0;
]])
if(NOT DEFINED excerpt_${FORM})
    message(FATAL_ERROR "FORM must be pin, old or fixed, not '${FORM}'")
endif()

file(MAKE_DIRECTORY "${WORK_DIR}")
file(WRITE "${WORK_DIR}/constr_SEQUENCE_aper.c" "${excerpt_${FORM}}")
libe3_asn1c_check_runtime("${WORK_DIR}/constr_SEQUENCE_aper.c")
