/**
 * @file test_e2sm_dapp_foreign_runtime.cpp
 * @brief The static libe3::e2sm_dapp behind another asn1c runtime.
 *
 * The executable links an asn1c runtime that is not libe3's, of another layout, before the
 * codec. Without a runtime of its own names, the codec called the other runtime: the program
 * did not link, or crashed in asn_check_constraints() on the first encode, as OAI's gNB did.
 * test_e2sm_dapp_link_coexist cannot show this: the runtimes that it links have one layout.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"

#include "e2sm_dapp_test_util.hpp"

using namespace e2sm_dapp_test;

extern "C" long foreign_encode_ctrl_hdr(unsigned long ran_function_id, unsigned long dapp_id,
                                        unsigned char* out, size_t size);

namespace {

/// The foreign runtime encodes ch1_min of the golden vectors.
void foreign_encode() {
    std::vector<uint8_t> out(64);
    const long           n = foreign_encode_ctrl_hdr(1, 2, out.data(), out.size());
    ASSERT_GT(n, 0L);
    out.resize(static_cast<size_t>(n));
    ASSERT_TRUE(matches_golden(golden("ch1_min"), out));
}

} // namespace

TEST(E2smDappForeignRuntime_foreign_encode_works) {
    foreign_encode();
}

TEST(E2smDappForeignRuntime_codec_keeps_its_own_runtime) {
    for (const auto& c : all_cases()) {
        std::vector<uint8_t> out;
        ASSERT_EQ(c.pack_fixture(out), ASN_SUCCESS);
        ASSERT_TRUE(matches_golden(golden(c.name), out));
        foreign_encode();
    }
}

TEST(E2smDappForeignRuntime_codec_decodes) {
    const auto                            bytes = golden("ch1_min").bytes;
    libe3::e2sm_dapp::e2sm_dapp_ctrl_hdr_s hdr;
    ASSERT_EQ(hdr.unpack(bytes.data(), bytes.size()), ASN_SUCCESS);
    foreign_encode();
}

int main() {
    return RUN_ALL_TESTS();
}
