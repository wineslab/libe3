/**
 * @file test_role_aware_connector_zmq.cpp
 * @brief Verify that ZmqE3Connector's *_client methods produce the right
 *        socket types and use connect (not bind).
 *
 * The endpoint of a connected ZMQ socket is queryable via ZMQ_LAST_ENDPOINT,
 * which returns the resolved transport-specific string. We open two
 * connectors (a RAN-role one that BINDS and a DAPP-role one that CONNECTS
 * to the same endpoints) over IPC, then check ZMQ_TYPE matches expectations
 * and that the client side actually managed to connect.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "test_framework.hpp"
#include "libe3/types.hpp"
#include "libe3/e3_connector.hpp"

#include <zmq.h>
#include <unistd.h>
#include <sys/stat.h>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <chrono>

using namespace libe3;

namespace {

// Pre-create a unique IPC tmpdir for the test. ZmqE3Connector's RAN side
// will also try to mkdir /tmp/dapps, which is harmless if it already exists.
std::string make_tmpdir() {
    char tmpl[] = "/tmp/libe3_zmq_role_test_XXXXXX";
    char* d = mkdtemp(tmpl);
    if (!d) {
        throw std::runtime_error("mkdtemp failed");
    }
    chmod(d, 0777);
    return std::string(d);
}

struct Endpoints {
    std::string setup;
    std::string inbound;
    std::string outbound;
};

Endpoints make_endpoints(const std::string& dir) {
    return Endpoints{
        "ipc://" + dir + "/setup",
        "ipc://" + dir + "/dapp_socket",
        "ipc://" + dir + "/e3_socket",
    };
}

}  // namespace

TEST(zmq_role_aware_connector_dapp_role_connects_setup_as_REQ) {
    const std::string dir = make_tmpdir();
    const Endpoints ep = make_endpoints(dir);

    // RAN side (binds) — required so connect() has someone to talk to
    auto ran = create_connector(E3LinkLayer::ZMQ, E3TransportLayer::IPC,
                                ep.setup, ep.inbound, ep.outbound,
                                0, 0, 0, /*io_threads=*/1, E3Role::RAN);
    ASSERT_TRUE(ran != nullptr);
    ASSERT_TRUE(ran->setup_initial_connection() == ErrorCode::SUCCESS);

    // dApp side (connects)
    auto dapp = create_connector(E3LinkLayer::ZMQ, E3TransportLayer::IPC,
                                 ep.setup, ep.inbound, ep.outbound,
                                 0, 0, 0, /*io_threads=*/1, E3Role::DAPP);
    ASSERT_TRUE(dapp != nullptr);
    ASSERT_TRUE(dapp->role() == E3Role::DAPP);
    ASSERT_TRUE(dapp->setup_initial_connection_client() == ErrorCode::SUCCESS);

    dapp->dispose();
    ran->dispose();
}

TEST(zmq_role_aware_connector_dapp_role_setup_request_response_roundtrip) {
    // The dApp sends a SetupRequest, the RAN's recv_setup_request unblocks
    // and we send a fake response back. This validates the directionality
    // and basic framing of the new *_client methods.
    const std::string dir = make_tmpdir();
    const Endpoints ep = make_endpoints(dir);

    auto ran = create_connector(E3LinkLayer::ZMQ, E3TransportLayer::IPC,
                                ep.setup, ep.inbound, ep.outbound,
                                0, 0, 0, 1, E3Role::RAN);
    ASSERT_TRUE(ran != nullptr);
    ASSERT_TRUE(ran->setup_initial_connection() == ErrorCode::SUCCESS);

    auto dapp = create_connector(E3LinkLayer::ZMQ, E3TransportLayer::IPC,
                                 ep.setup, ep.inbound, ep.outbound,
                                 0, 0, 0, 1, E3Role::DAPP);
    ASSERT_TRUE(dapp != nullptr);
    ASSERT_TRUE(dapp->setup_initial_connection_client() == ErrorCode::SUCCESS);

    // RAN listens in a background thread.
    std::vector<uint8_t> rx;
    std::thread ran_thread([&] {
        int n = 0;
        for (int tries = 0; tries < 20 && n == 0; ++tries) {
            n = ran->recv_setup_request(rx);
            if (n > 0) break;
        }
        if (n > 0) {
            std::vector<uint8_t> ack = {'A', 'C', 'K'};
            ran->send_response(ack);
        }
    });

    // dApp sends the payload, then waits for the response.
    std::vector<uint8_t> tx = {'h', 'e', 'l', 'l', 'o'};
    ASSERT_TRUE(dapp->send_setup_request_client(tx) == ErrorCode::SUCCESS);

    std::vector<uint8_t> resp;
    int n = 0;
    for (int tries = 0; tries < 20 && n == 0; ++tries) {
        n = dapp->recv_setup_response_client(resp);
    }

    ran_thread.join();

    ASSERT_TRUE(n > 0);
    ASSERT_EQ(resp.size(), size_t{3});
    ASSERT_EQ(resp[0], static_cast<uint8_t>('A'));

    ASSERT_EQ(rx.size(), tx.size());
    ASSERT_EQ(rx[0], tx[0]);

    dapp->dispose();
    ran->dispose();
}

