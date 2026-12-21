/**
 * @file types.hpp
 * @brief E3AP Protocol Types - Vendor-neutral type definitions
 *
 * This header defines all E3AP protocol types and structures used throughout
 * the libe3 library. These types are designed to be RAN-agnostic and can be
 * used by any RAN vendor integrating with the E3AP protocol.
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef LIBE3_TYPES_HPP
#define LIBE3_TYPES_HPP

#include <array>
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <variant>
#include <optional>
#include <chrono>
#include <memory>

#include "libe3/error_codes.h"

namespace libe3 {

/**
 * @brief Current realtime clock reading, in nanoseconds since the Unix epoch.
 *
 * This is the clock behind every producer-side timestamp libE3 puts on the
 * wire, chosen so the value stays comparable across hosts (bounded by whatever
 * NTP or PTP discipline is in place) rather than being meaningful only within
 * one process.
 *
 * @warning This is @c CLOCK_REALTIME, not a monotonic clock. It can step
 *          backwards or jump when the system clock is adjusted, and it must
 *          never be subtracted from a monotonic reading to derive a duration.
 *
 * @return Nanoseconds since the Unix epoch, UTC
 */
inline uint64_t now_realtime_ns() noexcept {
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::system_clock::now().time_since_epoch()
        ).count());
}

/**
 * @brief E3AP encoding formats supported by the library
 */
enum class EncodingFormat : uint8_t {
    ASN1 = 0,      ///< ASN.1 PER encoding (standard O-RAN format)
    JSON = 1,      ///< JSON encoding (for development/debugging)
    PROTOBUF = 2   ///< Protocol Buffers encoding
};

/**
 * @brief Link layer types (matches Python E3LinkLayer)
 */
enum class E3LinkLayer : uint8_t {
    ZMQ = 0,     ///< ZeroMQ-based transport
    POSIX = 1,   ///< POSIX socket-based transport
    URING = 2    ///< The POSIX link's wire driven through io_uring (Linux, built with liburing)
};

/**
 * @brief Role this E3 endpoint plays in the protocol.
 *
 * RAN is the existing behaviour: the agent binds the setup/inbound/outbound
 * sockets and answers dApp requests. DAPP is the symmetric client side: the
 * agent connects to those endpoints and drives setup/subscribe/release.
 *
 * Default is RAN so that any caller compiled against earlier libe3 headers
 * keeps today's behaviour.
 */
enum class E3Role : uint8_t {
    RAN = 0,     ///< RAN function (binds sockets; today's only behaviour)
    DAPP = 1     ///< dApp (connects to a RAN agent)
};

/**
 * @brief Transport layer types (matches Python E3TransportLayer)
 */
enum class E3TransportLayer : uint8_t {
    SCTP = 0,    ///< SCTP (O-RAN standard)
    TCP = 1,     ///< TCP
    IPC = 2      ///< Unix Domain Sockets / IPC
};

/**
 * @brief E3AP action types for Setup and Subscription requests
 */
enum class ActionType : uint8_t {
    INSERT = 0,    ///< Insert/create new entry
    UPDATE = 1,    ///< Update existing entry
    DELETE = 2     ///< Delete existing entry
};

/**
 * @brief E3AP response codes
 */
enum class ResponseCode : uint8_t {
    POSITIVE = 0,  ///< Request accepted
    NEGATIVE = 1   ///< Request rejected
};

/**
 * @brief Why a RAN refused a request (E3-Cause)
 *
 * Carried with a negative setup response, subscription response or message
 * acknowledgment, next to a free-text `detail`. The names and values are the
 * ones OCUDU's E3AP grammar uses; Aerial has no code and sends only text.
 */
enum class Cause : uint8_t {
    UNSPECIFIED = 0,                   ///< No more specific cause applies
    PROTOCOL_ERROR = 1,                ///< The message was malformed or out of sequence
    SETUP_REQUIRED = 2,                ///< The dApp has not completed setup
    SETUP_ALREADY_COMPLETE = 3,        ///< A second setup on one association
    UNSUPPORTED_PROTOCOL_VERSION = 4,  ///< The E3AP version of the dApp is not served
    UNSUPPORTED_RAN_FUNCTION = 5,      ///< The RAN function is not served
    UNSUPPORTED_IDENTIFIER = 6,        ///< A telemetry or control identifier is not advertised by the RAN function
    INVALID_REQUEST = 7,               ///< The request is well formed but its content is not acceptable
    NOT_FOUND = 8,                     ///< The subscription or procedure the request names does not exist
    DUPLICATE = 9,                     ///< The request repeats one that is already active
    RESOURCE_EXHAUSTED = 10,           ///< The RAN has no room for the request
    AUTHORIZATION_REJECTED = 11,       ///< The dApp is not allowed to do this
    PAYLOAD_TOO_LARGE = 12,            ///< The payload is over the bound the RAN accepts
    TRANSPORT_OVERRUN = 13,            ///< The transport could not keep up
    SHUTTING_DOWN = 14                 ///< The RAN is stopping
};

/**
 * @brief Why a dApp's session with the RAN ended (see DisconnectHandler)
 */
enum class DisconnectReason : uint8_t {
    RELEASED_BY_RAN = 0,  ///< The RAN sent a ReleaseMessage for this dApp
    CONNECTION_LOST = 1   ///< The peer closed the connection or the link failed
};

constexpr size_t MAX_E3_PDU_SIZE = 256 * 1024;   ///< Largest encoded E3AP PDU, in bytes, on every encoding and link

/**
 * @brief Why a message was dropped (see DroppedMessageHandler)
 */
