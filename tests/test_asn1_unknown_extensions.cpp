/**
 * @file test_asn1_unknown_extensions.cpp
 * @brief The APER decoder skips every extension addition that libe3's grammar does not declare.
 *
 * A peer with a newer grammar (OCUDU's, for one) can append several additions to a SEQUENCE.
 * The decoder must skip all of them and read what follows the SEQUENCE. asn1c's runtime skipped
 * only the first one, so the next addition was read as the next RAN function entry (#178).
 * build_libe3 patches asn1c (scripts/asn1c-patches) to skip them all.
 *
 * Each vector is a SetupResponse with two RAN function entries, written by hand from the bytes
 * libe3 itself writes for it, with additions added to the entries. The first test checks the
 * hand-written layout against libe3's encoder.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "libe3/e3_encoder.hpp"
#include "libe3/types.hpp"

#include <cstdint>
#include <string>
#include <vector>

using namespace libe3;

namespace {

constexpr uint32_t kMessageId = 42;
constexpr uint64_t kTimestamp = 1756800000123456789ull;

std::string to_hex(const std::vector<uint8_t>& bytes) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    for (uint8_t b : bytes) {
        out += digits[b >> 4];
        out += digits[b & 0xF];
    }
    return out;
}

std::vector<uint8_t> from_hex(const std::string& hex) {
    std::vector<uint8_t> out;
    for (size_t i = 0; i + 1 < hex.size(); i += 2) {
        out.push_back(static_cast<uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16)));
    }
    return out;
}

std::string ids(const std::vector<uint32_t>& values) {
    std::string out;
    for (uint32_t v : values) out += std::to_string(v) + ",";
    return out;
}

// The PDU of every vector: entry 1 is function 1 (telemetry 1 and 2, control 1, data dead),
// entry 2 is function 2 (telemetry 3, no control, data beef).
Pdu two_entry_setup_response() {
    SetupResponse response;
    response.request_id = kMessageId;
    response.response_code = ResponseCode::POSITIVE;
    response.e3ap_protocol_version = "1.0.0";
    response.dapp_identifier = 7;
    response.ran_identifier = "vector-ran";
    RanFunctionDef first;
    first.ran_function_identifier = 1;
    first.telemetry_identifier_list = {1, 2};
    first.control_identifier_list = {1};
    first.ran_function_data = {0xde, 0xad};
    RanFunctionDef second;
    second.ran_function_identifier = 2;
    second.telemetry_identifier_list = {3};
    second.ran_function_data = {0xbe, 0xef};
    response.ran_function_list = {first, second};

    Pdu pdu(PduType::SETUP_RESPONSE);
    pdu.message_id = kMessageId;
    pdu.timestamp = kTimestamp;
    pdu.choice = response;
    return pdu;
}

// The PDU header, the response's root fields up to the dApp id (7), as in the golden SetupResponse.
const std::string kHead = "4029081861684accc3cd150b802912766563746f722d72616e20312e302e300006";

// The list count (2, in 7 bits) and the extension bit of entry 1: 04 without additions, 05 with.
const std::string kCountEntry1Plain = "04";
const std::string kCountEntry1Extended = "05";

// Root fields of entry 1, from the identifier (1 - 1, two octets) to the data (length 2, dead).
const std::string kEntry1Root = "0000" "0002" "00000001" "0001" "0000" "02dead";

// Entry 2: its extension bit and the padding (00 without additions, 80 with), then the root fields.
const std::string kEntry2Plain = "00";
const std::string kEntry2Extended = "80";
const std::string kEntry2Root = "0001" "0001" "0002" "0000" "02beef";

// An addition block: the bitmap length minus one as a normally small number (0 and six bits),
// the presence bits, padding to the octet, then one open type (length octet, contents) for
// each bit that is set. The contents are opaque to libe3.
//   2 additions, 11:  0 000001 11 + 7 padding bits = 03 80
//   3 additions, 111: 0 000010 111 + 6 padding bits = 05 c0
//   3 additions, 011: 0 000010 011 + 6 padding bits = 04 c0
//   3 additions, 101: 0 000010 101 + 6 padding bits = 05 40
const std::string kTwoAdditions = "0380" "036b706d" "020100";
// OCUDU's ranFunctionName, ranFunctionVersion and ranFunctionOid.
const std::string kThreeAdditions = "05c0" "044b504d31" "02312e" "032b0601";
const std::string kSecondAndThird = "04c0" "02abcd" "0100";
const std::string kFirstAndThird = "0540" "03010203" "0104";

std::vector<uint8_t> vector_of(const std::string& entry1_additions, const std::string& entry2_additions) {
    std::string hex = kHead;
    hex += entry1_additions.empty() ? kCountEntry1Plain : kCountEntry1Extended;
    hex += kEntry1Root + entry1_additions;
    hex += entry2_additions.empty() ? kEntry2Plain : kEntry2Extended;
    hex += kEntry2Root + entry2_additions;
    return from_hex(hex);
}

// Decodes the vector and checks every field of both entries.
void expect_both_entries(const std::vector<uint8_t>& wire) {
    auto encoder = create_encoder(EncodingFormat::ASN1);
    ASSERT_TRUE(encoder != nullptr);
    auto decoded = encoder->decode(wire.data(), wire.size());
    ASSERT_TRUE(decoded.has_value());
    ASSERT_TRUE(decoded->type == PduType::SETUP_RESPONSE);
    ASSERT_EQ(decoded->message_id, kMessageId);

    const auto& response = std::get<SetupResponse>(decoded->choice);
    ASSERT_STREQ(response.ran_identifier, std::string("vector-ran"));
    ASSERT_TRUE(response.dapp_identifier.has_value());
    ASSERT_EQ(*response.dapp_identifier, 7u);
    ASSERT_EQ(response.ran_function_list.size(), 2u);

    const auto& first = response.ran_function_list[0];
    ASSERT_EQ(first.ran_function_identifier, 1u);
    ASSERT_STREQ(ids(first.telemetry_identifier_list), std::string("1,2,"));
    ASSERT_STREQ(ids(first.control_identifier_list), std::string("1,"));
    ASSERT_STREQ(to_hex(first.ran_function_data), std::string("dead"));

    const auto& second = response.ran_function_list[1];
    ASSERT_EQ(second.ran_function_identifier, 2u);
    ASSERT_STREQ(ids(second.telemetry_identifier_list), std::string("3,"));
    ASSERT_STREQ(ids(second.control_identifier_list), std::string(""));
    ASSERT_STREQ(to_hex(second.ran_function_data), std::string("beef"));
}

}  // namespace

TEST(Asn1UnknownExtensions_noAdditionsIsWhatLibe3Writes) {
    auto encoder = create_encoder(EncodingFormat::ASN1);
    ASSERT_TRUE(encoder != nullptr);
    auto encoded = encoder->encode(two_entry_setup_response());
    ASSERT_TRUE(encoded.has_value());
    ASSERT_STREQ(to_hex(encoded->buffer), to_hex(vector_of("", "")));
    expect_both_entries(vector_of("", ""));
}

TEST(Asn1UnknownExtensions_twoAdditionsInTheFirstEntry) {
    expect_both_entries(vector_of(kTwoAdditions, ""));
}

TEST(Asn1UnknownExtensions_threeAdditionsInTheFirstEntry) {
    expect_both_entries(vector_of(kThreeAdditions, ""));
}

TEST(Asn1UnknownExtensions_additionsWithAbsentBitsInBothEntries) {
    expect_both_entries(vector_of(kSecondAndThird, kFirstAndThird));
}

int main() {
    return RUN_ALL_TESTS();
}
