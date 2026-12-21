/**
 * @file test_refusal_message_ack_zmq.cpp
 * @brief On ZeroMQ the RAN's refusal reaches every dApp, and only its own dApp keeps it.
 *
 * A real RAN E3Agent over ZeroMQ IPC, a real dApp E3Agent and a bare dApp connection that
 * sends the PDUs itself. The ZeroMQ link cannot tell its peers apart, so the RAN sends each
 * refusal to every dApp and knows only the dApp identifier of a message.
 * test_refusal_message_ack does the same on the socket links. Properties verified:
 *   (1) a report that names a dApp identifier that is not registered is refused with
 *       SETUP_REQUIRED, a release that names one with INVALID_REQUEST, a message that a dApp
 *       does not send and a PDU that does not decode with PROTOCOL_ERROR;
 *   (2) a dApp that sent none of those messages does not give the refusals to its handler,
 *       and stays registered;
 *   (3) a dApp whose own report is refused gets the refusal in its handler, with the
 *       message id of the report in request_id.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "libe3/libe3.hpp"
#include "libe3/e3_agent.hpp"
#include "libe3/e3_connector.hpp"
#include "libe3/e3_encoder.hpp"
#include "libe3/types.hpp"

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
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
    oss << "ipc:///tmp/dapps/refusal_ack_zmq_test_" << getpid() << "_" << seq.fetch_add(1) << "_" << tag;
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

E3Config make_config(E3Role role, const Endpoints& ep) {
    E3Config c;
    c.role                  = role;
    c.link_layer            = E3LinkLayer::ZMQ;
    c.transport_layer       = E3TransportLayer::IPC;
    c.setup_endpoint        = ep.setup;
    c.subscriber_endpoint   = ep.sub;
    c.publisher_endpoint    = ep.pub;
    c.encoding              = pick_encoding();
    c.log_level             = 0;
    c.ran_identifier        = "refusal-ack-zmq-test";
    c.dapp_name             = "RefusalAckDApp";
    c.dapp_version          = "1.0.0";
    c.dapp_idle_timeout_s   = 0;
    c.reconnect_interval_ms = 0;
    return c;
}

/// The acks a dApp's handler got.
struct AckLog {
    std::mutex mu;
    std::vector<MessageAck> acks;

    void record(const MessageAck& ack) {
        std::lock_guard<std::mutex> lk(mu);
        acks.push_back(ack);
    }
    size_t size() {
        std::lock_guard<std::mutex> lk(mu);
        return acks.size();
    }
    std::optional<MessageAck> first() {
        std::lock_guard<std::mutex> lk(mu);
        if (acks.empty()) return std::nullopt;
        return acks.front();
    }
};

/// A bare ZeroMQ connection: a PUB to the RAN's SUB and a SUB to the RAN's PUB, no setup.
struct BareDApp {
    explicit BareDApp(const Endpoints& ep)
        : encoder(create_encoder(pick_encoding())),
          connector(create_connector(E3LinkLayer::ZMQ, E3TransportLayer::IPC, ep.setup, ep.sub, ep.pub, 0, 0,
                                     0, 1, E3Role::DAPP)) {}

    bool open_channels() {
        return connector && connector->setup_initial_connection_client() == ErrorCode::SUCCESS &&
               connector->setup_inbound_connection_client() == ErrorCode::SUCCESS &&
               connector->setup_outbound_connection_client() == ErrorCode::SUCCESS;
    }

    bool send(const Pdu& pdu) {
        auto encoded = encoder->encode(pdu);
        return encoded && connector->send(encoded->buffer) == ErrorCode::SUCCESS;
    }

    /// The next MessageAck within @p wait whose request_id is in @p ids, or any one when @p ids is empty.
    std::optional<MessageAck> ack_for(const std::set<uint32_t>& ids, std::chrono::milliseconds wait) {
        std::vector<uint8_t> buffer;
        const auto deadline = std::chrono::steady_clock::now() + wait;
        while (std::chrono::steady_clock::now() < deadline) {
            const int n = connector->receive(buffer);
            if (n <= 0) continue;
            auto decoded = encoder->decode(buffer.data(), static_cast<size_t>(n));
            if (!decoded) continue;
            const auto* ack = std::get_if<MessageAck>(&decoded->choice);
            if (ack && (ids.empty() || ids.count(ack->request_id))) return *ack;
        }
        return std::nullopt;
    }

    /// Sends a new copy of the PDU that @p make builds until the RAN refuses one, as a PUB drops
    /// what it sends before the subscription has reached it. Returns the refusal.
    template <typename Make>
    std::optional<MessageAck> send_until_refused(Make make) {
        std::set<uint32_t> sent;
        for (int i = 0; i < 50; ++i) {
            const uint32_t id = ++next_message_id;
            sent.insert(id);
            if (!send(make(id))) return std::nullopt;
            if (auto ack = ack_for(sent, 200ms)) return ack;
        }
        return std::nullopt;
    }

    std::unique_ptr<E3Encoder> encoder;
    std::unique_ptr<E3Connector> connector;
    uint32_t next_message_id{5000};
};

/// A payload that every encoder takes: the JSON encoder nests it, so it has to be JSON text.
std::vector<uint8_t> payload() {
    const std::string text = "{\"v\":1}";
    return std::vector<uint8_t>(text.begin(), text.end());
}

Pdu make_report(uint32_t message_id, uint32_t dapp_id) {
    Pdu pdu(PduType::DAPP_REPORT);
    DAppReport report;
    report.dapp_identifier = dapp_id;
    report.ran_function_identifier = 1;
    report.sequence_id = 7;
    report.report_data = payload();
    pdu.choice = report;
    pdu.message_id = message_id;
    return pdu;
}

Pdu make_release(uint32_t message_id, uint32_t dapp_id) {
    Pdu pdu(PduType::RELEASE_MESSAGE);
    ReleaseMessage release;
    release.dapp_identifier = dapp_id;
    pdu.choice = release;
    pdu.message_id = message_id;
    return pdu;
}

Pdu make_indication(uint32_t message_id, uint32_t dapp_id) {
    Pdu pdu(PduType::INDICATION_MESSAGE);
    IndicationMessage indication;
    indication.dapp_identifier = dapp_id;
    indication.ran_function_identifier = 1;
    indication.protocol_data = payload();
    pdu.choice = indication;
    pdu.message_id = message_id;
    return pdu;
}

void assert_refusal(const std::optional<MessageAck>& ack, Cause cause) {
    ASSERT_TRUE(ack.has_value());
    ASSERT_EQ(static_cast<int>(ack->response_code), static_cast<int>(ResponseCode::NEGATIVE));
    ASSERT_TRUE(ack->cause.has_value());
    ASSERT_EQ(static_cast<int>(*ack->cause), static_cast<int>(cause));
    ASSERT_TRUE(ack->detail.has_value() && !ack->detail->empty());
}

}  // namespace

TEST(RefusalMessageAck_zmq_everyDAppGetsTheRefusalAndOnlyItsSenderKeepsIt) {
    mkdir("/tmp/dapps", 0777);  // EEXIST is fine
    const Endpoints ep;
    E3Agent ran(make_config(E3Role::RAN, ep));
    ASSERT_EQ(static_cast<int>(ran.start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(200ms);

    AckLog log;
    E3Agent dapp(make_config(E3Role::DAPP, ep));
    dapp.set_message_ack_handler([&](const MessageAck& ack) { log.record(ack); });
    ASSERT_EQ(static_cast<int>(dapp.start()), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_EQ(static_cast<int>(dapp.wait_for_setup(5000ms)), static_cast<int>(ErrorCode::SUCCESS));
    const uint32_t dapp_id = *dapp.dapp_id();
    const uint32_t nobody = dapp_id + 100;

    BareDApp bare(ep);
    ASSERT_TRUE(bare.open_channels());

    // (1) The refusals, each sent to every dApp.
    assert_refusal(bare.send_until_refused([&](uint32_t id) { return make_report(id, nobody); }),
                   Cause::SETUP_REQUIRED);
    assert_refusal(bare.send_until_refused([&](uint32_t id) { return make_release(id, nobody); }),
                   Cause::INVALID_REQUEST);
    assert_refusal(bare.send_until_refused([&](uint32_t id) { return make_indication(id, dapp_id); }),
                   Cause::PROTOCOL_ERROR);
    ASSERT_TRUE(bare.connector->send({0xff, 0xfe, 0xfd, 0xfc, 0xfb, 0xfa}) == ErrorCode::SUCCESS);
    auto garbage = bare.ack_for({}, 5000ms);
    assert_refusal(garbage, Cause::PROTOCOL_ERROR);
    ASSERT_TRUE(garbage->request_id != 0);

    // (2) The real dApp got them too, and kept none.
    std::this_thread::sleep_for(300ms);
    ASSERT_EQ(log.size(), 0u);
    ASSERT_EQ(ran.dapp_count(), 1u);

    dapp.stop();
    ran.stop();
}

TEST(RefusalMessageAck_zmq_aDAppGetsTheRefusalOfItsOwnReport) {
    mkdir("/tmp/dapps", 0777);  // EEXIST is fine
    const Endpoints ep;
    E3Agent ran(make_config(E3Role::RAN, ep));
    ASSERT_EQ(static_cast<int>(ran.start()), static_cast<int>(ErrorCode::SUCCESS));
    std::this_thread::sleep_for(200ms);

    AckLog log;
    E3Agent dapp(make_config(E3Role::DAPP, ep));
    dapp.set_message_ack_handler([&](const MessageAck& ack) { log.record(ack); });
    ASSERT_EQ(static_cast<int>(dapp.start()), static_cast<int>(ErrorCode::SUCCESS));
    ASSERT_EQ(static_cast<int>(dapp.wait_for_setup(5000ms)), static_cast<int>(ErrorCode::SUCCESS));
    const uint32_t dapp_id = *dapp.dapp_id();

    // ZeroMQ cannot tell who sent a release, so a bare connection can end the dApp's
    // registration. The dApp is not told, and still sends as the dApp it was.
    BareDApp bare(ep);
    ASSERT_TRUE(bare.open_channels());
    for (int i = 0; i < 50 && ran.dapp_count() != 0; ++i) {
        ASSERT_TRUE(bare.send(make_release(++bare.next_message_id, dapp_id)));
        std::this_thread::sleep_for(100ms);
    }
    ASSERT_EQ(ran.dapp_count(), 0u);

    // (3) Its report is refused, and the refusal names it.
    std::set<uint32_t> sent;
    for (int i = 0; i < 50 && log.size() == 0; ++i) {
        uint32_t id = 0;
        ASSERT_EQ(static_cast<int>(dapp.send_report(1, payload(), 7, &id)), static_cast<int>(ErrorCode::SUCCESS));
        sent.insert(id);
        std::this_thread::sleep_for(100ms);
    }
    auto ack = log.first();
    assert_refusal(ack, Cause::SETUP_REQUIRED);
    ASSERT_TRUE(sent.count(ack->request_id) == 1);

    dapp.stop();
    ran.stop();
}

int main() {
    return RUN_ALL_TESTS();
}