enum class DropReason : uint8_t {
    TOO_LONG = 0   ///< The message was longer than MAX_E3_PDU_SIZE
};

/**
 * @brief A message that was dropped before it reached the application
 */
struct DroppedMessage {
    DropReason reason{DropReason::TOO_LONG};   ///< Why
    size_t size{0};                            ///< Its length in octets, or 0 where the link cannot say
    size_t limit{MAX_E3_PDU_SIZE};             ///< The limit it was measured against
};

/**
 * @brief E3AP PDU types
 */
enum class PduType : uint8_t {
    SETUP_REQUEST = 0,
    SETUP_RESPONSE = 1,
    SUBSCRIPTION_REQUEST = 2,
    SUBSCRIPTION_DELETE = 3,
    SUBSCRIPTION_RESPONSE = 4,
    INDICATION_MESSAGE = 5,
    DAPP_CONTROL_ACTION = 6,
    DAPP_REPORT = 7,
    XAPP_CONTROL_ACTION = 8,
    RELEASE_MESSAGE = 9,
    MESSAGE_ACK = 10,  ///< A RAN's refusal of a message that has no response of its own
    CONTROL_RESPONSE = 11
};

/**
 * @brief Agent state machine states
 *
 * init() takes UNINITIALIZED to INITIALIZED, and start() goes through CONNECTING and
 * CONNECTED to RUNNING. stop() goes through STOPPING to STOPPED, and does nothing in
 * UNINITIALIZED, STOPPING or STOPPED. start() runs again from STOPPED as it does from
 * INITIALIZED. A start() that fails part-way leaves ERROR, which only stop() leaves.
 */
enum class AgentState : uint8_t {
    UNINITIALIZED = 0,  ///< Agent not yet initialized
    INITIALIZED = 1,    ///< init() done, start() not yet called
    CONNECTING = 2,     ///< Connection in progress
    CONNECTED = 3,      ///< Connected and ready for operations
    RUNNING = 4,        ///< Main processing loop active
    STOPPING = 5,       ///< Shutdown in progress
    STOPPED = 6,        ///< stop() finished; start() runs again from here
    ERROR = 7           ///< start() failed part-way; only stop() leaves it
};

/**
 * @brief Error codes returned by libe3 operations
 * Use shared error-code list (see libe3/error_codes.h)
 */
enum class ErrorCode : int {
/// Expands one entry of the shared error-code list to an enumerator.
#define X(name, val) name = val,
    LIBE3_ERROR_CODE_LIST
#undef X
};

/**
 * @brief Convert ErrorCode to string name (C++ wrapper)
 * @param code Error code to name
 * @return The enumerator's name, or "UNKNOWN_ERROR_CODE" for a value outside the list
 */
inline const char* ErrorCodeToString(ErrorCode code) {
    switch (static_cast<int>(code)) {
/// Expands one entry of the shared error-code list to a case label that returns its name.
#define X(name, val) case val: return #name;
        LIBE3_ERROR_CODE_LIST
#undef X
        default: return "UNKNOWN_ERROR_CODE";
    }
}

// Maximum sizes for E3AP data fields (aligned with original C implementation)
constexpr size_t MAX_PROTOCOL_DATA_SIZE = 32768;     ///< Largest `protocolData` of an indication, in bytes
constexpr size_t MAX_ACTION_DATA_SIZE = 32768;       ///< Largest `actionData` of a dApp control action, in bytes
constexpr size_t MAX_DAPP_REPORT_DATA_SIZE = 32768;  ///< Largest `reportData` of a dApp report, in bytes
constexpr size_t MAX_XAPP_CTRL_DATA_SIZE = 32768;    ///< Largest `xAppControlData` of an xApp control action, in bytes
constexpr size_t MAX_PENDING_CONTROLS = 1024;        ///< Most dApp controls a RAN holds an answer for at once
constexpr size_t MAX_CONTROL_OUTCOME_SIZE = 32768;  ///< Largest `controlOutcome` of a control response, in bytes
constexpr size_t MAX_RAN_FUNCTIONS = 64;           ///< ranFunctionList SIZE (0..64)
constexpr size_t MAX_IDENTIFIER_LIST_SIZE = 256;   ///< telemetry and control lists SIZE (0..256)
constexpr size_t DEFAULT_BUFFER_SIZE = 60000;      ///< Default encode and receive buffer size, in bytes
constexpr size_t MAX_DETAIL_SIZE = 512;            ///< Largest `detail` text of a negative response, in bytes (E3-Text)

// Protocol version
constexpr uint32_t LIBE3_PROTOCOL_VERSION = 1;  ///< Protocol version this library speaks

/**
 * @brief Encoded message wrapper
 *
 * Unified wrapper for encoded data regardless of format used.
 */
struct EncodedMessage {
    std::vector<uint8_t> buffer;  ///< Encoded data buffer
    EncodingFormat format;        ///< Format used for encoding

    /// Empty message with no format set.
    EncodedMessage() = default;
    /// Wrap an already encoded buffer.
    /// @param buf Encoded bytes, moved in
    /// @param fmt Format the bytes are in
    EncodedMessage(std::vector<uint8_t> buf, EncodingFormat fmt)
        : buffer(std::move(buf)), format(fmt) {}

    /// @return Number of encoded bytes
    size_t size() const noexcept { return buffer.size(); }
    /// @return True when there are no encoded bytes
    bool empty() const noexcept { return buffer.empty(); }
    /// @return Read-only pointer to the first encoded byte
    const uint8_t* data() const noexcept { return buffer.data(); }
    /// @return Pointer to the first encoded byte
    uint8_t* data() noexcept { return buffer.data(); }
};

