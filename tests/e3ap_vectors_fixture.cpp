/**
 * @file e3ap_vectors_fixture.cpp
 * @brief Writes the reference E3-PDUs with every encoder of the build, one PDU per line
 *
 * The first line lists the encoders of the build. Each further line is a JSON
 * object: the vector name, the E3AP message type, and the output of each
 * encoder, as lowercase hex for APER and Protobuf and as the encoded object for
 * JSON. An encoder that the build does not have is written as null. JSON is
 * also null for a PDU whose payload is not JSON text, which the JSON encoding
 * cannot carry. tests/test_e3ap_vectors.py compares the lines with the published
 * vector file tests/vectors/e3ap-1.0.0.json, and rewrites the file with --write.
 *
 * The PDUs are those of e3ap_golden_pdus.hpp, so the APER bytes are also the
 * ones that tests/test_asn1_golden.cpp pins.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "e3ap_golden_pdus.hpp"
#include "libe3/e3_encoder.hpp"
#include "libe3/types.hpp"

#include <cctype>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace libe3;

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

// "SetupRequest" -> "setupRequest", "DAppReport" -> "dAppReport": the type
// names of the JSON encoding.
std::string json_type(PduType type) {
    std::string name = pdu_type_to_string(type);
    if (!name.empty()) name[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
    return name;
}

// The encoder's output as a JSON member value, null when the build has no such
// encoder. APER and Protobuf write every reference PDU, so their failure is an
// error; the JSON encoder refuses a payload that is not JSON text, which is null.
bool member(const std::unique_ptr<E3Encoder>& encoder, const Pdu& pdu, bool as_text, std::string& out) {
    out = "null";
    if (!encoder) return true;
    auto encoded = encoder->encode(pdu);
    if (!encoded) return as_text;
    if (as_text) {
        out.assign(encoded->buffer.begin(), encoded->buffer.end());
    } else {
        out = "\"" + to_hex(encoded->buffer) + "\"";
    }
    return true;
}

}  // namespace

int main() {
    std::unique_ptr<E3Encoder> aper;
    std::unique_ptr<E3Encoder> protobuf;
    std::unique_ptr<E3Encoder> json;
#ifdef LIBE3_ENABLE_ASN1
    aper = create_encoder(EncodingFormat::ASN1);
#endif
#ifdef LIBE3_ENABLE_PROTOBUF
    protobuf = create_encoder(EncodingFormat::PROTOBUF);
#endif
#ifdef LIBE3_ENABLE_JSON
    json = create_encoder(EncodingFormat::JSON);
#endif

    std::string built;
    for (const auto& [name, encoder] : {std::make_pair("aper", aper.get()), std::make_pair("protobuf", protobuf.get()),
                                        std::make_pair("json", json.get())}) {
        if (!encoder) continue;
        if (!built.empty()) built += ", ";
        built += std::string("\"") + name + "\"";
    }
    std::printf("{\"encoders\": [%s]}\n", built.c_str());

    bool ok = true;
    for (const auto& g : e3ap_golden::goldens()) {
        std::string a;
        std::string p;
        std::string j;
        if (!member(aper, g.pdu, false, a) || !member(protobuf, g.pdu, false, p) ||
            !member(json, g.pdu, true, j)) {
            std::fprintf(stderr, "encode failed for %s\n", g.name);
            ok = false;
            continue;
        }
        std::printf("{\"name\": \"%s\", \"type\": \"%s\", \"aper\": %s, \"protobuf\": %s, \"json\": %s}\n",
                    g.name, json_type(g.pdu.type).c_str(), a.c_str(), p.c_str(), j.c_str());
    }
    return ok ? 0 : 1;
}
