/**
 * @file test_message_dropped.cpp
 * @brief The application is told when a message is dropped for being too long.
 *
 * Before, a message above MAX_E3_PDU_SIZE (262144 octets) was dropped with a log line, or on
 * POSIX and io_uring with the connection of the peer that sent it, and the program that
 * embeds libe3 had nothing to react to. E3Agent::set_message_dropped_handler reports each one.
 *
 * Verified against a raw peer, so that the message is one libe3 itself would never send:
 *   - ZeroMQ: a raw REP + PUB pair stands in for the RAN and publishes 300000 octets. The dApp is
 *     told once per message, with the size and the limit, and the next ordinary message still
 *     arrives, so the link is not cut.
 *   - POSIX and io_uring over TCP: a raw client announces a 300000-octet PDU in the length prefix
 *     to a RAN. The RAN is told, with the announced size, and closes the connection.
 *   - The same through the C API, on a RAN made from C.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "link_under_test.hpp"
#include "libe3/libe3.hpp"
#include "libe3/c_api.h"
#include "libe3/e3_agent.hpp"
#include "libe3/e3_encoder.hpp"
#include "libe3/types.hpp"

#if LIBE3_HAS_ZMQ
#include <zmq.h>
#endif

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace libe3;
using namespace std::chrono_literals;

namespace {

constexpr size_t TOO_LONG = 300000;   // above MAX_E3_PDU_SIZE, below the ZeroMQ guard

std::atomic<int> g_seq{0};

EncodingFormat pick_encoding() {
#if defined(LIBE3_ENABLE_ASN1)
    return EncodingFormat::ASN1;
#else
    return EncodingFormat::JSON;
#endif
}

/// Records dropped-message callbacks and lets the test wait for them.
struct DroppedLog {
    std::mutex mu;
    std::condition_variable cv;
    std::vector<DroppedMessage> entries;

    void record(const DroppedMessage& dropped) {
        std::lock_guard<std::mutex> lk(mu);
        entries.push_back(dropped);
        cv.notify_all();
    }
    bool wait_for(size_t n, std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lk(mu);
        return cv.wait_for(lk, timeout, [&] { return entries.size() >= n; });
    }
};

#if LIBE3_HAS_ZMQ
std::string unique_ipc(const char* tag) {
    std::ostringstream oss;
    oss << "ipc:///tmp/dapps/dropped_test_" << getpid() << "_" << g_seq.fetch_add(1) << "_" << tag;
    return oss.str();
}

/// A raw ZMQ REP + PUB pair standing in for the RAN: answers one setup request with `assigned_id`,
/// and publishes whatever bytes the test gives it.
struct RawRan {
    void* ctx = nullptr;
    void* rep = nullptr;
    void* pub = nullptr;
    std::thread setup_thread;
    std::unique_ptr<E3Encoder> encoder;

    RawRan(const std::string& setup, const std::string& publisher, EncodingFormat enc, uint32_t assigned_id)
        : encoder(create_encoder(enc)) {
        (void)system("mkdir -p /tmp/dapps");
        ctx = zmq_ctx_new();
        rep = zmq_socket(ctx, ZMQ_REP);
        pub = zmq_socket(ctx, ZMQ_PUB);
        int zero = 0, rcv_timeout = 10000;
        zmq_setsockopt(rep, ZMQ_LINGER, &zero, sizeof(zero));
        zmq_setsockopt(pub, ZMQ_LINGER, &zero, sizeof(zero));
        zmq_setsockopt(rep, ZMQ_RCVTIMEO, &rcv_timeout, sizeof(rcv_timeout));
        zmq_bind(rep, setup.c_str());
        zmq_bind(pub, publisher.c_str());
        setup_thread = std::thread([this, assigned_id]() {
            uint8_t buf[4096];
            int n = zmq_recv(rep, buf, sizeof(buf), 0);
            if (n <= 0) return;
            auto req = encoder->decode(buf, static_cast<size_t>(n));
            auto resp = encoder->encode_setup_response(1, req ? req->message_id : 1, ResponseCode::POSITIVE,
                                                       std::string("1.0.0"), assigned_id, "raw-ran");
            if (resp) zmq_send(rep, resp->buffer.data(), resp->buffer.size(), 0);
        });
    }
    ~RawRan() {
        if (setup_thread.joinable()) setup_thread.join();
        zmq_close(rep);
        zmq_close(pub);
        zmq_ctx_destroy(ctx);
    }
    void publish_bytes(const std::vector<uint8_t>& bytes) {
        zmq_send(pub, bytes.data(), bytes.size(), 0);
    }
    /// A ControlResponse for @p dapp_id: an ordinary message that the dApp hands to its handler.
    void publish_control_response(uint32_t dapp_id) {
        Pdu pdu(PduType::CONTROL_RESPONSE);
        ControlResponse r;
        r.request_id = 9;
        r.dapp_identifier = dapp_id;
        r.ran_function_identifier = 1;
        r.control_identifier = 1;
        r.response_code = ResponseCode::POSITIVE;
        pdu.choice = r;
        pdu.message_id = 6;
        auto enc = encoder->encode(pdu);
        if (enc) zmq_send(pub, enc->buffer.data(), enc->buffer.size(), 0);
    }
};

void run_zmq() {
    const std::string setup = unique_ipc("setup");
    const std::string sub = unique_ipc("sub");
    const std::string pub = unique_ipc("pub");
    constexpr uint32_t kOurId = 5;
    const EncodingFormat enc = pick_encoding();
    RawRan ran(setup, pub, enc, kOurId);

    E3Config cfg;
    cfg.role = E3Role::DAPP;
    cfg.link_layer = E3LinkLayer::ZMQ;
    cfg.transport_layer = E3TransportLayer::IPC;
    cfg.setup_endpoint = setup;
    cfg.subscriber_endpoint = sub;
    cfg.publisher_endpoint = pub;
    cfg.encoding = enc;
    cfg.log_level = 0;
    cfg.ran_identifier = "dropped-test";
    cfg.dapp_name = "DroppedDApp";
    cfg.dapp_version = "1.0.0";
    cfg.reconnect_interval_ms = 0;

    DroppedLog log;
    std::atomic<int> responses{0};
    E3Agent dapp(std::move(cfg));
    dapp.set_message_dropped_handler([&](const DroppedMessage& d) { log.record(d); });
    dapp.set_control_response_handler([&](const ControlResponse&) { ++responses; });
    ASSERT_EQ(static_cast<int>(dapp.start()), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_EQ(static_cast<int>(dapp.wait_for_setup(5000ms)), static_cast<int>(ErrorCode::SUCCESS));

    // Publish until the dApp has seen one: a PUB drops what it sends before the SUB joined.
    const std::vector<uint8_t> big(TOO_LONG, 0x5a);
    for (int i = 0; i < 50; ++i) {
        ran.publish_bytes(big);
        if (log.wait_for(1, 100ms)) break;
    }
    ASSERT_TRUE(log.wait_for(1, 0ms));
    {
        std::lock_guard<std::mutex> lk(log.mu);
        for (const DroppedMessage& d : log.entries) {
            ASSERT_EQ(static_cast<int>(d.reason), static_cast<int>(DropReason::TOO_LONG));
            ASSERT_EQ(d.size, TOO_LONG);
            ASSERT_EQ(d.limit, MAX_E3_PDU_SIZE);
        }
    }

    // The link is not cut: an ordinary message after the long one arrives.
    for (int i = 0; i < 50 && responses.load() == 0; ++i) {
        ran.publish_control_response(kOurId);
        std::this_thread::sleep_for(100ms);
    }
    ASSERT_TRUE(responses.load() > 0);
    ASSERT_TRUE(dapp.dapp_id().has_value());
    dapp.stop();
}
#endif  // LIBE3_HAS_ZMQ

/// Connect to a RAN's TCP setup port, trying for a few seconds while it starts; -1 when it does not answer.
int connect_to(uint16_t port) {
    int fd = -1;
    for (int i = 0; i < 100 && fd < 0; ++i) {
        int candidate = ::socket(AF_INET, SOCK_STREAM, 0);
        if (candidate < 0) return -1;
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (::connect(candidate, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
            fd = candidate;
        } else {
            ::close(candidate);
            std::this_thread::sleep_for(50ms);
        }
    }
    return fd;
}

/// A raw TCP client that announces a PDU of `TOO_LONG` octets to a RAN.
void run_tcp(E3LinkLayer link) {
    const uint16_t port = libe3_test::free_port();
    E3Config cfg;
    cfg.role = E3Role::RAN;
    cfg.link_layer = link;
    cfg.transport_layer = E3TransportLayer::TCP;
    cfg.setup_port = port;
    cfg.subscriber_port = static_cast<uint16_t>(port + 1);
    cfg.publisher_port = static_cast<uint16_t>(port + 2);
    cfg.encoding = pick_encoding();
    cfg.log_level = 0;
    cfg.ran_identifier = "dropped-test";

    DroppedLog log;
    E3Agent ran(std::move(cfg));
    ran.set_message_dropped_handler([&](const DroppedMessage& d) { log.record(d); });
    ASSERT_EQ(static_cast<int>(ran.start()), static_cast<int>(ErrorCode::SUCCESS));

    int fd = connect_to(port);
    ASSERT_TRUE(fd >= 0);

    const uint32_t prefix = htonl(static_cast<uint32_t>(TOO_LONG));
    ASSERT_EQ(::send(fd, &prefix, sizeof(prefix), 0), static_cast<ssize_t>(sizeof(prefix)));

    ASSERT_TRUE(log.wait_for(1, 5000ms));
    {
        std::lock_guard<std::mutex> lk(log.mu);
        ASSERT_EQ(log.entries.size(), static_cast<size_t>(1));
        ASSERT_EQ(static_cast<int>(log.entries[0].reason), static_cast<int>(DropReason::TOO_LONG));
        ASSERT_EQ(log.entries[0].size, TOO_LONG);
        ASSERT_EQ(log.entries[0].limit, MAX_E3_PDU_SIZE);
    }

    // The RAN closes the connection of a peer that sent it.
    timeval wait{5, 0};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
    char byte;
    ASSERT_EQ(::recv(fd, &byte, 1, 0), static_cast<ssize_t>(0));
    ::close(fd);
    ran.stop();
}

// The C callback has no user data, so what it saw goes in globals.
std::mutex g_c_mu;
std::vector<DroppedMessage> g_c_seen;

void c_dropped(int reason, size_t size, size_t limit) {
    std::lock_guard<std::mutex> lk(g_c_mu);
    g_c_seen.push_back(DroppedMessage{static_cast<DropReason>(reason), size, limit});
}

/// The same refusal on a RAN made from C.
void run_c_api() {
    const uint16_t port = libe3_test::free_port();
    e3_config_t cfg{};
    cfg.ran_identifier = "capi-dropped-test";
    cfg.link_layer = 1;       // POSIX
    cfg.transport_layer = 1;  // TCP
    cfg.setup_port = port;
    cfg.subscriber_port = static_cast<uint16_t>(port + 1);
    cfg.publisher_port = static_cast<uint16_t>(port + 2);
#if defined(LIBE3_ENABLE_ASN1)
    cfg.encoding = 0;
#else
    cfg.encoding = 1;
#endif
    cfg.log_level = 0;
    ASSERT_EQ(e3_agent_set_message_dropped_handler(nullptr, c_dropped), static_cast<int>(ErrorCode::INVALID_PARAM));

    e3_agent_handle_t* agent = e3_agent_create_with_config(&cfg);
    ASSERT_TRUE(agent != nullptr);
    {
        std::lock_guard<std::mutex> lk(g_c_mu);
        g_c_seen.clear();
    }
    ASSERT_EQ(e3_agent_set_message_dropped_handler(agent, c_dropped), 0);
    ASSERT_EQ(e3_agent_init(agent), 0);
    ASSERT_EQ(e3_agent_start(agent), 0);

    const int fd = connect_to(port);
    ASSERT_TRUE(fd >= 0);
    const uint32_t prefix = htonl(static_cast<uint32_t>(TOO_LONG));
    ASSERT_EQ(::send(fd, &prefix, sizeof(prefix), 0), static_cast<ssize_t>(sizeof(prefix)));

    bool seen = false;
    for (int i = 0; i < 250 && !seen; ++i) {
        {
            std::lock_guard<std::mutex> lk(g_c_mu);
            seen = !g_c_seen.empty();
        }
        if (!seen) std::this_thread::sleep_for(20ms);
    }
    ASSERT_TRUE(seen);
    {
        std::lock_guard<std::mutex> lk(g_c_mu);
        ASSERT_EQ(g_c_seen.size(), static_cast<size_t>(1));
        ASSERT_EQ(static_cast<int>(g_c_seen[0].reason), E3_DROP_TOO_LONG);
        ASSERT_EQ(g_c_seen[0].size, TOO_LONG);
        ASSERT_EQ(g_c_seen[0].limit, MAX_E3_PDU_SIZE);
    }
    ::close(fd);

    // NULL clears it: nothing is reported after that.
    ASSERT_EQ(e3_agent_set_message_dropped_handler(agent, nullptr), 0);
    e3_agent_stop(agent);
    e3_agent_destroy(agent);
}

}  // namespace

#if LIBE3_HAS_ZMQ
TEST(MessageDropped_zmq_longMessageIsReportedAndLinkStays) {
    run_zmq();
}
#endif

TEST(MessageDropped_posix_tcp_announcedLengthIsReported) {
    run_tcp(E3LinkLayer::POSIX);
}

TEST(MessageDropped_uring_tcp_announcedLengthIsReported) {
    if (!libe3_test::uring_runs_here()) return;
    run_tcp(E3LinkLayer::URING);
}

TEST(MessageDropped_capi_posix_tcp_announcedLengthIsReported) {
    run_c_api();
}

int main() {
    return RUN_ALL_TESTS();
}