/**
 * @brief RAN Function definition (SM identification)
 */
struct RanFunctionDefinition {
    uint32_t ran_function_id{0};  ///< Unique identifier for this RAN function
    std::string sm_name;           ///< Human-readable Service Model name
    std::string sm_version;        ///< Service Model version string (e.g. "1.0.0")
};

/**
 * @brief A 16-octet identity: E3-Identifier, the type of dAppInstance and ranInstance
 */
using E3Instance = std::array<uint8_t, 16>;

/**
 * @brief E3AP Setup Request structure
 */
struct SetupRequest {
    std::string e3ap_protocol_version;  ///< E3AP protocol version (e.g., "0.0.0"); 1..32 bytes over ASN.1
    std::string dapp_name;               ///< Name of the dApp; 1..64 bytes over ASN.1
    std::string dapp_version;            ///< Version of the dApp (e.g., "0.0.0"); 1..32 bytes over ASN.1
    std::string vendor;                  ///< Vendor name; 1..64 bytes over ASN.1
    /// The identity that the dApp presents again at every setup (optional). A libe3 dApp
    /// makes a random one when its E3Agent is created and keeps it across reconnects.
    std::optional<E3Instance> dapp_instance;
};

/**
 * @brief RAN Function Definition for Setup Response
 */
struct RanFunctionDef {
    uint32_t ran_function_identifier{0};              ///< RAN function identifier
    std::vector<uint32_t> telemetry_identifier_list;  ///< List of telemetry identifiers
    std::vector<uint32_t> control_identifier_list;    ///< List of control identifiers
    std::vector<uint8_t> ran_function_data;           ///< Opaque description of the function, 1..262144 bytes over ASN.1
};

/**
 * @brief E3AP Setup Response structure
 */
struct SetupResponse {
    uint32_t request_id{0};                      ///< ID of the corresponding SetupRequest
    ResponseCode response_code{ResponseCode::NEGATIVE}; ///< Response code (positive/negative)
    std::optional<std::string> e3ap_protocol_version;   ///< E3AP protocol version (optional)
    std::optional<uint32_t> dapp_identifier;            ///< Assigned dApp identifier (optional)
    std::string ran_identifier;                         ///< RAN identifier (mandatory); 1..64 bytes over ASN.1
    std::vector<RanFunctionDef> ran_function_list;      ///< List of available RAN functions (optional)
    std::optional<Cause> cause;                         ///< Why the setup was refused (negative only)
    std::optional<std::string> detail;                  ///< UTF-8 text for the cause, up to MAX_DETAIL_SIZE bytes
    /// Changes when the RAN restarts (optional). A libe3 RAN makes a new one at every start.
    std::optional<E3Instance> ran_instance;
};

/**
 * @brief E3AP Subscription Request structure
 */
struct SubscriptionRequest {
    uint32_t dapp_identifier{0};                     ///< dApp identifier
    uint32_t ran_function_identifier{0};             ///< RAN function to subscribe to
    std::vector<uint32_t> telemetry_identifier_list; ///< List of telemetry identifiers
    std::vector<uint32_t> control_identifier_list;   ///< List of control identifiers
    std::optional<uint32_t> subscription_time;       ///< How long to keep the subscription (0-86400 sec)
    std::optional<uint32_t> periodicity;             ///< Microseconds between indications, 0 = every event (ASN.1: 0 to 60000000)
};

/**
 * @brief E3AP Subscription Delete structure
 */
struct SubscriptionDelete {
    uint32_t dapp_identifier{0};         ///< dApp identifier
    uint32_t subscription_id{0};         ///< Subscription ID to delete
};

/**
 * @brief E3AP Subscription Response structure
 */
struct SubscriptionResponse {
    uint32_t request_id{0};                      ///< ID of the corresponding SubscriptionRequest
    uint32_t dapp_identifier{0};                  ///< dApp identifier
    ResponseCode response_code{ResponseCode::NEGATIVE}; ///< Response code (positive/negative)
    std::optional<uint32_t> subscription_id;     ///< Subscription ID (optional)
    std::optional<std::vector<uint32_t>> telemetry_identifier_list;  ///< Granted telemetry ids (absent = not reported, empty = none granted)
    std::optional<std::vector<uint32_t>> control_identifier_list;    ///< Granted control ids (absent = not reported, empty = none granted)
    std::optional<uint32_t> ran_function_identifier;  ///< RAN function the grant is for
    std::optional<uint32_t> periodicity;              ///< Least microseconds the RAN keeps between two indications (absent = not reported)
    std::optional<Cause> cause;                       ///< Why the subscription was refused (negative only)
    std::optional<std::string> detail;                ///< UTF-8 text for the cause, up to MAX_DETAIL_SIZE bytes
};

/**
 * @brief E3AP Indication Message structure
 */
struct IndicationMessage {
    uint32_t dapp_identifier{0};         ///< dApp the indication is for
    uint32_t ran_function_identifier{0}; ///< RAN function identifier
    std::vector<uint8_t> protocol_data;  ///< Opaque payload of the service model
};

/**
 * @brief E3AP dApp Control Action structure
 */
struct DAppControlAction {
    uint32_t dapp_identifier{0};         ///< dApp that sends the control
    uint32_t ran_function_identifier{0}; ///< RAN function the control is for
    uint32_t control_identifier{0};      ///< Control identifier
    std::vector<uint8_t> action_data;    ///< Opaque payload of the service model
    /// Correlation id of the xApp procedure this control re-issues; 0 when the
    /// dApp decided on its own. Optional on the wire, absent when 0.
    uint32_t sequence_id{0};
    /// True when the dApp wants a ControlResponse for this control. Written on
    /// the wire only when true, so false and absent are the same.
    bool request_ack{false};
};