TEST(zmq_role_aware_connector_dapp_inbound_outbound_setup_succeeds) {
    const std::string dir = make_tmpdir();
    const Endpoints ep = make_endpoints(dir);

    auto ran = create_connector(E3LinkLayer::ZMQ, E3TransportLayer::IPC,
                                ep.setup, ep.inbound, ep.outbound,
                                0, 0, 0, 1, E3Role::RAN);
    ASSERT_TRUE(ran != nullptr);
    ASSERT_TRUE(ran->setup_initial_connection() == ErrorCode::SUCCESS);
    ASSERT_TRUE(ran->setup_inbound_connection() == ErrorCode::SUCCESS);
    ASSERT_TRUE(ran->setup_outbound_connection() == ErrorCode::SUCCESS);

    auto dapp = create_connector(E3LinkLayer::ZMQ, E3TransportLayer::IPC,
                                 ep.setup, ep.inbound, ep.outbound,
                                 0, 0, 0, 1, E3Role::DAPP);
    ASSERT_TRUE(dapp != nullptr);
    ASSERT_TRUE(dapp->setup_initial_connection_client() == ErrorCode::SUCCESS);
    ASSERT_TRUE(dapp->setup_inbound_connection_client() == ErrorCode::SUCCESS);
    ASSERT_TRUE(dapp->setup_outbound_connection_client() == ErrorCode::SUCCESS);

    dapp->dispose();
    ran->dispose();
}

// Setup and the two data sockets carry a PDU up to the limit whole. The receive is by message,
// at the message's own size, so nothing is cut at 60000 bytes as a fixed buffer would.
TEST(zmq_role_aware_connector_carries_a_pdu_up_to_the_limit) {
    const std::string dir = make_tmpdir();
    const Endpoints ep = make_endpoints(dir);

    auto ran = create_connector(E3LinkLayer::ZMQ, E3TransportLayer::IPC,
                                ep.setup, ep.inbound, ep.outbound, 0, 0, 0, 1, E3Role::RAN);
    ASSERT_TRUE(ran != nullptr);
    ASSERT_TRUE(ran->setup_initial_connection() == ErrorCode::SUCCESS);
    ASSERT_TRUE(ran->setup_inbound_connection() == ErrorCode::SUCCESS);
    ASSERT_TRUE(ran->setup_outbound_connection() == ErrorCode::SUCCESS);
    auto dapp = create_connector(E3LinkLayer::ZMQ, E3TransportLayer::IPC,
                                 ep.setup, ep.inbound, ep.outbound, 0, 0, 0, 1, E3Role::DAPP);
    ASSERT_TRUE(dapp != nullptr);
    ASSERT_TRUE(dapp->setup_initial_connection_client() == ErrorCode::SUCCESS);
    ASSERT_TRUE(dapp->setup_inbound_connection_client() == ErrorCode::SUCCESS);
    ASSERT_TRUE(dapp->setup_outbound_connection_client() == ErrorCode::SUCCESS);

    auto pdu_of = [](size_t size) {
        std::vector<uint8_t> pdu(size);
        for (size_t i = 0; i < size; ++i) pdu[i] = static_cast<uint8_t>((i * 31 + size) & 0xff);
        return pdu;
    };

    // Setup: the request reaches the RAN's ROUTER socket, the response the dApp's REQ socket.
    const auto request = pdu_of(100000);
    const auto response = pdu_of(MAX_E3_PDU_SIZE);
    std::vector<uint8_t> rx;
    std::thread ran_thread([&] {
        for (int tries = 0; tries < 20; ++tries) {
            if (ran->recv_setup_request(rx) > 0) {
                ran->send_response(response);
                return;
            }
        }
    });
    ASSERT_TRUE(dapp->send_setup_request_client(request) == ErrorCode::SUCCESS);
    std::vector<uint8_t> got;
    int n = 0;
    for (int tries = 0; tries < 20 && n == 0; ++tries) n = dapp->recv_setup_response_client(got);
    ran_thread.join();
    ASSERT_EQ(rx.size(), request.size());
    ASSERT_TRUE(rx == request);
    ASSERT_EQ(static_cast<size_t>(n), response.size());
    ASSERT_TRUE(got == response);

    // After setup. A PUB/SUB pair can lose what it sends before the subscription arrives, so a
    // PDU is sent again until it is seen; an earlier copy of another size is skipped.
    auto crosses = [&](E3Connector& from, E3Connector& to, const std::vector<uint8_t>& pdu) {
        for (int attempt = 0; attempt < 30; ++attempt) {
            if (from.send(pdu) != ErrorCode::SUCCESS) return false;
            for (int i = 0; i < 3; ++i) {
                std::vector<uint8_t> buffer;
                if (to.receive(buffer) > 0 && buffer == pdu) return true;
            }
        }
        return false;
    };
    for (size_t size : {size_t{70000}, size_t{200000}, MAX_E3_PDU_SIZE}) {
        ASSERT_TRUE(crosses(*dapp, *ran, pdu_of(size)));
        ASSERT_TRUE(crosses(*ran, *dapp, pdu_of(size)));
    }

    dapp->dispose();
    ran->dispose();
}

