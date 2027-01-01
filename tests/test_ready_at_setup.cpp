/**
 * @file test_ready_at_setup.cpp
 * @brief A dApp can subscribe from its setup response handler.
 *
 * This program replaces pthread_create(). `create_delay` makes the thread that
 * calls start() pause after each thread it makes, so everything a new thread
 * does at once comes before the end of start(). `creates_left` lets the n-th
 * creation fail. Properties verified:
 *   (1) the setup response handler finds the agent running and its subscribe()
 *       is accepted, at the first start and after libe3's own reconnect;
 *   (2) stop() during such a start ends it, and the agent is not running;
 *   (3) when start() cannot make one of its threads it throws, the agent does
 *       not say that it runs, and stop() returns.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "libe3/libe3.hpp"
#include "libe3/e3_agent.hpp"
#include "libe3/types.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <system_error>
#include <thread>

#include <dlfcn.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace libe3;
using namespace std::chrono_literals;

namespace {
std::atomic<int> create_delay_ms{0};
std::atomic<int> creates_left{-1};   // -1: no creation fails
}  // namespace

extern "C" int pthread_create(pthread_t* thread, const pthread_attr_t* attr, void* (*body)(void*), void* arg) {
    using Create = int (*)(pthread_t*, const pthread_attr_t*, void* (*)(void*), void*);
    static const Create next = reinterpret_cast<Create>(dlsym(RTLD_NEXT, "pthread_create"));
    if (creates_left.load() >= 0 && creates_left.fetch_sub(1) == 0) {
        return EAGAIN;
    }
    const int rc = next(thread, attr, body, arg);
    std::this_thread::sleep_for(std::chrono::milliseconds(create_delay_ms.load()));
    return rc;
}

namespace {

constexpr uint32_t RF = 100;

class IdleSM : public ServiceModel {
public:
    std::string name() const override { return "IdleSM"; }
    uint32_t version() const override { return 1; }
    uint32_t ran_function_id() const override { return RF; }
    std::vector<uint32_t> telemetry_ids() const override { return {1}; }
    std::vector<uint32_t> control_ids() const override { return {}; }
    // The JSON encoder carries ranFunctionData as a JSON value, so it must be one.
    std::vector<uint8_t> ran_function_data() const override { return {'{', '}'}; }
    ErrorCode init() override { return ErrorCode::SUCCESS; }
    void destroy() override { running_ = false; }
    ErrorCode start() override { running_ = true; return ErrorCode::SUCCESS; }
    void stop() override { running_ = false; }
    bool is_running() const override { return running_; }
    ErrorCode handle_control_action(uint32_t, const DAppControlAction&) override {
        return ErrorCode::SUCCESS;
    }

private:
    std::atomic<bool> running_{false};
};

bool wait_until(const std::function<bool()>& pred, std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (pred()) return true;
        std::this_thread::sleep_for(20ms);
    }
    return pred();
}

E3Config make_config(E3Role role, uint32_t reconnect_ms) {
    mkdir("/tmp/dapps", 0777);  // EEXIST is fine
    const std::string base = "ipc:///tmp/dapps/ready_test_" + std::to_string(getpid());
    E3Config c;
    c.role                = role;
    c.link_layer          = E3LinkLayer::POSIX;
    c.transport_layer     = E3TransportLayer::IPC;
    c.setup_endpoint      = base + "_setup";
    c.subscriber_endpoint = base + "_sub";
    c.publisher_endpoint  = base + "_pub";
#if defined(LIBE3_ENABLE_JSON)
    c.encoding            = EncodingFormat::JSON;
#else
    c.encoding            = EncodingFormat::ASN1;
#endif
    c.log_level           = 0;
    c.ran_identifier      = "ready-test";
    c.dapp_name           = "ReadyDApp";
    c.dapp_version        = "1.0.0";
    c.reconnect_interval_ms = reconnect_ms;
    return c;
}

std::unique_ptr<E3Agent> start_ran() {
    auto ran = std::make_unique<E3Agent>(make_config(E3Role::RAN, 0));
    ran->register_sm(std::make_unique<IdleSM>());
    if (ran->start() != ErrorCode::SUCCESS) return nullptr;
    return ran;
}

struct Delay {
    explicit Delay(int ms) { create_delay_ms = ms; }
    ~Delay() { create_delay_ms = 0; }
};

}  // namespace

TEST(ReadyAtSetup_theSetupHandlerCanSubscribe) {
    auto ran = start_ran();
    ASSERT_TRUE(ran != nullptr);

    E3Agent dapp(make_config(E3Role::DAPP, 200));
    std::atomic<int> setups{0}, running{0}, accepted{0};
    dapp.set_setup_response_handler([&](const SetupResponse&) {
        if (dapp.is_running()) ++running;
        if (dapp.subscribe(RF, {1}, {}) == ErrorCode::SUCCESS) ++accepted;
        ++setups;
    });
    const Delay delay(100);
    ASSERT_EQ(static_cast<int>(dapp.start()), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_TRUE(wait_until([&] { return setups.load() == 1; }, 10000ms));
    ASSERT_EQ(running.load(), 1);
    ASSERT_EQ(accepted.load(), 1);
    ASSERT_TRUE(wait_until([&] { return ran->subscription_count() == 1u; }, 10000ms));

    ran->stop();
    ran = start_ran();
    ASSERT_TRUE(ran != nullptr);
    ASSERT_TRUE(wait_until([&] { return setups.load() == 2; }, 20000ms));
    ASSERT_EQ(running.load(), 2);
    ASSERT_EQ(accepted.load(), 2);
    ASSERT_TRUE(wait_until([&] { return ran->subscription_count() == 1u; }, 10000ms));

    dapp.stop();
    ran->stop();
}

TEST(ReadyAtSetup_stopDuringAStart) {
    auto ran = start_ran();
    ASSERT_TRUE(ran != nullptr);
    for (int ms = 0; ms <= 600; ms += 150) {
        E3Agent dapp(make_config(E3Role::DAPP, 0));
        dapp.init();
        std::atomic<bool> started{false};
        const Delay delay(100);
        std::thread starter([&] {
            dapp.start();
            started = true;
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(ms));
        dapp.stop();
        starter.join();
        ASSERT_TRUE(started.load());
        dapp.stop();   // for a start() that came after the first stop()
        ASSERT_FALSE(dapp.is_running());
    }
    ran->stop();
}

TEST(ReadyAtSetup_aThreadThatCannotBeMade) {
    auto ran = start_ran();
    ASSERT_TRUE(ran != nullptr);
    int failures = 0;
    for (int n = 0;; ++n) {
        E3Agent dapp(make_config(E3Role::DAPP, 0));
        bool threw = false;
        creates_left = n;
        try {
            dapp.start();
        } catch (const std::system_error&) {
            threw = true;
        }
        creates_left = -1;
        if (!threw) {
            ASSERT_TRUE(dapp.is_running());
            dapp.stop();
            break;
        }
        ++failures;
        ASSERT_FALSE(dapp.is_running());
        dapp.stop();
        ASSERT_FALSE(dapp.is_running());
    }
    ASSERT_GE(failures, 4);   // setup, inbound, outbound and expiry
    ran->stop();
}

int main() {
    return RUN_ALL_TESTS();
}
