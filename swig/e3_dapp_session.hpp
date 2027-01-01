/**
 * @file e3_dapp_session.hpp
 * @brief Python-facing dApp session over libe3 — batched, low-latency seam.
 *
 * @section why Why this class exists
 * libe3's core @ref libe3::E3Agent drives the dApp role with `std::function`
 * handlers (@ref libe3::E3Agent::set_indication_handler et al.). SWIG cannot
 * bridge those callbacks to Python across libe3's inbound worker threads
 * without either running Python under the GIL *on the hot thread* (directors —
 * deadlock-prone, serialises dispatch) or paying a GIL round-trip per message.
 * Both are unacceptable at the E3AP target rate (real-time, sub-millisecond
 * cadence, very high message throughput).
 *
 * @ref libe3::py::DAppSession is the answer: it owns an @ref libe3::E3Agent in
 * DAPP role, registers the C++ handlers itself, and funnels every inbound
 * message into a **bounded lock-free ring** (@ref libe3::LockFreeQueue). Python
 * drains that ring in **batches** via @ref libe3::py::DAppSession::poll_events "poll_events", so one GIL acquire and
 * one Python↔C++ boundary crossing are amortised across many messages. The
 * SWIG wrapper releases the GIL around the blocking calls (see swig/libe3.i,
 * `%module(threads="1")`), so libe3's C++ threads never stall on Python.
 *
 * The E3SM (service-model) payloads stay opaque here (`std::vector<uint8_t>`);
 * dApp-library encodes/decodes them in Python. This class is E3AP only, mirroring
 * the OAI split where libe3 owns E3AP and the SM owns encode/decode.
 *
 * @section lifecycle Lifecycle
 * ctor (registers handlers) → @ref libe3::py::DAppSession::start "start" → @ref libe3::py::DAppSession::wait_for_setup "wait_for_setup" →
 * (read setup via @ref libe3::py::DAppSession::dapp_id "dapp_id" / setup accessors) → @ref libe3::py::DAppSession::subscribe "subscribe" →
 * loop: @ref libe3::py::DAppSession::poll_events "poll_events" + @ref libe3::py::DAppSession::send_control "send_control" / @ref libe3::py::DAppSession::send_report "send_report" →
 * @ref libe3::py::DAppSession::release "release" → @ref libe3::py::DAppSession::stop "stop".
 *
 * @section rejected Rejected alternatives (auditable)
 * - SWIG directors: run the Python callback on libe3's inbound thread under the
 *   GIL — serialises dispatch, deadlock-prone if Python re-enters libe3.
 * - per-message poll: one GIL round-trip + one boundary crossing per message
 *   caps throughput; batching is strictly better with no added latency (the
 *   ring still wakes on the first event).
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef LIBE3_PY_E3_DAPP_SESSION_HPP
#define LIBE3_PY_E3_DAPP_SESSION_HPP

#include <libe3/types.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace libe3 {
namespace py {

/**
 * @brief Discriminator for @ref libe3::py::E3Event.
 */
enum E3EventKind {
    E3_EVENT_NONE = 0,                  ///< placeholder (never enqueued)
    E3_EVENT_INDICATION = 1,            ///< RAN → dApp IndicationMessage
    E3_EVENT_XAPP_CONTROL = 2,          ///< xApp → dApp XAppControlAction
    E3_EVENT_SUBSCRIPTION_RESPONSE = 3, ///< RAN → dApp SubscriptionResponse
    E3_EVENT_SETUP_RESPONSE = 4,        ///< RAN → dApp SetupResponse
    E3_EVENT_MESSAGE_ACK = 5,           ///< RAN → dApp MessageAck: the RAN refused a message of this dApp that has no response of its own
    E3_EVENT_DISCONNECT = 6,            ///< the RAN is gone; see E3Event::disconnect_reason
    E3_EVENT_CONTROL_RESPONSE = 7,      ///< RAN → dApp ControlResponse
    E3_EVENT_MESSAGE_DROPPED = 8,       ///< a message was dropped for its length; see E3Event::dropped_size
    E3_EVENT_RAN_RESTARTED = 9          ///< the RAN restarted: its ranInstance changed since the previous setup; comes before the E3_EVENT_SETUP_RESPONSE
};

/**
 * @brief One inbound E3AP event, POD-flat for a clean SWIG crossing.
 *
 * `payload` carries the opaque E3SM bytes for indications
 * (protocol_data) and xApp controls (xapp_control_data); it is empty for
 * subscription/setup responses. Fields not relevant to a given
 * `kind` are left zero, except where noted.
 *
 * A subscription response also carries the grant: `ran_function_id` (0 = not
 * reported), `periodicity`, and the id lists, valid only when their has_* flag is set.
 *
 * A negative subscription response, setup response or message ack also carries why:
 * `cause` (a @ref libe3::Cause value, -1 when the RAN gave none, as Aerial does) and
 * `detail` (the RAN's text, empty when there is none). A dApp reads them to decide what
 * to do, for example to drop a control the RAN function does not offer and subscribe again.
 */
