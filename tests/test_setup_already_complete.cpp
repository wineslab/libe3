/**
 * @file test_setup_already_complete.cpp
 * @brief A second SetupRequest on one connection is refused with SETUP_ALREADY_COMPLETE.
 *
 * A real RAN E3Agent and bare dApp connections that send SetupRequests themselves, on the
 * POSIX and the io_uring link (CTest runs it again over io_uring and mixed, see
 * link_under_test.hpp). A socket link reads only the first PDU of a connection as a setup
 * request, so the second one reaches the RAN's inbound loop. test_setup_already_complete_zmq
 * does the same on ZeroMQ. Properties verified:
 *   (1) the first SetupRequest of a connection is answered positive with a dApp id;
 *   (2) a second one on the same connection is answered negative with the cause
 *       SETUP_ALREADY_COMPLETE and no dApp id, and registers no second dApp;
 *   (3) another connection still sets up, and gets another id.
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
    oss << "ipc:///tmp/dapps/setup_twice_test_" << getpid() << "_" << seq.fetch_add(1) << "_" << tag;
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
    c.ran_identifier      = "setup-twice-test";
    c.dapp_idle_timeout_s = 0;
    return c;
}

/// A bare connection that sends SetupRequests when it is told to.
struct BareDApp {
    BareDApp(E3LinkLayer link, const Endpoints& ep)
        : encoder(create_encoder(pick_encoding())),
          connector(create_connector(link, E3TransportLayer::IPC, ep.setup, ep.sub, ep.pub, 0, 0, 0, 1,
                                     E3Role::DAPP)) {}

    bool connect() { return connector && connector->setup_initial_connection_client() == ErrorCode::SUCCESS; }

    /// Sends a SetupRequest and returns what the RAN answers.
    std::optional<SetupResponse> setup() {
        Pdu request(PduType::SETUP_REQUEST);
        SetupRequest setup;
        setup.e3ap_protocol_version = "1.0.0";
        setup.dapp_name = "BareDApp";
        setup.dapp_version = "1.0.0";
        setup.vendor = "test";
        request.choice = setup;
        request.message_id = ++next_message_id;
        auto encoded = encoder->encode(request);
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

    /// A second SetupRequest on the connection of the first: it is an ordinary PDU of the
    /// connection, where setup() would open a new one.
    std::optional<SetupResponse> setup_again() {
        Pdu request(PduType::SETUP_REQUEST);
        SetupRequest setup;
        setup.e3ap_protocol_version = "1.0.0";
        setup.dapp_name = "BareDApp";
        setup.dapp_version = "1.0.0";
        setup.vendor = "test";
        request.choice = setup;
        request.message_id = ++next_message_id;
        auto encoded = encoder->encode(request);
        if (!encoded || connector->send(encoded->buffer) != ErrorCode::SUCCESS) return std::nullopt;
        std::vector<uint8_t> buffer;
        const auto deadline = std::chrono::steady_clock::now() + 10s;
        while (std::chrono::steady_clock::now() < deadline) {
            const int n = connector->receive(buffer);
            if (n < 0) return std::nullopt;
            if (n == 0) continue;
            auto decoded = encoder->decode(buffer.data(), static_cast<size_t>(n));
            if (!decoded) continue;
            if (const auto* answer = std::get_if<SetupResponse>(&decoded->choice)) return *answer;
        }
        return std::nullopt;
    }

    bool open_channels() {
        return connector->setup_inbound_connection_client() == ErrorCode::SUCCESS &&
               connector->setup_outbound_connection_client() == ErrorCode::SUCCESS;
    }

    std::unique_ptr<E3Encoder> encoder;
    std::unique_ptr<E3Connector> connector;
    uint32_t next_message_id{1000};
};

void second_setup_is_refused(E3LinkLayer ran_link, E3LinkLayer dapp_link) {
    mkdir("/tmp/dapps", 0777);  // EEXIST is fine
    const Endpoints ep;
    E3Agent ran(ran_config(ran_link, ep));
    ASSERT_EQ(static_cast<int>(ran.start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(200ms);

    // (1) The first request is answered positive.
    BareDApp first(dapp_link, ep);
    ASSERT_TRUE(first.connect());
    auto answer = first.setup();
    ASSERT_TRUE(answer.has_value());
    ASSERT_EQ(static_cast<int>(answer->response_code), static_cast<int>(ResponseCode::POSITIVE));
    ASSERT_TRUE(answer->dapp_identifier.has_value());
    const uint32_t first_id = *answer->dapp_identifier;
    ASSERT_EQ(ran.dapp_count(), 1u);
    ASSERT_TRUE(first.open_channels());

    // (2) The second, on the same connection, is refused, and nothing more is registered.
    auto again = first.setup_again();
    ASSERT_TRUE(again.has_value());
    ASSERT_EQ(static_cast<int>(again->response_code), static_cast<int>(ResponseCode::NEGATIVE));
    ASSERT_TRUE(again->cause.has_value());
    ASSERT_EQ(static_cast<int>(*again->cause), static_cast<int>(Cause::SETUP_ALREADY_COMPLETE));
    ASSERT_FALSE(again->dapp_identifier.has_value());
    ASSERT_EQ(ran.dapp_count(), 1u);

    // (3) Another connection is another association.
    BareDApp second(dapp_link, ep);
    ASSERT_TRUE(second.connect());
    auto other = second.setup();
    ASSERT_TRUE(other.has_value());
    ASSERT_EQ(static_cast<int>(other->response_code), static_cast<int>(ResponseCode::POSITIVE));
    ASSERT_TRUE(other->dapp_identifier.has_value());
    ASSERT_TRUE(*other->dapp_identifier != first_id);
    ASSERT_EQ(ran.dapp_count(), 2u);

    ran.stop();
}

}  // namespace

TEST(SetupAlreadyComplete_link_aSecondSetupOnOneConnectionIsRefused) {
    second_setup_is_refused(libe3_test::ran_link(), libe3_test::dapp_link());
}

int main(int argc, char** argv) {
    if (const int rc = libe3_test::select_links(argc, argv); rc >= 0) return rc;
    return RUN_ALL_TESTS();
}