/**
 * @brief E3AP Message Acknowledgment structure
 *
 * A RAN sends it, negative and with a cause, to refuse a message that has no
 * response of its own: a report, a release, a message that a dApp does not send, or
 * a PDU that does not decode. It sends no positive one. The answer to a control is
 * ControlResponse. A RAN ignores a MessageAck from a dApp.
 */
struct MessageAck {
    uint32_t request_id{0};              ///< ID of the request being acknowledged
    ResponseCode response_code{ResponseCode::NEGATIVE}; ///< Response code (positive/negative)
    std::optional<Cause> cause;          ///< Why the request was refused (negative only)
    std::optional<std::string> detail;   ///< UTF-8 text for the cause, up to MAX_DETAIL_SIZE bytes
};

/**
 * @brief E3AP Control Response structure
 *
 * The answer to a dApp control or an xApp control that asked for one
 * (`request_ack`). The RAN sends it for a dApp control, the dApp for an xApp
 * control. It also carries the refusals the RAN makes before a Service Model
 * sees a control, whether the control asked for an answer or not.
 */
struct ControlResponse {
    uint32_t request_id{0};              ///< Message id of the control this answers
    uint32_t dapp_identifier{0};         ///< dApp the control belongs to
    uint32_t ran_function_identifier{0}; ///< RAN function of the control
    uint32_t control_identifier{0};      ///< Control the answer is about
    ResponseCode response_code{ResponseCode::NEGATIVE}; ///< Response code (positive/negative)
    std::optional<Cause> cause;          ///< Why the control was refused (negative only)
    std::optional<std::string> detail;   ///< UTF-8 text for the cause, up to MAX_DETAIL_SIZE bytes
    /// What the Service Model reports about applying the control: opaque
    /// service-model content, 1..MAX_CONTROL_OUTCOME_SIZE bytes, absent when it has none.
    std::optional<std::vector<uint8_t>> control_outcome;
};

/**
 * @brief What a Service Model answers to a control (see ServiceModel::respond_to_control)
 */
struct ControlResult {
    ResponseCode response_code{ResponseCode::POSITIVE}; ///< Whether the control was applied
    std::optional<Cause> cause;          ///< Why not (negative only)
    std::optional<std::string> detail;   ///< UTF-8 text for the cause, up to MAX_DETAIL_SIZE bytes
    std::vector<uint8_t> outcome;        ///< Opaque service-model content; empty for none
};

/**
 * @brief E3AP dApp Report structure
 */
struct DAppReport {
    uint32_t dapp_identifier{0};         ///< dApp that sends the report
    uint32_t ran_function_identifier{0}; ///< RAN function the report is for
    std::vector<uint8_t> report_data;    ///< Opaque payload of the service model
    /// Correlation id assigned by the dApp; the head of the loop's chain.
    /// Mandatory on the wire.
    uint32_t sequence_id{0};
    uint64_t recv_seq{0};          ///< Set by the inbound loop; keys the [latrec] L-stage records
};

/**
 * @brief E3AP xApp Control Action structure
 */
struct XAppControlAction {
    uint32_t dapp_identifier{0};         ///< dApp the control is for
    uint32_t ran_function_identifier{0}; ///< RAN function the control is for
    std::vector<uint8_t> xapp_control_data;  ///< Opaque payload of the service model
    /// Correlation id copied by the RAN bridge from the E2SM-DAPP control
    /// header's sequence-id. Mandatory on the wire.
    uint32_t sequence_id{0};
    /// Set by the inbound loop from the wrapping E3-PDU's id field; not
    /// serialized, so it carries no ASN.1/JSON/Protobuf grammar of its own.
    uint32_t message_id{0};
    /// True when the RAN wants a ControlResponse from the dApp for this control.
    /// Written on the wire only when true.
    bool request_ack{false};
};

/**
 * @brief E3AP Release Message structure
 */
struct ReleaseMessage {
    uint32_t dapp_identifier{0};         ///< dApp identifier
};

/**
 * @brief Generic E3AP PDU using std::variant for type-safe union
 */
using PduChoice = std::variant<
    SetupRequest,
    SetupResponse,
    SubscriptionRequest,
    SubscriptionDelete,
    SubscriptionResponse,
    IndicationMessage,
    DAppControlAction,
    DAppReport,
    XAppControlAction,
    ReleaseMessage,
    MessageAck,
    ControlResponse
>;

/**
 * @brief Generic E3AP PDU structure
 */
struct Pdu {
    PduType type{PduType::SETUP_REQUEST};  ///< Which alternative of `choice` is set
    PduChoice choice;                      ///< The message itself
    uint32_t message_id{0};        ///< Unique message identifier
    uint64_t enqueue_seq{0};       ///< Set by queue_outbound; keys the [latrec] L-stage records

    /**
     * @brief Producer timestamp, in nanoseconds since the Unix epoch.
     *
     * Stamped from the realtime clock (see @ref now_realtime_ns) when the PDU
     * is constructed, so a caller gets one for free. Zero means "no producer
     * reference": every encoding transmits it as an absent field and decodes
     * an absent field back to zero, so the clock read is opt-out and a PDU
     * without a timestamp is a normal message rather than a malformed one.
     *
     * @warning Realtime, not monotonic. Never subtract it from a monotonic
     *          reading.
     */
    uint64_t timestamp{0};

    /// SetupRequest-typed PDU with a default-constructed message and a fresh timestamp.
    Pdu() : timestamp(now_realtime_ns()) {}

