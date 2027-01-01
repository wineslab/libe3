/**
 * @file json_schema_fixture.cpp
 * @brief Writes every E3-PDU with libe3's JSON encoder, one message per line
 *
 * tests/test_json_schema.py validates each line against
 * messages/json/V1/e3ap-1.0.0.schema.json, so the schema and the encoder cannot
 * drift apart. Every message type is written, with and without its optional
 * members.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "libe3/e3_encoder.hpp"
#include "libe3/types.hpp"

#include <cstdio>
#include <string>
#include <vector>

using namespace libe3;

namespace {

std::vector<uint8_t> bytes(const std::string& text) {
    return std::vector<uint8_t>(text.begin(), text.end());
}

uint32_t next_id = 1;

template <typename Msg>
bool emit(E3Encoder& encoder, PduType type, Msg msg) {
    Pdu pdu(type);
    pdu.choice = std::move(msg);
    pdu.message_id = next_id++;
    auto encoded = encoder.encode(pdu);
    if (!encoded) {
        std::fprintf(stderr, "encode failed for %s\n", pdu_type_to_string(type));
        return false;
    }
    std::fwrite(encoded->buffer.data(), 1, encoded->buffer.size(), stdout);
    std::fputc('\n', stdout);
    return true;
}

}  // namespace

int main() {
    auto encoder = create_encoder(EncodingFormat::JSON);
    if (!encoder) {
        std::fprintf(stderr, "no JSON encoder in this build\n");
        return 1;
    }
    E3Encoder& enc = *encoder;
    bool ok = true;

    SetupRequest setup_req;
    setup_req.e3ap_protocol_version = "1.0.0";
    setup_req.dapp_name = "spectrum-dapp";
    setup_req.dapp_version = "0.5.3";
    setup_req.vendor = "libe3";
    ok = emit(enc, PduType::SETUP_REQUEST, setup_req) && ok;

    SetupResponse setup_ok;
    setup_ok.request_id = 1;
    setup_ok.response_code = ResponseCode::POSITIVE;
    setup_ok.e3ap_protocol_version = "1.0.0";
    setup_ok.dapp_identifier = 7;
    setup_ok.ran_identifier = "gnb-1";
    RanFunctionDef spectrum;
    spectrum.ran_function_identifier = 1;
    spectrum.telemetry_identifier_list = {1};
    spectrum.control_identifier_list = {1, 2};
    spectrum.ran_function_data = bytes(R"({"name":"spectrum_sm","version":1})");
    RanFunctionDef kpm;
    kpm.ran_function_identifier = 2;
    kpm.telemetry_identifier_list = {1, 2, 3, 4};
    kpm.control_identifier_list = {};
    kpm.ran_function_data = bytes(R"([{"id":1,"name":"iq_samples"}])");
    setup_ok.ran_function_list = {spectrum, kpm};
    ok = emit(enc, PduType::SETUP_RESPONSE, setup_ok) && ok;

    SetupResponse setup_refused;
    setup_refused.request_id = 1;
    setup_refused.response_code = ResponseCode::NEGATIVE;
    setup_refused.ran_identifier = "gnb-1";
    setup_refused.cause = Cause::UNSUPPORTED_PROTOCOL_VERSION;
    setup_refused.detail = "E3AP 2.0.0 is not served";
    ok = emit(enc, PduType::SETUP_RESPONSE, setup_refused) && ok;

    SubscriptionRequest sub_req;
    sub_req.dapp_identifier = 7;
    sub_req.ran_function_identifier = 1;
    sub_req.telemetry_identifier_list = {1};
    sub_req.control_identifier_list = {1, 2};
    ok = emit(enc, PduType::SUBSCRIPTION_REQUEST, sub_req) && ok;
    sub_req.subscription_time = 60;
    sub_req.periodicity = 1000;
    ok = emit(enc, PduType::SUBSCRIPTION_REQUEST, sub_req) && ok;

    SubscriptionDelete sub_del;
    sub_del.dapp_identifier = 7;
    sub_del.subscription_id = 3;
    ok = emit(enc, PduType::SUBSCRIPTION_DELETE, sub_del) && ok;

    SubscriptionResponse sub_ok;
    sub_ok.request_id = 4;
    sub_ok.dapp_identifier = 7;
    sub_ok.response_code = ResponseCode::POSITIVE;
    sub_ok.subscription_id = 3;
    sub_ok.telemetry_identifier_list = std::vector<uint32_t>{1};
    sub_ok.control_identifier_list = std::vector<uint32_t>{};
    sub_ok.ran_function_identifier = 1;
    sub_ok.periodicity = 1000;
    ok = emit(enc, PduType::SUBSCRIPTION_RESPONSE, sub_ok) && ok;

    SubscriptionResponse sub_refused;
    sub_refused.request_id = 4;
    sub_refused.dapp_identifier = 7;
    sub_refused.response_code = ResponseCode::NEGATIVE;
    sub_refused.cause = Cause::UNSUPPORTED_RAN_FUNCTION;
    sub_refused.detail = "RAN function 9 is not served";
    ok = emit(enc, PduType::SUBSCRIPTION_RESPONSE, sub_refused) && ok;

    IndicationMessage ind;
    ind.dapp_identifier = 7;
    ind.ran_function_identifier = 1;
    ind.protocol_data = bytes(R"({"indicationType":"sensing","sensingIndication":{"sfn":512,"slot":7}})");
    ok = emit(enc, PduType::INDICATION_MESSAGE, ind) && ok;

    DAppControlAction ctrl;
    ctrl.dapp_identifier = 7;
    ctrl.ran_function_identifier = 1;
    ctrl.control_identifier = 1;
    ctrl.action_data = bytes(R"({"blacklistedPRBs":[10,11],"validityPeriod":60000})");
    ok = emit(enc, PduType::DAPP_CONTROL_ACTION, ctrl) && ok;
    ctrl.sequence_id = 42;
    ctrl.request_ack = true;
    ok = emit(enc, PduType::DAPP_CONTROL_ACTION, ctrl) && ok;

    DAppReport report;
    report.dapp_identifier = 7;
    report.ran_function_identifier = 1;
    report.sequence_id = 42;
    report.report_data = bytes(R"({"blacklistedPRBs":[10,11]})");
    ok = emit(enc, PduType::DAPP_REPORT, report) && ok;

    XAppControlAction xctrl;
    xctrl.dapp_identifier = 7;
    xctrl.ran_function_identifier = 1;
    xctrl.sequence_id = 42;
    xctrl.xapp_control_data = bytes(R"({"policyName":"incumbent_wide"})");
    ok = emit(enc, PduType::XAPP_CONTROL_ACTION, xctrl) && ok;
    xctrl.request_ack = true;
    ok = emit(enc, PduType::XAPP_CONTROL_ACTION, xctrl) && ok;

    ReleaseMessage release;
    release.dapp_identifier = 7;
    ok = emit(enc, PduType::RELEASE_MESSAGE, release) && ok;

    MessageAck ack;
    ack.request_id = 9;
    ack.response_code = ResponseCode::NEGATIVE;
    ack.cause = Cause::INVALID_REQUEST;
    ack.detail = "deprecated message";
    ok = emit(enc, PduType::MESSAGE_ACK, ack) && ok;

    ControlResponse resp_ok;
    resp_ok.request_id = 10;
    resp_ok.dapp_identifier = 7;
    resp_ok.ran_function_identifier = 1;
    resp_ok.control_identifier = 1;
    resp_ok.response_code = ResponseCode::POSITIVE;
    resp_ok.control_outcome = bytes(R"({"installed":true})");
    ok = emit(enc, PduType::CONTROL_RESPONSE, resp_ok) && ok;

    ControlResponse resp_refused;
    resp_refused.request_id = 10;
    resp_refused.dapp_identifier = 7;
    resp_refused.ran_function_identifier = 1;
    resp_refused.control_identifier = 3;
    resp_refused.response_code = ResponseCode::NEGATIVE;
    resp_refused.cause = Cause::UNSUPPORTED_IDENTIFIER;
    resp_refused.detail = "control 3 is not advertised";
    ok = emit(enc, PduType::CONTROL_RESPONSE, resp_refused) && ok;

    return ok ? 0 : 1;
}
