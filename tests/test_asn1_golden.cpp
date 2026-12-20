/**
 * @file test_asn1_golden.cpp
 * @brief Pins the APER bytes libe3 puts on the wire, one PDU per message type.
 *
 * Nothing else in the suite decodes bytes it did not just produce, so an
 * encoder or grammar change could alter what a peer receives without a test
 * failing. These vectors are the same shape as the ones OCUDU keeps (message
 * id 42, timestamp 1756800000123456789, one PDU per procedure), so OCUDU can
 * re-pin against them.
 *
 * The PDUs and their bytes are in e3ap_golden_pdus.hpp, which the published
 * vector file tests/vectors/e3ap-1.0.0.json is also made from.
 *
 * A failure here means the wire format changed. If that was intended, update
 * the hex in e3ap_golden_pdus.hpp, regenerate the vector file, and add a row
 * to the change ledger in docs/interop.md in the same PR; if not, the change
 * is a bug.
 *
 * The second half feeds libe3 the 11 PDUs OCUDU recorded from libe3 0.1.3
 * (grammar before 3be38cd, release 0.2.0) and checks that the current decoder
 * refuses them rather than inventing a message.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "e3ap_golden_pdus.hpp"
#include "libe3/e3_encoder.hpp"
#include "libe3/types.hpp"

#include <cstdint>
#include <string>
#include <vector>

using namespace libe3;
using namespace e3ap_golden;

namespace {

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

// The 11 PDUs OCUDU recorded from libe3 0.1.3 (python/tests/fixtures/libe3_vectors.json
// in ocudu-dapp-platform, 38fc00bb526c). libe3's own output, from before ids were
// widened and sequenceId was added, so the current grammar must not decode them.
struct Legacy {
    const char* name;
    const char* hex;
};

const Legacy kLegacy[] = {
    {"SetupRequest", "400029081861684accc3cd150100312e302e3028766563746f722d6461707040302e312e331c77696e65736c6162"},
    {"SetupResponse", "400029081861684accc3cd150b80002912766563746f722d72616e40312e302e300c010004000810000001dead"},
    {"SubscriptionRequest", "400029081861684accc3cd15130c0010002000003c0064"},
    {"SubscriptionDelete", "400029081861684accc3cd15183000"},
    {"SubscriptionResponse", "400029081861684accc3cd15220000290c00"},
    {"IndicationMessage", "400029081861684accc3cd15283000000f0102030405060708090a0b0c0d0e0f10"},
    {"DAppControlAction", "400029081861684accc3cd15303000000001aabb"},
    {"DAppReport", "400029081861684accc3cd153830000000cc"},
    {"XAppControlAction", "400029081861684accc3cd154030000001eeff"},
    {"ReleaseMessage", "400029081861684accc3cd154830"},
    {"MessageAck", "400029081861684accc3cd1550002980"},
};

}  // namespace

TEST(Asn1Golden_encodeProducesThePinnedBytes) {
    auto encoder = create_encoder(EncodingFormat::ASN1);
    ASSERT_TRUE(encoder != nullptr);

    std::string drift;
    for (const auto& g : goldens()) {
        auto encoded = encoder->encode(g.pdu);
        ASSERT_TRUE(encoded.has_value());
        const std::string got = to_hex(encoded->buffer);
        if (got != g.hex) drift += std::string("\n  ") + g.name + ": " + got;
    }
    ASSERT_STREQ(drift, "");
}

TEST(Asn1Golden_pinnedBytesDecodeAndReencodeIdentically) {
    auto encoder = create_encoder(EncodingFormat::ASN1);
    ASSERT_TRUE(encoder != nullptr);

    for (const auto& g : goldens()) {
        const std::vector<uint8_t> wire = from_hex(g.hex);
        auto decoded = encoder->decode(wire.data(), wire.size());
        ASSERT_TRUE(decoded.has_value());
        ASSERT_TRUE(decoded->type == g.pdu.type);
        ASSERT_EQ(decoded->message_id, kMessageId);
        ASSERT_EQ(decoded->timestamp, kTimestamp);

        auto again = encoder->encode(*decoded);
        ASSERT_TRUE(again.has_value());
        ASSERT_STREQ(to_hex(again->buffer), g.hex);
    }
}

TEST(Asn1Golden_libe3_0_1_3_pdusAreRefused) {
    auto encoder = create_encoder(EncodingFormat::ASN1);
    ASSERT_TRUE(encoder != nullptr);

    std::string accepted;
    for (const auto& legacy : kLegacy) {
        const std::vector<uint8_t> wire = from_hex(legacy.hex);
        auto decoded = encoder->decode(wire.data(), wire.size());
        if (decoded.has_value()) {
            accepted += std::string("\n  ") + legacy.name;
        } else {
            // A decode failure is reported as one, not as an encode failure.
            ASSERT_EQ(static_cast<int>(decoded.error()),
                      static_cast<int>(ErrorCode::DECODE_FAILED));
        }
    }
    ASSERT_STREQ(accepted, "");
}

TEST(Asn1Golden_aMessageAckIsStillReadAndIsNotAControlResponse) {
    // E3-MessageAck is deprecated and stays at index 10, so controlResponse is at 11 as
    // in OCUDU's grammar. The bytes of an ack decode as an ack, and the bytes of a
    // response as a response: neither can be read as the other.
    auto encoder = create_encoder(EncodingFormat::ASN1);
    ASSERT_TRUE(encoder != nullptr);
    const std::vector<uint8_t> ack_wire = from_hex("4029081861684accc3cd15502980");
    auto ack = encoder->decode(ack_wire.data(), ack_wire.size());
    ASSERT_TRUE(ack.has_value());
    ASSERT_TRUE(ack->type == PduType::MESSAGE_ACK);
    ASSERT_EQ(std::get<MessageAck>(ack->choice).request_id, kMessageId);

    for (const auto& g : goldens()) {
        if (g.pdu.type != PduType::CONTROL_RESPONSE) continue;
        const std::vector<uint8_t> wire = from_hex(g.hex);
        auto decoded = encoder->decode(wire.data(), wire.size());
        ASSERT_TRUE(decoded.has_value());
        ASSERT_TRUE(decoded->type == PduType::CONTROL_RESPONSE);
    }
}

TEST(Asn1Golden_detailIsCutAtACharacterBoundary) {
    auto encoder = create_encoder(EncodingFormat::ASN1);
    ASSERT_TRUE(encoder != nullptr);

    // 511 bytes, then a two-byte character that would end at byte 513.
    ControlResponse response;
    response.request_id = kMessageId;
    response.dapp_identifier = 7;
    response.ran_function_identifier = 1;
    response.control_identifier = 1;
    response.response_code = ResponseCode::NEGATIVE;
    response.detail = std::string(511, 'a') + "\xC3\xA9" + "tail";

    auto encoded = encoder->encode(make(PduType::CONTROL_RESPONSE, response));
    ASSERT_TRUE(encoded.has_value());
    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    const auto& got = std::get<ControlResponse>(decoded->choice);
    ASSERT_TRUE(got.detail.has_value());
    // The text is shortened to 511 bytes and not left as half a character.
    ASSERT_EQ(got.detail->size(), 511u);
    ASSERT_STREQ(*got.detail, std::string(511, 'a'));
}

TEST(Asn1Golden_detailThatIsNotUtf8IsDroppedOnDecode) {
    auto encoder = create_encoder(EncodingFormat::ASN1);
    ASSERT_TRUE(encoder != nullptr);

    ControlResponse response;
    response.request_id = kMessageId;
    response.dapp_identifier = 7;
    response.ran_function_identifier = 1;
    response.control_identifier = 1;
    response.response_code = ResponseCode::NEGATIVE;
    response.cause = Cause::INVALID_REQUEST;
    response.detail = std::string("bad \xFF\xFE bytes");

    auto encoded = encoder->encode(make(PduType::CONTROL_RESPONSE, response));
    ASSERT_TRUE(encoded.has_value());
    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    const auto& got = std::get<ControlResponse>(decoded->choice);
    // The refusal and its cause survive; the text is not passed on.
    ASSERT_TRUE(got.response_code == ResponseCode::NEGATIVE);
    ASSERT_TRUE(got.cause.has_value());
    ASSERT_FALSE(got.detail.has_value());
}

int main() {
    return RUN_ALL_TESTS();
}