    /// PDU of type `t` with a default-constructed message and a fresh timestamp.
    /// @param t PDU type
    explicit Pdu(PduType t) : type(t), timestamp(now_realtime_ns()) {}

    /// PDU of type `t` that holds `data`, with a fresh timestamp.
    /// @param t PDU type; it must match the type of `data`
    /// @param data The message
    template<typename T>
    Pdu(PduType t, T&& data)
        : type(t), choice(std::forward<T>(data)), timestamp(now_realtime_ns()) {}

    /**
     * @brief Get PDU data with type checking
     * @tparam T Message type to look for
     * @return The message, or nullptr when the PDU holds another type
     */
    template<typename T>
    T* get_if() noexcept {
        return std::get_if<T>(&choice);
    }

    /**
     * @brief Get PDU data with type checking
     * @tparam T Message type to look for
     * @return The message, or nullptr when the PDU holds another type
     */
    template<typename T>
    const T* get_if() const noexcept {
        return std::get_if<T>(&choice);
    }
};

/**
 * @brief Configuration for E3Agent
 */
struct E3Config {
    /// Role: RAN (today's default — binds sockets) or DAPP (connects).
    E3Role role{E3Role::RAN};

    // RAN identification (used when role==RAN to advertise this RAN's id)
    std::string ran_identifier;  ///< Unique identifier for this RAN function (e.g. "DU-1")

    // dApp identification (used when role==DAPP to send in SetupRequest)
    std::string dapp_name{"libe3-dapp"};   ///< dApp name advertised in SetupRequest
    std::string dapp_version{"0.0.0"};      ///< dApp version advertised in SetupRequest
    std::string vendor;                     ///< Vendor name for SetupRequest (optional)

    std::string e3ap_version{"1.0.0"};  ///< E3AP protocol version advertised during setup

    // Transport configuration
#if defined(LIBE3_HAS_ZMQ) && !LIBE3_HAS_ZMQ
    // A build without ZeroMQ has no ZMQ connector to create, so defaulting to
    // it would make every default-constructed config fail to initialise. The
    // POSIX connector accepts the same ZMQ-style endpoint URIs (it strips the
    // scheme), so the endpoint defaults below need no counterpart.
    E3LinkLayer link_layer{E3LinkLayer::POSIX};            ///< Link-layer transport (ZMQ, POSIX or URING)
#else
    E3LinkLayer link_layer{E3LinkLayer::ZMQ};             ///< Link-layer transport (ZMQ, POSIX or URING)
#endif
    E3TransportLayer transport_layer{E3TransportLayer::IPC}; ///< Transport-layer protocol (SCTP, TCP, IPC)
    
    // Ports. The POSIX link serves everything on setup_port and ignores the other two;
    // the ZeroMQ link uses all three. The io_uring link is the POSIX link's wire: whatever
    // this structure says of the POSIX link holds for it too.
    uint16_t setup_port{9990};       ///< Port of the setup channel; the one port of the POSIX link
    uint16_t subscriber_port{9999};  ///< Port of the inbound control/subscription channel (ZeroMQ)
    uint16_t publisher_port{9991};   ///< Port of the outbound indication/publication channel (ZeroMQ)

    // Endpoints. The POSIX link serves everything on setup_endpoint and ignores the other two.
    // Its IPC path is /tmp/dapps/e3 unless setup_endpoint is set to something else; for TCP and
    // SCTP, "tcp://host:port" or "sctp://host:port" (a host in brackets for IPv6) names the host
    // and, if given, the port, and anything else means every address to listen on and
    // 127.0.0.1 to connect to.
    std::string setup_endpoint{"ipc:///tmp/dapps/setup"};            ///< Endpoint URI of the setup channel; the one endpoint of the POSIX link
    std::string subscriber_endpoint{"ipc:///tmp/dapps/dapp_socket"}; ///< Endpoint URI of the inbound channel (ZeroMQ)
    std::string publisher_endpoint{"ipc:///tmp/dapps/e3_socket"};    ///< Endpoint URI of the outbound channel (ZeroMQ)

    /**
     * @brief SO_SNDBUF and SO_RCVBUF of the SCTP sockets of the POSIX link, in bytes.
     *
     * Set on both peers before the association exists. With the Linux defaults an
     * SCTP message of megabytes waits seconds for the send buffer and the delayed
     * SACK; the library caps a PDU well below that today, so the setting shows only
     * once it grows. 0 keeps the kernel's size. Ignored by TCP, IPC and ZeroMQ.
     */
    size_t socket_buffer_bytes{2 * 1024 * 1024};

    /**
     * @brief Whether SCTP may delay the SACK of a message (POSIX link).
     *
     * false, the default, turns delayed SACK off, which is what OCUDU does on both
     * peers. Ignored by TCP, IPC and ZeroMQ.
     */
    bool sctp_delayed_sack{false};

    /**
     * @brief Literal addresses a dApp may connect from (POSIX link, RAN role, TCP and SCTP).
     *
     * A connection from any other address is closed at once. Empty accepts every
     * address, which is the default. An IPv4 address is written in dotted form
     * whether the RAN listens on IPv4 or on both families.
     */
    std::vector<std::string> allowed_peers;

    /**
     * @brief Most dApps connected at once (POSIX link, RAN role).
     *
     * A connection beyond it is closed at once. 0 is unlimited, the default.
     */
    size_t maximum_associations{0};
    
