/*
 * The consumer's side of test_e2sm_dapp_foreign_runtime: an encoder on an asn1c runtime that is
 * not libe3's. It is compiled against that runtime's headers only.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "E2SM-DAPP-ControlHeader-Format1.h"
#include "E2SM-DAPP-ControlHeader.h"

#include <string.h>

/* Encodes an E2SM-DAPP control header. Returns its length in octets, or -1. */
long foreign_encode_ctrl_hdr(unsigned long ran_function_id, unsigned long dapp_id,
                             unsigned char *out, size_t size)
{
    E2SM_DAPP_ControlHeader_Format1_t format1;
    E2SM_DAPP_ControlHeader_t         hdr;
    asn_enc_rval_t                    encoded;

    memset(&format1, 0, sizeof(format1));
    format1.ran_function_id = ran_function_id;
    format1.dapp_id         = dapp_id;

    memset(&hdr, 0, sizeof(hdr));
    hdr.ric_controlHeader_formats.present =
        E2SM_DAPP_ControlHeader__ric_controlHeader_formats_PR_controlHeader_Format1;
    hdr.ric_controlHeader_formats.choice.controlHeader_Format1 = &format1;

    if (asn_check_constraints(&asn_DEF_E2SM_DAPP_ControlHeader, &hdr, NULL, NULL) != 0) {
        return -1;
    }
    encoded = aper_encode_to_buffer(&asn_DEF_E2SM_DAPP_ControlHeader, NULL, &hdr, out, size);
    return encoded.encoded < 0 ? -1 : (long)((encoded.encoded + 7) / 8);
}