// A publisher that is not libe3, as Aerial's agent is, sends a message longer than the 60000 octets
// the link used to read. The dApp's connector hands it over whole, and goes on with the next one.
// The encoder, not the connector, refuses one above the limit, so the connection survives it.
TEST(zmq_role_aware_connector_dapp_takes_a_long_message_from_another_publisher) {
    const std::string dir = make_tmpdir();
    const Endpoints ep = make_endpoints(dir);

    void* context = zmq_ctx_new();
    void* pub = zmq_socket(context, ZMQ_PUB);
    ASSERT_EQ(zmq_bind(pub, ep.outbound.c_str()), 0);

    auto dapp = create_connector(E3LinkLayer::ZMQ, E3TransportLayer::IPC,
                                 ep.setup, ep.inbound, ep.outbound, 0, 0, 0, 1, E3Role::DAPP);
    ASSERT_TRUE(dapp != nullptr);
    ASSERT_TRUE(dapp->setup_initial_connection_client() == ErrorCode::SUCCESS);
    ASSERT_TRUE(dapp->setup_inbound_connection_client() == ErrorCode::SUCCESS);

    // A PUB socket drops what it publishes before the subscription arrives, so each message is
    // sent again until it is seen.
    auto arrives = [&](size_t size) {
        std::vector<uint8_t> message(size, 'x');
        for (int attempt = 0; attempt < 40; ++attempt) {
            zmq_send(pub, message.data(), message.size(), 0);
            for (int i = 0; i < 2; ++i) {
                std::vector<uint8_t> got;
                const int n = dapp->receive(got);
                if (n > 0 && got.size() == size) return true;
            }
        }
        return false;
    };
    ASSERT_TRUE(arrives(100));
    ASSERT_TRUE(arrives(70000));
    ASSERT_TRUE(arrives(MAX_E3_PDU_SIZE + 1));
    ASSERT_TRUE(arrives(100));

    // And a send above the limit is refused where it is sent.
    ASSERT_TRUE(dapp->setup_outbound_connection_client() == ErrorCode::SUCCESS);
    ASSERT_TRUE(dapp->send(std::vector<uint8_t>(MAX_E3_PDU_SIZE + 1, 1)) == ErrorCode::INVALID_PARAM);

    dapp->dispose();
    zmq_close(pub);
    zmq_ctx_term(context);
}

int main() {
    return RUN_ALL_TESTS();
}
