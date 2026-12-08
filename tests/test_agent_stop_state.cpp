/**
 * @file test_agent_stop_state.cpp
 * @brief state() reads Stopped after stop(), and start() restarts from it.
 *
 * Before, stop() ended in Initialized: AgentState::STOPPED was declared, had a
 * string and a C API integer, and nothing assigned it. Properties verified
 * against a real RAN E3Agent, over ZMQ, POSIX and io_uring IPC:
 *   (1) init, start, stop, stop, init, start, stop read Initialized, Running,
 *       Stopped, Stopped, Stopped (init refused), Running, Stopped;
 *   (2) init, stop, start, with no start before the stop, gives a RAN that
 *       works: a dApp sets up against it and gets the answer to its subscription;
 *   (3) the destructor of a stopped agent does not run the shutdown again, so it
 *       leaves the Service Models of another agent in the process alone;
 *   (4) e3_agent_get_state() returns 6 after e3_agent_stop();
 *   (5) a start() that failed leaves Error, a second start() is refused, and stop() then
 *       start() works, which is the way out the start() documentation names;
 *   (6) stop() leaves a RAN with no dApp registrations and no subscriptions: after a
 *       restart a new dApp gets id 1 and, as the first subscriber, starts the Service Model.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "link_under_test.hpp"
#include "libe3/libe3.hpp"
#include "libe3/c_api.h"
#include "libe3/e3_agent.hpp"
#include "libe3/types.hpp"

#include <atomic>
#include <chrono>
#include <memory>
#include <sstream>
#include <string>
#include <thread>

#include <sys/stat.h>
#include <unistd.h>

using namespace libe3;
using namespace std::chrono_literals;

namespace {

constexpr uint32_t RF = 100;

/// The IPC endpoints live in /tmp/dapps. EEXIST is fine.
void ensure_ipc_dir() { mkdir("/tmp/dapps", 0777); }

std::string unique_ipc(const char* tag) {
    static std::atomic<int> seq{0};
    std::ostringstream oss;
    oss << "ipc:///tmp/dapps/stopstate_test_" << getpid() << "_" << seq.fetch_add(1) << "_" << tag;
    return oss.str();
}

#if defined(LIBE3_ENABLE_JSON)
constexpr int C_ENCODING = 1;
constexpr EncodingFormat CPP_ENCODING = EncodingFormat::JSON;
#else
constexpr int C_ENCODING = 0;
constexpr EncodingFormat CPP_ENCODING = EncodingFormat::ASN1;
#endif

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
    c.encoding            = CPP_ENCODING;
    c.log_level           = 0;
    c.ran_identifier      = "stopstate-test";
    c.dapp_name           = "StopStateDApp";
    c.dapp_version        = "1.0.0";
    c.reconnect_interval_ms = 0;
    return c;
}

int code(ErrorCode e) { return static_cast<int>(e); }

const char* link_tag(E3LinkLayer link) {
    return link == E3LinkLayer::ZMQ ? "zmq" : "posix";
}

/// A Service Model that only has to be registered.
class ListedSM : public ServiceModel {
public:
    std::string name() const override { return "ListedSM"; }
    uint32_t version() const override { return 1; }
    uint32_t ran_function_id() const override { return RF; }
    std::vector<uint32_t> telemetry_ids() const override { return {1}; }
    std::vector<uint32_t> control_ids() const override { return {10}; }
    // Non-empty, and a JSON value: the JSON encoder carries ranFunctionData as one.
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
    bool running_ = false;
};

class CountingSM : public ListedSM {
public:
    ErrorCode start() override { ++starts; return ListedSM::start(); }
    std::atomic<int>* counter() { return &starts; }
    std::atomic<int> starts{0};
};

void run_state_sequence(E3LinkLayer link) {
    ensure_ipc_dir();
    const Endpoints ep;
    E3Agent ran(make_config(E3Role::RAN, link, ep));
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Uninitialized");

    ASSERT_EQ(code(ran.init()), code(ErrorCode::SUCCESS));
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Initialized");

    ASSERT_EQ(code(ran.start()), code(ErrorCode::SUCCESS));
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Running");
    ASSERT_TRUE(ran.is_running());

    ran.stop();
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Stopped");
    ASSERT_FALSE(ran.is_running());

    // The destructor stops once more; so does a caller that stops twice.
    ran.stop();
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Stopped");

    // A stopped agent is still initialized: init() does not run again.
    ASSERT_EQ(code(ran.init()), code(ErrorCode::ALREADY_INITIALIZED));
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Stopped");

    ASSERT_EQ(code(ran.start()), code(ErrorCode::SUCCESS));
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Running");

    ran.stop();
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Stopped");
}

void run_init_stop_start(E3LinkLayer link) {
    ensure_ipc_dir();
    const Endpoints ep;

    // Stopped before it ever started: its connector is disposed and its queues are shut down.
    E3Agent ran(make_config(E3Role::RAN, link, ep));
    ASSERT_EQ(code(ran.init()), code(ErrorCode::SUCCESS));
    ran.stop();
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Stopped");

    // stop() clears the Service Model registry, so the SM is registered after it.
    ASSERT_EQ(code(ran.register_sm(std::make_unique<ListedSM>())), code(ErrorCode::SUCCESS));
    ASSERT_EQ(code(ran.start()), code(ErrorCode::SUCCESS));
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Running");
    std::this_thread::sleep_for(100ms);

    // Reading Running is not enough, and neither is registering: the RAN has to answer. Its
    // answers go through the outbound queue, which stop() shut down.
    E3Agent dapp(make_config(E3Role::DAPP, link, ep));
    std::atomic<int> answers{0};
    dapp.set_subscription_response_handler([&](const SubscriptionResponse&) { ++answers; });
    ASSERT_EQ(code(dapp.start()), code(ErrorCode::SUCCESS));
    ASSERT_EQ(code(dapp.wait_for_setup(5000ms)), code(ErrorCode::SUCCESS));
    ASSERT_TRUE(dapp.dapp_id().has_value());
    ASSERT_EQ(code(dapp.subscribe(RF, {1}, {10})), code(ErrorCode::SUCCESS));
    for (int i = 0; i < 100 && answers.load() == 0; ++i) std::this_thread::sleep_for(50ms);
    ASSERT_EQ(answers.load(), 1);

    dapp.stop();
    ASSERT_STREQ(agent_state_to_string(dapp.state()), "Stopped");
    ran.stop();
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Stopped");
}

void run_destructor_leaves_other_sms(E3LinkLayer link) {
    ensure_ipc_dir();
    const Endpoints ep_a;
    const Endpoints ep_b;

    auto a = std::make_unique<E3Agent>(make_config(E3Role::RAN, link, ep_a));
    ASSERT_EQ(code(a->start()), code(ErrorCode::SUCCESS));
    a->stop();
    ASSERT_STREQ(agent_state_to_string(a->state()), "Stopped");

    // The registry is process-wide. B registers after A stopped.
    E3Agent b(make_config(E3Role::RAN, link, ep_b));
    ASSERT_EQ(code(b.register_sm(std::make_unique<ListedSM>())), code(ErrorCode::SUCCESS));
    ASSERT_EQ(b.get_available_ran_functions().size(), 1u);

    // A stopped agent has nothing left to shut down, so destroying it removes nothing of B's.
    a.reset();
    ASSERT_EQ(b.get_available_ran_functions().size(), 1u);
}

void run_restart_forgets_dapps(E3LinkLayer link) {
    ensure_ipc_dir();
    const Endpoints ep;
    E3Agent ran(make_config(E3Role::RAN, link, ep));
    ASSERT_EQ(code(ran.register_sm(std::make_unique<ListedSM>())), code(ErrorCode::SUCCESS));
    ASSERT_EQ(code(ran.start()), code(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(100ms);

    E3Agent dapp1(make_config(E3Role::DAPP, link, ep));
    std::atomic<int> answers1{0};
    dapp1.set_subscription_response_handler([&](const SubscriptionResponse&) { ++answers1; });
    ASSERT_EQ(code(dapp1.start()), code(ErrorCode::SUCCESS));
    ASSERT_EQ(code(dapp1.wait_for_setup(5000ms)), code(ErrorCode::SUCCESS));
    ASSERT_EQ(code(dapp1.subscribe(RF, {1}, {10})), code(ErrorCode::SUCCESS));
    for (int i = 0; i < 100 && answers1.load() == 0; ++i) std::this_thread::sleep_for(50ms);
    ASSERT_EQ(answers1.load(), 1);
    ASSERT_EQ(ran.get_registered_dapps().size(), 1u);

    ran.stop();
    ASSERT_EQ(ran.get_registered_dapps().size(), 0u);

    auto sm = std::make_unique<CountingSM>();
    std::atomic<int>* starts = sm->counter();
    ASSERT_EQ(code(ran.register_sm(std::move(sm))), code(ErrorCode::SUCCESS));
    ASSERT_EQ(code(ran.start()), code(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(100ms);

    E3Agent dapp2(make_config(E3Role::DAPP, link, ep));
    std::atomic<int> answers2{0};
    dapp2.set_subscription_response_handler([&](const SubscriptionResponse&) { ++answers2; });
    ASSERT_EQ(code(dapp2.start()), code(ErrorCode::SUCCESS));
    ASSERT_EQ(code(dapp2.wait_for_setup(5000ms)), code(ErrorCode::SUCCESS));
    ASSERT_TRUE(dapp2.dapp_id().has_value());
    ASSERT_EQ(*dapp2.dapp_id(), 1u);
    ASSERT_EQ(code(dapp2.subscribe(RF, {1}, {10})), code(ErrorCode::SUCCESS));
    for (int i = 0; i < 100 && answers2.load() == 0; ++i) std::this_thread::sleep_for(50ms);
    ASSERT_EQ(answers2.load(), 1);
    for (int i = 0; i < 100 && starts->load() == 0; ++i) std::this_thread::sleep_for(50ms);
    ASSERT_EQ(starts->load(), 1);
    ASSERT_EQ(ran.get_registered_dapps().size(), 1u);

    dapp2.stop();
    dapp1.stop();
    ran.stop();
}

void run_failed_start_way_out(E3LinkLayer link) {
    ensure_ipc_dir();
    // The setup endpoint sits in a directory that does not exist yet, so start() cannot bind it.
    std::ostringstream dir;
    dir << "/tmp/dapps/stopstate_missing_" << getpid() << "_" << link_tag(link);
    Endpoints ep;
    ep.setup = "ipc://" + dir.str() + "/setup";
    E3Agent ran(make_config(E3Role::RAN, link, ep));
    ASSERT_EQ(code(ran.init()), code(ErrorCode::SUCCESS));
    ASSERT_TRUE(code(ran.start()) != code(ErrorCode::SUCCESS));
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Error");

    // The user fixes the endpoint. A plain retry is refused: only stop() leaves Error.
    ASSERT_EQ(mkdir(dir.str().c_str(), 0777), 0);
    ASSERT_EQ(code(ran.start()), code(ErrorCode::STATE_ERROR));
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Error");

    ran.stop();
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Stopped");
    ASSERT_EQ(code(ran.start()), code(ErrorCode::SUCCESS));
    ASSERT_STREQ(agent_state_to_string(ran.state()), "Running");
    ran.stop();
    rmdir(dir.str().c_str());
}

void run_c_api_state(int c_link) {
    ensure_ipc_dir();
    const Endpoints ep;
    e3_config_t cfg{};
    cfg.ran_identifier = "stopstate-capi-test";
    cfg.link_layer = c_link;
    cfg.transport_layer = 2;  // IPC
    cfg.setup_endpoint = ep.setup.c_str();
    cfg.subscriber_endpoint = ep.sub.c_str();
    cfg.publisher_endpoint = ep.pub.c_str();
    cfg.encoding = C_ENCODING;
    cfg.log_level = 0;

    e3_agent_handle_t* agent = e3_agent_create_with_config(&cfg);
    ASSERT_TRUE(agent != nullptr);
    ASSERT_EQ(e3_agent_init(agent), 0);
    ASSERT_EQ(e3_agent_start(agent), 0);
    ASSERT_EQ(e3_agent_get_state(agent), static_cast<int>(AgentState::RUNNING));

    e3_agent_stop(agent);
    // The integer is part of the C contract: 6.
    ASSERT_EQ(e3_agent_get_state(agent), 6);
    ASSERT_EQ(e3_agent_get_state(agent), static_cast<int>(AgentState::STOPPED));
    ASSERT_EQ(e3_agent_is_running(agent), 0);

    e3_agent_destroy(agent);
}

}  // namespace

#if LIBE3_HAS_ZMQ
TEST(AgentStopState_zmq_readsStoppedAndRestarts) {
    run_state_sequence(E3LinkLayer::ZMQ);
}

TEST(AgentStopState_zmq_initStopStartWorks) {
    run_init_stop_start(E3LinkLayer::ZMQ);
}

TEST(AgentStopState_zmq_destructorLeavesOtherSms) {
    run_destructor_leaves_other_sms(E3LinkLayer::ZMQ);
}

TEST(AgentStopState_zmq_restartForgetsDapps) {
    run_restart_forgets_dapps(E3LinkLayer::ZMQ);
}

TEST(AgentStopState_zmq_stopIsTheWayOutOfAFailedStart) {
    run_failed_start_way_out(E3LinkLayer::ZMQ);
}
#endif

TEST(AgentStopState_posix_readsStoppedAndRestarts) {
    run_state_sequence(E3LinkLayer::POSIX);
}

TEST(AgentStopState_posix_initStopStartWorks) {
    run_init_stop_start(E3LinkLayer::POSIX);
}

TEST(AgentStopState_posix_destructorLeavesOtherSms) {
    run_destructor_leaves_other_sms(E3LinkLayer::POSIX);
}

TEST(AgentStopState_posix_restartForgetsDapps) {
    run_restart_forgets_dapps(E3LinkLayer::POSIX);
}

TEST(AgentStopState_posix_stopIsTheWayOutOfAFailedStart) {
    run_failed_start_way_out(E3LinkLayer::POSIX);
}

TEST(AgentStopState_posix_capiReturnsSix) {
    run_c_api_state(1);
}

TEST(AgentStopState_uring_readsStoppedAndRestarts) {
    if (!libe3_test::uring_runs_here()) return;
    run_state_sequence(E3LinkLayer::URING);
}

TEST(AgentStopState_uring_initStopStartWorks) {
    if (!libe3_test::uring_runs_here()) return;
    run_init_stop_start(E3LinkLayer::URING);
}

int main() {
    return RUN_ALL_TESTS();
}
