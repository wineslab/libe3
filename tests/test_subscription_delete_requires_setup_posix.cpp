/**
 * @file test_subscription_delete_requires_setup_posix.cpp
 * @brief A subscription delete that names a dApp the RAN has not registered is refused with SETUP_REQUIRED.
 *
 * A real RAN E3Agent and a bare connection that registers as a dApp and then names
 * dApp ids on its own. CTest runs it again over the io_uring link and mixed
 * (link_under_test.hpp). Properties verified:
 *   (1) a delete that names an id the RAN never registered is answered negative with the
 *       cause SETUP_REQUIRED, as a subscription request and a control are;
 *   (2) it removes nothing: the subscription of the registered dApp stays;
 *   (3) a delete by a registered dApp for a subscription it does not hold is still
 *       answered NOT_FOUND.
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
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <thread>

#include <sys/stat.h>
#include <unistd.h>

using namespace libe3;
using namespace std::chrono_literals;

namespace {

constexpr uint32_t SERVED_RF = 100;
constexpr uint32_t NEVER_REGISTERED = 4242;

std::string unique_ipc(const char* tag) {
    static std::atomic<int> seq{0};
    std::ostringstream oss;
    oss << "ipc:///tmp/dapps/delete_setup_test_" << getpid() << "_" << seq.fetch_add(1) << "_" << tag;
    return oss.str();
}

EncodingFormat pick_encoding() {
#if defined(LIBE3_ENABLE_JSON)
    return EncodingFormat::JSON;
#else
    return EncodingFormat::ASN1;
#endif
}

class ServedSM : public ServiceModel {
public:
    std::string name() const override { return "ServedSM"; }
    uint32_t version() const override { return 1; }
    uint32_t ran_function_id() const override { return SERVED_RF; }
    std::vector<uint32_t> telemetry_ids() const override { return {1}; }
    std::vector<uint32_t> control_ids() const override { return {1}; }
    // The JSON encoder carries ranFunctionData as a JSON value, so it must be one.
    std::vector<uint8_t> ran_function_data() const override { return {'{', '}'}; }
    ErrorCode init() override { return ErrorCode::SUCCESS; }
    void destroy() override { running_ = false; }
    ErrorCode start() override { running_ = true; return ErrorCode::SUCCESS; }
    void stop() override { running_ = false; }
    bool is_running() const override { return running_; }
    ErrorCode handle_control_action(uint32_t, const DAppControlAction&) override { return ErrorCode::SUCCESS; }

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

struct Endpoints {
    std::string setup = unique_ipc("setup");
    std::string sub = unique_ipc("sub");
    std::string pub = unique_ipc("pub");
};

E3Config make_config(E3Role role, const Endpoints& ep) {
    E3Config c;
    c.role                = role;
    c.link_layer          = libe3_test::link_for(role);
    c.transport_layer     = E3TransportLayer::IPC;
    c.setup_endpoint      = ep.setup;
    c.subscriber_endpoint = ep.sub;
    c.publisher_endpoint  = ep.pub;
    c.encoding            = pick_encoding();
    c.log_level           = 0;
    c.ran_identifier      = "delete-setup-test";
    c.dapp_name           = "DeleteSetupDApp";
    c.dapp_version        = "1.0.0";
    c.dapp_idle_timeout_s = 0;
    c.reconnect_interval_ms = 0;
    return c;
}

/// A bare connection that registers as a dApp, sends what it is told to and reads what the RAN answers.
struct BareDApp {
    explicit BareDApp(const Endpoints& ep)
        : encoder(create_encoder(pick_encoding())),
          connector(create_connector(libe3_test::dapp_link(), E3TransportLayer::IPC, ep.setup, ep.sub,
                                     ep.pub, 0, 0, 0, 1, E3Role::DAPP)) {}

    /// Registers; the id the RAN gave is in @c id afterwards.
    bool open() {
        if (!connector || connector->setup_initial_connection_client() != ErrorCode::SUCCESS) return false;
        Pdu request(PduType::SETUP_REQUEST);
        SetupRequest setup;
        setup.e3ap_protocol_version = "1.0.0";
        setup.dapp_name = "BareDApp";
        setup.dapp_version = "1.0.0";
        setup.vendor = "test";
        request.choice = setup;
        request.message_id = ++next_message_id;
        auto encoded = encoder->encode(request);
        if (!encoded || connector->send_setup_request_client(encoded->buffer) != ErrorCode::SUCCESS) return false;
        std::vector<uint8_t> response;
        for (int i = 0; i < 20; ++i) {
            const int n = connector->recv_setup_response_client(response);
            if (n < 0) return false;
            if (n == 0) continue;
            auto decoded = encoder->decode(response.data(), static_cast<size_t>(n));
            const auto* setup_response = decoded ? std::get_if<SetupResponse>(&decoded->choice) : nullptr;
            if (!setup_response || setup_response->response_code != ResponseCode::POSITIVE) return false;
            if (!setup_response->dapp_identifier) return false;
            id = *setup_response->dapp_identifier;
            return connector->setup_inbound_connection_client() == ErrorCode::SUCCESS &&
                   connector->setup_outbound_connection_client() == ErrorCode::SUCCESS;
        }
        return false;
    }

    /// Sends a SubscriptionDelete and returns the SubscriptionResponse that answers it.
    std::optional<SubscriptionResponse> delete_and_wait(uint32_t dapp_id, uint32_t subscription_id) {
        Pdu pdu(PduType::SUBSCRIPTION_DELETE);
        SubscriptionDelete del;
        del.dapp_identifier = dapp_id;
        del.subscription_id = subscription_id;
        pdu.choice = del;
        pdu.message_id = ++next_message_id;
        auto encoded = encoder->encode(pdu);
        if (!encoded || connector->send(encoded->buffer) != ErrorCode::SUCCESS) return std::nullopt;
        std::vector<uint8_t> buffer;
        const auto deadline = std::chrono::steady_clock::now() + 10s;
        while (std::chrono::steady_clock::now() < deadline) {
            const int n = connector->receive(buffer);
            if (n < 0) return std::nullopt;
            if (n == 0) continue;
            auto decoded = encoder->decode(buffer.data(), static_cast<size_t>(n));
            if (!decoded) continue;
            if (const auto* response = std::get_if<SubscriptionResponse>(&decoded->choice)) return *response;
        }
        return std::nullopt;
    }

    std::unique_ptr<E3Encoder> encoder;
    std::unique_ptr<E3Connector> connector;
    uint32_t next_message_id{1000};
    uint32_t id{0};
};

}  // namespace

TEST(DeleteSetupRequired_posix_anUnregisteredDAppIsToldToCompleteSetup) {
    mkdir("/tmp/dapps", 0777);  // EEXIST is fine
    const Endpoints ep;
    E3Agent ran(make_config(E3Role::RAN, ep));
    ran.register_sm(std::make_unique<ServedSM>());
    ASSERT_EQ(static_cast<int>(ran.start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(100ms);

    E3Agent dapp(make_config(E3Role::DAPP, ep));
    ASSERT_EQ(static_cast<int>(dapp.start()), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_EQ(static_cast<int>(dapp.wait_for_setup(15000ms)), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_EQ(static_cast<int>(dapp.subscribe(SERVED_RF, {1}, {})), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_TRUE(wait_until([&] { return ran.subscription_count() == 1u; }, 15000ms));

    BareDApp other(ep);
    ASSERT_TRUE(other.open());

    // (1) and (2) An id the RAN never registered: SETUP_REQUIRED, and nothing is removed.
    auto unregistered = other.delete_and_wait(NEVER_REGISTERED, 1);
    ASSERT_TRUE(unregistered.has_value());
    ASSERT_EQ(static_cast<int>(unregistered->response_code), static_cast<int>(ResponseCode::NEGATIVE));
    ASSERT_TRUE(unregistered->cause.has_value());
    ASSERT_EQ(static_cast<int>(*unregistered->cause), static_cast<int>(Cause::SETUP_REQUIRED));
    ASSERT_EQ(ran.subscription_count(), 1u);

    // (3) A registered dApp that holds no such subscription: NOT_FOUND, as before.
    auto missing = other.delete_and_wait(other.id, 77);
    ASSERT_TRUE(missing.has_value());
    ASSERT_EQ(static_cast<int>(missing->response_code), static_cast<int>(ResponseCode::NEGATIVE));
    ASSERT_TRUE(missing->cause.has_value());
    ASSERT_EQ(static_cast<int>(*missing->cause), static_cast<int>(Cause::NOT_FOUND));
    ASSERT_EQ(ran.subscription_count(), 1u);

    dapp.stop();
    ran.stop();
}

int main(int argc, char** argv) {
    if (const int rc = libe3_test::select_links(argc, argv); rc >= 0) return rc;
    return RUN_ALL_TESTS();
}
