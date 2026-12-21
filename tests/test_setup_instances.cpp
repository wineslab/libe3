/**
 * @file test_setup_instances.cpp
 * @brief dAppInstance and ranInstance in the setup procedure (issue #187).
 *
 * A dApp presents a dAppInstance at every setup, and a RAN puts a ranInstance in a
 * positive setup response. The ranInstance changes when the RAN restarts, so that a
 * dApp can tell a restart from a link that was only interrupted.
 *
 * Against a raw ZeroMQ peer standing in for the RAN, which records each setup
 * request and answers with a ranInstance chosen by the test:
 *   (1) every setup request of a dApp carries the same dAppInstance, also after
 *       stop() and start();
 *   (2) another dApp presents another dAppInstance;
 *   (3) the same ranInstance again calls no restart handler; a different one calls
 *       it once, with the previous and the new value, before the setup response handler;
 *   (4) a setup response without a ranInstance calls nothing, and the next one is
 *       compared with nothing.
 *
 * Against a real RAN E3Agent, for ZMQ and for the POSIX and io_uring links over IPC:
 *   (5) a positive setup response carries a ranInstance;
 *   (6) when the RAN stops and starts again, the dApp registers again by itself and
 *       its restart handler is called once, with the ranInstance of each start.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "link_under_test.hpp"
#include "libe3/libe3.hpp"
#include "libe3/e3_agent.hpp"
#include "libe3/e3_encoder.hpp"
#include "libe3/types.hpp"

#if LIBE3_HAS_ZMQ
#include <zmq.h>
#endif

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <memory>
#include <mutex>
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

std::atomic<int> g_seq{0};

std::string unique_ipc(const char* tag) {
    std::ostringstream oss;
    oss << "ipc:///tmp/dapps/instances_test_" << getpid() << "_" << g_seq.fetch_add(1) << "_" << tag;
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

E3Config make_config(E3Role role, E3LinkLayer link, const Endpoints& ep) {
    E3Config c;
    c.role                = role;
    c.link_layer          = link;
    c.transport_layer     = E3TransportLayer::IPC;
    c.setup_endpoint      = ep.setup;
    c.subscriber_endpoint = ep.sub;
    c.publisher_endpoint  = ep.pub;
    c.encoding            = pick_encoding();
    c.log_level           = 0;
    c.ran_identifier      = "instances-test";
    c.dapp_name           = "InstancesDApp";
    c.dapp_version        = "1.0.0";
    c.reconnect_interval_ms = 0;
    return c;
}

E3Instance instance_of(uint8_t fill) {
    E3Instance id{};
    id.fill(fill);
    return id;
}

/// What the dApp's handlers saw, in order: "restart" or "setup".
struct HandlerLog {
    std::mutex mu;
    std::condition_variable cv;
    std::vector<std::string> order;
    std::vector<std::pair<E3Instance, E3Instance>> restarts;
    std::vector<std::optional<E3Instance>> setups;

    void attach(E3Agent& dapp) {
        dapp.set_ran_restart_handler([this](const E3Instance& previous, const E3Instance& current) {
            std::lock_guard<std::mutex> lk(mu);
            order.push_back("restart");
            restarts.emplace_back(previous, current);
            cv.notify_all();
        });
        dapp.set_setup_response_handler([this](const SetupResponse& resp) {
            std::lock_guard<std::mutex> lk(mu);
            order.push_back("setup");
            setups.push_back(resp.ran_instance);
            cv.notify_all();
        });
    }
    bool wait_setups(size_t n, std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lk(mu);
        return cv.wait_for(lk, timeout, [&] { return setups.size() >= n; });
    }
};

#if LIBE3_HAS_ZMQ
/// A raw ZMQ REP standing in for the RAN's setup endpoint. It answers each setup
/// request with the next ranInstance of `answers` (nullopt sends none) and records
/// the dAppInstance of each request.
struct RawSetupRan {
    void* ctx = nullptr;
    void* rep = nullptr;
    void* pub = nullptr;
    std::thread thread;
    std::atomic<bool> stop{false};
    std::unique_ptr<E3Encoder> encoder;
    std::vector<std::optional<E3Instance>> answers;
    std::mutex mu;
    std::vector<std::optional<E3Instance>> presented;

    RawSetupRan(const Endpoints& ep, std::vector<std::optional<E3Instance>> ran_instances)
        : encoder(create_encoder(pick_encoding())), answers(std::move(ran_instances)) {
        ctx = zmq_ctx_new();
        rep = zmq_socket(ctx, ZMQ_REP);
        pub = zmq_socket(ctx, ZMQ_PUB);
        int zero = 0, rcv_timeout = 100;
        zmq_setsockopt(rep, ZMQ_LINGER, &zero, sizeof(zero));
        zmq_setsockopt(pub, ZMQ_LINGER, &zero, sizeof(zero));
        zmq_setsockopt(rep, ZMQ_RCVTIMEO, &rcv_timeout, sizeof(rcv_timeout));
        zmq_bind(rep, ep.setup.c_str());
        zmq_bind(pub, ep.pub.c_str());
        thread = std::thread([this]() {
            size_t answered = 0;
            uint8_t buf[4096];
            while (!stop.load()) {
                const int n = zmq_recv(rep, buf, sizeof(buf), 0);
                if (n <= 0) continue;
                auto req = encoder->decode(buf, static_cast<size_t>(n));
                std::optional<E3Instance> instance;
                uint32_t request_id = 1;
                if (req && req->type == PduType::SETUP_REQUEST) {
                    request_id = req->message_id;
                    std::lock_guard<std::mutex> lk(mu);
                    presented.push_back(std::get<SetupRequest>(req->choice).dapp_instance);
                }
                if (answered < answers.size()) instance = answers[answered];
                ++answered;
                auto resp = encoder->encode_setup_response(
                    static_cast<uint32_t>(100 + answered), request_id, ResponseCode::POSITIVE,
                    std::string("1.0.0"), 7u, "raw-ran", std::nullopt, std::nullopt, std::nullopt, instance);
                if (resp) zmq_send(rep, resp->buffer.data(), resp->buffer.size(), 0);
            }
        });
    }
    ~RawSetupRan() {
        stop.store(true);
        if (thread.joinable()) thread.join();
        zmq_close(rep);
        zmq_close(pub);
        zmq_ctx_destroy(ctx);
    }
    std::vector<std::optional<E3Instance>> requests() {
        std::lock_guard<std::mutex> lk(mu);
        return presented;
    }
};

/// Start the dApp, or stop and start it again, and wait for its next setup response.
void set_up(E3Agent& dapp, HandlerLog& log, size_t setups) {
    if (setups > 1) dapp.stop();
    ASSERT_EQ(static_cast<int>(dapp.start()), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_EQ(static_cast<int>(dapp.wait_for_setup(5000ms)), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_TRUE(log.wait_setups(setups, 2000ms));
}
#endif

}  // namespace

#if LIBE3_HAS_ZMQ
TEST(SetupInstances_dapp_presents_one_instance_and_reports_a_new_ran_instance) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    const E3Instance a = instance_of(0xa1);
    const E3Instance b = instance_of(0xb2);
    RawSetupRan ran(ep, {a, a, b, std::nullopt, a});

    HandlerLog log;
    E3Agent dapp(make_config(E3Role::DAPP, E3LinkLayer::ZMQ, ep));
    log.attach(dapp);
    for (size_t setup = 1; setup <= 5; ++setup) {
        set_up(dapp, log, setup);
    }
    dapp.stop();

    // (1) Five setups, one dAppInstance.
    const auto presented = ran.requests();
    ASSERT_EQ(presented.size(), static_cast<size_t>(5));
    ASSERT_TRUE(presented[0].has_value());
    for (const auto& instance : presented) {
        ASSERT_TRUE(instance == presented[0]);
    }

    // (3) a -> a: nothing; a -> b: one call, before the setup response.
    // (4) b -> none: nothing; none -> a: nothing.
    std::lock_guard<std::mutex> lk(log.mu);
    ASSERT_EQ(log.restarts.size(), static_cast<size_t>(1));
    ASSERT_TRUE(log.restarts[0].first == a);
    ASSERT_TRUE(log.restarts[0].second == b);
    const std::vector<std::string> expected = {"setup", "setup", "restart", "setup", "setup", "setup"};
    ASSERT_TRUE(log.order == expected);
}

TEST(SetupInstances_two_dapps_present_two_instances) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    RawSetupRan ran(ep, {});

    HandlerLog log1, log2;
    E3Agent first(make_config(E3Role::DAPP, E3LinkLayer::ZMQ, ep));
    E3Agent second(make_config(E3Role::DAPP, E3LinkLayer::ZMQ, ep));
    log1.attach(first);
    log2.attach(second);
    set_up(first, log1, 1);
    set_up(second, log2, 1);
    first.stop();
    second.stop();

    // (2) Same name, same process, two identities.
    const auto presented = ran.requests();
    ASSERT_EQ(presented.size(), static_cast<size_t>(2));
    ASSERT_TRUE(presented[0].has_value());
    ASSERT_TRUE(presented[1].has_value());
    ASSERT_FALSE(presented[0] == presented[1]);
}
#endif

namespace {

void run_ran_restart(E3LinkLayer link) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    E3Agent ran(make_config(E3Role::RAN, link, ep));
    ASSERT_EQ(static_cast<int>(ran.start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(100ms);

    auto cfg = make_config(E3Role::DAPP, link, ep);
    cfg.reconnect_interval_ms = 200;  // registers again by itself
    HandlerLog log;
    E3Agent dapp(std::move(cfg));
    log.attach(dapp);
    ASSERT_EQ(static_cast<int>(dapp.start()), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_EQ(static_cast<int>(dapp.wait_for_setup(10000ms)), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_TRUE(log.wait_setups(1, 2000ms));
    // On ZMQ a dApp's subscription to the RAN's publisher takes effect a little after its
    // setup, and the RAN's release would be lost before that.
    if (link == E3LinkLayer::ZMQ) std::this_thread::sleep_for(300ms);

    // (6) The RAN stops (and releases the dApp), then starts again.
    ran.stop();
    std::this_thread::sleep_for(300ms);
    ASSERT_EQ(static_cast<int>(ran.start()), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_TRUE(log.wait_setups(2, 15000ms));
    dapp.stop();
    ran.stop();

    std::lock_guard<std::mutex> lk(log.mu);
    // (5) Each positive response carries one.
    ASSERT_TRUE(log.setups[0].has_value());
    ASSERT_TRUE(log.setups[1].has_value());
    ASSERT_FALSE(log.setups[0] == log.setups[1]);
    ASSERT_EQ(log.restarts.size(), static_cast<size_t>(1));
    ASSERT_TRUE(log.restarts[0].first == *log.setups[0]);
    ASSERT_TRUE(log.restarts[0].second == *log.setups[1]);
}

}  // namespace

#if LIBE3_HAS_ZMQ
TEST(SetupInstances_zmq_ran_restart_is_reported) { run_ran_restart(E3LinkLayer::ZMQ); }
#endif

TEST(SetupInstances_posix_ran_restart_is_reported) { run_ran_restart(E3LinkLayer::POSIX); }

TEST(SetupInstances_uring_ran_restart_is_reported) {
    if (!libe3_test::uring_runs_here()) return;
    run_ran_restart(E3LinkLayer::URING);
}

int main() {
    return RUN_ALL_TESTS();
}