    // Encoding format
#if defined(LIBE3_ENABLE_ASN1)
    EncodingFormat encoding{EncodingFormat::ASN1}; ///< PDU encoding format (ASN.1 PER or JSON)
#elif defined(LIBE3_ENABLE_JSON)
    EncodingFormat encoding{EncodingFormat::JSON};  ///< PDU encoding format (ASN.1 PER or JSON)
#else // Fallback
    EncodingFormat encoding{EncodingFormat::ASN1};  ///< PDU encoding format (ASN.1 PER or JSON)
#endif
    
    // Timeouts (milliseconds)
    uint32_t connect_timeout_ms{5000}; ///< Connection establishment timeout in milliseconds
    uint32_t recv_timeout_ms{1000};    ///< Receive operation timeout in milliseconds
    uint32_t send_timeout_ms{1000};    ///< Send operation timeout in milliseconds

    /**
     * @brief Seconds a RAN waits for a message from a dApp with no subscription before it removes the dApp.
     *
     * RAN role only. A dApp that holds no live subscription and sends nothing
     * for this long is told with a ReleaseMessage, then its registration is
     * dropped. Only what the dApp sends counts, never what the RAN sends to it.
     * The time counts from the dApp's last message, from its registration if it
     * never spoke, or from the moment its last subscription ran out, whichever
     * is latest. A dApp that holds a subscription is kept, as Aerial and OCUDU
     * do; subscribed_dapp_idle_timeout_s decides for it. 0 never removes a dApp
     * for being quiet. The default is Aerial's 1800 s.
     */
    uint32_t dapp_idle_timeout_s{1800};

    /**
     * @brief Seconds a RAN waits for a message from a dApp that holds a subscription before it removes the dApp.
     *
     * RAN role only. As dapp_idle_timeout_s, for a dApp that holds a live
     * subscription: after this long without a message from it, the dApp is
     * told with a ReleaseMessage, its registration and subscriptions are
     * dropped, and a RAN function it was the last subscriber of is stopped.
     * Indications sent to the dApp do not count. 0, the default, never removes
     * a subscribed dApp for being quiet, as Aerial and OCUDU do: a dApp that
     * subscribes and then only listens stays. A POSIX RAN removes a dApp whose
     * connection closes in any case; on ZeroMQ, which cannot see a closed
     * connection, set this to remove a subscribed dApp that has gone away.
     */
    uint32_t subscribed_dapp_idle_timeout_s{0};

    /**
     * @brief Seconds a RAN keeps the id of a removed dApp before it gives the id to a new dApp.
     *
     * RAN role only. A dApp is removed when it releases, when it is released
     * for being quiet, or when its POSIX connection closes. Its id then stays
     * unused for this long, so that a late message or an xApp control that
     * still names it finds no dApp, not the next one. A new dApp gets the
     * lowest id that is neither in use nor held. Setup is refused with
     * resourceExhausted only when every id in 1..65535 is in use or held.
     * 0 gives the id to the next dApp at once. The default is OCUDU's 60 s;
     * Aerial never reuses an id. stop() forgets the held ids.
     */
    uint32_t dapp_id_hold_s{60};

    /**
     * @brief Seconds a RAN keeps the ids of a dApp whose link closed without a release, for its return.
     *
     * RAN role only, as OCUDU's restore_grace. It applies to a dApp that
     * presented a dAppInstance at its setup. When its POSIX connection closes
     * without a release, the RAN removes the dApp and its subscriptions, and
     * keeps its dApp id and its subscription ids for this long. A setup with
     * the same dAppInstance in that time gets the same dApp id. A subscription
     * request equal to one the dApp held (RAN function, telemetry and control
     * ids, periodicity) gets the same subscription id. The dApp subscribes
     * again: the subscriptions are not kept. When the time ends, the dApp id is
     * held for dapp_id_hold_s. A setup with the dAppInstance of a registered
     * dApp removes that dApp and closes its POSIX or io_uring connection, as
     * OCUDU does, and the new setup gets a new id. This is how a ZeroMQ RAN,
     * which cannot see a closed connection, removes a dApp that registers again.
     * 0 turns the grace off. The default is OCUDU's 10 s.
     * stop() forgets the kept ids.
     */
    uint32_t dapp_restore_grace_s{10};

    /**
     * @brief Milliseconds a dApp waits before it registers with the RAN again (dApp role).
     *
     * When the RAN releases the dApp or the connection to it is lost, or setup
     * did not complete, a dApp that was started with start() stops and starts
     * itself again after this long, and again every this long until the RAN
     * answers. The new session has none of the subscriptions of the old one,
     * and a new dApp id unless the RAN gives back the old one (see
     * dapp_restore_grace_s): the application subscribes again, and learns that the
     * dApp is back from the setup response handler. A dApp that called
     * release(), or stop(), is not restarted. 0 turns it off, so a dApp stays
     * down until the program calls stop() and start(). The default is
     * Aerial's one second.
     */
    uint32_t reconnect_interval_ms{1000};
    
    // Buffer sizes
    size_t receive_buffer_size{DEFAULT_BUFFER_SIZE}; ///< Size of the receive buffer in bytes
    size_t send_buffer_size{DEFAULT_BUFFER_SIZE};    ///< Size of the send buffer in bytes
    
    // Threading
    size_t io_threads{2};  ///< Number of I/O threads (used by ZMQ context)

    /**
     * @brief CPU core to pin the I/O threads to.
     *
     * When set to a non-negative value the inbound, outbound and report threads
     * are pinned to this logical CPU core via
     * pthread_setaffinity_np (Linux only; ignored on other platforms).
     * This eliminates cache-migration overhead and reduces scheduling jitter
     * in sub-millisecond control loops.
     *
     * -1 (default) disables core pinning.
     *
     * All of the agent's I/O threads share this core and take turns on it, so
     * libe3 skips the yield step of its queue waits: it would hold the core from
     * the inbound thread after each send. Unpinned threads run on cores of their
     * own, keep the yield step, and are faster when cores are free. See
     * docs/tuning.md.
     */
    int io_thread_affinity{-1};

