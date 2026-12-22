/**
 * @file test_dapp_return.cpp
 * @brief A RAN gives a dApp that returns after its link closed its ids back (issue #189).
 *
 * A real RAN E3Agent with a Service Model, and real dApp E3Agents, on the POSIX and the io_uring
 * link over IPC. A dApp's stop() sends no release, so its connection closes without one:
 *   (1) a dApp that sets up again within dapp_restore_grace_s gets the dApp id it had;
 *   (2) its subscriptions are not kept: the RAN holds none of them until the dApp subscribes
 *       again, and a request equal to one it held gets the subscription id it had;
 *   (3) another dApp, with another dAppInstance, gets neither the kept dApp id nor the kept
 *       subscription id, even when the dApp id hold is 0;
 *   (4) a dApp that sets up again after the grace gets a new dApp id: the old one is held;
 *   (5) a dApp that released before it stopped gets a new dApp id.
 * Against bare connections that present the same dAppInstance:
 *   (6) a setup with the dAppInstance of a registered dApp removes that dApp and its
 *       subscriptions, and gets a new dApp id.
 * On ZeroMQ, which cannot see a closed connection:
 *   (7) a dApp that stops and starts again replaces its old registration: the RAN holds one
 *       dApp, with a new id, and none of the old subscriptions.
 * A RAN made through the C API:
 *   (8) applies dapp_restore_grace_s only with the flag set_dapp_restore_grace, so a zeroed
 *       e3_config_t keeps the default grace.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "link_under_test.hpp"
#include "libe3/libe3.hpp"
#include "libe3/c_api.h"
#include "libe3/e3_agent.hpp"
#include "libe3/e3_connector.hpp"
#include "libe3/e3_encoder.hpp"
#include "libe3/types.hpp"

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <sys/stat.h>
#include <unistd.h>

using namespace libe3;
using namespace std::chrono_literals;

namespace {

constexpr uint32_t RF = 100;

std::string unique_ipc(const char* tag) {
    static std::atomic<int> seq{0};
    std::ostringstream oss;
    oss << "ipc:///tmp/dapps/dapp_return_test_" << getpid() << "_" << seq.fetch_add(1) << "_" << tag;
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
    c.role                  = role;
    c.link_layer            = link;
    c.transport_layer       = E3TransportLayer::IPC;
    c.setup_endpoint        = ep.setup;
    c.subscriber_endpoint   = ep.sub;
    c.publisher_endpoint    = ep.pub;
    c.encoding              = pick_encoding();
    c.log_level             = 0;
    c.ran_identifier        = "dapp-return-test";
    c.dapp_name             = "ReturnDApp";
    c.dapp_version          = "1.0.0";
    c.reconnect_interval_ms = 0;
    c.dapp_idle_timeout_s   = 0;
    return c;
}

class CountingSM : public ServiceModel {
public:
    std::string name() const override { return "CountingSM"; }
    uint32_t version() const override { return 1; }
    uint32_t ran_function_id() const override { return RF; }
    std::vector<uint32_t> telemetry_ids() const override { return {1, 2, 3}; }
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

/// A RAN E3Agent with the CountingSM, started.
struct Ran {
    explicit Ran(E3Config config) : agent(std::move(config)) {
        auto sm = std::make_unique<CountingSM>();
        started = agent.register_sm(std::move(sm)) == ErrorCode::SUCCESS &&
                  agent.start() == ErrorCode::SUCCESS;
        std::this_thread::sleep_for(100ms);
    }
    ~Ran() { agent.stop(); }

    E3Agent agent;
    bool started{false};
};

/// A dApp E3Agent that keeps the subscription ids that the RAN sent it.
struct DApp {
    explicit DApp(E3Config config) : agent(std::move(config)) {
        agent.set_subscription_response_handler([this](const SubscriptionResponse& r) {
            std::lock_guard<std::mutex> lk(mu);
            responses.push_back(r);
        });
    }
    ~DApp() { agent.stop(); }

    bool start() {
        return agent.start() == ErrorCode::SUCCESS && agent.wait_for_setup(10000ms) == ErrorCode::SUCCESS &&
               agent.dapp_id().has_value();
    }

    /// Subscribes to RF with one fixed request and returns the subscription id it gets.
    std::optional<uint32_t> subscribe() {
        size_t before = 0;
        {
            std::lock_guard<std::mutex> lk(mu);
            before = responses.size();
        }
        if (agent.subscribe(RF, {1, 2}, {}, std::nullopt, 5000u) != ErrorCode::SUCCESS) return std::nullopt;
        if (!wait_until([&] {
                std::lock_guard<std::mutex> lk(mu);
                return responses.size() > before;
            }, 5000ms)) {
            return std::nullopt;
        }
        std::lock_guard<std::mutex> lk(mu);
        const SubscriptionResponse& r = responses.back();
        if (r.response_code != ResponseCode::POSITIVE) return std::nullopt;
        return r.subscription_id;
    }

    E3Agent agent;
    std::mutex mu;
    std::vector<SubscriptionResponse> responses;
};

#if defined(LIBE3_ENABLE_JSON)
constexpr int C_ENCODING = 1;
#else
constexpr int C_ENCODING = 0;
#endif

/// A POSIX RAN made from C, started. `set_flag` and `grace_s` go to set_dapp_restore_grace and
/// dapp_restore_grace_s; the dApp id hold keeps its default, so a new registration gets a new id.
struct CRan {
    CRan(const Endpoints& ep, int set_flag, uint32_t grace_s) {
        e3_config_t cfg{};
        cfg.ran_identifier = "capi-return-test";
        cfg.link_layer = 1;       // POSIX
        cfg.transport_layer = 2;  // IPC
        cfg.setup_endpoint = ep.setup.c_str();
        cfg.subscriber_endpoint = ep.sub.c_str();
        cfg.publisher_endpoint = ep.pub.c_str();
        cfg.encoding = C_ENCODING;
        cfg.log_level = 0;
        cfg.set_dapp_restore_grace = set_flag;
        cfg.dapp_restore_grace_s = grace_s;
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

/// Whether a dApp whose link closed gets its id back from @p ran when it sets up again.
std::optional<bool> returns_with_its_id(const Endpoints& ep, CRan& ran) {
    DApp a(make_config(E3Role::DAPP, E3LinkLayer::POSIX, ep));
    if (!a.start()) return std::nullopt;
    const uint32_t first = *a.agent.dapp_id();
    a.agent.stop();
    if (!wait_until([&] { return e3_agent_dapp_count(ran.agent) == 0u; }, 5000ms)) return std::nullopt;
    if (!a.start()) return std::nullopt;
    return *a.agent.dapp_id() == first;
}

void run_return(E3LinkLayer link) {
    mkdir("/tmp/dapps", 0777);  // EEXIST is fine
    const Endpoints ep;
    auto ran_cfg = make_config(E3Role::RAN, link, ep);
    ran_cfg.dapp_id_hold_s = 0;  // without the grace, the next dApp would get the id at once
    Ran ran(std::move(ran_cfg));
    ASSERT_TRUE(ran.started);

    DApp a(make_config(E3Role::DAPP, link, ep));
    ASSERT_TRUE(a.start());
    const uint32_t a_id = *a.agent.dapp_id();
    const auto a_sub = a.subscribe();
    ASSERT_TRUE(a_sub.has_value());
    ASSERT_EQ(ran.agent.subscription_count(), 1u);

    // The link closes without a release.
    a.agent.stop();
    ASSERT_TRUE(wait_until([&] { return ran.agent.dapp_count() == 0u; }, 5000ms));
    ASSERT_EQ(ran.agent.subscription_count(), 0u);

    // (3) Another dApp gets neither kept id.
    DApp b(make_config(E3Role::DAPP, link, ep));
    ASSERT_TRUE(b.start());
    ASSERT_TRUE(*b.agent.dapp_id() != a_id);
    const auto b_sub = b.subscribe();
    ASSERT_TRUE(b_sub.has_value());
    ASSERT_TRUE(*b_sub != *a_sub);

    // (1) The dApp returns within the grace and gets its id back.
    ASSERT_TRUE(a.start());
    ASSERT_EQ(*a.agent.dapp_id(), a_id);
    ASSERT_EQ(ran.agent.dapp_count(), 2u);
    // (2) Its subscription is not kept; an equal request gets the id it had.
    ASSERT_EQ(ran.agent.subscription_count(), 1u);
    const auto again = a.subscribe();
    ASSERT_TRUE(again.has_value());
    ASSERT_EQ(*again, *a_sub);
    ASSERT_EQ(ran.agent.subscription_count(), 2u);
}

void run_no_return(E3LinkLayer link) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    auto ran_cfg = make_config(E3Role::RAN, link, ep);
    ran_cfg.dapp_restore_grace_s = 1;
    ran_cfg.dapp_id_hold_s = 60;  // so that a new registration does not get the old id
    Ran ran(std::move(ran_cfg));
    ASSERT_TRUE(ran.started);

    // (4) After the grace.
    DApp a(make_config(E3Role::DAPP, link, ep));
    ASSERT_TRUE(a.start());
    const uint32_t first = *a.agent.dapp_id();
    a.agent.stop();
    ASSERT_TRUE(wait_until([&] { return ran.agent.dapp_count() == 0u; }, 5000ms));
    std::this_thread::sleep_for(1500ms);
    ASSERT_TRUE(a.start());
    const uint32_t second = *a.agent.dapp_id();
    ASSERT_TRUE(second != first);

    // (5) After a release.
    ASSERT_EQ(static_cast<int>(a.agent.release()), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_TRUE(wait_until([&] { return ran.agent.dapp_count() == 0u; }, 5000ms));
    a.agent.stop();
    ASSERT_TRUE(a.start());
    const uint32_t third = *a.agent.dapp_id();
    ASSERT_TRUE(third != second && third != first);
}

/// A bare connection that sets up with a dAppInstance chosen by the test.
struct BareDApp {
    BareDApp(E3LinkLayer link, const Endpoints& ep)
        : encoder(create_encoder(pick_encoding())),
          connector(create_connector(link, E3TransportLayer::IPC, ep.setup, ep.sub, ep.pub, 0, 0, 0, 1,
                                     E3Role::DAPP)) {}

    std::optional<uint32_t> set_up(const E3Instance& instance) {
        if (!connector || connector->setup_initial_connection_client() != ErrorCode::SUCCESS) return std::nullopt;
        Pdu request(PduType::SETUP_REQUEST);
        SetupRequest setup;
        setup.e3ap_protocol_version = "1.0.0";
        setup.dapp_name = "BareDApp";
        setup.dapp_version = "1.0.0";
        setup.vendor = "test";
        setup.dapp_instance = instance;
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
            const auto* answer = std::get_if<SetupResponse>(&decoded->choice);
            if (!answer || answer->response_code != ResponseCode::POSITIVE) return std::nullopt;
            if (connector->setup_inbound_connection_client() != ErrorCode::SUCCESS ||
                connector->setup_outbound_connection_client() != ErrorCode::SUCCESS) {
                return std::nullopt;
            }
            return answer->dapp_identifier;
        }
        return std::nullopt;
    }

    bool subscribe(uint32_t dapp_id) {
        Pdu pdu(PduType::SUBSCRIPTION_REQUEST);
        SubscriptionRequest request;
        request.dapp_identifier = dapp_id;
        request.ran_function_identifier = RF;
        request.telemetry_identifier_list.push_back(1);
        pdu.choice = std::move(request);
        pdu.message_id = ++next_message_id;
        auto encoded = encoder->encode(pdu);
        return encoded && connector->send(encoded->buffer) == ErrorCode::SUCCESS;
    }

    std::unique_ptr<E3Encoder> encoder;
    std::unique_ptr<E3Connector> connector;
    uint32_t next_message_id{2000};
};

void run_replace(E3LinkLayer link) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    Ran ran(make_config(E3Role::RAN, link, ep));
    ASSERT_TRUE(ran.started);

    E3Instance instance{};
    instance.fill(0x5a);
    BareDApp old_link(link, ep);
    const auto old_id = old_link.set_up(instance);
    ASSERT_TRUE(old_id.has_value());
    ASSERT_TRUE(old_link.subscribe(*old_id));
    ASSERT_TRUE(wait_until([&] { return ran.agent.subscription_count() == 1u; }, 5000ms));

    // (6) The same dAppInstance on a new connection, while the old one is still open.
    BareDApp new_link(link, ep);
    const auto new_id = new_link.set_up(instance);
    ASSERT_TRUE(new_id.has_value());
    ASSERT_TRUE(*new_id != *old_id);
    ASSERT_EQ(ran.agent.dapp_count(), 1u);
    ASSERT_EQ(ran.agent.subscription_count(), 0u);

    // As OCUDU, the RAN closes the old connection. The new dApp keeps its registration.
    std::vector<uint8_t> buffer;
    ASSERT_TRUE(wait_until([&] { return old_link.connector->receive(buffer) < 0; }, 3000ms));
    std::this_thread::sleep_for(200ms);
    ASSERT_EQ(ran.agent.dapp_count(), 1u);
    ASSERT_TRUE(new_link.subscribe(*new_id));
    ASSERT_TRUE(wait_until([&] { return ran.agent.subscription_count() == 1u; }, 5000ms));
}

}  // namespace

TEST(DAppReturn_posix_a_returning_dapp_gets_its_ids_back) { run_return(E3LinkLayer::POSIX); }

TEST(DAppReturn_posix_after_the_grace_or_a_release_a_dapp_gets_a_new_id) {
    run_no_return(E3LinkLayer::POSIX);
}

TEST(DAppReturn_posix_the_same_instance_replaces_a_registered_dapp) { run_replace(E3LinkLayer::POSIX); }

TEST(DAppReturn_uring_a_returning_dapp_gets_its_ids_back) {
    if (!libe3_test::uring_runs_here()) return;
    run_return(E3LinkLayer::URING);
}

TEST(DAppReturn_uring_after_the_grace_or_a_release_a_dapp_gets_a_new_id) {
    if (!libe3_test::uring_runs_here()) return;
    run_no_return(E3LinkLayer::URING);
}

TEST(DAppReturn_uring_the_same_instance_replaces_a_registered_dapp) {
    if (!libe3_test::uring_runs_here()) return;
    run_replace(E3LinkLayer::URING);
}

TEST(DAppReturn_capi_a_zeroed_config_keeps_the_default_grace) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    CRan ran(ep, 0, 0);  // would keep nothing if it were applied
    ASSERT_TRUE(ran.ok);
    const auto back = returns_with_its_id(ep, ran);
    ASSERT_TRUE(back.has_value());
    ASSERT_TRUE(*back);
}

TEST(DAppReturn_capi_a_grace_set_from_c_is_applied) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    CRan ran(ep, 1, 0);
    ASSERT_TRUE(ran.ok);
    const auto back = returns_with_its_id(ep, ran);
    ASSERT_TRUE(back.has_value());
    ASSERT_FALSE(*back);
}

#if LIBE3_HAS_ZMQ
TEST(DAppReturn_zmq_a_dapp_that_starts_again_replaces_its_registration) {
    mkdir("/tmp/dapps", 0777);
    const Endpoints ep;
    Ran ran(make_config(E3Role::RAN, E3LinkLayer::ZMQ, ep));
    ASSERT_TRUE(ran.started);

    DApp a(make_config(E3Role::DAPP, E3LinkLayer::ZMQ, ep));
    ASSERT_TRUE(a.start());
    const uint32_t first = *a.agent.dapp_id();
    ASSERT_TRUE(a.subscribe().has_value());
    ASSERT_EQ(ran.agent.subscription_count(), 1u);

    // (7) ZeroMQ shows the RAN no closed connection: the old registration is still there.
    a.agent.stop();
    std::this_thread::sleep_for(200ms);
    ASSERT_EQ(ran.agent.dapp_count(), 1u);
    ASSERT_TRUE(a.start());
    ASSERT_TRUE(*a.agent.dapp_id() != first);
    ASSERT_EQ(ran.agent.dapp_count(), 1u);
    ASSERT_EQ(ran.agent.subscription_count(), 0u);
}
#endif

int main() {
    return RUN_ALL_TESTS();
}