struct E3Event {
    int kind{E3_EVENT_NONE};        ///< one of @ref E3EventKind
    uint32_t dapp_id{0};            ///< dApp identifier the message targets
    uint32_t ran_function_id{0};    ///< RAN function (indication / xApp control / subscription response)
    uint32_t subscription_id{0};    ///< subscription id (subscription response)
    uint32_t request_id{0};         ///< request/message id (subscription response / control response / xApp control); for a control response, the id `send_control` returned
    uint32_t sequence_id{0};        ///< loop correlation id (xApp control); echo it on the control you re-issue
    uint32_t control_id{0};         ///< control identifier (control response)
    bool request_ack{false};        ///< xApp control: the RAN wants a control response; answer it with send_control_response
    bool has_outcome{false};        ///< control response: `payload` is the Service Model's outcome
    int response_code{-1};          ///< 0=positive, 1=negative, -1=n/a
    int disconnect_reason{-1};      ///< disconnect: 0=released by RAN, 1=connection lost, -1=n/a
    uint64_t dropped_size{0};       ///< message dropped: its length in octets, 0 where the link cannot say
    uint64_t dropped_limit{0};      ///< message dropped: the limit it was measured against (MAX_E3_PDU_SIZE)
    std::vector<uint8_t> payload;   ///< opaque E3SM bytes (indication / xApp control)
    long periodicity{-1};           ///< least microseconds the RAN keeps between two indications (subscription response), -1 = not reported
    int cause{-1};                  ///< why a negative response (setup, subscription or control) was refused, a libe3::Cause value 0 to 14; -1 = none given
    std::string detail;             ///< the RAN's text for the refusal; empty = none given
    bool has_telemetry_granted{false};          ///< telemetry_granted was reported
    bool has_control_granted{false};            ///< control_granted was reported
    std::vector<uint32_t> telemetry_granted;    ///< granted telemetry ids
    std::vector<uint32_t> control_granted;      ///< granted control ids
    uint64_t trace_seq{0};          ///< set when queued; keys the [latrec] LQ-stage records
    // NOTE: in Python (libe3py) the payload is read via ev.get_payload(), which
    // returns native `bytes`. SWIG member getters return a wrapped vector, so the
    // binding exposes the payload as a by-value method instead (see swig/libe3.i);
    // likewise the granted lists, via get_telemetry_granted() / get_control_granted().
};

/**
 * @brief dApp-role E3AP session with a batched, lock-free inbound ring.
 *
 * Thread model: two producers push into the ring — the setup-response handler
 * (libe3 setup thread) and the other handlers (libe3 inbound thread), which run
 * concurrently at startup; the Python drainer thread is the single consumer via
 * @ref poll_events. The ring is MPMC, so this is safe (do not "optimize" it to
 * SPSC). All outbound verbs are thread-safe (delegated to @ref libe3::E3Agent).
 */
class DAppSession {
public:
    /**
     * @brief Construct the session and register all inbound handlers.
     * @param config Agent config; `role` is forced to @ref E3Role::DAPP.
     * @param queue_capacity Inbound ring capacity (rounded up to a power of
     *        two). Sized for high-throughput headroom; overflow increments the
     *        drop counter (@ref dropped_events) rather than blocking libe3.
     */
    explicit DAppSession(libe3::E3Config config, std::size_t queue_capacity = 8192);
    ~DAppSession();

    DAppSession(const DAppSession&) = delete;
    DAppSession& operator=(const DAppSession&) = delete;

    /** @brief Start the agent, re-arming the inbound ring so a stop()->start()
     *  cycle works again. @return ErrorCode as int. */
    int start();
    /** @brief Block until the setup handshake completes. @param timeout_ms longest wait, in milliseconds. @return ErrorCode as int. */
    int wait_for_setup(int timeout_ms);
    /** @brief Send a ReleaseMessage (session keeps running until @ref stop). @return ErrorCode as int. */
    int release();
    /** @brief Stop the agent and shut down the ring so a blocked @ref poll_events
     *  returns an empty batch (i.e. empty-after-stop means "done"). Restartable
     *  via @ref start. */
    void stop();

    /** @brief dApp id assigned at setup. @return the id, or -1 if not yet assigned. */
    long dapp_id() const;
    /** @brief RAN identifier from the SetupResponse. @return the identifier, or "" if none. */
    std::string ran_identifier() const;

    /** @brief SetupResponse code. @return 0=positive, 1=negative, -1=not received. */
    int setup_response_code() const;
    /** @brief Number of RAN functions advertised in the SetupResponse. @return the count. */
    std::size_t setup_ran_function_count() const;
    /** @brief RAN function id of an advertised entry. @param i index of the entry. @return the id, 0 if out of range. */
    uint32_t setup_ran_function_id(std::size_t i) const;
    /** @brief Telemetry ids of an advertised entry. @param i index of the entry. @return the ids. */
    std::vector<uint32_t> setup_ran_function_telemetry(std::size_t i) const;
    /** @brief Control ids of an advertised entry. @param i index of the entry. @return the ids. */
    std::vector<uint32_t> setup_ran_function_control(std::size_t i) const;
    /** @brief Opaque ranFunctionData bytes of an advertised entry. @param i index of the entry. @return the bytes. */
    std::vector<uint8_t> setup_ran_function_data(std::size_t i) const;

