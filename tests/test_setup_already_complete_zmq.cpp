/**
 * @file test_setup_already_complete_zmq.cpp
 * @brief A second SetupRequest on one ZeroMQ connection is refused with SETUP_ALREADY_COMPLETE.
 *
 * A real RAN E3Agent over ZeroMQ IPC and raw REQ sockets, each of which is one connection to
 * the RAN's setup socket. libe3's own dApp opens a new REQ socket for every attempt, so only a
 * peer that sends twice on one socket is refused. Properties verified:
 *   (1) the first SetupRequest of a REQ socket is answered positive with a dApp id;
 *   (2) a second one on the same socket is answered negative with the cause
 *       SETUP_ALREADY_COMPLETE and no dApp id, and registers no second dApp;
 *   (3) another REQ socket is another association: it sets up and gets another id;
 *   (4) a request on a new socket is not refused, as a dApp's retry on a new socket is not.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "libe3/libe3.hpp"
#include "libe3/e3_agent.hpp"
#include "libe3/e3_encoder.hpp"
#include "libe3/types.hpp"

#include <zmq.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

using namespace libe3;
using namespace std::chrono_literals;

namespace {

std::string unique_ipc(const char* tag) {
    static std::atomic<int> seq{0};
    std::ostringstream oss;
    oss << "ipc:///tmp/dapps/setup_twice_zmq_test_" << getpid() << "_" << seq.fetch_add(1) << "_" << tag;
    return oss.str();
}

EncodingFormat pick_encoding() {
#if defined(LIBE3_ENABLE_JSON)
    return EncodingFormat::JSON;
#else
    return EncodingFormat::ASN1;
#endif
}

/// One raw REQ socket: one connection to the setup socket of the RAN.
struct RawDApp {
    RawDApp(void* context, const std::string& endpoint, EncodingFormat encoding)
        : encoder(create_encoder(encoding)), socket(zmq_socket(context, ZMQ_REQ)) {
        int timeout = 5000;
        zmq_setsockopt(socket, ZMQ_RCVTIMEO, &timeout, sizeof(timeout));
        int linger = 0;
        zmq_setsockopt(socket, ZMQ_LINGER, &linger, sizeof(linger));
        connected = zmq_connect(socket, endpoint.c_str()) == 0;
    }
    ~RawDApp() { zmq_close(socket); }

    /// Sends a SetupRequest on this socket and returns what the RAN answers.
    std::optional<SetupResponse> setup() {
        Pdu request(PduType::SETUP_REQUEST);
        SetupRequest setup;
        setup.e3ap_protocol_version = "1.0.0";
        setup.dapp_name = "RawDApp";
        setup.dapp_version = "1.0.0";
        setup.vendor = "test";
        request.choice = setup;
        request.message_id = ++next_message_id;
        auto encoded = encoder->encode(request);
        if (!encoded || zmq_send(socket, encoded->buffer.data(), encoded->buffer.size(), 0) < 0) {
            return std::nullopt;
        }
        std::vector<uint8_t> buffer(65536);
        const int n = zmq_recv(socket, buffer.data(), buffer.size(), 0);
        if (n <= 0) return std::nullopt;
        auto decoded = encoder->decode(buffer.data(), static_cast<size_t>(n));
        if (!decoded) return std::nullopt;
        if (const auto* answer = std::get_if<SetupResponse>(&decoded->choice)) return *answer;
        return std::nullopt;
    }

    std::unique_ptr<E3Encoder> encoder;
    void* socket;
    bool connected{false};
    uint32_t next_message_id{1000};
};

}  // namespace

TEST(SetupAlreadyComplete_zmq_aSecondSetupOnOneSocketIsRefused) {
    mkdir("/tmp/dapps", 0777);  // EEXIST is fine
    const std::string setup_ep = unique_ipc("setup");
    const EncodingFormat encoding = pick_encoding();

    E3Config c;
    c.role                = E3Role::RAN;
    c.link_layer          = E3LinkLayer::ZMQ;
    c.transport_layer     = E3TransportLayer::IPC;
    c.setup_endpoint      = setup_ep;
    c.subscriber_endpoint = unique_ipc("sub");
    c.publisher_endpoint  = unique_ipc("pub");
    c.encoding            = encoding;
    c.log_level           = 0;
    c.ran_identifier      = "setup-twice-zmq-test";
    c.dapp_idle_timeout_s = 0;
    E3Agent ran(std::move(c));
    ASSERT_EQ(static_cast<int>(ran.start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(200ms);

    void* context = zmq_ctx_new();
    ASSERT_TRUE(context != nullptr);
    {
        // (1)
        RawDApp first(context, setup_ep, encoding);
        ASSERT_TRUE(first.connected);
        auto answer = first.setup();
        ASSERT_TRUE(answer.has_value());
        ASSERT_EQ(static_cast<int>(answer->response_code), static_cast<int>(ResponseCode::POSITIVE));
        ASSERT_TRUE(answer->dapp_identifier.has_value());
        const uint32_t first_id = *answer->dapp_identifier;
        ASSERT_EQ(ran.dapp_count(), 1u);

        // (2)
        auto again = first.setup();
        ASSERT_TRUE(again.has_value());
        ASSERT_EQ(static_cast<int>(again->response_code), static_cast<int>(ResponseCode::NEGATIVE));
        ASSERT_TRUE(again->cause.has_value());
        ASSERT_EQ(static_cast<int>(*again->cause), static_cast<int>(Cause::SETUP_ALREADY_COMPLETE));
        ASSERT_FALSE(again->dapp_identifier.has_value());
        ASSERT_EQ(ran.dapp_count(), 1u);

        // (3)
        RawDApp second(context, setup_ep, encoding);
        ASSERT_TRUE(second.connected);
        auto other = second.setup();
        ASSERT_TRUE(other.has_value());
        ASSERT_EQ(static_cast<int>(other->response_code), static_cast<int>(ResponseCode::POSITIVE));
        ASSERT_TRUE(other->dapp_identifier.has_value());
        ASSERT_TRUE(*other->dapp_identifier != first_id);
        ASSERT_EQ(ran.dapp_count(), 2u);

        // (4) A retry on a socket of its own is a new association, and registered as before.
        RawDApp retry(context, setup_ep, encoding);
        ASSERT_TRUE(retry.connected);
        auto retried = retry.setup();
        ASSERT_TRUE(retried.has_value());
        ASSERT_EQ(static_cast<int>(retried->response_code), static_cast<int>(ResponseCode::POSITIVE));
        ASSERT_EQ(ran.dapp_count(), 3u);
    }
    zmq_ctx_destroy(context);
    ran.stop();
}

int main() {
    return RUN_ALL_TESTS();
}