    /**
     * @brief Nice value applied to the inbound, outbound and report threads.
     *
     * Range -20 (highest priority) to 19 (lowest priority), 0 = system
     * default.  A negative value reduces OS scheduling latency at the cost of
     * slightly less CPU time for other processes.  Requires appropriate
     * privileges for negative values (CAP_SYS_NICE on Linux).
     *
     * Applied via setpriority(PRIO_PROCESS, tid, value) on Linux.
     */
    int io_thread_niceness{0};

    // Logging level (0=none, 1=error, 2=warn, 3=info, 4=debug, 5=trace)
    int log_level{3};  ///< Logging verbosity: 0=none, 1=error, 2=warn, 3=info, 4=debug, 5=trace

    /**
     * @brief Path of the shared log file. Empty (default) => auto-generated.
     *
     * When left empty the library derives a per-process path of the form
     * `/tmp/e3_<role>[_<sanitized-id>]_<euid>.log` (see E3Interface ctor).
     * The trailing effective-uid keeps the file owned by whoever opens it,
     * which avoids `fs.protected_regular` blocking an O_CREAT re-open of a
     * /tmp file owned by a different user (e.g. a root gNB vs. a prior
     * non-sudo run). Set this explicitly to override the location entirely.
     */
    std::string log_path;
};

/**
 * @brief Timestamp type using steady_clock for monotonic time
 */
using Timestamp = std::chrono::time_point<std::chrono::steady_clock>;

/**
 * @brief dApp registration entry
 */
struct DAppEntry {
    uint32_t dapp_identifier{0};  ///< Assigned dApp identifier (1–100)
    Timestamp registered_time;     ///< Monotonic timestamp of when the dApp registered
    Timestamp last_seen;           ///< Monotonic timestamp of the last message from the dApp, of its registration, or of the end of its last subscription, whichever is latest
    uint64_t generation{0};        ///< Counts registrations: an id handed out again gets a higher one
};

/**
 * @brief Subscription entry representing dApp-RAN function association
 */
struct SubscriptionEntry {
    uint32_t dapp_identifier{0};  ///< Identifier of the subscribed dApp
    uint32_t ran_function_id{0};  ///< RAN function the dApp is subscribed to
    Timestamp created_time;        ///< Monotonic timestamp of when the subscription was created
};

// Utility functions for type conversions

/**
 * @brief Convert PduType to string representation
 * @param type PDU type
 * @return A static name, "unknown" for a value outside the enumeration
 */
inline const char* pdu_type_to_string(PduType type) noexcept {
    switch (type) {
        case PduType::SETUP_REQUEST: return "SetupRequest";
        case PduType::SETUP_RESPONSE: return "SetupResponse";
        case PduType::SUBSCRIPTION_REQUEST: return "SubscriptionRequest";
        case PduType::SUBSCRIPTION_DELETE: return "SubscriptionDelete";
        case PduType::SUBSCRIPTION_RESPONSE: return "SubscriptionResponse";
        case PduType::INDICATION_MESSAGE: return "IndicationMessage";
        case PduType::DAPP_CONTROL_ACTION: return "DAppControlAction";
        case PduType::DAPP_REPORT: return "DAppReport";
        case PduType::XAPP_CONTROL_ACTION: return "XAppControlAction";
        case PduType::RELEASE_MESSAGE: return "ReleaseMessage";
        case PduType::MESSAGE_ACK: return "MessageAck";
        case PduType::CONTROL_RESPONSE: return "ControlResponse";
        default: return "unknown";
    }
}

/**
 * @brief Convert ActionType to string representation
 * @param type Action type
 * @return A static name, "unknown" for a value outside the enumeration
 */
inline const char* action_type_to_string(ActionType type) noexcept {
    switch (type) {
        case ActionType::INSERT: return "insert";
        case ActionType::UPDATE: return "update";
        case ActionType::DELETE: return "delete";
        default: return "unknown";
    }
}

/**
 * @brief Convert ResponseCode to string representation
 * @param code Response code
 * @return "positive" or "negative", "unknown" for a value outside the enumeration
 */
inline const char* response_code_to_string(ResponseCode code) noexcept {
    switch (code) {
        case ResponseCode::POSITIVE: return "positive";
        case ResponseCode::NEGATIVE: return "negative";
        default: return "unknown";
    }
}

/**
 * @brief Convert Cause to the name E3AP gives it in JSON and in logs
 * @param cause Cause to name
 * @return The camelCase name, for example "unsupportedIdentifier"; "unspecified" for a value outside the enumeration
 */
inline const char* cause_to_string(Cause cause) noexcept {
    switch (cause) {
        case Cause::UNSPECIFIED: return "unspecified";
        case Cause::PROTOCOL_ERROR: return "protocolError";
        case Cause::SETUP_REQUIRED: return "setupRequired";
        case Cause::SETUP_ALREADY_COMPLETE: return "setupAlreadyComplete";
        case Cause::UNSUPPORTED_PROTOCOL_VERSION: return "unsupportedProtocolVersion";
        case Cause::UNSUPPORTED_RAN_FUNCTION: return "unsupportedRanFunction";
        case Cause::UNSUPPORTED_IDENTIFIER: return "unsupportedIdentifier";
        case Cause::INVALID_REQUEST: return "invalidRequest";
        case Cause::NOT_FOUND: return "notFound";
        case Cause::DUPLICATE: return "duplicate";
        case Cause::RESOURCE_EXHAUSTED: return "resourceExhausted";
        case Cause::AUTHORIZATION_REJECTED: return "authorizationRejected";
        case Cause::PAYLOAD_TOO_LARGE: return "payloadTooLarge";
        case Cause::TRANSPORT_OVERRUN: return "transportOverrun";
        case Cause::SHUTTING_DOWN: return "shuttingDown";
        default: return "unspecified";
    }
}

