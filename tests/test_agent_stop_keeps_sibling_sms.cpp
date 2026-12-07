/**
 * @file test_agent_stop_keeps_sibling_sms.cpp
 * @brief stop() of a RAN agent removes only the Service Models that agent registered.
 *
 * The Service Model registry is process-wide. stop() used to clear all of it, and the
 * destructor calls stop(), so destroying a RAN agent that never started removed the
 * Service Models of every other RAN agent in the process. Verified against real RAN
 * E3Agents, over ZMQ and POSIX IPC:
 *   (1) an agent that was initialised and never started, then destroyed, leaves the
 *       Service Models of a running sibling alone;
 *   (2) a started agent that stops removes its own Service Model and keeps the sibling's;
 *   (3) an agent that registered a Service Model and never started removes it when it
 *       is destroyed, since the model holds callbacks into that agent.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "libe3/libe3.hpp"
#include "libe3/e3_agent.hpp"
#include "libe3/types.hpp"

#include <algorithm>
#include <atomic>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

using namespace libe3;

namespace {

constexpr uint32_t RF_A = 5;
constexpr uint32_t RF_B = 6;

void ensure_ipc_dir() { mkdir("/tmp/dapps", 0777); }

std::string unique_ipc(const char* tag) {
    static std::atomic<int> seq{0};
    std::ostringstream oss;
    oss << "ipc:///tmp/dapps/sibling_sms_test_" << getpid() << "_" << seq.fetch_add(1) << "_" << tag;
    return oss.str();
}

#if defined(LIBE3_ENABLE_JSON)
constexpr EncodingFormat CPP_ENCODING = EncodingFormat::JSON;
#else
constexpr EncodingFormat CPP_ENCODING = EncodingFormat::ASN1;
#endif

E3Config make_ran_config(E3LinkLayer link) {
    E3Config c;
    c.role                = E3Role::RAN;
    c.link_layer          = link;
    c.transport_layer     = E3TransportLayer::IPC;
    c.setup_endpoint      = unique_ipc("setup");
    c.subscriber_endpoint = unique_ipc("sub");
    c.publisher_endpoint  = unique_ipc("pub");
    c.encoding            = CPP_ENCODING;
    c.log_level           = 0;
    c.ran_identifier      = "sibling-sms-test";
    return c;
}

int code(ErrorCode e) { return static_cast<int>(e); }

/// A Service Model that only has to be registered.
class ListedSM : public ServiceModel {
public:
    explicit ListedSM(uint32_t rf) : rf_(rf) {}
    std::string name() const override { return "ListedSM"; }
    uint32_t version() const override { return 1; }
    uint32_t ran_function_id() const override { return rf_; }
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
    uint32_t rf_;
    bool running_ = false;
};

bool has(const E3Agent& agent, uint32_t rf) {
    const auto ids = agent.get_available_ran_functions();
    return std::find(ids.begin(), ids.end(), rf) != ids.end();
}

// The reproduction of libe3#161.
void run_never_started_sibling(E3LinkLayer link) {
    ensure_ipc_dir();
    E3Agent a(make_ran_config(link));
    ASSERT_EQ(code(a.register_sm(std::make_unique<ListedSM>(RF_A))), code(ErrorCode::SUCCESS));
    ASSERT_EQ(code(a.start()), code(ErrorCode::SUCCESS));
    ASSERT_EQ(a.get_available_ran_functions().size(), 1u);

    {
        E3Agent b(make_ran_config(link));
        ASSERT_EQ(code(b.init()), code(ErrorCode::SUCCESS));
        ASSERT_STREQ(agent_state_to_string(b.state()), "Initialized");
    }  // The destructor of b calls stop().

    ASSERT_EQ(a.get_available_ran_functions().size(), 1u);
    ASSERT_TRUE(has(a, RF_A));
    a.stop();
}

void run_started_sibling(E3LinkLayer link) {
    ensure_ipc_dir();
    E3Agent a(make_ran_config(link));
    ASSERT_EQ(code(a.register_sm(std::make_unique<ListedSM>(RF_A))), code(ErrorCode::SUCCESS));
    ASSERT_EQ(code(a.start()), code(ErrorCode::SUCCESS));

    E3Agent b(make_ran_config(link));
    ASSERT_EQ(code(b.register_sm(std::make_unique<ListedSM>(RF_B))), code(ErrorCode::SUCCESS));
    ASSERT_EQ(code(b.start()), code(ErrorCode::SUCCESS));
    ASSERT_TRUE(has(a, RF_A));
    ASSERT_TRUE(has(a, RF_B));

    b.stop();
    ASSERT_TRUE(has(a, RF_A));
    ASSERT_FALSE(has(a, RF_B));
    a.stop();
    ASSERT_FALSE(has(a, RF_A));
}

void run_destroyed_without_start(E3LinkLayer link) {
    ensure_ipc_dir();
    E3Agent a(make_ran_config(link));
    ASSERT_EQ(code(a.register_sm(std::make_unique<ListedSM>(RF_A))), code(ErrorCode::SUCCESS));
    ASSERT_EQ(code(a.start()), code(ErrorCode::SUCCESS));

    auto b = std::make_unique<E3Agent>(make_ran_config(link));
    ASSERT_EQ(code(b->register_sm(std::make_unique<ListedSM>(RF_B))), code(ErrorCode::SUCCESS));
    ASSERT_TRUE(has(a, RF_B));

    // b never started, yet its Service Model holds callbacks into b.
    b.reset();
    ASSERT_FALSE(has(a, RF_B));
    ASSERT_TRUE(has(a, RF_A));
    a.stop();
}

}  // namespace

#if LIBE3_HAS_ZMQ
TEST(AgentStopSiblingSms_zmq_neverStartedSibling) { run_never_started_sibling(E3LinkLayer::ZMQ); }
TEST(AgentStopSiblingSms_zmq_startedSibling) { run_started_sibling(E3LinkLayer::ZMQ); }
TEST(AgentStopSiblingSms_zmq_destroyedWithoutStart) { run_destroyed_without_start(E3LinkLayer::ZMQ); }
#endif

TEST(AgentStopSiblingSms_posix_neverStartedSibling) { run_never_started_sibling(E3LinkLayer::POSIX); }
TEST(AgentStopSiblingSms_posix_startedSibling) { run_started_sibling(E3LinkLayer::POSIX); }
TEST(AgentStopSiblingSms_posix_destroyedWithoutStart) { run_destroyed_without_start(E3LinkLayer::POSIX); }

int main() {
    return RUN_ALL_TESTS();
}
