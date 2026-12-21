/**
 * @file e3ap_golden_pdus.hpp
 * @brief The reference E3-PDUs of libe3, one or more per message type, with their APER bytes
 *
 * tests/test_asn1_golden.cpp checks that the APER encoder writes the pinned bytes.
 * tests/e3ap_vectors_fixture.cpp writes the same PDUs with every encoder of the
 * build, and tests/test_e3ap_vectors.py compares that output with the published
 * vector file tests/vectors/e3ap-1.0.0.json. Message id 42 and timestamp
 * 1756800000123456789 are the values OCUDU keeps for its vectors.
 *
 * A change of the APER bytes is a wire change: update the hex below, regenerate
 * the vector file, and add a row to the change ledger in docs/interop.md.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef LIBE3_TESTS_E3AP_GOLDEN_PDUS_HPP
#define LIBE3_TESTS_E3AP_GOLDEN_PDUS_HPP

#include "libe3/types.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace e3ap_golden {

using namespace libe3;

inline constexpr uint32_t kMessageId = 42;
inline constexpr uint64_t kTimestamp = 1756800000123456789ull;

struct Golden {
    const char* name;
    Pdu pdu;
    const char* hex;
};

inline Pdu make(PduType type, PduChoice choice) {
    Pdu pdu(type);
    pdu.message_id = kMessageId;
    pdu.timestamp = kTimestamp;
    pdu.choice = std::move(choice);
    return pdu;
}

inline std::vector<uint8_t> json_payload(const std::string& text) {
    return std::vector<uint8_t>(text.begin(), text.end());
}

inline std::vector<Golden> goldens() {
    std::vector<Golden> out;

    SetupRequest setup_request;
    setup_request.e3ap_protocol_version = "1.0.0";
    setup_request.dapp_name = "vector-dapp";
    setup_request.dapp_version = "0.1.3";
    setup_request.vendor = "wineslab";
    out.push_back({"SetupRequest", make(PduType::SETUP_REQUEST, setup_request), "4029081861684accc3cd150080312e302e3028766563746f722d6461707020302e312e331c77696e65736c6162"});

    SetupResponse setup_response;
    setup_response.request_id = kMessageId;
    setup_response.response_code = ResponseCode::POSITIVE;
    setup_response.e3ap_protocol_version = "1.0.0";
    setup_response.dapp_identifier = 7;
    setup_response.ran_identifier = "vector-ran";
    RanFunctionDef function;
    function.ran_function_identifier = 1;
    function.telemetry_identifier_list = {1, 2};
    function.control_identifier_list = {1};
    function.ran_function_data = {0xde, 0xad};
    setup_response.ran_function_list = {function};
    out.push_back({"SetupResponse", make(PduType::SETUP_RESPONSE, setup_response), "4029081861684accc3cd150b802912766563746f722d72616e20312e302e3000060200000002000000010001000002dead"});

    SubscriptionRequest subscription_request;
    subscription_request.dapp_identifier = 7;
    subscription_request.ran_function_identifier = 1;
    subscription_request.telemetry_identifier_list = {1, 2};
    subscription_request.subscription_time = 60;
    subscription_request.periodicity = 100;
    out.push_back({"SubscriptionRequest",
                   make(PduType::SUBSCRIPTION_REQUEST, subscription_request), "4029081861684accc3cd1513000600000002000000010000003c0064"});

    SubscriptionDelete subscription_delete;
    subscription_delete.dapp_identifier = 7;
    subscription_delete.subscription_id = 1;
    out.push_back({"SubscriptionDelete",
                   make(PduType::SUBSCRIPTION_DELETE, subscription_delete), "4029081861684accc3cd151800060000"});

    SubscriptionResponse subscription_response;
    subscription_response.request_id = kMessageId;
    subscription_response.dapp_identifier = 7;
    subscription_response.response_code = ResponseCode::POSITIVE;
    subscription_response.subscription_id = 1;
    out.push_back({"SubscriptionResponse",
                   make(PduType::SUBSCRIPTION_RESPONSE, subscription_response), "4029081861684accc3cd152200290006000000"});

    IndicationMessage indication;
    indication.dapp_identifier = 7;
    indication.ran_function_identifier = 1;
    indication.protocol_data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    out.push_back({"IndicationMessage", make(PduType::INDICATION_MESSAGE, indication), "4029081861684accc3cd152800060000000f0102030405060708090a0b0c0d0e0f10"});

    DAppControlAction control;
    control.dapp_identifier = 7;
    control.ran_function_identifier = 1;
    control.control_identifier = 1;
    control.action_data = {0xaa, 0xbb};
    out.push_back({"DAppControlAction", make(PduType::DAPP_CONTROL_ACTION, control), "4029081861684accc3cd15300006000000000001aabb"});

    DAppReport report;
    report.dapp_identifier = 7;
    report.ran_function_identifier = 1;
    report.report_data = {0xcc};
    report.sequence_id = 9;
    out.push_back({"DAppReport", make(PduType::DAPP_REPORT, report), "4029081861684accc3cd15380006000000080000cc"});

    XAppControlAction xapp;
    xapp.dapp_identifier = 7;
    xapp.ran_function_identifier = 1;
    xapp.xapp_control_data = {0xee, 0xff};
    xapp.sequence_id = 9;
    out.push_back({"XAppControlAction", make(PduType::XAPP_CONTROL_ACTION, xapp), "4029081861684accc3cd15400006000000080001eeff"});

    ReleaseMessage release;
    release.dapp_identifier = 7;
    out.push_back({"ReleaseMessage", make(PduType::RELEASE_MESSAGE, release), "4029081861684accc3cd15480006"});

    MessageAck ack;
    ack.request_id = kMessageId;
    ack.response_code = ResponseCode::NEGATIVE;
    out.push_back({"MessageAck", make(PduType::MESSAGE_ACK, ack), "4029081861684accc3cd15502980"});

    ControlResponse response;
    response.request_id = kMessageId;
    response.dapp_identifier = 7;
    response.ran_function_identifier = 1;
    response.control_identifier = 1;
    response.response_code = ResponseCode::POSITIVE;
    out.push_back({"ControlResponse", make(PduType::CONTROL_RESPONSE, response), "4029081861684accc3cd1558002900060000000000"});

    ControlResponse response_with_outcome = response;
    response_with_outcome.control_outcome = std::vector<uint8_t>{0xca, 0xfe};
    out.push_back({"ControlResponseWithOutcome", make(PduType::CONTROL_RESPONSE, response_with_outcome), "4029081861684accc3cd15588029000600000000000001cafe"});

    // requestAck is the first extension addition of both controls. A control that
    // does not ask is the DAppControlAction and XAppControlAction above, unchanged.
    DAppControlAction control_asking = control;
    control_asking.request_ack = true;
    out.push_back({"DAppControlActionRequestAck", make(PduType::DAPP_CONTROL_ACTION, control_asking), "4029081861684accc3cd15340006000000000001aabb010180"});

    XAppControlAction xapp_asking = xapp;
    xapp_asking.request_ack = true;
    out.push_back({"XAppControlActionRequestAck", make(PduType::XAPP_CONTROL_ACTION, xapp_asking), "4029081861684accc3cd15440006000000080001eeff010180"});

    // The reason a RAN gives with a refusal. cause and detail are the first
    // extension additions of all three responses.
    SetupResponse setup_refused;
    setup_refused.request_id = kMessageId;
    setup_refused.response_code = ResponseCode::NEGATIVE;
    setup_refused.ran_identifier = "vector-ran";
    setup_refused.cause = Cause::UNSUPPORTED_PROTOCOL_VERSION;
    setup_refused.detail = "unsupported version";
    out.push_back({"SetupResponseRefused", make(PduType::SETUP_RESPONSE, setup_refused), "4029081861684accc3cd150c002992766563746f722d72616e07800120150013756e737570706f727465642076657273696f6e"});

    SubscriptionResponse subscription_refused;
    subscription_refused.request_id = kMessageId;
    subscription_refused.dapp_identifier = 7;
    subscription_refused.response_code = ResponseCode::NEGATIVE;
    subscription_refused.cause = Cause::UNSUPPORTED_IDENTIFIER;
    subscription_refused.detail = "unknown telemetry identifier 7";
    out.push_back({"SubscriptionResponseRefused",
                   make(PduType::SUBSCRIPTION_RESPONSE, subscription_refused), "4029081861684accc3cd15240029000683c0013020001e756e6b6e6f776e2074656c656d65747279206964656e7469666965722037"});

    // A granted subscription, with the two extension additions that follow
    // cause and detail: their place in the extension bitmap is what the
    // grammar order fixes.
    SubscriptionResponse subscription_granted;
    subscription_granted.request_id = kMessageId;
    subscription_granted.dapp_identifier = 7;
    subscription_granted.response_code = ResponseCode::POSITIVE;
    subscription_granted.subscription_id = 1;
    subscription_granted.telemetry_identifier_list = std::vector<uint32_t>{1, 2};
    subscription_granted.control_identifier_list = std::vector<uint32_t>{};
    subscription_granted.ran_function_identifier = 1;
    subscription_granted.periodicity = 100;
    out.push_back({"SubscriptionResponseGranted",
                   make(PduType::SUBSCRIPTION_RESPONSE, subscription_granted), "4029081861684accc3cd15278029000600000000020000000100000660020000020064"});

    MessageAck ack_refused;
    ack_refused.request_id = kMessageId;
    ack_refused.response_code = ResponseCode::NEGATIVE;
    ack_refused.cause = Cause::NOT_FOUND;
    ack_refused.detail = "no subscription to this RAN function";
    out.push_back({"MessageAckRefused", make(PduType::MESSAGE_ACK, ack_refused), "4029081861684accc3cd15542981c001402600246e6f20737562736372697074696f6e20746f20746869732052414e2066756e6374696f6e"});

    ControlResponse response_refused;
    response_refused.request_id = kMessageId;
    response_refused.dapp_identifier = 7;
    response_refused.ran_function_identifier = 1;
    response_refused.control_identifier = 1;
    response_refused.response_code = ResponseCode::NEGATIVE;
    response_refused.cause = Cause::NOT_FOUND;
    response_refused.detail = "no subscription to this RAN function";
    out.push_back({"ControlResponseRefused", make(PduType::CONTROL_RESPONSE, response_refused), "4029081861684accc3cd155b0029000600000000a000246e6f20737562736372697074696f6e20746f20746869732052414e2066756e6374696f6e"});

    // dAppInstance and ranInstance, OCUDU's extension additions (issue #187), after
    // OCUDU's capabilities, which libe3 does not send.
    SetupRequest setup_request_instance = setup_request;
    setup_request_instance.dapp_instance = E3Instance{0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                                                      0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f};
    out.push_back({"SetupRequestDAppInstance", make(PduType::SETUP_REQUEST, setup_request_instance), "4029081861684accc3cd150480312e302e3028766563746f722d6461707020302e312e331c77696e65736c6162028010000102030405060708090a0b0c0d0e0f"});

    // The same messages with payloads that are JSON text. The JSON encoding
    // carries a payload only as nested JSON, so it cannot write the raw payloads
    // above; these give every message type a JSON form in the vector file.
    SetupResponse setup_response_json = setup_response;
    setup_response_json.ran_function_list[0].ran_function_data = json_payload(R"({"name":"vector-sm"})");
    out.push_back({"SetupResponseJsonPayload", make(PduType::SETUP_RESPONSE, setup_response_json), "4029081861684accc3cd150b802912766563746f722d72616e20312e302e30000602000000020000000100010000147b226e616d65223a22766563746f722d736d227d"});

    SetupResponse setup_response_instance = setup_response_json;
    setup_response_instance.ran_instance = E3Instance{0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7,
                                                      0xf8, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff};
    out.push_back({"SetupResponseRanInstance", make(PduType::SETUP_RESPONSE, setup_response_instance), "4029081861684accc3cd150f802912766563746f722d72616e20312e302e30000602000000020000000100010000147b226e616d65223a22766563746f722d736d227d062010f0f1f2f3f4f5f6f7f8f9fafbfcfdfeff"});

    IndicationMessage indication_json = indication;
    indication_json.protocol_data = json_payload(R"({"sfn":512,"slot":5})");
    out.push_back({"IndicationMessageJsonPayload", make(PduType::INDICATION_MESSAGE, indication_json), "4029081861684accc3cd15280006000000137b2273666e223a3531322c22736c6f74223a357d"});

    DAppControlAction control_json = control;
    control_json.action_data = json_payload(R"({"prbs":[1,2]})");
    out.push_back({"DAppControlActionJsonPayload", make(PduType::DAPP_CONTROL_ACTION, control_json), "4029081861684accc3cd1530000600000000000d7b2270726273223a5b312c325d7d"});

    DAppReport report_json = report;
    report_json.report_data = json_payload(R"({"load":7})");
    out.push_back({"DAppReportJsonPayload", make(PduType::DAPP_REPORT, report_json), "4029081861684accc3cd153800060000000800097b226c6f6164223a377d"});

    XAppControlAction xapp_json = xapp;
    xapp_json.xapp_control_data = json_payload(R"({"policy":"on"})");
    out.push_back({"XAppControlActionJsonPayload", make(PduType::XAPP_CONTROL_ACTION, xapp_json), "4029081861684accc3cd1540000600000008000e7b22706f6c696379223a226f6e227d"});

    ControlResponse response_json = response;
    response_json.control_outcome = json_payload(R"({"installed":true})");
    out.push_back({"ControlResponseJsonPayload", make(PduType::CONTROL_RESPONSE, response_json), "4029081861684accc3cd155880290006000000000000117b22696e7374616c6c6564223a747275657d"});

    return out;
}

}  // namespace e3ap_golden

#endif  // LIBE3_TESTS_E3AP_GOLDEN_PDUS_HPP
