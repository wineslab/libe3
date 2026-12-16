/**
 * @file test_dapp_id_hold.cpp
 * @brief A RAN holds the id of a dApp that went away before it gives the id to another dApp.
 *
 * A real RAN and real dApps over POSIX IPC. Properties verified:
 *   (1) with the default hold (60 s), a dApp that sets up after another dApp
 *       released gets a new id, not the released one;
 *   (2) with dapp_id_hold_s 0, it gets the released id at once;
 *   (3) a RAN made through the C API applies dapp_id_hold_s only with the flag
 *       set_dapp_id_hold, so a zeroed e3_config_t keeps the default.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "libe3/libe3.hpp"
#include "libe3/c_api.h"
#include "libe3/e3_agent.hpp"
#include "libe3/types.hpp"

#include <atomic>
#include <chrono>
#include <functional>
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
    oss << "ipc:///tmp/dapps/idhold_test_" << getpid() << "_" << seq.fetch_add(1) << "_" << tag;
    return oss.str();
}

#if defined(LIBE3_ENABLE_JSON)
constexpr int C_ENCODING = 1;
constexpr EncodingFormat ENCODING = EncodingFormat::JSON;
#else
constexpr int C_ENCODING = 0;
constexpr EncodingFormat ENCODING = EncodingFormat::ASN1;
#endif

struct Endpoints {
    std::string setup = unique_ipc("setup");
    std::string sub = unique_ipc("sub");
    std::string pub = unique_ipc("pub");
};

E3Config make_config(E3Role role, const Endpoints& ep) {
    E3Config c;
    c.role                = role;
    c.link_layer          = E3LinkLayer::POSIX;
    c.transport_layer     = E3TransportLayer::IPC;
    c.setup_endpoint      = ep.setup;
    c.subscriber_endpoint = ep.sub;
    c.publisher_endpoint  = ep.pub;
    c.encoding            = ENCODING;
    c.log_level           = 0;
    c.ran_identifier      = "idhold-test";
    c.dapp_name           = "IdHoldDApp";
    c.dapp_version        = "1.0.0";
    c.reconnect_interval_ms = 0;
    return c;
}

bool wait_until(const std::function<bool()>& pred, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (pred()) return true;
        std::this_thread::sleep_for(20ms);
    }
    return pred();
}

/// Sets a dApp up and returns its id, or nothing if setup failed.
std::optional<uint32_t> set_up(E3Agent& dapp) {
    if (dapp.start() != ErrorCode::SUCCESS) return std::nullopt;
    if (dapp.wait_for_setup(15000ms) != ErrorCode::SUCCESS) return std::nullopt;
    return dapp.dapp_id();
}

/**
 * One dApp sets up and releases, then a second one sets up. Returns the ids of
 * both, or {0, 0} if a step failed. `dapp_count` reads the RAN's count of dApps.
 */
std::pair<uint32_t, uint32_t> release_then_set_up(const Endpoints& ep,
                                                  const std::function<size_t()>& dapp_count) {
    E3Agent first(make_config(E3Role::DAPP, ep));
    const auto first_id = set_up(first);
    if (!first_id) return {0, 0};
    if (first.release() != ErrorCode::SUCCESS) return {0, 0};
    if (!wait_until([&] { return dapp_count() == 0u; }, 10000ms)) return {0, 0};
    first.stop();

    E3Agent second(make_config(E3Role::DAPP, ep));
    const auto second_id = set_up(second);
    second.stop();
    if (!second_id) return {0, 0};
    return {*first_id, *second_id};
}

/// A RAN made from C, started. `set_flag` and `hold_s` go to set_dapp_id_hold and dapp_id_hold_s.
struct CRan {
    CRan(const Endpoints& ep, int set_flag, uint32_t hold_s) {
        e3_config_t cfg{};
        cfg.ran_identifier = "capi-idhold-test";
        cfg.link_layer = 1;       // POSIX
        cfg.transport_layer = 2;  // IPC
        cfg.setup_endpoint = ep.setup.c_str();
        cfg.subscriber_endpoint = ep.sub.c_str();
        cfg.publisher_endpoint = ep.pub.c_str();
        cfg.encoding = C_ENCODING;
        cfg.log_level = 0;
        cfg.set_dapp_id_hold = set_flag;
        cfg.dapp_id_hold_s = hold_s;
        agent = e3_agent_create_with_config(&cfg);
        ok = agent && e3_agent_init(agent) == 0 && e3_agent_start(agent) == 0;
        std::this_thread::sleep_for(100ms);
    }
    ~CRan() {
        if (agent) {
            e3_agent_stop(agent);
            e3_agent_destroy(agent);
        }
    }
    e3_agent_handle_t* agent{nullptr};
    bool ok{false};
};

}  // namespace

TEST(DAppIdHold_byDefaultAReleasedIdIsNotGivenToTheNextDApp) {
    mkdir("/tmp/dapps", 0777);  // EEXIST is fine
    const Endpoints ep;
    E3Agent ran(make_config(E3Role::RAN, ep));
    ASSERT_EQ(static_cast<int>(ran.start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(100ms);

    const auto [first, second] = release_then_set_up(ep, [&] { return ran.dapp_count(); });
    ASSERT_EQ(first, 1u);
    ASSERT_EQ(second, 2u);
    ran.stop();
}

TEST(DAppIdHold_aHoldOfZeroGivesTheReleasedIdToTheNextDApp) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    E3Config c = make_config(E3Role::RAN, ep);
    c.dapp_id_hold_s = 0;
    E3Agent ran(c);
    ASSERT_EQ(static_cast<int>(ran.start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(100ms);

    const auto [first, second] = release_then_set_up(ep, [&] { return ran.dapp_count(); });
    ASSERT_EQ(first, 1u);
    ASSERT_EQ(second, 1u);
    ran.stop();
}

TEST(DAppIdHold_aHoldSetFromCIsApplied) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    CRan ran(ep, 1, 0);
    ASSERT_TRUE(ran.ok);

    const auto [first, second] =
        release_then_set_up(ep, [&] { return e3_agent_dapp_count(ran.agent); });
    ASSERT_EQ(first, 1u);
    ASSERT_EQ(second, 1u);
}

TEST(DAppIdHold_aHoldFromCWithoutTheFlagIsIgnored) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    CRan ran(ep, 0, 0);  // would reuse the id at once if it were applied
    ASSERT_TRUE(ran.ok);

    const auto [first, second] =
        release_then_set_up(ep, [&] { return e3_agent_dapp_count(ran.agent); });
    ASSERT_EQ(first, 1u);
    ASSERT_EQ(second, 2u);
}

int main() {
    return RUN_ALL_TESTS();
}
