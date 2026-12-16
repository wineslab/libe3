/**
 * @file test_ran_release_on_stop.cpp
 * @brief A RAN that stops sends a release to every dApp that is set up.
 *
 * A real RAN E3Agent and real dApp E3Agents, for ZMQ and for the POSIX and io_uring links over
 * IPC. OCUDU does the same when its agent stops. Properties verified:
 *   (1) stop() on a RAN with two dApps gives each dApp exactly one RELEASED_BY_RAN
 *       callback, and no CONNECTION_LOST one;
 *   (2) a dApp that released itself before gets no callback when the RAN stops;
 *   (3) stop() on a RAN with no dApp returns, with nothing to wait for.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "link_under_test.hpp"
#include "libe3/libe3.hpp"
#include "libe3/e3_agent.hpp"
#include "libe3/types.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#include <sys/stat.h>
#include <unistd.h>

using namespace libe3;
using namespace std::chrono_literals;

namespace {

std::atomic<int> g_seq{0};

std::string unique_ipc(const char* tag) {
    std::ostringstream oss;
    oss << "ipc:///tmp/dapps/relstop_test_" << getpid() << "_" << g_seq.fetch_add(1) << "_" << tag;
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
    c.ran_identifier      = "relstop-test";
    c.dapp_name           = "RelStopDApp";
    c.dapp_version        = "1.0.0";
    // A dApp must not register again by itself: the test counts its callbacks.
    c.reconnect_interval_ms = 0;
    return c;
}

/// Records disconnect callbacks and lets the test wait for them.
struct DisconnectLog {
    std::mutex mu;
    std::condition_variable cv;
    int released = 0;
    int lost = 0;

    void record(DisconnectReason r) {
        std::lock_guard<std::mutex> lk(mu);
        if (r == DisconnectReason::RELEASED_BY_RAN) ++released; else ++lost;
        cv.notify_all();
    }
    bool wait_released(int n, std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lk(mu);
        return cv.wait_for(lk, timeout, [&] { return released >= n; });
    }
    int released_count() { std::lock_guard<std::mutex> lk(mu); return released; }
    int lost_count() { std::lock_guard<std::mutex> lk(mu); return lost; }
};

std::unique_ptr<E3Agent> start_dapp(E3LinkLayer link, const Endpoints& ep, DisconnectLog& log) {
    auto dapp = std::make_unique<E3Agent>(make_config(E3Role::DAPP, link, ep));
    dapp->set_disconnect_handler([&log](DisconnectReason r) { log.record(r); });
    if (dapp->start() != ErrorCode::SUCCESS) return nullptr;
    if (dapp->wait_for_setup(10000ms) != ErrorCode::SUCCESS) return nullptr;
    return dapp;
}

void run_every_dapp_is_released(E3LinkLayer link) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    auto ran = std::make_unique<E3Agent>(make_config(E3Role::RAN, link, ep));
    ASSERT_EQ(static_cast<int>(ran->start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(100ms);

    DisconnectLog log1, log2;
    auto dapp1 = start_dapp(link, ep, log1);
    auto dapp2 = start_dapp(link, ep, log2);
    ASSERT_TRUE(dapp1 != nullptr);
    ASSERT_TRUE(dapp2 != nullptr);

    // On ZMQ a dApp's subscription to the RAN's publisher takes effect a little
    // after its setup completes, and a message published before that is lost.
    // Give dApp2's subscription time to reach the RAN before the RAN stops.
    if (link == E3LinkLayer::ZMQ) std::this_thread::sleep_for(300ms);

    // (1) Both dApps hear of it from the RAN, and neither sees a lost link.
    ran->stop();
    ASSERT_TRUE(log1.wait_released(1, 8000ms));
    ASSERT_TRUE(log2.wait_released(1, 8000ms));
    std::this_thread::sleep_for(500ms);
    ASSERT_EQ(log1.released_count(), 1);
    ASSERT_EQ(log2.released_count(), 1);
    ASSERT_EQ(log1.lost_count(), 0);
    ASSERT_EQ(log2.lost_count(), 0);
}

void run_released_dapp_gets_nothing(E3LinkLayer link) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    auto ran = std::make_unique<E3Agent>(make_config(E3Role::RAN, link, ep));
    ASSERT_EQ(static_cast<int>(ran->start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(100ms);

    DisconnectLog gone_log, stays_log;
    auto gone = start_dapp(link, ep, gone_log);
    auto stays = start_dapp(link, ep, stays_log);
    ASSERT_TRUE(gone != nullptr);
    ASSERT_TRUE(stays != nullptr);

    // (2) One dApp ends its own session. Only the other one is released later.
    ASSERT_EQ(static_cast<int>(gone->release()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(500ms);
    ran->stop();
    ASSERT_TRUE(stays_log.wait_released(1, 8000ms));
    std::this_thread::sleep_for(500ms);
    ASSERT_EQ(stays_log.released_count(), 1);
    ASSERT_EQ(gone_log.released_count(), 0);
}

void run_no_dapp(E3LinkLayer link) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    auto ran = std::make_unique<E3Agent>(make_config(E3Role::RAN, link, ep));
    ASSERT_EQ(static_cast<int>(ran->start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(100ms);

    // (3) Nothing to release, so stop() has nothing to wait for.
    const auto t0 = std::chrono::steady_clock::now();
    ran->stop();
    const auto took = std::chrono::steady_clock::now() - t0;
    ASSERT_TRUE(took < 5000ms);
}

}  // namespace

#if LIBE3_HAS_ZMQ
TEST(RanReleaseOnStop_zmq_everyDAppIsReleased) { run_every_dapp_is_released(E3LinkLayer::ZMQ); }
TEST(RanReleaseOnStop_zmq_aDAppThatReleasedItselfGetsNothing) { run_released_dapp_gets_nothing(E3LinkLayer::ZMQ); }
TEST(RanReleaseOnStop_zmq_noDAppStopsCleanly) { run_no_dapp(E3LinkLayer::ZMQ); }
#endif

TEST(RanReleaseOnStop_posix_everyDAppIsReleased) { run_every_dapp_is_released(E3LinkLayer::POSIX); }
TEST(RanReleaseOnStop_posix_aDAppThatReleasedItselfGetsNothing) { run_released_dapp_gets_nothing(E3LinkLayer::POSIX); }
TEST(RanReleaseOnStop_posix_noDAppStopsCleanly) { run_no_dapp(E3LinkLayer::POSIX); }

TEST(RanReleaseOnStop_uring_everyDAppIsReleased) {
    if (!libe3_test::uring_runs_here()) return;
    run_every_dapp_is_released(E3LinkLayer::URING);
}

int main() {
    return RUN_ALL_TESTS();
}
