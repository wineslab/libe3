/**
 * @file test_refusal_message_ack.cpp
 * @brief The RAN refuses a message that has no response of its own with a negative MessageAck.
 *
 * A real RAN E3Agent and bare dApp connections that send the PDUs themselves, on the POSIX and
 * the io_uring link (CTest runs it again over io_uring and mixed, see link_under_test.hpp).
 * test_refusal_message_ack_zmq does the same on ZeroMQ. Properties verified:
 *   (1) a report on a connection that has not completed setup is refused with SETUP_REQUIRED;
 *   (2) a report that names another dApp, registered or not, is refused with INVALID_REQUEST;
 *   (3) a release that names another dApp is refused with INVALID_REQUEST and removes nothing;
 *   (4) a message that a dApp does not send is refused with PROTOCOL_ERROR;
 *   (5) a PDU that does not decode is refused with PROTOCOL_ERROR, the connection stays open,
 *       and requestId is a valid E3-MessageID;
 *   (6) a MessageAck from a dApp and a report that the RAN takes get no answer;
 *   (7) each refusal is negative, carries a detail, names the refused message in requestId,
 *       and goes on the connection of that message only.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "link_under_test.hpp"
#include "libe3/libe3.hpp"
#include "libe3/e3_agent.hpp"
#include "libe3/e3_connector.hpp"
#include "libe3/e3_encoder.hpp"
#include "libe3/types.hpp"

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>

#include <sys/stat.h>
#include <unistd.h>

using namespace libe3;
using namespace std::chrono_literals;

namespace {

std::string unique_ipc(const char* tag) {
    static std::atomic<int> seq{0};
    std::ostringstream oss;
    oss << "ipc:///tmp/dapps/refusal_ack_test_" << getpid() << "_" << seq.fetch_add(1) << "_" << tag;
    return oss.str();
}

EncodingFormat pick_encoding() {
#if defined(LIBE3_ENABLE_JSON)
    return EncodingFormat::JSON;
#else
    return EncodingFormat::ASN1;
#endif
}

struct Endpoints {
    std::string setup = unique_ipc("setup");
    std::string sub = unique_ipc("sub");
    std::string pub = unique_ipc("pub");
};

E3Config ran_config(E3LinkLayer link, const Endpoints& ep) {
    E3Config c;
    c.role                = E3Role::RAN;
    c.link_layer          = link;
    c.transport_layer     = E3TransportLayer::IPC;
    c.setup_endpoint      = ep.setup;
    c.subscriber_endpoint = ep.sub;
    c.publisher_endpoint  = ep.pub;
    c.encoding            = pick_encoding();
    c.log_level           = 0;
    c.ran_identifier      = "refusal-ack-test";
    c.dapp_idle_timeout_s = 0;
    return c;
}

/// A payload that every encoder takes: the JSON encoder nests it, so it has to be JSON text.
std::vector<uint8_t> payload() {
    const std::string text = "{\"v\":1}";
    return std::vector<uint8_t>(text.begin(), text.end());
}

Pdu make_report(uint32_t message_id, uint32_t dapp_id) {
    Pdu pdu(PduType::DAPP_REPORT);
    DAppReport report;
    report.dapp_identifier = dapp_id;
    report.ran_function_identifier = 1;
    report.sequence_id = 7;
    report.report_data = payload();
    pdu.choice = report;
    pdu.message_id = message_id;
    return pdu;
}

Pdu make_release(uint32_t message_id, uint32_t dapp_id) {
    Pdu pdu(PduType::RELEASE_MESSAGE);
    ReleaseMessage release;
    release.dapp_identifier = dapp_id;
    pdu.choice = release;
    pdu.message_id = message_id;
    return pdu;
}

Pdu make_indication(uint32_t message_id, uint32_t dapp_id) {
    Pdu pdu(PduType::INDICATION_MESSAGE);
    IndicationMessage indication;
    indication.dapp_identifier = dapp_id;
    indication.ran_function_identifier = 1;
    indication.protocol_data = payload();
    pdu.choice = indication;
    pdu.message_id = message_id;
    return pdu;
}

Pdu make_ack(uint32_t message_id, uint32_t request_id) {
    Pdu pdu(PduType::MESSAGE_ACK);
    MessageAck ack;
    ack.request_id = request_id;
    ack.response_code = ResponseCode::POSITIVE;
    pdu.choice = ack;
    pdu.message_id = message_id;
    return pdu;
}

/// A bare connection that sends PDUs when it is told to and reads what the RAN sends back.
struct BareDApp {
    BareDApp(E3LinkLayer link, const Endpoints& ep)
        : encoder(create_encoder(pick_encoding())),
          connector(create_connector(link, E3TransportLayer::IPC, ep.setup, ep.sub, ep.pub, 0, 0, 0, 1,
                                     E3Role::DAPP)) {}

    bool connect() { return connector && connector->setup_initial_connection_client() == ErrorCode::SUCCESS; }

    /// Sends @p first as the first PDU of the connection and returns the SetupResponse it gets.
    std::optional<SetupResponse> open_with(const Pdu& first) {
        auto encoded = encoder->encode(first);
        if (!encoded || connector->send_setup_request_client(encoded->buffer) != ErrorCode::SUCCESS) {
            return std::nullopt;
        }
        std::vector<uint8_t> response;
        for (int i = 0; i < 40; ++i) {
            const int n = connector->recv_setup_response_client(response);
            if (n < 0) return std::nullopt;
            if (n == 0) continue;
            auto decoded = encoder->decode(response.data(), static_cast<size_t>(n));
            if (!decoded) return std::nullopt;
            if (const auto* answer = std::get_if<SetupResponse>(&decoded->choice)) return *answer;
            return std::nullopt;
        }
        return std::nullopt;
    }

    std::optional<SetupResponse> setup() {
        Pdu request(PduType::SETUP_REQUEST);
        SetupRequest setup;
        setup.e3ap_protocol_version = "1.0.0";
        setup.dapp_name = "BareDApp";
        setup.dapp_version = "1.0.0";
        setup.vendor = "test";
        request.choice = setup;
        request.message_id = next_id();
        return open_with(request);
    }

    bool open_channels() {
        return connector->setup_inbound_connection_client() == ErrorCode::SUCCESS &&
               connector->setup_outbound_connection_client() == ErrorCode::SUCCESS;
    }

    bool send(const Pdu& pdu) {
        auto encoded = encoder->encode(pdu);
        return encoded && connector->send(encoded->buffer) == ErrorCode::SUCCESS;
    }

    bool send_bytes(const std::vector<uint8_t>& bytes) {
        return connector->send(bytes) == ErrorCode::SUCCESS;
    }

    /// The next MessageAck the RAN sends on this connection, if one comes within @p wait.
    std::optional<MessageAck> next_ack(std::chrono::milliseconds wait) {
        std::vector<uint8_t> buffer;
        const auto deadline = std::chrono::steady_clock::now() + wait;
        while (std::chrono::steady_clock::now() < deadline) {
            const int n = connector->receive(buffer);
            if (n < 0) return std::nullopt;
            if (n == 0) continue;
            auto decoded = encoder->decode(buffer.data(), static_cast<size_t>(n));
            if (!decoded) continue;
            if (const auto* ack = std::get_if<MessageAck>(&decoded->choice)) return *ack;
        }
        return std::nullopt;
    }

    uint32_t next_id() { return ++next_message_id; }

    std::unique_ptr<E3Encoder> encoder;
    std::unique_ptr<E3Connector> connector;
    uint32_t next_message_id{1000};
};

/// Asserts that @p ack refuses the message @p request_id with @p cause.
void assert_refusal(const std::optional<MessageAck>& ack, uint32_t request_id, Cause cause) {
    ASSERT_TRUE(ack.has_value());
    ASSERT_EQ(ack->request_id, request_id);
    ASSERT_EQ(static_cast<int>(ack->response_code), static_cast<int>(ResponseCode::NEGATIVE));
    ASSERT_TRUE(ack->cause.has_value());
    ASSERT_EQ(static_cast<int>(*ack->cause), static_cast<int>(cause));
    ASSERT_TRUE(ack->detail.has_value() && !ack->detail->empty());
}

void refusals_are_message_acks(E3LinkLayer ran_link, E3LinkLayer dapp_link) {
    mkdir("/tmp/dapps", 0777);  // EEXIST is fine
    const Endpoints ep;
    E3Agent ran(ran_config(ran_link, ep));
    std::atomic<int> reports{0};
    ran.set_dapp_report_handler([&](const DAppReport&) { ++reports; });
    ASSERT_EQ(static_cast<int>(ran.start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(200ms);

    // Two dApps that complete setup.
    BareDApp a(dapp_link, ep);
    ASSERT_TRUE(a.connect());
    auto a_setup = a.setup();
    ASSERT_TRUE(a_setup.has_value() && a_setup->dapp_identifier.has_value());
    const uint32_t a_id = *a_setup->dapp_identifier;
    ASSERT_TRUE(a.open_channels());

    BareDApp c(dapp_link, ep);
    ASSERT_TRUE(c.connect());
    auto c_setup = c.setup();
    ASSERT_TRUE(c_setup.has_value() && c_setup->dapp_identifier.has_value());
    const uint32_t c_id = *c_setup->dapp_identifier;
    ASSERT_TRUE(c.open_channels());

    // A connection whose first PDU is not a setup request: its setup is refused.
    BareDApp b(dapp_link, ep);
    ASSERT_TRUE(b.connect());
    auto b_setup = b.open_with(make_report(b.next_id(), a_id));
    ASSERT_TRUE(b_setup.has_value());
    ASSERT_EQ(static_cast<int>(b_setup->response_code), static_cast<int>(ResponseCode::NEGATIVE));
    ASSERT_TRUE(b.open_channels());
    ASSERT_EQ(ran.dapp_count(), 2u);

    // (1) A report on a connection without setup, even one that names a set-up dApp.
    const uint32_t early = b.next_id();
    ASSERT_TRUE(b.send(make_report(early, a_id)));
    assert_refusal(b.next_ack(5000ms), early, Cause::SETUP_REQUIRED);

    // (2) A report that names another set-up dApp, and one that names no dApp.
    const uint32_t foreign = a.next_id();
    ASSERT_TRUE(a.send(make_report(foreign, c_id)));
    assert_refusal(a.next_ack(5000ms), foreign, Cause::INVALID_REQUEST);
    const uint32_t unknown = a.next_id();
    ASSERT_TRUE(a.send(make_report(unknown, a_id + c_id + 100)));
    assert_refusal(a.next_ack(5000ms), unknown, Cause::INVALID_REQUEST);

    // (3) A release that names another dApp removes nothing.
    const uint32_t release = a.next_id();
    ASSERT_TRUE(a.send(make_release(release, c_id)));
    assert_refusal(a.next_ack(5000ms), release, Cause::INVALID_REQUEST);
    ASSERT_EQ(ran.dapp_count(), 2u);

    // (4) A message that a dApp does not send.
    const uint32_t indication = a.next_id();
    ASSERT_TRUE(a.send(make_indication(indication, a_id)));
    assert_refusal(a.next_ack(5000ms), indication, Cause::PROTOCOL_ERROR);

    // (5) Bytes that do not decode: the id cannot be read, so the RAN puts a valid one of its own.
    ASSERT_TRUE(a.send_bytes({0xff, 0xfe, 0xfd, 0xfc, 0xfb, 0xfa}));
    auto garbage = a.next_ack(5000ms);
    ASSERT_TRUE(garbage.has_value());
    ASSERT_TRUE(garbage->request_id != 0);
    ASSERT_EQ(static_cast<int>(garbage->response_code), static_cast<int>(ResponseCode::NEGATIVE));
    ASSERT_TRUE(garbage->cause.has_value());
    ASSERT_EQ(static_cast<int>(*garbage->cause), static_cast<int>(Cause::PROTOCOL_ERROR));

    // (6) A MessageAck and a report that the RAN takes get no answer, and the connection still
    // works: the next refusal on it is that of the message sent after them.
    ASSERT_TRUE(a.send(make_ack(a.next_id(), 1)));
    ASSERT_TRUE(a.send(make_report(a.next_id(), a_id)));
    const uint32_t after = a.next_id();
    ASSERT_TRUE(a.send(make_indication(after, a_id)));
    assert_refusal(a.next_ack(5000ms), after, Cause::PROTOCOL_ERROR);
    for (int i = 0; i < 100 && reports.load() == 0; ++i) std::this_thread::sleep_for(20ms);
    ASSERT_EQ(reports.load(), 1);

    // (7) Nothing reached the dApp that sent none of these.
    ASSERT_FALSE(c.next_ack(300ms).has_value());
    ASSERT_EQ(ran.dapp_count(), 2u);

    ran.stop();
}

}  // namespace

TEST(RefusalMessageAck_link_aMessageWithoutAResponseIsRefusedWithAMessageAck) {
    refusals_are_message_acks(libe3_test::ran_link(), libe3_test::dapp_link());
}

int main(int argc, char** argv) {
    if (const int rc = libe3_test::select_links(argc, argv); rc >= 0) return rc;
    return RUN_ALL_TESTS();
}
