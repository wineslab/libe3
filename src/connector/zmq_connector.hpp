/**
 * @file zmq_connector.hpp
 * @brief ZeroMQ-based E3 Connector
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef LIBE3_ZMQ_CONNECTOR_HPP
#define LIBE3_ZMQ_CONNECTOR_HPP

#include "libe3/e3_connector.hpp"
#include <atomic>
#include <vector>
#include <memory>

namespace libe3 {

/**
 * @brief ZeroMQ-based E3 connector
 *
 * Provides transport using ZeroMQ sockets. Supports TCP and IPC transports.
 * Ported from the original C implementation's zeromq_* functions.
 */
class ZmqE3Connector : public E3Connector {
public:
    /**
     * @brief Create a connector; nothing is opened until the setup_* calls.
     * @param transport_layer TCP or IPC
     * @param setup_endpoint endpoint of the setup socket (IPC path)
     * @param inbound_endpoint endpoint of the inbound socket (IPC path)
     * @param outbound_endpoint endpoint of the outbound socket (IPC path)
     * @param setup_port port of the setup socket (TCP)
     * @param inbound_port port of the inbound socket (TCP)
     * @param outbound_port port of the outbound socket (TCP)
     * @param io_threads number of ZeroMQ I/O threads
     */
    ZmqE3Connector(
        E3TransportLayer transport_layer,
        const std::string& setup_endpoint,
        const std::string& inbound_endpoint,
        const std::string& outbound_endpoint,
        uint16_t setup_port,
        uint16_t inbound_port,
        uint16_t outbound_port,
        size_t io_threads
    );
    
    /// Closes the sockets and the ZeroMQ context.
    ~ZmqE3Connector() override;

    ErrorCode setup_initial_connection() override;
    int recv_setup_request(std::vector<uint8_t>& buffer) override;
    ErrorCode send_response(const std::vector<uint8_t>& data) override;
    uint64_t last_setup_peer_token() const override { return setup_peer_token_.load(); }
    ErrorCode setup_inbound_connection() override;
    int receive(std::vector<uint8_t>& buffer) override;
    ErrorCode setup_outbound_connection() override;
    ErrorCode send(const std::vector<uint8_t>& data) override;

    // Client-side (dApp role) operations
    ErrorCode setup_initial_connection_client() override;
    ErrorCode send_setup_request_client(const std::vector<uint8_t>& data) override;
    int recv_setup_response_client(std::vector<uint8_t>& buffer) override;
    ErrorCode setup_inbound_connection_client() override;
    ErrorCode setup_outbound_connection_client() override;

    void dispose() override;
    void shutdown() override;
    
    E3LinkLayer link_layer() const noexcept override {
        return E3LinkLayer::ZMQ;
    }
    
    E3TransportLayer transport_layer() const noexcept override {
        return transport_layer_;
    }
    
    bool is_connected() const noexcept override {
        return connected_;
    }

private:
    E3TransportLayer transport_layer_;
    size_t io_threads_;
    uint16_t setup_port_;
    uint16_t inbound_port_;
    uint16_t outbound_port_;
    
    void* context_{nullptr};
    void* setup_socket_{nullptr};
    // RAN role: the setup socket is a ROUTER, so every request arrives with the routing id of its
    // connection. The frames that came before the payload (that id and the delimiter a REQ peer
    // sends) are kept for the reply, and the id is the token of the connection.
    std::vector<std::vector<uint8_t>> setup_route_;
    std::atomic<uint64_t> setup_peer_token_{0};
    void* inbound_socket_{nullptr};
    void* outbound_socket_{nullptr};
    // dApp role: PAIR socket fed by zmq_socket_monitor on inbound_socket_.
    void* monitor_socket_{nullptr};
    
    bool connected_{false};

    // Set by shutdown(). shutdown() itself does not touch outbound_socket_
    // (only recv timeouts matter there), so send() cannot tell a genuine
    // transport failure apart from one racing a concurrent shutdown()
    // without this -- see the equivalent check in PosixE3Connector::send().
    std::atomic<bool> shutdown_requested_{false};

    void setup_ipc_permissions(const std::string& path);
    bool reset_setup_socket();
    ErrorCode open_setup_req_socket();
    bool inbound_peer_disconnected();
    void open_inbound_monitor();
};

} // namespace libe3

#endif // LIBE3_ZMQ_CONNECTOR_HPP
