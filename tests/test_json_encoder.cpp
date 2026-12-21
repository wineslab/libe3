/**
 * @file test_json_encoder.cpp
 * @brief Unit tests for JSON encoder
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "libe3/e3_encoder.hpp"
#include "libe3/logger.hpp"
#include "libe3/types.hpp"
#include <nlohmann/json.hpp>

using namespace libe3;

// Get a JSON encoder instance
static std::unique_ptr<E3Encoder> create_encoder() {
    return create_encoder(EncodingFormat::JSON);
}

TEST(JsonEncoder_encode_setup_request) {
    auto encoder = create_encoder();
    ASSERT_TRUE(encoder != nullptr);
    
    Pdu pdu(PduType::SETUP_REQUEST);
    SetupRequest req;
    req.e3ap_protocol_version = "1.0.0";
    req.dapp_name = "TestDApp";
    req.dapp_version = "2.0.0";
    req.vendor = "TestVendor";
    pdu.choice = req;
    
    auto encoded = encoder->encode(pdu);
    ASSERT_TRUE(encoded.has_value());
    ASSERT_FALSE(encoded->buffer.empty());
    
    // Verify JSON contains expected fields
    std::string json(encoded->buffer.begin(), encoded->buffer.end());
    ASSERT_TRUE(json.find("setupRequest") != std::string::npos);
    ASSERT_TRUE(json.find("TestDApp") != std::string::npos);
    ASSERT_TRUE(json.find("TestVendor") != std::string::npos);
}

TEST(JsonEncoder_encode_decode_setup_request) {
    auto encoder = create_encoder();
    
    Pdu original(PduType::SETUP_REQUEST);
    SetupRequest req;
    req.e3ap_protocol_version = "1.0.0";
    req.dapp_name = "MyDApp";
    req.dapp_version = "1.2.3";
    req.vendor = "MyVendor";
    original.choice = req;
    original.message_id = 12345;
    
    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());
    
    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    ASSERT_TRUE(decoded->type == PduType::SETUP_REQUEST);
    
    auto& restored = std::get<SetupRequest>(decoded->choice);
    ASSERT_STREQ(restored.dapp_name.c_str(), "MyDApp");
    ASSERT_STREQ(restored.e3ap_protocol_version.c_str(), "1.0.0");
    ASSERT_STREQ(restored.vendor.c_str(), "MyVendor");
}

TEST(JsonEncoder_encode_setup_response) {
    auto encoder = create_encoder();
    
    Pdu pdu(PduType::SETUP_RESPONSE);
    SetupResponse resp;
    resp.request_id = 100;
    resp.response_code = ResponseCode::POSITIVE;
    resp.dapp_identifier = 42;
    pdu.choice = resp;
    
    auto encoded = encoder->encode(pdu);
    ASSERT_TRUE(encoded.has_value());
    
    std::string json(encoded->buffer.begin(), encoded->buffer.end());
    ASSERT_TRUE(json.find("setupResponse") != std::string::npos);
}

static Pdu setup_response_with_data(const std::string& data) {
    Pdu pdu(PduType::SETUP_RESPONSE);
    SetupResponse resp;
    resp.request_id = 100;
    resp.response_code = ResponseCode::POSITIVE;
    resp.dapp_identifier = 42;
    resp.ran_identifier = "ran-1";
    RanFunctionDef func;
    func.ran_function_identifier = 5;
    func.telemetry_identifier_list = {1, 2};
    func.control_identifier_list = {3};
    func.ran_function_data.assign(data.begin(), data.end());
    resp.ran_function_list.push_back(func);
    pdu.choice = resp;
    return pdu;
}

TEST(JsonEncoder_setup_response_ran_function_data_is_nested) {
    auto encoder = create_encoder();

    auto encoded = encoder->encode(setup_response_with_data(R"({"name":"SIMPLE"})"));
    ASSERT_TRUE(encoded.has_value());

    auto wire = nlohmann::json::parse(encoded->buffer);
    ASSERT_TRUE(wire["ranFunctionList"][0]["ranFunctionData"].is_object());
    ASSERT_STREQ(wire["ranFunctionList"][0]["ranFunctionData"]["name"].get<std::string>().c_str(),
                 "SIMPLE");

    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    auto& restored = std::get<SetupResponse>(decoded->choice);
    ASSERT_EQ(restored.ran_function_list.size(), 1u);
    auto data = nlohmann::json::parse(restored.ran_function_list[0].ran_function_data);
    ASSERT_STREQ(data["name"].get<std::string>().c_str(), "SIMPLE");
}

TEST(JsonEncoder_negative_response_writes_cause_and_detail) {
    auto encoder = create_encoder();

    Pdu pdu(PduType::SUBSCRIPTION_RESPONSE);
    SubscriptionResponse resp;
    resp.request_id = 5;
    resp.dapp_identifier = 3;
    resp.response_code = ResponseCode::NEGATIVE;
    resp.cause = Cause::UNSUPPORTED_IDENTIFIER;
    resp.detail = "unknown telemetry identifier 7";
    pdu.choice = resp;

    auto encoded = encoder->encode(pdu);
    ASSERT_TRUE(encoded.has_value());
    auto wire = nlohmann::json::parse(encoded->buffer);
    ASSERT_STREQ(wire["responseCode"].get<std::string>().c_str(), "negative");
    ASSERT_STREQ(wire["cause"].get<std::string>().c_str(), "unsupportedIdentifier");
    ASSERT_STREQ(wire["detail"].get<std::string>().c_str(), "unknown telemetry identifier 7");
    // Aerial's name for the text is read, never written.
    ASSERT_FALSE(wire.contains("message"));
}

TEST(JsonEncoder_positive_response_writes_no_reason) {
    auto encoder = create_encoder();

    Pdu pdu(PduType::CONTROL_RESPONSE);
    ControlResponse resp;
    resp.request_id = 5;
    resp.dapp_identifier = 1;
    resp.ran_function_identifier = 2;
    resp.control_identifier = 3;
    resp.response_code = ResponseCode::POSITIVE;
    pdu.choice = resp;

    auto encoded = encoder->encode(pdu);
    ASSERT_TRUE(encoded.has_value());
    auto wire = nlohmann::json::parse(encoded->buffer);
    ASSERT_FALSE(wire.contains("cause"));
    ASSERT_FALSE(wire.contains("detail"));
}

TEST(JsonEncoder_decode_reads_aerials_message_as_detail) {
    auto encoder = create_encoder();
    const std::string wire = R"JSON({
        "type": "subscriptionResponse", "id": 1, "requestId": 4, "dAppIdentifier": 1,
        "responseCode": "negative", "message": "unknown telemetry identifier"})JSON";
    auto decoded = encoder->decode(reinterpret_cast<const uint8_t*>(wire.data()), wire.size());
    ASSERT_TRUE(decoded.has_value());
    auto& resp = std::get<SubscriptionResponse>(decoded->choice);
    ASSERT_TRUE(resp.detail.has_value());
    ASSERT_STREQ(resp.detail->c_str(), "unknown telemetry identifier");
    ASSERT_FALSE(resp.cause.has_value());
}

TEST(JsonEncoder_decode_prefers_detail_over_message_and_reads_unknown_cause) {
    auto encoder = create_encoder();
    const std::string wire = R"JSON({
        "type": "setupResponse", "id": 1, "requestId": 7, "responseCode": "negative",
        "ranIdentifier": "ran", "cause": "someFutureCause",
        "detail": "the new text", "message": "the old text"})JSON";
    auto decoded = encoder->decode(reinterpret_cast<const uint8_t*>(wire.data()), wire.size());
    ASSERT_TRUE(decoded.has_value());
    auto& resp = std::get<SetupResponse>(decoded->choice);
    ASSERT_TRUE(resp.response_code == ResponseCode::NEGATIVE);
    // A cause this version does not know is still a refusal with a cause.
    ASSERT_TRUE(resp.cause.has_value());
    ASSERT_TRUE(*resp.cause == Cause::UNSPECIFIED);
    ASSERT_STREQ(resp.detail->c_str(), "the new text");
}

TEST(JsonEncoder_decode_setup_response_with_stream_descriptor_array) {
    // The shape an Aerial agent sends: ranFunctionData is an array of stream
    // descriptors. The dApp must still get its id.
    const std::string wire = R"JSON({
        "type": "setupResponse", "id": 1, "timestamp": 0,
        "requestId": 7, "responseCode": "positive", "dAppIdentifier": 3,
        "ranIdentifier": "aerial",
        "ranFunctionList": [{
            "ranFunctionIdentifier": 1,
            "telemetryIdentifierList": [1, 4],
            "controlIdentifierList": [],
            "ranFunctionData": [
                {"stream_id": "sfn", "data_type": "uint16", "status": "available"},
                {"stream_id": "iq_samples", "data_type": "array(int16)", "status": "unavailable"}
            ]
        }]
    })JSON";
    auto encoder = create_encoder();
    auto decoded = encoder->decode(reinterpret_cast<const uint8_t*>(wire.data()), wire.size());
    ASSERT_TRUE(decoded.has_value());

    auto& resp = std::get<SetupResponse>(decoded->choice);
    ASSERT_TRUE(resp.dapp_identifier.has_value());
    ASSERT_EQ(*resp.dapp_identifier, 3u);
    auto data = nlohmann::json::parse(resp.ran_function_list.at(0).ran_function_data);
    ASSERT_TRUE(data.is_array());
    ASSERT_EQ(data.size(), 2u);
    ASSERT_STREQ(data[0]["stream_id"].get<std::string>().c_str(), "sfn");
}

TEST(JsonEncoder_decode_setup_response_rejects_string_ran_function_data) {
    const std::string wire = R"({
        "type": "setupResponse", "id": 1, "timestamp": 0,
        "requestId": 7, "responseCode": "positive", "dAppIdentifier": 3,
        "ranIdentifier": "x",
        "ranFunctionList": [{"ranFunctionIdentifier": 1, "ranFunctionData": "0a0b0c"}]
    })";
    auto encoder = create_encoder();
    auto decoded = encoder->decode(reinterpret_cast<const uint8_t*>(wire.data()), wire.size());
    ASSERT_FALSE(decoded.has_value());
}

TEST(JsonEncoder_encode_setup_response_non_json_ran_function_data_fails) {
    auto encoder = create_encoder();

    Pdu pdu = setup_response_with_data("");
    auto& func = std::get<SetupResponse>(pdu.choice).ran_function_list[0];
    func.ran_function_data = {0xDE, 0xAD, 0xBE, 0xEF};

    auto result = encoder->encode(pdu);
    ASSERT_FALSE(result.has_value());
    ASSERT_TRUE(result.error() == ErrorCode::ENCODE_FAILED);

    // A bare scalar is valid JSON but would not decode.
    auto scalar = encoder->encode(setup_response_with_data("\"abcd\""));
    ASSERT_FALSE(scalar.has_value());
}

TEST(JsonEncoder_encode_decode_subscription_request) {
    auto encoder = create_encoder();
    
    Pdu original(PduType::SUBSCRIPTION_REQUEST);
    SubscriptionRequest req;
    req.dapp_identifier = 42;
    req.ran_function_identifier = 100;
    req.telemetry_identifier_list = {1, 2, 3};
    req.control_identifier_list = {10, 20};
    original.choice = req;
    
    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());
    
    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    
    auto& restored = std::get<SubscriptionRequest>(decoded->choice);
    ASSERT_EQ(restored.dapp_identifier, 42u);
    ASSERT_EQ(restored.ran_function_identifier, 100u);
}

TEST(JsonEncoder_encode_decode_subscription_delete) {
    auto encoder = create_encoder();
    
    Pdu original(PduType::SUBSCRIPTION_DELETE);
    SubscriptionDelete del;
    del.dapp_identifier = 42;
    del.subscription_id = 77;
    original.choice = del;
    
    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());
    
    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    ASSERT_TRUE(decoded->type == PduType::SUBSCRIPTION_DELETE);
    
    auto& restored = std::get<SubscriptionDelete>(decoded->choice);
    ASSERT_EQ(restored.dapp_identifier, 42u);
    ASSERT_EQ(restored.subscription_id, 77u);
}

TEST(JsonEncoder_encode_decode_subscription_response) {
    auto encoder = create_encoder();
    
    Pdu original(PduType::SUBSCRIPTION_RESPONSE);
    SubscriptionResponse resp;
    resp.request_id = 55;
    resp.response_code = ResponseCode::POSITIVE;
    original.choice = resp;
    
    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());
    
    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    
    auto& restored = std::get<SubscriptionResponse>(decoded->choice);
    ASSERT_EQ(restored.request_id, 55u);
}

TEST(JsonEncoder_subscription_response_grants_roundtrip) {
    auto encoder = create_encoder();

    Pdu original(PduType::SUBSCRIPTION_RESPONSE);
    SubscriptionResponse resp;
    resp.request_id = 3;
    resp.dapp_identifier = 42;
    resp.response_code = ResponseCode::POSITIVE;
    resp.subscription_id = 5;
    resp.telemetry_identifier_list = std::vector<uint32_t>{1, 4, 5};
    resp.control_identifier_list = std::vector<uint32_t>{};  // present, none granted
    resp.ran_function_identifier = 9;
    resp.periodicity = 250;
    original.choice = resp;

    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());

    // Written under the ASN.1 field names.
    auto wire = nlohmann::json::parse(encoded->buffer);
    ASSERT_EQ(wire["telemetryIdentifierList"].size(), 3u);
    ASSERT_TRUE(wire["controlIdentifierList"].is_array());
    ASSERT_FALSE(wire.contains("telemetryGrantedList"));

    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    auto& r = std::get<SubscriptionResponse>(decoded->choice);
    ASSERT_TRUE(*r.telemetry_identifier_list == (std::vector<uint32_t>{1, 4, 5}));
    ASSERT_TRUE(r.control_identifier_list.has_value());
    ASSERT_TRUE(r.control_identifier_list->empty());
    ASSERT_EQ(*r.ran_function_identifier, 9u);
    ASSERT_EQ(*r.periodicity, 250u);
}

TEST(JsonEncoder_decode_aerial_subscription_response_grants) {
    // The shape an Aerial agent sends: the lists are named ...GrantedList.
    const std::string wire = R"({
        "type": "subscriptionResponse", "id": 4, "timestamp": 0,
        "requestId": 3, "dAppIdentifier": 42, "responseCode": "positive",
        "subscriptionId": 5, "ranFunctionIdentifier": 1,
        "telemetryGrantedList": [1, 4, 5, 6], "controlGrantedList": [],
        "periodicity": 100000
    })";
    auto encoder = create_encoder();
    auto decoded = encoder->decode(reinterpret_cast<const uint8_t*>(wire.data()), wire.size());
    ASSERT_TRUE(decoded.has_value());

    auto& r = std::get<SubscriptionResponse>(decoded->choice);
    ASSERT_TRUE(*r.telemetry_identifier_list == (std::vector<uint32_t>{1, 4, 5, 6}));
    ASSERT_TRUE(r.control_identifier_list.has_value());
    ASSERT_TRUE(r.control_identifier_list->empty());
    ASSERT_EQ(*r.ran_function_identifier, 1u);
    ASSERT_EQ(*r.periodicity, 100000u);
}

TEST(JsonEncoder_decode_subscription_response_without_grants) {
    // Not reported must stay distinct from none granted.
    const std::string wire = R"({
        "type": "subscriptionResponse", "id": 4, "timestamp": 0,
        "requestId": 3, "dAppIdentifier": 42, "responseCode": "positive", "subscriptionId": 5
    })";
    auto encoder = create_encoder();
    auto decoded = encoder->decode(reinterpret_cast<const uint8_t*>(wire.data()), wire.size());
    ASSERT_TRUE(decoded.has_value());

    auto& r = std::get<SubscriptionResponse>(decoded->choice);
    ASSERT_FALSE(r.telemetry_identifier_list.has_value());
    ASSERT_FALSE(r.control_identifier_list.has_value());
    ASSERT_FALSE(r.ran_function_identifier.has_value());
    ASSERT_FALSE(r.periodicity.has_value());
}

TEST(JsonEncoder_encode_decode_indication_message) {
    auto encoder = create_encoder();
    
    Pdu original(PduType::INDICATION_MESSAGE);
    IndicationMessage msg;
    msg.dapp_identifier = 77;
    msg.ran_function_identifier = 55;
    std::string payload = R"({"rnti":42069,"mcs":9,"snr":12.5})";
    msg.protocol_data.assign(payload.begin(), payload.end());
    original.choice = msg;
    
    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());
    
    auto decoded = encoder->decode((*encoded));
    ASSERT_TRUE(decoded.has_value());
    
    auto& restored = std::get<IndicationMessage>((*decoded).choice);
    ASSERT_EQ(restored.dapp_identifier, 77u);
    ASSERT_EQ(restored.ran_function_identifier, 55u);
    auto restored_json = nlohmann::json::parse(restored.protocol_data);
    ASSERT_EQ(restored_json["rnti"].get<int>(), 42069);
    ASSERT_EQ(restored_json["mcs"].get<int>(), 9);
}

TEST(JsonEncoder_encode_decode_control_action) {
    auto encoder = create_encoder();
    
    Pdu original(PduType::DAPP_CONTROL_ACTION);
    DAppControlAction action;
    action.dapp_identifier = 123;
    action.ran_function_identifier = 456;
    action.control_identifier = 789;
    const std::string payload = R"({"mcs":12,"prb":[1,2,3]})";
    action.action_data.assign(payload.begin(), payload.end());
    original.choice = action;
    
    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());

    // Nested like Aerial's actionData.
    auto wire = nlohmann::json::parse(encoded->buffer);
    ASSERT_TRUE(wire["actionData"].is_object());
    ASSERT_EQ(wire["actionData"]["mcs"].get<int>(), 12);
    
    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    
    auto& restored = std::get<DAppControlAction>(decoded->choice);
    ASSERT_EQ(restored.dapp_identifier, 123u);
    ASSERT_EQ(restored.ran_function_identifier, 456u);
    ASSERT_EQ(restored.control_identifier, 789u);
    ASSERT_EQ(std::string(restored.action_data.begin(), restored.action_data.end()), payload);
}

TEST(JsonEncoder_encode_decode_dapp_report) {
    auto encoder = create_encoder();
    
    Pdu original(PduType::DAPP_REPORT);
    DAppReport report;
    report.dapp_identifier = 999;
    report.ran_function_identifier = 888;
    const std::string payload = R"({"detections":[{"snr":7.5}]})";
    report.report_data.assign(payload.begin(), payload.end());
    original.choice = report;
    
    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());
    ASSERT_TRUE(nlohmann::json::parse(encoded->buffer)["reportData"].is_object());
    
    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    
    auto& restored = std::get<DAppReport>(decoded->choice);
    ASSERT_EQ(restored.dapp_identifier, 999u);
    ASSERT_EQ(restored.ran_function_identifier, 888u);
    ASSERT_EQ(std::string(restored.report_data.begin(), restored.report_data.end()), payload);
}

TEST(JsonEncoder_encode_decode_xapp_control_action) {
    auto encoder = create_encoder();

    Pdu original(PduType::XAPP_CONTROL_ACTION);
    XAppControlAction action;
    action.dapp_identifier = 5;
    action.ran_function_identifier = 6;
    action.sequence_id = 77;
    const std::string payload = R"({"policy":"hold"})";
    action.xapp_control_data.assign(payload.begin(), payload.end());
    original.choice = action;

    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());
    ASSERT_TRUE(nlohmann::json::parse(encoded->buffer)["xAppControlData"].is_object());

    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    auto& restored = std::get<XAppControlAction>(decoded->choice);
    ASSERT_EQ(restored.sequence_id, 77u);
    ASSERT_EQ(std::string(restored.xapp_control_data.begin(), restored.xapp_control_data.end()),
              payload);
}

TEST(JsonEncoder_payload_roundtrip_preserves_bytes_exactly) {
    // Keys out of order and whitespace kept: the splice must not reformat.
    auto encoder = create_encoder();

    Pdu pdu(PduType::DAPP_CONTROL_ACTION);
    DAppControlAction action;
    action.control_identifier = 1;
    const std::string payload = R"({"z": 1,  "a": {"k": [1, 2]}, "s": "}{"})";
    action.action_data.assign(payload.begin(), payload.end());
    pdu.choice = action;

    auto encoded = encoder->encode(pdu);
    ASSERT_TRUE(encoded.has_value());
    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    auto& restored = std::get<DAppControlAction>(decoded->choice);
    ASSERT_EQ(std::string(restored.action_data.begin(), restored.action_data.end()), payload);
}

TEST(JsonEncoder_decode_aerial_control_with_nested_action_data) {
    // The shape an Aerial dApp sends: actionData is an object.
    const std::string wire = R"({
        "type": "dAppControlAction", "id": 9, "timestamp": 0,
        "dAppIdentifier": 3, "ranFunctionIdentifier": 1, "controlIdentifier": 2,
        "actionData": {"cell": 0, "mask": [1, 0, 1]}
    })";
    auto encoder = create_encoder();
    auto decoded = encoder->decode(reinterpret_cast<const uint8_t*>(wire.data()), wire.size());
    ASSERT_TRUE(decoded.has_value());

    auto& action = std::get<DAppControlAction>(decoded->choice);
    auto data = nlohmann::json::parse(action.action_data);
    ASSERT_EQ(data["cell"].get<int>(), 0);
    ASSERT_EQ(data["mask"].size(), 3u);
}

TEST(JsonEncoder_decode_rejects_string_payloads) {
    auto encoder = create_encoder();
    auto decode = [&](const std::string& wire) {
        return encoder->decode(reinterpret_cast<const uint8_t*>(wire.data()), wire.size());
    };
    ASSERT_FALSE(decode(R"({"type":"dAppControlAction","id":1,"timestamp":0,"actionData":"deadbeef"})").has_value());
    ASSERT_FALSE(decode(R"({"type":"dAppReport","id":1,"timestamp":0,"reportData":"deadbeef"})").has_value());
    ASSERT_FALSE(decode(R"({"type":"xAppControlAction","id":1,"timestamp":0,"xAppControlData":"deadbeef"})").has_value());
}

TEST(JsonEncoder_encode_non_json_payloads_fail) {
    auto encoder = create_encoder();
    const std::vector<uint8_t> binary = {0xDE, 0xAD, 0xBE, 0xEF};

    Pdu control(PduType::DAPP_CONTROL_ACTION);
    DAppControlAction c;
    c.action_data = binary;
    control.choice = c;
    auto r1 = encoder->encode(control);
    ASSERT_FALSE(r1.has_value());
    ASSERT_TRUE(r1.error() == ErrorCode::ENCODE_FAILED);

    Pdu report(PduType::DAPP_REPORT);
    DAppReport rep;
    rep.report_data = binary;
    report.choice = rep;
    ASSERT_FALSE(encoder->encode(report).has_value());

    Pdu xapp(PduType::XAPP_CONTROL_ACTION);
    XAppControlAction x;
    x.xapp_control_data = binary;
    xapp.choice = x;
    ASSERT_FALSE(encoder->encode(xapp).has_value());

    // Empty is invalid too: the ASN.1 grammar requires at least one octet.
    Pdu empty(PduType::DAPP_REPORT);
    empty.choice = DAppReport{};
    ASSERT_FALSE(encoder->encode(empty).has_value());
}

namespace {
ControlResponse sample_response() {
    ControlResponse resp;
    resp.request_id = 54321;
    resp.dapp_identifier = 7;
    resp.ran_function_identifier = 8;
    resp.control_identifier = 9;
    resp.response_code = ResponseCode::NEGATIVE;
    resp.cause = Cause::NOT_FOUND;
    resp.detail = "no subscription to this RAN function";
    resp.control_outcome = std::vector<uint8_t>{'{', '"', 'o', 'k', '"', ':', '1', '}'};
    return resp;
}
}  // namespace

TEST(JsonEncoder_control_response_round_trip) {
    auto encoder = create_encoder();

    Pdu original(PduType::CONTROL_RESPONSE);
    original.choice = sample_response();

    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());
    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());

    auto& restored = std::get<ControlResponse>(decoded->choice);
    ASSERT_EQ(restored.request_id, 54321u);
    ASSERT_EQ(restored.dapp_identifier, 7u);
    ASSERT_EQ(restored.ran_function_identifier, 8u);
    ASSERT_EQ(restored.control_identifier, 9u);
    ASSERT_TRUE(restored.response_code == ResponseCode::NEGATIVE);
    ASSERT_TRUE(restored.cause == Cause::NOT_FOUND);
    ASSERT_STREQ(restored.detail->c_str(), "no subscription to this RAN function");
    ASSERT_TRUE(restored.control_outcome.has_value());
    ASSERT_TRUE(*restored.control_outcome == *sample_response().control_outcome);
}

TEST(JsonEncoder_control_response_names_on_the_wire) {
    auto encoder = create_encoder();

    Pdu pdu(PduType::CONTROL_RESPONSE);
    pdu.choice = sample_response();
    auto encoded = encoder->encode(pdu);
    ASSERT_TRUE(encoded.has_value());
    auto wire = nlohmann::json::parse(encoded->buffer);

    ASSERT_STREQ(wire["type"].get<std::string>().c_str(), "controlResponse");
    ASSERT_EQ(wire["requestId"].get<uint32_t>(), 54321u);
    ASSERT_EQ(wire["dAppIdentifier"].get<uint32_t>(), 7u);
    ASSERT_EQ(wire["ranFunctionIdentifier"].get<uint32_t>(), 8u);
    ASSERT_EQ(wire["controlIdentifier"].get<uint32_t>(), 9u);
    ASSERT_STREQ(wire["responseCode"].get<std::string>().c_str(), "negative");
    ASSERT_STREQ(wire["cause"].get<std::string>().c_str(), "notFound");
    ASSERT_STREQ(wire["detail"].get<std::string>().c_str(), "no subscription to this RAN function");
    // The outcome is nested, as actionData is, not a string of hex.
    ASSERT_TRUE(wire["controlOutcome"].is_object());
    ASSERT_EQ(wire["controlOutcome"]["ok"].get<int>(), 1);
}

TEST(JsonEncoder_control_response_without_an_outcome_writes_none) {
    auto encoder = create_encoder();

    Pdu pdu(PduType::CONTROL_RESPONSE);
    ControlResponse resp = sample_response();
    resp.control_outcome.reset();
    pdu.choice = resp;
    auto encoded = encoder->encode(pdu);
    ASSERT_TRUE(encoded.has_value());
    ASSERT_FALSE(nlohmann::json::parse(encoded->buffer).contains("controlOutcome"));
    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());
    ASSERT_FALSE(std::get<ControlResponse>(decoded->choice).control_outcome.has_value());
}

TEST(JsonEncoder_control_response_outcome_must_be_json) {
    auto encoder = create_encoder();

    Pdu pdu(PduType::CONTROL_RESPONSE);
    ControlResponse resp = sample_response();
    resp.control_outcome = std::vector<uint8_t>{0xde, 0xad};
    pdu.choice = resp;
    ASSERT_FALSE(encoder->encode(pdu).has_value());
}

TEST(JsonEncoder_request_ack_is_written_only_when_true) {
    auto encoder = create_encoder();

    DAppControlAction dapp;
    dapp.dapp_identifier = 1;
    dapp.ran_function_identifier = 2;
    dapp.control_identifier = 3;
    dapp.action_data = {'{', '}'};
    XAppControlAction xapp;
    xapp.dapp_identifier = 1;
    xapp.ran_function_identifier = 2;
    xapp.sequence_id = 4;
    xapp.xapp_control_data = {'{', '}'};

    for (bool ask : {false, true}) {
        dapp.request_ack = ask;
        xapp.request_ack = ask;
        Pdu d(PduType::DAPP_CONTROL_ACTION);
        d.choice = dapp;
        Pdu x(PduType::XAPP_CONTROL_ACTION);
        x.choice = xapp;
        for (const Pdu* pdu : {&d, &x}) {
            auto encoded = encoder->encode(*pdu);
            ASSERT_TRUE(encoded.has_value());
            auto wire = nlohmann::json::parse(encoded->buffer);
            ASSERT_EQ(wire.contains("requestAck"), ask);
            auto decoded = encoder->decode(*encoded);
            ASSERT_TRUE(decoded.has_value());
            const bool got = pdu->type == PduType::DAPP_CONTROL_ACTION
                                 ? std::get<DAppControlAction>(decoded->choice).request_ack
                                 : std::get<XAppControlAction>(decoded->choice).request_ack;
            ASSERT_EQ(got, ask);
        }
    }
}

TEST(JsonEncoder_request_ack_false_on_the_wire_reads_as_false) {
    auto encoder = create_encoder();
    const std::string wire = R"JSON({
        "type": "dAppControlAction", "id": 1, "dAppIdentifier": 1, "ranFunctionIdentifier": 2,
        "controlIdentifier": 3, "requestAck": false, "actionData": {}})JSON";
    auto decoded = encoder->decode(reinterpret_cast<const uint8_t*>(wire.data()), wire.size());
    ASSERT_TRUE(decoded.has_value());
    ASSERT_FALSE(std::get<DAppControlAction>(decoded->choice).request_ack);
}

TEST(JsonEncoder_encode_decode_message_ack) {
    // Deprecated and kept: libe3 sends none, and reads one from another RAN.
    auto encoder = create_encoder();

    Pdu original(PduType::MESSAGE_ACK);
    MessageAck ack;
    ack.request_id = 54321;
    ack.response_code = ResponseCode::POSITIVE;
    original.choice = ack;

    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());
    ASSERT_STREQ(nlohmann::json::parse(encoded->buffer)["type"].get<std::string>().c_str(), "messageAck");

    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());

    auto& restored = std::get<MessageAck>(decoded->choice);
    ASSERT_EQ(restored.request_id, 54321u);
    ASSERT_TRUE(restored.response_code == ResponseCode::POSITIVE);
}

TEST(JsonEncoder_decode_reads_aerials_message_ack_with_its_text_as_detail) {
    auto encoder = create_encoder();
    const std::string wire = R"JSON({
        "type": "messageAck", "id": 1, "requestId": 4, "dAppIdentifier": 1,
        "responseCode": "negative", "message": "control actions not implemented"})JSON";
    auto decoded = encoder->decode(reinterpret_cast<const uint8_t*>(wire.data()), wire.size());
    ASSERT_TRUE(decoded.has_value());
    auto& ack = std::get<MessageAck>(decoded->choice);
    ASSERT_STREQ(ack.detail->c_str(), "control actions not implemented");
    ASSERT_FALSE(ack.cause.has_value());
}

TEST(JsonEncoder_decode_invalid_json) {
    auto encoder = create_encoder();
    
    std::vector<uint8_t> invalid = {'n', 'o', 't', ' ', 'j', 's', 'o', 'n'};
    EncodedMessage encoded_msg(invalid, EncodingFormat::JSON);
    auto result = encoder->decode(encoded_msg);
    ASSERT_FALSE(result.has_value());
}

TEST(JsonEncoder_decode_empty) {
    auto encoder = create_encoder();
    
    std::vector<uint8_t> empty;
    EncodedMessage encoded_msg(empty, EncodingFormat::JSON);
    auto result = encoder->decode(encoded_msg);
    ASSERT_FALSE(result.has_value());
}

TEST(JsonEncoder_format) {
    auto encoder = create_encoder();
    ASSERT_TRUE(encoder->format() == EncodingFormat::JSON);
}

TEST(JsonEncoder_roundtrip_large_data) {
    auto encoder = create_encoder();
    
    Pdu original(PduType::INDICATION_MESSAGE);
    IndicationMessage msg;
    msg.dapp_identifier = 1;
    nlohmann::json large;
    for (int i = 0; i < 256; ++i) {
        large["k" + std::to_string(i)] = i;
    }
    std::string payload = large.dump();
    msg.protocol_data.assign(payload.begin(), payload.end());
    original.choice = msg;
    
    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());
    
    auto decoded = encoder->decode((*encoded));
    ASSERT_TRUE(decoded.has_value());
    
    auto& restored = std::get<IndicationMessage>((*decoded).choice);
    auto restored_json = nlohmann::json::parse(restored.protocol_data);
    ASSERT_EQ(restored_json.size(), 256u);
    ASSERT_EQ(restored_json["k0"].get<int>(), 0);
    ASSERT_EQ(restored_json["k255"].get<int>(), 255);
}

TEST(JsonEncoder_reject_nested_data_wrapper) {
    auto encoder = create_encoder();

    std::string nested_json = R"({
        "type": "setupRequest",
        "id": 99,
        "timestamp": 0,
        "data": {
            "e3apProtocolVersion": "2.0.0",
            "dAppName": "NestedDApp",
            "dAppVersion": "3.0.0",
            "vendor": "NestedVendor"
        }
    })";

    std::vector<uint8_t> buf(nested_json.begin(), nested_json.end());
    auto result = encoder->decode(buf.data(), buf.size());
    ASSERT_FALSE(result.has_value());
}

TEST(JsonEncoder_encode_malformed_protocol_data_fails_with_attribution) {
    // A malformed SM payload must fail encode() with an attributable log
    // (RAN function id + payload size), not just a generic "JSON encode
    // error" with no context.
    auto encoder = create_encoder();

    std::string captured;
    Logger::instance().set_callback([&](LogLevel level, const std::string&, const std::string& msg) {
        if (level == LogLevel::ERROR) captured = msg;
    });

    Pdu pdu(PduType::INDICATION_MESSAGE);
    IndicationMessage msg;
    msg.dapp_identifier = 7;
    msg.ran_function_identifier = 55;
    std::string bad = R"({"rnti":42069,)";  // truncated / malformed JSON
    msg.protocol_data.assign(bad.begin(), bad.end());
    pdu.choice = msg;

    auto result = encoder->encode(pdu);

    Logger::instance().clear_callback();

    ASSERT_FALSE(result.has_value());
    ASSERT_TRUE(result.error() == ErrorCode::ENCODE_FAILED);
    ASSERT_TRUE(captured.find("55") != std::string::npos);
    ASSERT_TRUE(captured.find(std::to_string(bad.size())) != std::string::npos);
}

TEST(JsonEncoder_indication_roundtrip_preserves_bytes_exactly) {
    // encode+decode must preserve the SM's protocol_data bytes exactly, not
    // just its parsed field values. Keys are deliberately out of alphabetical
    // order with extra internal whitespace: a DOM round trip would silently
    // reorder/reformat this instead of preserving it verbatim.
    auto encoder = create_encoder();

    Pdu original(PduType::INDICATION_MESSAGE);
    IndicationMessage msg;
    msg.dapp_identifier = 77;
    msg.ran_function_identifier = 55;
    std::string payload = R"({"snr": 12.5,  "rnti":42069, "mcs":9})";
    msg.protocol_data.assign(payload.begin(), payload.end());
    original.choice = msg;

    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());

    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());

    auto& restored = std::get<IndicationMessage>(decoded->choice);
    std::string restored_str(restored.protocol_data.begin(), restored.protocol_data.end());
    ASSERT_STREQ(restored_str.c_str(), payload.c_str());
}

TEST(JsonEncoder_indication_roundtrip_payload_is_scalar) {
    // Scanner edge case: protocolData is a bare JSON scalar, not an object,
    // exercising skip_json_value's bare-token path.
    auto encoder = create_encoder();

    Pdu original(PduType::INDICATION_MESSAGE);
    IndicationMessage msg;
    msg.dapp_identifier = 1;
    msg.ran_function_identifier = 2;
    std::string payload = "42";
    msg.protocol_data.assign(payload.begin(), payload.end());
    original.choice = msg;

    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());

    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());

    auto& restored = std::get<IndicationMessage>(decoded->choice);
    std::string restored_str(restored.protocol_data.begin(), restored.protocol_data.end());
    ASSERT_STREQ(restored_str.c_str(), payload.c_str());
}

TEST(JsonEncoder_indication_roundtrip_nested_protocoldata_key) {
    // Scanner edge case: the payload itself contains a nested key literally
    // named "protocolData", confirming the scanner isn't confused by the
    // substring appearing again inside the very value it's extracting.
    auto encoder = create_encoder();

    Pdu original(PduType::INDICATION_MESSAGE);
    IndicationMessage msg;
    msg.dapp_identifier = 1;
    msg.ran_function_identifier = 2;
    std::string payload = R"({"protocolData":{"nested":1}})";
    msg.protocol_data.assign(payload.begin(), payload.end());
    original.choice = msg;

    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());

    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());

    auto& restored = std::get<IndicationMessage>(decoded->choice);
    std::string restored_str(restored.protocol_data.begin(), restored.protocol_data.end());
    ASSERT_STREQ(restored_str.c_str(), payload.c_str());
}

TEST(JsonEncoder_indication_roundtrip_escaped_quotes_in_payload) {
    // Scanner edge case: an escaped quote/backslash inside a string value,
    // exercising skip_json_string's escape handling.
    auto encoder = create_encoder();

    Pdu original(PduType::INDICATION_MESSAGE);
    IndicationMessage msg;
    msg.dapp_identifier = 1;
    msg.ran_function_identifier = 2;
    std::string payload = R"({"msg":"a\"b\\c"})";
    msg.protocol_data.assign(payload.begin(), payload.end());
    original.choice = msg;

    auto encoded = encoder->encode(original);
    ASSERT_TRUE(encoded.has_value());

    auto decoded = encoder->decode(*encoded);
    ASSERT_TRUE(decoded.has_value());

    auto& restored = std::get<IndicationMessage>(decoded->choice);
    std::string restored_str(restored.protocol_data.begin(), restored.protocol_data.end());
    ASSERT_STREQ(restored_str.c_str(), payload.c_str());
}

TEST(JsonEncoder_reject_pascal_case_pdu_type) {
    auto encoder = create_encoder();

    std::string pascal_json = R"({
        "type": "SetupRequest",
        "id": 1,
        "timestamp": 0,
        "dAppName": "Test",
        "dAppVersion": "1.0",
        "vendor": "V"
    })";

    std::vector<uint8_t> buf(pascal_json.begin(), pascal_json.end());
    auto result = encoder->decode(buf.data(), buf.size());
    ASSERT_FALSE(result.has_value());
}

static std::unique_ptr<E3Encoder> make_encoder() { return create_encoder(EncodingFormat::JSON); }

// The limit of an encoded PDU is MAX_E3_PDU_SIZE for every encoding, as it is for ASN.1: a PDU above
// it is refused on encode, and bytes above it are refused on decode before they are parsed.
static EncodeResult<EncodedMessage> setup_response_with_functions(size_t count) {
    std::vector<RanFunctionDef> functions;
    for (uint32_t id = 1; id <= count; ++id) {
        RanFunctionDef def;
        def.ran_function_identifier = id;
        def.telemetry_identifier_list = {1};
        def.control_identifier_list = {1};
        // A JSON object of MAX_PROTOCOL_DATA_SIZE octets: the JSON encoding carries the data as JSON.
        const std::string text = "{\"p\":\"" + std::string(MAX_PROTOCOL_DATA_SIZE - 8, 'a') + "\"}";
        def.ran_function_data.assign(text.begin(), text.end());
        functions.push_back(def);
    }
    return make_encoder()->encode_setup_response(9, 7, ResponseCode::POSITIVE, std::string("1.0.0"), 3u, "ran",
                                                 functions);
}

TEST(JsonEncoder_encode_refuses_a_pdu_above_the_limit) {
    ASSERT_TRUE(setup_response_with_functions(1).has_value());
    auto too_long = setup_response_with_functions(8);
    ASSERT_FALSE(too_long.has_value());
    ASSERT_EQ(static_cast<int>(too_long.error()), static_cast<int>(ErrorCode::ENCODE_FAILED));
}

TEST(JsonEncoder_decode_refuses_bytes_above_the_limit_without_parsing_them) {
    std::vector<uint8_t> bytes(MAX_E3_PDU_SIZE + 1, ' ');
    auto result = make_encoder()->decode(bytes.data(), bytes.size());
    ASSERT_FALSE(result.has_value());
    ASSERT_EQ(static_cast<int>(result.error()), static_cast<int>(ErrorCode::DECODE_FAILED));
}

// A JSON message longer than 60000 octets was cut by the ZeroMQ link (issue #175). White space after
// the value is valid JSON, so padding a small message makes one of any size that decodes.
TEST(JsonEncoder_decode_takes_a_message_longer_than_60000_octets_up_to_the_limit) {
    auto small = setup_response_with_functions(1);
    ASSERT_TRUE(small.has_value());
    for (size_t size : {size_t{100000}, MAX_E3_PDU_SIZE}) {
        std::vector<uint8_t> padded = small->buffer;
        ASSERT_TRUE(padded.size() < size);
        padded.resize(size, ' ');
        auto decoded = make_encoder()->decode(padded.data(), padded.size());
        ASSERT_TRUE(decoded.has_value());
        ASSERT_TRUE(decoded->type == PduType::SETUP_RESPONSE);
    }
}

// dAppInstance and ranInstance (E3-Identifier) are 32 hexadecimal digits. libe3 writes lowercase,
// reads either case, and refuses a value that is not 16 octets.
static EncodeResult<Pdu> decode_text(const std::string& text) {
    return make_encoder()->decode(reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

static std::string setup_request_with_instance(const std::string& instance) {
    return R"({"type":"setupRequest","id":1,"e3apProtocolVersion":"1.0.0","dAppName":"d",)"
           R"("dAppVersion":"1","vendor":"v","dAppInstance":)" + instance + "}";
}

TEST(JsonEncoder_instance_is_lowercase_hex) {
    const E3Instance id{0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
                        0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff};
    auto request = make_encoder()->encode_setup_request(1, "1.0.0", "d", "1", "v", id);
    ASSERT_TRUE(request.has_value());
    const std::string request_text(request->buffer.begin(), request->buffer.end());
    ASSERT_TRUE(request_text.find(R"("dAppInstance":"00112233445566778899aabbccddeeff")") != std::string::npos);

    auto response = make_encoder()->encode_setup_response(2, 1, ResponseCode::POSITIVE, std::string("1.0.0"), 3u,
                                                          "ran", std::nullopt, std::nullopt, std::nullopt, id);
    ASSERT_TRUE(response.has_value());
    const std::string response_text(response->buffer.begin(), response->buffer.end());
    ASSERT_TRUE(response_text.find(R"("ranInstance":"00112233445566778899aabbccddeeff")") != std::string::npos);
    auto decoded = make_encoder()->decode(*response);
    ASSERT_TRUE(decoded.has_value());
    ASSERT_TRUE(std::get<SetupResponse>(decoded->choice).ran_instance == id);
}

TEST(JsonEncoder_instance_is_read_in_either_case) {
    auto decoded = decode_text(setup_request_with_instance(R"("00112233445566778899AABBCCDDEEFF")"));
    ASSERT_TRUE(decoded.has_value());
    const auto& req = std::get<SetupRequest>(decoded->choice);
    ASSERT_TRUE(req.dapp_instance.has_value());
    ASSERT_EQ(static_cast<int>((*req.dapp_instance)[10]), 0xaa);
    ASSERT_EQ(static_cast<int>((*req.dapp_instance)[15]), 0xff);
}

TEST(JsonEncoder_instance_that_is_not_16_octets_does_not_decode) {
    for (const char* bad : {R"("0011")", R"("00112233445566778899aabbccddeeff00")",
                            R"("0011223344556677889gaabbccddeeff")", "17", "null"}) {
        auto decoded = decode_text(setup_request_with_instance(bad));
        ASSERT_FALSE(decoded.has_value());
    }
    ASSERT_TRUE(decode_text(setup_request_with_instance(R"("00112233445566778899aabbccddeeff")")).has_value());
}

int main() {
    return RUN_ALL_TESTS();
}