    /**
     * @brief Subscribe to a RAN function (after a positive setup).
     * @param ran_function_id RAN function to subscribe to
     * @param telemetry_ids telemetry identifiers requested
     * @param control_ids control identifiers requested
     * @param sub_time_ms subscription time in seconds (the name is historical), or
     *        -1 for unset. 0 is no limit. The RAN ends the subscription when it runs out.
     * @param periodicity microseconds between indications, 0 = every event, or -1 for
     *        unset. Over ASN.1 the range is 0 to 60000000. An OCUDU RAN reads the
     *        same number as milliseconds.
     * @return the assigned request id (positive, 1..4294967295) on success, so
     *         the caller can correlate the SubscriptionResponse by its
     *         request_id; a negative ErrorCode on failure.
     */
    int64_t subscribe(uint32_t ran_function_id,
                  std::vector<uint32_t> telemetry_ids,
                  std::vector<uint32_t> control_ids,
                  int sub_time_ms,
                  int periodicity);
    /** @brief Delete a previously created subscription. @param ran_function_id RAN function it was for. @return ErrorCode as int. */
    int unsubscribe(uint32_t ran_function_id);

    /**
     * @brief Send a dApp control action to the RAN.
     * @param ran_function_id RAN function the control is for
     * @param control_id control identifier granted by the RAN
     * @param action_data opaque E3SM control payload
     * @param sequence_id correlation id of the xApp procedure this control
     *        re-issues; 0 when the dApp decided on its own.
     * @param request_ack true to ask the RAN for a control response (an
     *        E3_EVENT_CONTROL_RESPONSE event) once it has dealt with the control.
     *        The RAN answers a control it refuses itself either way.
     * @return the assigned message id (positive, 1..4294967295) on success, so
     *         the caller can correlate a later response by id; a negative
     *         ErrorCode on failure. Returned as int64_t because a message id
     *         now spans the full uint32 range and would alias onto the negative
     *         error codes if narrowed to int.
     */
    int64_t send_control(uint32_t ran_function_id, uint32_t control_id,
                         std::vector<uint8_t> action_data,
                         uint32_t sequence_id = 0,
                         bool request_ack = false);
    /**
     * @brief Send a dApp report to the RAN.
     * @param ran_function_id RAN function the report is for
     * @param report_data opaque E3SM report payload
     * @param sequence_id correlation id this dApp assigns to the detection;
     *        mandatory on the wire, 1..4294967295 (0 is refused with
     *        INVALID_PARAM).
     * @return the assigned message id (positive, 1..4294967295) on success, so
     *         the caller can correlate a later response by id; a negative
     *         ErrorCode on failure.
     */
    int64_t send_report(uint32_t ran_function_id, std::vector<uint8_t> report_data,
                        uint32_t sequence_id);
    /** @brief Acknowledge a request. DEPRECATED TO BE REMOVED: answer an xApp control with send_control_response. @param request_id request being acknowledged. @param response_code 0=positive,1=negative. @return ErrorCode as int. */
    int send_message_ack(uint32_t request_id, int response_code);

    /**
     * @brief Answer an xApp control that has `request_ack` (E3_EVENT_XAPP_CONTROL).
     * @param request_id the event's `request_id`
     * @param ran_function_id the event's `ran_function_id`
     * @param control_id the control the dApp applied, from the list the RAN advertised for the function
     * @param response_code 0=applied (positive), 1=not applied (negative)
     * @param cause why not, a libe3 Cause value 0 to 14, or -1 for none
     * @param detail text for the cause, up to 512 bytes, empty for none
     * @param outcome what the dApp reports about the control, up to 32768 bytes, empty for none
     * @return ErrorCode as int.
     */
    int send_control_response(uint32_t request_id, uint32_t ran_function_id, uint32_t control_id,
                              int response_code, int cause, std::string detail,
                              std::vector<uint8_t> outcome);

    /**
     * @brief Drain up to @p max_batch inbound events, waiting up to
     *        @p timeout_ms for the first.
     *
     * Blocks on the ring for the first event (latency ≈ ring wakeup), then
     * sweeps up any further already-queued events without blocking.
     * @p timeout_ms <= 0 polls non-blocking (does not busy-wait). Returns an
     * empty vector on a quiet tick or after @ref stop. The SWIG wrapper releases
     * the GIL for the whole call so libe3's threads run freely while Python waits.
     * @param max_batch most events to return
     * @param timeout_ms longest wait for the first event, in milliseconds
     * @return the events, empty on a quiet tick or after stop
     */
    std::vector<E3Event> poll_events(std::size_t max_batch, int timeout_ms);

    /** @brief Total inbound events dropped due to ring overflow (backpressure). @return the count. */
    unsigned long long dropped_events() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace py
} // namespace libe3

#endif // LIBE3_PY_E3_DAPP_SESSION_HPP