/**
 * @brief Read a Cause from its E3AP name
 * @param name camelCase name, for example "unsupportedIdentifier"
 * @return The cause; Cause::UNSPECIFIED for a name this version does not know, so a
 *         peer that adds a cause is still read as a refusal
 */
inline Cause cause_from_string(const std::string& name) noexcept {
    for (uint8_t v = 0; v <= static_cast<uint8_t>(Cause::SHUTTING_DOWN); ++v) {
        if (name == cause_to_string(static_cast<Cause>(v))) return static_cast<Cause>(v);
    }
    return Cause::UNSPECIFIED;
}

/**
 * @brief Read a Cause from its wire value
 * @param value Enumeration value as APER or Protocol Buffers carries it
 * @return The cause; Cause::UNSPECIFIED for a value this version does not know
 */
inline Cause cause_from_value(long value) noexcept {
    return (value >= 0 && value <= static_cast<long>(Cause::SHUTTING_DOWN))
        ? static_cast<Cause>(value) : Cause::UNSPECIFIED;
}

/**
 * @brief Convert ErrorCode to string representation
 * @param code Error code
 * @return A short description, "Unknown error" for a value outside the enumeration
 */
inline const char* error_code_to_string(ErrorCode code) noexcept {
    switch (code) {
        case ErrorCode::SUCCESS: return "Success";
        case ErrorCode::INVALID_PARAM: return "Invalid parameter";
        case ErrorCode::NOT_INITIALIZED: return "Not initialized";
        case ErrorCode::ALREADY_INITIALIZED: return "Already initialized";
        case ErrorCode::NOT_CONNECTED: return "Not connected";
        case ErrorCode::CONNECTION_FAILED: return "Connection failed";
        case ErrorCode::TIMEOUT: return "Timeout";
        case ErrorCode::ENCODE_FAILED: return "Encode failed";
        case ErrorCode::DECODE_FAILED: return "Decode failed";
        case ErrorCode::SM_NOT_FOUND: return "Service Model not found";
        case ErrorCode::SM_ALREADY_REGISTERED: return "Service Model already registered";
        case ErrorCode::BUFFER_TOO_SMALL: return "Buffer too small";
        case ErrorCode::INTERNAL_ERROR: return "Internal error";
        case ErrorCode::SUBSCRIPTION_EXISTS: return "Subscription already exists";
        case ErrorCode::SUBSCRIPTION_NOT_FOUND: return "Subscription not found";
        case ErrorCode::DAPP_NOT_REGISTERED: return "dApp not registered";
        case ErrorCode::TRANSPORT_ERROR: return "Transport error";
        case ErrorCode::STATE_ERROR: return "State error";
        case ErrorCode::SM_START_FAILED: return "Service Model start failed";
        case ErrorCode::NOT_FOUND: return "Not found";
        case ErrorCode::CANCELLED: return "Operation cancelled";
        default: return "Unknown error";
    }
}

/**
 * @brief Convert AgentState to string representation
 * @param state Agent state
 * @return A static name, "Unknown" for a value outside the enumeration
 */
inline const char* agent_state_to_string(AgentState state) noexcept {
    switch (state) {
        case AgentState::UNINITIALIZED: return "Uninitialized";
        case AgentState::INITIALIZED: return "Initialized";
        case AgentState::CONNECTING: return "Connecting";
        case AgentState::CONNECTED: return "Connected";
        case AgentState::RUNNING: return "Running";
        case AgentState::STOPPING: return "Stopping";
        case AgentState::STOPPED: return "Stopped";
        case AgentState::ERROR: return "Error";
        default: return "Unknown";
    }
}

/**
 * @brief Convert E3Role to string representation
 * @param role Role
 * @return "ran" or "dapp", "unknown" for a value outside the enumeration
 */
inline const char* role_to_string(E3Role role) noexcept {
    switch (role) {
        case E3Role::RAN: return "ran";
        case E3Role::DAPP: return "dapp";
        default: return "unknown";
    }
}

/**
 * @brief Convert E3LinkLayer to string representation
 * @param layer Link layer
 * @return "zmq", "posix" or "uring", "unknown" for a value outside the enumeration
 */
inline const char* link_layer_to_string(E3LinkLayer layer) noexcept {
    switch (layer) {
        case E3LinkLayer::ZMQ: return "zmq";
        case E3LinkLayer::POSIX: return "posix";
        case E3LinkLayer::URING: return "uring";
        default: return "unknown";
    }
}

/**
 * @brief Convert E3TransportLayer to string representation
 * @param layer Transport layer
 * @return "sctp", "tcp" or "ipc", "unknown" for a value outside the enumeration
 */
inline const char* transport_layer_to_string(E3TransportLayer layer) noexcept {
    switch (layer) {
        case E3TransportLayer::SCTP: return "sctp";
        case E3TransportLayer::TCP: return "tcp";
        case E3TransportLayer::IPC: return "ipc";
        default: return "unknown";
    }
}

} // namespace libe3

#endif // LIBE3_TYPES_HPP
