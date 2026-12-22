/**
 * @file e3_interface.cpp
 * @brief E3Interface implementation
 *
 * Ported from the original C implementation's e3_agent.c
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "libe3/e3_interface.hpp"
#include "libe3/logger.hpp"
#include "libe3/latrec.h"
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <signal.h>
#include <string>
#include <tuple>

#ifdef __linux__
#include <pthread.h>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace libe3 {

namespace {
constexpr const char* LOG_TAG = "E3Iface";

// How often subscriptions whose time has run out are looked for. On the RAN,
// dispatch already skips an expired subscription, so this only bounds how late
// its SM is stopped and the status handler told.
constexpr auto EXPIRY_SWEEP_INTERVAL = std::chrono::milliseconds(250);

// How long stop() waits for the releases it queued to leave. OCUDU waits as long
// for its associations to close.
constexpr auto RELEASE_FLUSH_TIMEOUT = std::chrono::milliseconds(500);

/// Counts a ReleaseMessage as sent, or dropped, when the outbound loop is done
/// with it, whichever way the loop leaves its turn.
struct ReleaseDoneGuard {
    std::atomic<uint32_t>& in_flight;
    bool is_release;
    ~ReleaseDoneGuard() {
        if (is_release) in_flight.fetch_sub(1, std::memory_order_acq_rel);
    }
};

/// The dApp that sent @p pdu, or 0 for a PDU that names none (a setup request,
/// or a type a dApp does not send).
uint32_t dapp_id_of(const Pdu& pdu) {
    if (const auto* m = std::get_if<SubscriptionRequest>(&pdu.choice)) return m->dapp_identifier;
    if (const auto* m = std::get_if<SubscriptionDelete>(&pdu.choice)) return m->dapp_identifier;
    if (const auto* m = std::get_if<DAppControlAction>(&pdu.choice)) return m->dapp_identifier;
    if (const auto* m = std::get_if<DAppReport>(&pdu.choice)) return m->dapp_identifier;
    if (const auto* m = std::get_if<ReleaseMessage>(&pdu.choice)) return m->dapp_identifier;
    if (const auto* m = std::get_if<ControlResponse>(&pdu.choice)) return m->dapp_identifier;
    return 0;
}

/// The dApp that an outbound @p pdu is for, or 0 for a PDU that names none.
uint32_t target_dapp_of(const Pdu& pdu) {
    if (const auto* m = std::get_if<SubscriptionResponse>(&pdu.choice)) return m->dapp_identifier;
    if (const auto* m = std::get_if<IndicationMessage>(&pdu.choice)) return m->dapp_identifier;
    if (const auto* m = std::get_if<XAppControlAction>(&pdu.choice)) return m->dapp_identifier;
    if (const auto* m = std::get_if<ReleaseMessage>(&pdu.choice)) return m->dapp_identifier;
    if (const auto* m = std::get_if<ControlResponse>(&pdu.choice)) return m->dapp_identifier;
    return 0;
}

/**
 * @brief Build the default log-file path for a given role/identifier.
 *
 * Produces `/tmp/e3_<role>[_<sanitized-id>]_<euid>.log`. The id is sanitized
 * to `[A-Za-z0-9._-]` (other bytes become '_') and omitted when empty. The
 * effective uid is appended so the file is always owned by the opener,
 * sidestepping `fs.protected_regular` denials in sticky /tmp.
 */
std::string default_log_path(E3Role role, const std::string& id) {
    std::string san;
    san.reserve(id.size());
    for (char c : id) {
        san.push_back((std::isalnum(static_cast<unsigned char>(c)) ||
                       c == '.' || c == '_' || c == '-')
                          ? c
                          : '_');
    }
    std::string path = "/tmp/e3_";
    path += (role == E3Role::DAPP) ? "dapp" : "agent";
    if (!san.empty()) {
        path += '_';
        path += san;
    }
#ifdef __linux__
    path += '_';
    path += std::to_string(static_cast<unsigned long>(geteuid()));
#endif
    path += ".log";
    return path;
}

/**
 * @brief Tell whether io_thread_affinity puts the I/O threads on one core.
 *
 * Pinning is Linux only; elsewhere the setting is ignored and the threads float.
 *
 * @param affinity  Logical CPU core from E3Config::io_thread_affinity, -1 when unset.
 * @return true when every I/O thread is pinned to that one core.
 */
constexpr bool pins_io_threads(int affinity) noexcept {
#ifdef __linux__
    return affinity >= 0;
#else
    (void)affinity;
    return false;
#endif
}

/**
 * @brief Apply CPU-affinity and niceness to the calling thread, then open its
 *        latrec ring.
 *
 * Invoked at the very start of each I/O thread so that the settings take
 * effect before any real work begins.
 *
 * @param affinity  Logical CPU core to pin to, or -1 to skip pinning.
 * @param niceness  Nice value in [-20, 19], or 0 to skip.
 * @param role      latrec ring name for this thread (see LATREC_ROLE_* below).
 */
void apply_thread_config(int affinity, int niceness, const char* role) noexcept {
#ifdef __linux__
    if (affinity >= 0) {
        cpu_set_t cpuset;
        CPU_ZERO(&cpuset);
        CPU_SET(static_cast<size_t>(affinity), &cpuset);
        // Non-fatal, but say so: a silent miss looks identical to a working pin.
        int rc = pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset);
        if (rc != 0) {
            E3_LOG_WARN(LOG_TAG) << "Failed to pin " << role << " thread to core "
                                 << affinity << ": " << std::strerror(rc)
                                 << " (thread left unpinned)";
        } else {
            E3_LOG_INFO(LOG_TAG) << "Pinned " << role << " thread to core " << affinity;
        }
    }
    if (niceness != 0) {
        // Use the kernel TID so only this thread's scheduling priority changes.
        // syscall(SYS_gettid) returns the kernel thread ID as a long; cast it
        // to pid_t first, then to the id_t expected by setpriority(PRIO_PROCESS).
        auto tid = static_cast<id_t>(static_cast<pid_t>(syscall(SYS_gettid)));
        // Non-fatal: negative values require CAP_SYS_NICE.
        if (setpriority(PRIO_PROCESS, tid, niceness) == -1) {
            E3_LOG_WARN(LOG_TAG) << "Failed to set niceness " << niceness << " on "
                                 << role << " thread: " << std::strerror(errno);
        }
    }
#else
    (void)affinity;
    (void)niceness;
#endif
    // Open this thread's latrec ring up front: the stamp path never opens one,
    // and doing it after pinning faults the mapping on the local NUMA node.
    latrec_tls_open_as(role);
}

/* latrec ring names for the threads libe3 starts; an unnamed ring falls back to
 * the program name, which is the same for all of them. They also select the
 * per-role LATREC_ENTRIES_LOG2_<ROLE> sizing override. The RAN and dApp roles
 * run in separate processes, so the two sides reuse one name per function. */
constexpr const char* LATREC_ROLE_OUTBOUND = "libe3.outbound";
constexpr const char* LATREC_ROLE_INBOUND  = "libe3.inbound";
constexpr const char* LATREC_ROLE_REPORT   = "libe3.report";
constexpr const char* LATREC_ROLE_SETUP    = "libe3.setup";
#ifdef LIBE3_ENABLE_LATREC
constexpr const char* LATREC_ROLE_CONTEXT  = "libe3.context";
#endif

// Byte limits of E3-Name and E3-Version in e3ap-1.0.0.asn1.
constexpr size_t MAX_NAME_BYTES = 64;
constexpr size_t MAX_VERSION_BYTES = 32;

// Largest periodicity e3ap-1.0.0.asn1 carries, in microseconds.
constexpr uint32_t MAX_PERIODICITY_US = 60000000;

// OCTET STRING (SIZE (1..n)) refuses an empty string, so a name the config
// left unset goes out as a placeholder on every encoding.
std::string name_or_unknown(const std::string& name) {
    return name.empty() ? "unknown" : name;
}

// Over ASN.1 an out-of-range string fails the setup encode, which aborts a RAN
// answering its first dApp. Refuse the config up front instead.
bool wire_text_fits(const char* field, const std::string& value, size_t max_bytes,
                    bool may_be_empty) {
    if (value.size() > max_bytes || (value.empty() && !may_be_empty)) {
        E3_LOG_ERROR(LOG_TAG) << "Config " << field << " is " << value.size()
                              << " bytes; ASN.1 allows "
                              << (may_be_empty ? 0 : 1) << ".." << max_bytes;
        return false;
    }
    return true;
}

// dAppInstance and ranInstance: 16 random octets.
E3Instance random_instance() {
    std::random_device source;
    E3Instance id{};
    for (size_t i = 0; i < id.size(); i += 4) {
        const uint32_t word = source();
        for (size_t k = 0; k < 4; ++k) {
            id[i + k] = static_cast<uint8_t>(word >> (8 * k));
        }
    }
    return id;
}

std::string instance_to_string(const E3Instance& id) {
    static const char digits[] = "0123456789abcdef";
    std::string text;
    for (uint8_t octet : id) {
        text.push_back(digits[octet >> 4]);
        text.push_back(digits[octet & 0x0F]);
    }
    return text;
}
} // anonymous namespace

uint32_t E3Interface::generate_message_id() {
    // Monotonic over the ASN.1 E3-MessageID (1..4294967295) range, skipping 0
    // (the grammar's lower bound is 1). A 32-bit counter does not wrap within
    // any realistic run, so an id identifies a request uniquely rather than
    // only across the in-flight window.
    const uint64_t n = next_message_id_.fetch_add(1, std::memory_order_relaxed);
    return static_cast<uint32_t>(n % 0xFFFFFFFFull) + 1;
}

void E3Interface::remember_subscription_op(
        uint32_t request_id, uint32_t ran_function_id, bool is_delete,
        std::optional<uint32_t> subscription_time_s) {
    std::lock_guard<std::mutex> lk(pending_subscriptions_mutex_);
    pending_subscriptions_[request_id] =
        PendingSubscriptionOp{ran_function_id, is_delete, subscription_time_s};
}

void E3Interface::forget_subscription_op(uint32_t request_id) {
    std::lock_guard<std::mutex> lk(pending_subscriptions_mutex_);
    pending_subscriptions_.erase(request_id);
}

uint32_t E3Interface::sanitize_request_message_id(uint32_t request_id) {
    // E3-MessageID is 1..4294967295: every non-zero id can be echoed, a peer
    // that counts across message types (Aerial) passes 1000 within seconds.
    if (request_id != 0) {
        return request_id;
    }
    return generate_message_id();
}

E3Interface::E3Interface(const E3Config& config)
    : config_(config)
{
    // Suppress shared log-file writes when logging is disabled. This lets
    // multiple E3Interface instances (e.g. a RAN-role and a dApp-role one in
    // the same process — integration tests, the latency benchmark, or
    // production multi-peer dApps) coexist without racing on the same file.
    if (config.log_level > 0) {
        std::string log_path = config.log_path;
        if (log_path.empty()) {
            const std::string& id = (config.role == E3Role::DAPP)
                ? config.dapp_name
                : config.ran_identifier;
            log_path = default_log_path(config.role, id);
        }
        Logger::instance().set_log_file(log_path);
    }
    Logger::instance().set_level(config.log_level);
    if (config.role == E3Role::DAPP) {
        dapp_instance_ = random_instance();
    }
    E3_LOG_INFO(LOG_TAG) << "E3Interface created (role=" << role_to_string(config.role) << ")";
}

E3Interface::~E3Interface() {
    stop();
    E3_LOG_INFO(LOG_TAG) << "E3Interface destroyed";
}

ErrorCode E3Interface::init() {
    if (state_.load() != AgentState::UNINITIALIZED) {
        E3_LOG_WARN(LOG_TAG) << "Interface already initialized";
        return ErrorCode::ALREADY_INITIALIZED;
    }
    
    E3_LOG_INFO(LOG_TAG) << "Initializing E3Interface";
    
    // Create encoder
    encoder_ = create_encoder(config_.encoding);
    if (!encoder_) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to create encoder";
        return ErrorCode::INTERNAL_ERROR;
    }
    
    if (config_.encoding == EncodingFormat::ASN1) {
        const bool fits =
            wire_text_fits("e3ap_version", config_.e3ap_version, MAX_VERSION_BYTES, false) &&
            (config_.role == E3Role::RAN
                 ? wire_text_fits("ran_identifier", config_.ran_identifier, MAX_NAME_BYTES, true)
                 : wire_text_fits("dapp_name", config_.dapp_name, MAX_NAME_BYTES, false) &&
                   wire_text_fits("dapp_version", config_.dapp_version, MAX_VERSION_BYTES, false) &&
                   wire_text_fits("vendor", config_.vendor, MAX_NAME_BYTES, true));
        if (!fits) {
            return ErrorCode::INVALID_PARAM;
        }
    }

    // Allocate role-specific state. Exactly one is non-null.
    if (config_.role == E3Role::RAN) {
        subscription_manager_ = std::make_unique<SubscriptionManager>(
            SubscriptionClock{}, std::chrono::seconds(config_.dapp_id_hold_s));
        subscription_manager_->set_sm_lifecycle_callback(
            [this](uint32_t ran_function_id, bool should_start) {
                on_sm_lifecycle_change(ran_function_id, should_start);
            }
        );
    } else {
        dapp_state_ = std::make_unique<DAppSubscriptionState>();
    }

    // Pinned I/O threads share one core, which a yielding consumer holds from the
    // inbound thread. Unpinned, they have cores of their own and the yield saves a wake-up.
    const size_t yield_count = pins_io_threads(config_.io_thread_affinity)
                                   ? 0 : LockFreeQueue<Pdu>::DEFAULT_YIELD_COUNT;

    // Create response queue
    response_queue_ = std::make_unique<LockFreeQueue<Pdu>>(128, yield_count);

    // Create dApp-report queue (RAN side drains it via the report worker)
    report_queue_ = std::make_unique<LockFreeQueue<DAppReport>>(1024, yield_count);

    ErrorCode conn_rc = create_connector_from_config();
    if (conn_rc != ErrorCode::SUCCESS) {
        return conn_rc;
    }

    state_.store(AgentState::INITIALIZED);
    E3_LOG_INFO(LOG_TAG) << "E3Interface initialized successfully";
    
    return ErrorCode::SUCCESS;
}

ErrorCode E3Interface::create_connector_from_config() {
    connector_ = create_connector(
        config_.link_layer,
        config_.transport_layer,
        config_.setup_endpoint,
        config_.subscriber_endpoint,
        config_.publisher_endpoint,
        config_.setup_port,
        config_.subscriber_port,
        config_.publisher_port,
        config_.io_threads,
        config_.role,
        PosixOptions{config_.socket_buffer_bytes, config_.sctp_delayed_sack,
                     config_.allowed_peers, config_.maximum_associations}
    );

    if (!connector_) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to create connector";
        return ErrorCode::INTERNAL_ERROR;
    }
    return ErrorCode::SUCCESS;
}

ErrorCode E3Interface::start() {
    std::lock_guard<std::mutex> lifecycle(lifecycle_mu_);
    {
        std::lock_guard<std::mutex> lk(reconnect_mu_);
        user_stopped_ = false;
        reconnect_pending_ = false;
    }
    const ErrorCode rc = start_locked();
    if (rc == ErrorCode::SUCCESS && config_.role == E3Role::DAPP &&
        config_.reconnect_interval_ms > 0 && !reconnect_thread_) {
        reconnect_thread_ = std::make_unique<std::thread>(&E3Interface::reconnect_loop, this);
    }
    return rc;
}

ErrorCode E3Interface::start_locked() {
    // start() and restart_session() hold lifecycle_mu_, as does every caller of
    // stop_locked(), so nothing moves the state between this load and the exchange.
    AgentState expected = state_.load();
    if ((expected != AgentState::INITIALIZED && expected != AgentState::STOPPED) ||
        !state_.compare_exchange_strong(expected, AgentState::CONNECTING)) {
        E3_LOG_ERROR(LOG_TAG) << "Cannot start from state: "
                              << agent_state_to_string(expected)
                              << (expected == AgentState::ERROR
                                      ? "; a start() failed earlier, call stop() first"
                                      : "");
        return ErrorCode::STATE_ERROR;
    }
    const bool restart = (expected == AgentState::STOPPED);
    
    E3_LOG_INFO(LOG_TAG) << "Starting E3Interface (role=" << role_to_string(config_.role) << ")";
    should_stop_.store(false);
    if (config_.role == E3Role::RAN) {
        // Before any thread starts: the setup loop reads it.
        ran_instance_ = random_instance();
        E3_LOG_INFO(LOG_TAG) << "ranInstance " << instance_to_string(ran_instance_);
    }

    // A start after stop(), whether or not the interface ever ran: the connector
    // was disposed and its shutdown flag is set, and stop() shut the queues down.
    if (restart) {
        ErrorCode conn_rc = create_connector_from_config();
        if (conn_rc != ErrorCode::SUCCESS) {
            state_.store(AgentState::ERROR);
            return conn_rc;
        }
        response_queue_->rearm();
        report_queue_->rearm();
    }
    if (dapp_state_) {
        dapp_state_->clear_session();
        std::lock_guard<std::mutex> lk(pending_subscriptions_mutex_);
        pending_subscriptions_.clear();
    }
    ran_gone_.store(false);
    release_sent_.store(false);
    releases_in_flight_.store(0);
    {
        std::lock_guard<std::mutex> lk(setup_complete_mu_);
        setup_complete_ = false;
        setup_succeeded_ = false;
    }

    // Set up the setup channel. RAN binds; dApp connects.
    ErrorCode conn_result = (config_.role == E3Role::RAN)
        ? connector_->setup_initial_connection()
        : connector_->setup_initial_connection_client();
    if (conn_result != ErrorCode::SUCCESS) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to setup initial connection: "
                              << error_code_to_string(conn_result);
        state_.store(AgentState::ERROR);
        return conn_result;
    }

    state_.store(AgentState::CONNECTED);

    // Start threads. RAN runs setup+inbound+outbound plus a report worker; dApp
    // runs setup+inbound+outbound (dApps host no SMs and receive no reports).
    if (config_.role == E3Role::RAN) {
        setup_thread_ = std::make_unique<std::thread>(&E3Interface::setup_loop_ran, this);
        inbound_thread_ = std::make_unique<std::thread>(&E3Interface::inbound_loop_ran, this);
        outbound_thread_ = std::make_unique<std::thread>(&E3Interface::outbound_loop_ran, this);
        // RAN receives dApp reports; drain them off the inbound thread.
        report_worker_thread_ = std::make_unique<std::thread>(&E3Interface::report_worker_loop, this);
    } else {
        setup_thread_ = std::make_unique<std::thread>(&E3Interface::setup_loop_dapp, this);
        inbound_thread_ = std::make_unique<std::thread>(&E3Interface::inbound_loop_dapp, this);
        outbound_thread_ = std::make_unique<std::thread>(&E3Interface::outbound_loop_dapp, this);
    }
    expiry_thread_ = std::make_unique<std::thread>(&E3Interface::subscription_expiry_loop, this);

#ifdef LIBE3_ENABLE_LATREC
    context_thread_ = std::make_unique<std::thread>(&E3Interface::context_monitor_loop, this);
#endif

    state_.store(AgentState::RUNNING);
    E3_LOG_INFO(LOG_TAG) << "E3Interface started successfully";

    return ErrorCode::SUCCESS;
}

void E3Interface::stop() {
    // The reconnect thread goes first. It takes the lifecycle lock to restart, so
    // it is joined before this takes the lock, and it does not restart once
    // user_stopped_ is set.
    {
        std::lock_guard<std::mutex> lk(reconnect_mu_);
        user_stopped_ = true;
    }
    reconnect_cv_.notify_all();
    if (reconnect_thread_ && reconnect_thread_->joinable()) {
        reconnect_thread_->join();
    }
    reconnect_thread_.reset();

    std::lock_guard<std::mutex> lifecycle(lifecycle_mu_);
    stop_locked();
}

void E3Interface::stop_locked() {
    // Nothing to stop. For STOPPED this also keeps the destructor of a stopped
    // interface from running the shutdown again: it clears the process-wide
    // Service Model registry, which another agent may have filled since.
    if (state_.load() == AgentState::UNINITIALIZED ||
        state_.load() == AgentState::STOPPING ||
        state_.load() == AgentState::STOPPED) {
        return;
    }
    
    E3_LOG_INFO(LOG_TAG) << "Stopping E3Interface";
    // The release goes while the outbound thread and the links are still up.
    if (config_.role == E3Role::RAN && state_.load() == AgentState::RUNNING) {
        release_dapps_on_stop();
    }
    state_.store(AgentState::STOPPING);
    should_stop_.store(true);
    
    // Wake up response queue
    if (response_queue_) {
        response_queue_->shutdown();
    }

    // Wake up the report queue so the report worker's blocking pop returns.
    if (report_queue_) {
        report_queue_->shutdown();
    }

    {
        std::lock_guard<std::mutex> lk(expiry_mu_);
        expiry_cv_.notify_all();
    }

    // Interrupt blocking socket operations
    if (connector_) {
        connector_->shutdown();
    }
    
    // Join threads
    if (setup_thread_ && setup_thread_->joinable()) {
        setup_thread_->join();
    }
    if (inbound_thread_ && inbound_thread_->joinable()) {
        inbound_thread_->join();
    }
    if (outbound_thread_ && outbound_thread_->joinable()) {
        outbound_thread_->join();
    }
    if (report_worker_thread_ && report_worker_thread_->joinable()) {
        report_worker_thread_->join();
    }
    if (expiry_thread_ && expiry_thread_->joinable()) {
        expiry_thread_->join();
    }
#ifdef LIBE3_ENABLE_LATREC
    if (context_thread_ && context_thread_->joinable()) {
        context_thread_->join();
    }
#endif

    // Wake up anyone blocked in wait_for_setup so they don't hang.
    {
        std::lock_guard<std::mutex> lk(setup_complete_mu_);
        setup_complete_ = true;
    }
    setup_complete_cv_.notify_all();
    
    // Remove the SMs this interface registered, and no others. The registry is
    // process-wide, so clearing it would take the SMs of every sibling RAN-role
    // interface with it (two agents in one process, integration tests, the
    // latency benchmark). The SMs hold callbacks that capture this interface,
    // so they cannot outlive it. The dApp role registers none.
    std::vector<uint32_t> owned;
    {
        std::lock_guard<std::mutex> lk(registered_sms_mu_);
        owned.swap(registered_sm_ids_);
    }
    for (const uint32_t id : owned) {
        SmRegistry::instance().unregister_sm(id);
    }

    // Registrations and subscriptions must not outlive the Service Models. clear()
    // calls no Service Model callback; they are already removed.
    if (subscription_manager_) {
        subscription_manager_->clear();
    }
    {
        std::lock_guard<std::mutex> lock(instances_mu_);
        dapp_instances_.clear();
    }

    // Dispose connector
    if (connector_) {
        connector_->dispose();
    }
    
    state_.store(AgentState::STOPPED);
    E3_LOG_INFO(LOG_TAG) << "E3Interface stopped";
}

void E3Interface::release_dapps_on_stop() {
    if (!subscription_manager_ || !response_queue_) return;
    const std::vector<uint32_t> dapps = subscription_manager_->get_registered_dapps();
    if (dapps.empty()) return;

    E3_LOG_INFO(LOG_TAG) << "Releasing " << dapps.size() << " dApp(s) before the RAN stops";
    for (const uint32_t dapp_id : dapps) {
        Pdu pdu(PduType::RELEASE_MESSAGE);
        ReleaseMessage release;
        release.dapp_identifier = dapp_id;
        pdu.choice = release;
        pdu.message_id = generate_message_id();
        queue_outbound(std::move(pdu));
    }

    // The outbound thread sends them. The connector is shut down only after that,
    // or the releases would be lost with the queue.
    const auto deadline = std::chrono::steady_clock::now() + RELEASE_FLUSH_TIMEOUT;
    while (releases_in_flight_.load(std::memory_order_acquire) > 0) {
        if (std::chrono::steady_clock::now() >= deadline) {
            E3_LOG_WARN(LOG_TAG) << "Not every release left within "
                                 << RELEASE_FLUSH_TIMEOUT.count() << " ms, stopping anyway";
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

ErrorCode E3Interface::queue_outbound(Pdu pdu) {
    if (!response_queue_) {
        return ErrorCode::NOT_INITIALIZED;
    }
    // Per-thread ring: open the producer thread's outbound ring so the L0 stamp
    // below is recorded (idempotent; no-op with tracing off).
    latrec_tls_open_as(LATREC_ROLE_OUTBOUND);
    // enqueue_seq identifies this PDU across the latrec stage records. An emit
    // path that already stamped LATREC_EMIT_ENTER allocated it there, so
    // that record and these share one key; everything else allocates here.
    if (pdu.enqueue_seq == 0)
        pdu.enqueue_seq = latrec_seq_next();
    const uint64_t seq = pdu.enqueue_seq;
    latrec_tstamp(seq, LATREC_ENQUEUE, 0, static_cast<uint64_t>(pdu.type));
    // stop() waits for the releases that are still in the queue.
    const bool is_release = pdu.type == PduType::RELEASE_MESSAGE;
    if (is_release) releases_in_flight_.fetch_add(1, std::memory_order_acq_rel);
    if (config_.role == E3Role::DAPP) remember_sent_message(pdu.message_id);
    const ErrorCode rc = response_queue_->push(std::move(pdu));
    if (rc != ErrorCode::SUCCESS) {
        if (is_release) releases_in_flight_.fetch_sub(1, std::memory_order_acq_rel);
        // NOT_INITIALIZED means shutdown() had already been called on this
        // queue (e.g. a registered SM's own producer thread, not one of
        // E3Interface's own, still emitting in the window between
        // response_queue_->shutdown() and that thread being joined via
        // SmRegistry::clear() in stop()) -- distinct from the queue actually
        // being full.
        const uint64_t reason = (rc == ErrorCode::NOT_INITIALIZED)
            ? LATREC_DROP_SHUTDOWN : LATREC_DROP_QUEUE_PUSH;
        latrec_tstamp(seq, LATREC_DROP, 0, reason);
    }
    return rc;
}

std::vector<uint32_t> E3Interface::get_available_ran_functions() const {
    return SmRegistry::instance().get_available_ran_functions();
}

ErrorCode E3Interface::register_sm(std::unique_ptr<ServiceModel> sm) {
    if (!sm) {
        return ErrorCode::INVALID_PARAM;
    }
    const uint32_t ran_function_id = sm->ran_function_id();
    sm->set_subscribers_provider([this, ran_function_id]() {
        if (!subscription_manager_) {
            return std::vector<uint32_t>{};
        }
        return subscription_manager_->get_subscribed_dapps(ran_function_id);
    });
    sm->set_outbound_emitter([this, ran_function_id](Pdu&& pdu) {
        if (pdu.message_id == 0) {
            pdu.message_id = generate_message_id();
        }
        // Mirrors E3Agent::send_indication / e3_service_model_emit_indication:
        // this is an emit path, so it stamps EMIT_ENTER itself rather than
        // leaving it to queue_outbound, which only allocates enqueue_seq for a
        // Pdu that arrives with none (its own comment says as much -- this was
        // "everything else", the one emit path that hadn't followed it). A
        // Service Model that has opened its own ring and called
        // latrec_ctx_set() before this point -- the documented pattern every
        // producer follows -- gets a real join to the outbound leg; one that
        // hasn't gets an EMIT_ENTER with aux 0, same as an unset context
        // anywhere else.
        pdu.enqueue_seq = latrec_seq_next();
        latrec_tstamp(pdu.enqueue_seq, LATREC_EMIT_ENTER, latrec_ctx(), ran_function_id);
        return queue_outbound(std::move(pdu));
    });
    sm->set_control_responder([this](uint32_t dapp_id, uint32_t request_id, const ControlResult& result) {
        return respond_to_control(dapp_id, request_id, result);
    });
    const ErrorCode rc = SmRegistry::instance().register_sm(std::move(sm));
    if (rc == ErrorCode::SUCCESS) {
        std::lock_guard<std::mutex> lk(registered_sms_mu_);
        registered_sm_ids_.push_back(ran_function_id);
    }
    return rc;
}

void E3Interface::notify_dapp_status_changed() {
    if (dapp_status_changed_handler_) {
        dapp_status_changed_handler_();
    }
}

// =========================================================================
// Thread Entry Points
// =========================================================================

void E3Interface::setup_loop_ran() {
    // This thread takes no affinity/niceness config, so open its ring here.
    latrec_tls_open_as(LATREC_ROLE_SETUP);
    E3_LOG_INFO(LOG_TAG) << "Setup loop (RAN) started";
    
    auto available_ran_functions = SmRegistry::instance().get_available_ran_functions();
    
    while (!should_stop_.load()) {
        std::vector<uint8_t> buffer;
        int ret = connector_->recv_setup_request(buffer);
        report_refused_pdus();
        
        if (ret <= 0) {
            if (should_stop_.load()) break;
            continue;
        }

        E3_LOG_INFO(LOG_TAG) << "Setup request received: " << ret << " bytes";
        report_if_too_long(static_cast<size_t>(ret));
        
        // Decode the setup request. On any failure the REQ/REP exchange
        // must still be completed (see send_negative_setup_reply) or the
        // setup channel wedges for every subsequent dApp.
        auto decode_result = encoder_->decode(buffer.data(), static_cast<size_t>(ret));
        if (!decode_result) {
            E3_LOG_WARN(LOG_TAG) << "Undecodable setup message (" << ret
                                 << " bytes, wrong encoding or garbage); rejecting";
            send_negative_setup_reply(0);
            continue;
        }

        Pdu& pdu = *decode_result;
        if (pdu.type != PduType::SETUP_REQUEST) {
            E3_LOG_WARN(LOG_TAG) << "Unexpected PDU type in setup: "
                                 << pdu_type_to_string(pdu.type) << "; rejecting";
            send_negative_setup_reply(pdu.message_id);
            continue;
        }

        auto* request = std::get_if<SetupRequest>(&pdu.choice);
        if (!request) {
            E3_LOG_WARN(LOG_TAG) << "Failed to get SetupRequest from PDU; rejecting";
            send_negative_setup_reply(pdu.message_id);
            continue;
        }

        handle_setup_request(*request, pdu.message_id);
    }
    
    E3_LOG_INFO(LOG_TAG) << "Setup loop (RAN) stopped";
}

void E3Interface::inbound_loop_ran() {
    apply_thread_config(config_.io_thread_affinity, config_.io_thread_niceness, LATREC_ROLE_INBOUND);
    E3_LOG_INFO(LOG_TAG) << "Inbound loop (RAN) started";

    ErrorCode result = connector_->setup_inbound_connection();
    if (result != ErrorCode::SUCCESS) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to setup inbound connection";
        return;
    }
    
    std::vector<uint8_t> buffer;
    
    while (!should_stop_.load()) {
        int ret = connector_->receive(buffer);

        // After the receive, which delivers what a peer sent before it closed.
        remove_dapps_of_closed_peers();
        report_refused_pdus();
        
        if (ret <= 0) {
            if (should_stop_.load()) break;
            continue;
        }
        
        // seq comes from the process-wide counter, so an inbound message never
        // shares a key with an outbound one.
        const uint64_t seq = latrec_seq_next();
        latrec_tstamp(seq, LATREC_RECV, static_cast<uint64_t>(ret), 0);
        report_if_too_long(static_cast<size_t>(ret));

        auto decode_result = encoder_->decode(buffer.data(), static_cast<size_t>(ret));
        if (!decode_result) {
            E3_LOG_ERROR(LOG_TAG) << "Failed to decode PDU in subscriber";
            latrec_tstamp(seq, LATREC_DROP, 0, LATREC_DROP_DECODE);
            // The link stays open: the connector still has the frame boundaries.
            send_refusal(connector_->last_peer_token(), 0, Cause::PROTOCOL_ERROR, "not a decodable E3-PDU");
            continue;
        }
        
        Pdu& pdu = *decode_result;
        latrec_tstamp(seq, LATREC_DECODE_E3AP_DONE, pdu.message_id, static_cast<uint64_t>(pdu.type));
        
        if (refused_before_dispatch(pdu, connector_->last_peer_token())) {
            latrec_tstamp(seq, LATREC_DROP, 0, LATREC_DROP_FILTERED);
            continue;
        }

        // Before the dispatch, so a report that the queue then drops still counts.
        if (const uint32_t sender = dapp_id_of(pdu); sender != 0) {
            if (!admit_dapp_message(connector_->last_peer_token(), sender)) {
                E3_LOG_WARN(LOG_TAG) << "Dropping " << pdu_type_to_string(pdu.type)
                                     << " that names dApp " << sender
                                     << ", which belongs to another connection";
                latrec_tstamp(seq, LATREC_DROP, 0, LATREC_DROP_FILTERED);
                continue;
            }
            subscription_manager_->touch_dapp(sender);
        }

        switch (pdu.type) {
            case PduType::SUBSCRIPTION_REQUEST: {
                auto* request = std::get_if<SubscriptionRequest>(&pdu.choice);
                if (request) {
                    handle_subscription_request(*request, pdu.message_id);
                }
                break;
            }
            
            case PduType::SUBSCRIPTION_DELETE: {
                auto* del = std::get_if<SubscriptionDelete>(&pdu.choice);
                if (del) {
                    handle_subscription_delete(*del, pdu.message_id);
                }
                break;
            }
            
            case PduType::DAPP_CONTROL_ACTION: {
                auto* action = std::get_if<DAppControlAction>(&pdu.choice);
                if (action) {
                    handle_control_action(*action, pdu.message_id, seq);
                }
                break;
            }
            
            case PduType::DAPP_REPORT: {
                auto* report = std::get_if<DAppReport>(&pdu.choice);
                if (report) {
                    if (report_queue_) {
                        // Hand off to the report worker so downstream work
                        // never blocks the inbound read path. The queue logs
                        // on overflow; surface it here as an error too.
                        report->recv_seq = seq;
                        // Timestamped before the push, not after: the worker
                        // is already blocked on pop(), so it can drain, run
                        // the handler and stamp REPORT_DONE inside the window
                        // between the push returning and this thread issuing
                        // its own stamp. Stamping afterwards puts the queue
                        // entry after the queue exit whenever that happens.
                        const uint64_t t_queued = latrec_tnow();
                        const ErrorCode report_rc = report_queue_->push(std::move(*report));
                        if (report_rc != ErrorCode::SUCCESS) {
                            E3_LOG_ERROR(LOG_TAG) << "Report queue full — dropping dApp report";
                            // See queue_outbound: NOT_INITIALIZED means
                            // shutdown() already ran, not that this queue was
                            // actually full.
                            const uint64_t reason = (report_rc == ErrorCode::NOT_INITIALIZED)
                                ? LATREC_DROP_SHUTDOWN : LATREC_DROP_REPORT_QUEUE;
                            latrec_tstamp(seq, LATREC_DROP, 0, reason);
                        } else {
                            latrec_tstamp_at(seq, LATREC_REPORT_QUEUED, 0, 0, t_queued);
                        }
                    }
                }
                break;
            }
            
            case PduType::RELEASE_MESSAGE: {
                auto* release = std::get_if<ReleaseMessage>(&pdu.choice);
                if (release) {
                    handle_release_message(*release);
                }
                break;
            }

            case PduType::CONTROL_RESPONSE: {
                auto* response = std::get_if<ControlResponse>(&pdu.choice);
                if (response) {
                    handle_control_response_from_dapp(*response);
                }
                break;
            }

            case PduType::SETUP_REQUEST: {
                // A socket link reads only the first PDU of a connection as the setup request.
                const uint64_t peer = connector_->last_peer_token();
                if (connection_has_registered_dapp(peer)) {
                    refuse_repeated_setup(pdu.message_id, peer);
                    break;
                }
                E3_LOG_WARN(LOG_TAG) << "Received unexpected PDU type: "
                                     << pdu_type_to_string(pdu.type);
                latrec_tstamp(seq, LATREC_DROP, 0, LATREC_DROP_NO_HANDLER);
                break;
            }

            default:
                // refused_before_dispatch() took every other type.
                E3_LOG_WARN(LOG_TAG) << "Received unexpected PDU type: "
                                     << pdu_type_to_string(pdu.type);
                latrec_tstamp(seq, LATREC_DROP, 0, LATREC_DROP_NO_HANDLER);
                break;
        }
    }
    
    E3_LOG_INFO(LOG_TAG) << "Inbound loop (RAN) stopped";
}

bool E3Interface::refused_before_dispatch(const Pdu& pdu, uint64_t peer) {
    switch (pdu.type) {
        case PduType::MESSAGE_ACK:
            // A dApp has nothing to acknowledge, and an answer to an answer could loop.
            E3_LOG_DEBUG(LOG_TAG) << "Ignoring a MessageAck from a dApp";
            return true;

        case PduType::SETUP_RESPONSE:
        case PduType::SUBSCRIPTION_RESPONSE:
        case PduType::INDICATION_MESSAGE:
        case PduType::XAPP_CONTROL_ACTION:
            E3_LOG_WARN(LOG_TAG) << "Refusing a " << pdu_type_to_string(pdu.type)
                                 << ", which a dApp does not send";
            send_refusal(peer, pdu.message_id, Cause::PROTOCOL_ERROR, "message is not valid from a dApp");
            return true;

        case PduType::DAPP_REPORT: {
            const auto* report = std::get_if<DAppReport>(&pdu.choice);
            if (!report) return false;
            const uint32_t dapp_id = report->dapp_identifier;
            const bool registered = subscription_manager_->dapp_generation(dapp_id).has_value();
            // A connector that cannot tell its peers apart knows only the identifier.
            const bool set_up = peer != 0 ? connection_has_registered_dapp(peer) : registered;
            if (!set_up) {
                E3_LOG_WARN(LOG_TAG) << "Refusing a report from a dApp that did not complete setup (it names "
                                     << dapp_id << ")";
                send_refusal(peer, pdu.message_id, Cause::SETUP_REQUIRED, "complete E3 setup first");
                return true;
            }
            if (!registered || !admit_dapp_message(peer, dapp_id)) {
                E3_LOG_WARN(LOG_TAG) << "Refusing a report that names dApp " << dapp_id
                                     << ", which is not the dApp of its connection";
                send_refusal(peer, pdu.message_id, Cause::INVALID_REQUEST, "the report names another dApp");
                return true;
            }
            return false;
        }

        case PduType::RELEASE_MESSAGE: {
            const auto* release = std::get_if<ReleaseMessage>(&pdu.choice);
            if (!release) return false;
            const uint32_t dapp_id = release->dapp_identifier;
            if (!subscription_manager_->dapp_generation(dapp_id).has_value() ||
                !admit_dapp_message(peer, dapp_id)) {
                E3_LOG_WARN(LOG_TAG) << "Refusing a release that names dApp " << dapp_id
                                     << ", which is not the dApp of its connection";
                send_refusal(peer, pdu.message_id, Cause::INVALID_REQUEST, "the release names another dApp");
                return true;
            }
            return false;
        }

        default:
            return false;
    }
}

void E3Interface::send_refusal(uint64_t peer, uint32_t request_id, Cause cause, std::string detail) {
    Pdu pdu(PduType::MESSAGE_ACK);
    pdu.message_id = generate_message_id();
    MessageAck ack;
    // 0 is the id of a PDU that did not decode, and it is not a valid E3-MessageID.
    ack.request_id = sanitize_request_message_id(request_id);
    ack.response_code = ResponseCode::NEGATIVE;
    ack.cause = cause;
    ack.detail = std::move(detail);
    pdu.choice = std::move(ack);

    if (peer == 0) {
        // The connector cannot tell its peers apart (ZeroMQ). The outbound thread, which owns
        // the socket, sends the refusal to every dApp, and each one keeps it only when
        // requestId names a message that it sent.
        if (queue_outbound(std::move(pdu)) != ErrorCode::SUCCESS) {
            E3_LOG_WARN(LOG_TAG) << "Failed to queue a refusal for request " << request_id;
        }
        return;
    }
    auto encoded = encoder_->encode(pdu);
    if (!encoded) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to encode a refusal for request " << request_id;
        return;
    }
    const ErrorCode sent = connector_->send_to(peer, encoded->buffer, PduClass::PROCEDURE);
    if (sent != ErrorCode::SUCCESS) {
        E3_LOG_WARN(LOG_TAG) << "Failed to send a refusal for request " << request_id << ": "
                             << error_code_to_string(sent);
    }
}

void E3Interface::outbound_loop_ran() {
    apply_thread_config(config_.io_thread_affinity, config_.io_thread_niceness, LATREC_ROLE_OUTBOUND);
    E3_LOG_INFO(LOG_TAG) << "Outbound loop (RAN) started";

    // Ignore SIGPIPE to handle closed connections gracefully
    signal(SIGPIPE, SIG_IGN);

    // Set up the outbound (PUB) socket. Try immediately; retry with backoff
    // only on failure. Putting an unconditional sleep before the first
    // attempt introduces a multi-second startup latency that breaks
    // integration tests and any colocated RAN/dApp pair.
    ErrorCode result = connector_->setup_outbound_connection();
    while (result != ErrorCode::SUCCESS && !should_stop_.load()) {
        E3_LOG_WARN(LOG_TAG) << "Outbound connection setup failed ("
                             << error_code_to_string(result) << "), retrying in 1s";
        std::this_thread::sleep_for(std::chrono::seconds(1));
        if (should_stop_.load()) return;
        result = connector_->setup_outbound_connection();
    }

    if (result != ErrorCode::SUCCESS) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to setup outbound connection";
        return;
    }
    E3_LOG_INFO(LOG_TAG) << "Outbound connection established";
    
    while (!should_stop_.load()) {
        // Pop from queue (blocking)
        auto pdu_opt = response_queue_->pop(std::chrono::milliseconds(10));
        
        if (!pdu_opt) {
            continue;
        }
        latrec_tstamp(pdu_opt->enqueue_seq, LATREC_DEQUEUE, 0, static_cast<uint64_t>(pdu_opt->type));
        const ReleaseDoneGuard release_done{releases_in_flight_, pdu_opt->type == PduType::RELEASE_MESSAGE};
        
        // Encode and send
        auto encode_result = encoder_->encode(*pdu_opt);
        if (!encode_result) {
            E3_LOG_ERROR(LOG_TAG) << "Failed to encode PDU for sending";
            latrec_tstamp(pdu_opt->enqueue_seq, LATREC_DROP, 0, LATREC_DROP_ENCODE);
            continue;
        }
        latrec_tstamp(pdu_opt->enqueue_seq, LATREC_ENCODE_E3AP_DONE, encode_result->buffer.size(), 0);
        
        latrec_ctx_set(pdu_opt->enqueue_seq);   // for the connector's LC stamps
        // To the connection of the dApp the PDU is for. A dApp that is not bound to one (the
        // connector cannot tell its peers apart, or the connection is gone) gets the broadcast,
        // and each dApp filters by its own identifier.
        const uint32_t target = target_dapp_of(*pdu_opt);
        const uint64_t peer = target != 0 ? connection_of(target) : 0;
        const PduClass kind = pdu_opt->type == PduType::INDICATION_MESSAGE
            ? PduClass::INDICATION : PduClass::PROCEDURE;
        ErrorCode send_result = connector_->send_to(peer, encode_result->buffer, kind);
        if (send_result != ErrorCode::SUCCESS) {
            E3_LOG_ERROR(LOG_TAG) << "Failed to send PDU";
            // CANCELLED means the connector's shutdown() had already run,
            // distinct from a genuine transport failure.
            const uint64_t reason = (send_result == ErrorCode::CANCELLED)
                ? LATREC_DROP_SHUTDOWN : LATREC_DROP_SEND;
            latrec_tstamp(pdu_opt->enqueue_seq, LATREC_DROP, 0, reason);
        } else {
            E3_LOG_DEBUG(LOG_TAG) << "Sent PDU: " << pdu_type_to_string(pdu_opt->type);
            latrec_tstamp(pdu_opt->enqueue_seq, LATREC_SEND_DONE, pdu_opt->message_id, 0);
        }
    }
    
    E3_LOG_INFO(LOG_TAG) << "Outbound loop (RAN) stopped";
}

void E3Interface::report_worker_loop() {
    apply_thread_config(config_.io_thread_affinity, config_.io_thread_niceness, LATREC_ROLE_REPORT);
    E3_LOG_INFO(LOG_TAG) << "Report worker loop started";

    while (!should_stop_.load()) {
        // Blocking pop with the queue's adaptive spin-wait, mirroring
        // outbound_loop_ran's use of response_queue_.
        auto report_opt = report_queue_->pop(std::chrono::milliseconds(10));
        if (report_opt) {
            handle_dapp_report(*report_opt);
            latrec_tstamp(report_opt->recv_seq, LATREC_REPORT_DONE, 0, 0);
        }
    }

    // Drain anything left after shutdown was signalled.
    while (auto report_opt = report_queue_->try_pop()) {
        handle_dapp_report(*report_opt);
    }

    E3_LOG_INFO(LOG_TAG) << "Report worker loop stopped";
}

void E3Interface::subscription_expiry_loop() {
    E3_LOG_INFO(LOG_TAG) << "Subscription expiry loop started";
    std::unique_lock<std::mutex> lk(expiry_mu_);
    while (!should_stop_.load()) {
        expiry_cv_.wait_for(lk, EXPIRY_SWEEP_INTERVAL);
        if (should_stop_.load()) {
            break;
        }
        lk.unlock();
        if (subscription_manager_) {
            if (!subscription_manager_->expire_subscriptions().empty()) {
                notify_dapp_status_changed();
            }
            remove_idle_dapps();
        } else if (dapp_state_) {
            for (uint32_t ran_function_id :
                 dapp_state_->expire_subscriptions(std::chrono::steady_clock::now())) {
                E3_LOG_INFO(LOG_TAG) << "Subscription to RAN function " << ran_function_id
                                     << " ran out of time";
            }
        }
        lk.lock();
    }
}

#ifdef LIBE3_ENABLE_LATREC
void E3Interface::context_monitor_loop() {
    latrec_tls_open_as(LATREC_ROLE_CONTEXT);

#ifdef __linux__
    long prev_nivcsw = 0;
    {
        struct rusage ru {};
        if (getrusage(RUSAGE_SELF, &ru) == 0) {
            prev_nivcsw = ru.ru_nivcsw;
        }
    }
#endif

    while (!should_stop_.load()) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        if (should_stop_.load()) {
            break;
        }

        uint64_t nivcsw_delta = 0;
        uint64_t cur_freq_khz = 0;
#ifdef __linux__
        struct rusage ru {};
        if (getrusage(RUSAGE_SELF, &ru) == 0) {
            nivcsw_delta = static_cast<uint64_t>(ru.ru_nivcsw - prev_nivcsw);
            prev_nivcsw = ru.ru_nivcsw;
        }

        // Best-effort: absent under most VMs/containers and some CI runners,
        // in which case this stays 0 rather than failing the sample.
        const int cpu = sched_getcpu();
        if (cpu >= 0) {
            char path[128];
            std::snprintf(path, sizeof(path),
                          "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", cpu);
            if (FILE* f = std::fopen(path, "r")) {
                long khz = 0;
                if (std::fscanf(f, "%ld", &khz) == 1) {
                    cur_freq_khz = static_cast<uint64_t>(khz);
                }
                std::fclose(f);
            }
        }
#endif
        // seq = 0: a 1 Hz slow-lane record carries no per-message key.
        latrec_tstamp(0, LATREC_CONTEXT, nivcsw_delta, cur_freq_khz);
    }
}
#endif  // LIBE3_ENABLE_LATREC

// =========================================================================
// Refusals
// =========================================================================

namespace {

/// The reason a peer gave with a negative answer, for a log line: " (cause: detail)", or nothing.
template <typename Response>
std::string reason_suffix(const Response& resp) {
    if (resp.response_code != ResponseCode::NEGATIVE || (!resp.cause && !resp.detail)) return {};
    std::string out = " (";
    if (resp.cause) out += cause_to_string(*resp.cause);
    if (resp.cause && resp.detail) out += ": ";
    if (resp.detail) out += *resp.detail;
    return out + ")";
}

/// Why a request is refused: the code and the text a RAN sends with a negative answer.
struct Refusal {
    Cause cause;
    std::string detail;
};

/// Key of a control that waits for an answer: the dApp that sent it and its message id.
uint64_t pending_key(uint32_t dapp_id, uint32_t request_id) {
    return (static_cast<uint64_t>(dapp_id) << 32) | request_id;
}

bool contains(const std::vector<uint32_t>& ids, uint32_t id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

/// What a subscription asks for against what the RAN function advertises in its setup
/// response. The same three questions Aerial's and OCUDU's agents ask: is the function
/// served, is anything asked for, is every identifier one the function offers.
/// Unknown identifiers are refused for controls as well as telemetry, because a RAN
/// function may have controls (OCUDU refuses any control, Aerial ignores the list).
std::optional<Refusal> refusal_for_subscription(const SubscriptionRequest& request) {
    ServiceModel* sm = SmRegistry::instance().get_by_ran_function(request.ran_function_identifier);
    if (sm == nullptr) {
        return Refusal{Cause::UNSUPPORTED_RAN_FUNCTION,
                       "RAN function " + std::to_string(request.ran_function_identifier)
                           + " is not served"};
    }
    if (request.telemetry_identifier_list.empty() && request.control_identifier_list.empty()) {
        return Refusal{Cause::INVALID_REQUEST,
                       "a subscription names at least one telemetry or control identifier"};
    }
    const std::vector<uint32_t> telemetry = sm->telemetry_ids();
    for (uint32_t id : request.telemetry_identifier_list) {
        if (!contains(telemetry, id)) {
            return Refusal{Cause::UNSUPPORTED_IDENTIFIER,
                           "unknown telemetry identifier " + std::to_string(id)};
        }
    }
    const std::vector<uint32_t> controls = sm->control_ids();
    for (uint32_t id : request.control_identifier_list) {
        if (!contains(controls, id)) {
            return Refusal{Cause::UNSUPPORTED_IDENTIFIER,
                           "unknown control identifier " + std::to_string(id)};
        }
    }
    return std::nullopt;
}

}  // namespace

// =========================================================================
// Message Handlers
// =========================================================================

void E3Interface::handle_setup_request(const SetupRequest& request, uint32_t request_message_id) {
    request_message_id = sanitize_request_message_id(request_message_id);
    latrec_tstamp(request_message_id, LATREC_SETUP_BEGIN, 0, 0);
    E3_LOG_INFO(LOG_TAG) << "Handling setup request from dApp '" << request.dapp_name 
                         << "' (version=" << request.dapp_version 
                         << ", vendor=" << request.vendor 
                         << ", e3ap_version=" << request.e3ap_protocol_version << ")";
    
    ResponseCode response_code = ResponseCode::NEGATIVE;
    uint32_t assigned_dapp_id = 0;
    std::optional<Cause> refusal_cause;
    std::optional<std::string> refusal_detail;
    
    // A second setup on one association is refused and registers no second dApp. A connector that
    // cannot tell its peers apart (token 0) has no association to compare with.
    const uint64_t setup_peer = connector_->last_setup_peer_token();
    const bool already_set_up = connection_has_registered_dapp(setup_peer);

    // Register the dApp
    ErrorCode result = ErrorCode::SUCCESS;
    uint32_t dapp_id = 0;
    bool restored = false;
    if (!already_set_up) {
        if (request.dapp_instance) {
            // As OCUDU: a dApp that returns within dapp_restore_grace_s after its link
            // closed gets the dApp id it had.
            if (auto kept = subscription_manager_->restore_dapp(*request.dapp_instance)) {
                dapp_id = *kept;
                restored = true;
            } else {
                // As OCUDU: a registered dApp with the same dAppInstance is stale. It is
                // removed as if it had released, its connection is closed, and the new
                // setup gets a new id. ZeroMQ has no connection to close.
                for (uint32_t stale : dapps_with_instance(*request.dapp_instance)) {
                    const uint64_t old_peer = connection_of(stale);
                    E3_LOG_INFO(LOG_TAG) << "dApp '" << request.dapp_name
                                         << "' sets up again with the dAppInstance of dApp " << stale
                                         << "; removing dApp " << stale << " and closing its connection";
                    handle_dapp_disconnection(stale);
                    if (old_peer != 0 && old_peer != setup_peer) {
                        connector_->close_peer(old_peer);
                    }
                }
            }
        }
        if (!restored) {
            std::tie(result, dapp_id) = subscription_manager_->register_dapp();
        }
    }
    assigned_dapp_id = dapp_id;
    
    if (already_set_up) {
        E3_LOG_WARN(LOG_TAG) << "Refusing a second setup request from dApp '" << request.dapp_name
                             << "' on a connection that has a registered dApp";
        refusal_cause = Cause::SETUP_ALREADY_COMPLETE;
        refusal_detail = "setup is already complete on this connection";
    } else if (result == ErrorCode::SUCCESS) {
        response_code = ResponseCode::POSITIVE;
        // The connection that sent the request is the dApp's, from now on.
        bind_dapp_to_connection(assigned_dapp_id, setup_peer);
        if (request.dapp_instance) {
            if (const auto generation = subscription_manager_->dapp_generation(assigned_dapp_id)) {
                std::lock_guard<std::mutex> lock(instances_mu_);
                dapp_instances_[assigned_dapp_id] = InstanceBinding{*request.dapp_instance, *generation};
            }
        }
        E3_LOG_INFO(LOG_TAG) << "dApp '" << request.dapp_name << "' registered with assigned ID " << assigned_dapp_id
                             << (restored ? ", the id it had before its link closed" : "");
        notify_dapp_status_changed();
    } else {
        E3_LOG_ERROR(LOG_TAG) << "Failed to register dApp '" << request.dapp_name << "': " << error_code_to_string(result);
        refusal_cause = Cause::RESOURCE_EXHAUSTED;
        refusal_detail = "no free dApp identifier";
    }
    
    // Create and send response
    // Get available RAN functions and convert to RanFunctionDef list
    auto available_ran_function_ids = SmRegistry::instance().get_available_ran_functions();
    E3_LOG_DEBUG(LOG_TAG) << "Available RAN function ids count: " << available_ran_function_ids.size();
    std::vector<RanFunctionDef> ran_function_list;
    for (auto id : available_ran_function_ids) {
        RanFunctionDef func;
        func.ran_function_identifier = id;
        ServiceModel* sm = SmRegistry::instance().get_by_ran_function(id);
        if (sm) {
            func.telemetry_identifier_list = sm->telemetry_ids();
            func.control_identifier_list = sm->control_ids();
            func.ran_function_data = sm->ran_function_data();
        }
        // ranFunctionData is mandatory SIZE(1..262144) per entry (limited to 1..32768), and the value
        // is recomputed on every SetupRequest, so registration cannot vouch for
        // what we get here. An entry that cannot be encoded would fail the whole
        // response -- every other RAN function with it -- so omit it instead:
        // ranFunctionList itself is OPTIONAL, which is how E3AP spells "nothing
        // to advertise".
        if (func.ran_function_data.empty()
            || func.ran_function_data.size() > MAX_PROTOCOL_DATA_SIZE) {
            E3_LOG_ERROR(LOG_TAG) << "Omitting RAN function " << id
                                  << " from the setup response: "
                                  << func.ran_function_data.size()
                                  << " bytes of ran_function_data (need 1.."
                                  << MAX_PROTOCOL_DATA_SIZE << ")";
            continue;
        }
        if (func.telemetry_identifier_list.size() > MAX_IDENTIFIER_LIST_SIZE
            || func.control_identifier_list.size() > MAX_IDENTIFIER_LIST_SIZE) {
            E3_LOG_ERROR(LOG_TAG) << "Omitting RAN function " << id
                                  << " from the setup response: more than "
                                  << MAX_IDENTIFIER_LIST_SIZE << " telemetry or control ids";
            continue;
        }
        if (ran_function_list.size() >= MAX_RAN_FUNCTIONS) {
            E3_LOG_ERROR(LOG_TAG) << "Omitting RAN function " << id
                                  << " from the setup response: it lists at most "
                                  << MAX_RAN_FUNCTIONS;
            continue;
        }
        ran_function_list.push_back(func);
    }
    E3_LOG_DEBUG(LOG_TAG) << "Constructed ran_function_list size: " << ran_function_list.size();
    for (const auto &rf : ran_function_list) {
        E3_LOG_DEBUG(LOG_TAG) << "  RAN function id=" << rf.ran_function_identifier
                               << ", telemetry_count=" << rf.telemetry_identifier_list.size()
                               << ", control_count=" << rf.control_identifier_list.size()
                               << ", ran_function_data_len=" << rf.ran_function_data.size();
    }
    
    // Every function passes the per-entry checks above, yet together they can still exceed
    // MAX_E3_PDU_SIZE (64 entries of up to 32 KiB each). A response that cannot be encoded
    // would end the RAN, so the last entries are left out until it fits, as an entry that
    // fails its own check is.
    auto encode_response = [&] {
        return encoder_->encode_setup_response(
            generate_message_id(),
            request_message_id,
            response_code,
            config_.e3ap_version,
            // A failed registration assigns no id; engaging the optional with 0
            // would violate E3-DAppID (1..65535) at encode.
            response_code == ResponseCode::POSITIVE
                ? std::optional<uint32_t>(assigned_dapp_id)
                : std::nullopt,
            name_or_unknown(config_.ran_identifier),
            ran_function_list,
            refusal_cause,
            refusal_detail,
            // As OCUDU: on a positive response only.
            response_code == ResponseCode::POSITIVE
                ? std::optional<E3Instance>(ran_instance_)
                : std::nullopt
        );
    };
    auto encode_result = encode_response();
    while (!encode_result && !ran_function_list.empty()) {
        E3_LOG_ERROR(LOG_TAG) << "Omitting RAN function " << ran_function_list.back().ran_function_identifier
                              << " from the setup response: the response could not be encoded within "
                              << MAX_E3_PDU_SIZE << " bytes";
        ran_function_list.pop_back();
        encode_result = encode_response();
    }

    if (!encode_result) {
        // The peer-controlled inputs are sanitized above, so a failure here
        // is an internal encoder or configuration bug.
        E3_LOG_ERROR(LOG_TAG) << "Failed to encode setup response for request id "
                              << request_message_id << "; aborting";
        std::abort();
    }

    ErrorCode send_result = connector_->send_response(encode_result->buffer);
    if (send_result != ErrorCode::SUCCESS) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to send setup response for request id " << request_message_id
                              << "; error=" << error_code_to_string(send_result);
    } else {
        E3_LOG_INFO(LOG_TAG) << "Sent setup response for request id " << request_message_id;
    }
    latrec_tstamp(request_message_id, LATREC_SETUP_DONE, 0,
                  send_result == ErrorCode::SUCCESS ? 1 : 0);
}

void E3Interface::send_negative_setup_reply(uint32_t request_id) {
    // A bare negative SetupResponse omits every OPTIONAL field
    // (ranFunctionList included), so with the fixed, mutually known
    // encoding it always encodes. The mandatory fields have to satisfy
    // their schema constraints, though: requestId is E3-MessageID
    // INTEGER (1..4294967295) — an id that cannot be echoed (0, from
    // undecodable bytes) is replaced with a freshly generated one — and ranIdentifier is
    // SIZE (1..64), hence the placeholder when the config left it empty.
    uint32_t message_id = generate_message_id();
    request_id = sanitize_request_message_id(request_id);
    auto encode_result = encoder_->encode_setup_response(
        message_id,
        request_id,
        ResponseCode::NEGATIVE,
        config_.e3ap_version,
        std::nullopt,  // no dApp identifier assigned
        name_or_unknown(config_.ran_identifier),
        std::nullopt,  // no RAN functions advertised
        Cause::PROTOCOL_ERROR,
        std::string("not a decodable setup request")
    );

    if (!encode_result) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to encode negative setup response for request id "
                              << request_id << "; setup channel may be left unusable";
        return;
    }

    ErrorCode send_result = connector_->send_response(encode_result->buffer);
    if (send_result != ErrorCode::SUCCESS) {
        E3_LOG_WARN(LOG_TAG) << "Failed to send negative setup response for request id "
                             << request_id << "; error=" << error_code_to_string(send_result);
    }
    latrec_tstamp(request_id, LATREC_SETUP_DONE, 0, 0 /* rejected */);
}

void E3Interface::refuse_repeated_setup(uint32_t request_id, uint64_t peer) {
    request_id = sanitize_request_message_id(request_id);
    E3_LOG_WARN(LOG_TAG) << "Refusing a second setup request on a connection that has a registered dApp";
    auto encode_result = encoder_->encode_setup_response(
        generate_message_id(),
        request_id,
        ResponseCode::NEGATIVE,
        config_.e3ap_version,
        std::nullopt,  // no dApp identifier assigned
        name_or_unknown(config_.ran_identifier),
        std::nullopt,  // no RAN functions advertised
        Cause::SETUP_ALREADY_COMPLETE,
        std::string("setup is already complete on this connection")
    );
    if (!encode_result) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to encode the refusal of a second setup request";
        return;
    }
    const ErrorCode sent = connector_->send_to(peer, encode_result->buffer, PduClass::PROCEDURE);
    if (sent != ErrorCode::SUCCESS) {
        E3_LOG_WARN(LOG_TAG) << "Failed to send the refusal of a second setup request: "
                             << error_code_to_string(sent);
    }
}

void E3Interface::handle_subscription_request(const SubscriptionRequest& request, uint32_t request_message_id) {
    latrec_tstamp(request_message_id, LATREC_SUB_BEGIN, 0, 0);
    E3_LOG_INFO(LOG_TAG) << "Handling subscription request from dApp " << request.dapp_identifier
                         << " for RAN function " << request.ran_function_identifier;

    ResponseCode response_code = ResponseCode::NEGATIVE;
    uint32_t subscription_id = 1;
    std::optional<Refusal> refusal;
    // What the RAN holds when the request repeats a subscription it already has.
    std::optional<SubscriptionDetails> held;
    bool repeated = false;
    
    // Check if dApp is registered
    if (!subscription_manager_->is_dapp_registered(request.dapp_identifier)) {
        E3_LOG_ERROR(LOG_TAG) << "dApp " << request.dapp_identifier << " not registered";
        refusal = Refusal{Cause::SETUP_REQUIRED, "complete setup before subscribing"};
    } else if ((refusal = refusal_for_subscription(request))) {
        E3_LOG_WARN(LOG_TAG) << "Refusing subscription of dApp " << request.dapp_identifier
                             << " to RAN function " << request.ran_function_identifier << ": "
                             << cause_to_string(refusal->cause) << " (" << refusal->detail << ")";
    } else {
        uint32_t period = request.periodicity.value_or(0);
        // Seconds, absent or 0 = no limit.
        const uint32_t subscription_time = request.subscription_time.value_or(0);
        auto [result, sub_id] = subscription_manager_->add_subscription(
            request.dapp_identifier,
            request.ran_function_identifier,
            request.telemetry_identifier_list,
            request.control_identifier_list,
            period,
            subscription_time
        );
        subscription_id = sub_id;
        
        if (result == ErrorCode::SUCCESS || result == ErrorCode::SUBSCRIPTION_EXISTS) {
            response_code = ResponseCode::POSITIVE;
            E3_LOG_INFO(LOG_TAG) << "Subscription added: dApp " << request.dapp_identifier
                                 << " -> RAN function " << request.ran_function_identifier
                                 << " (subscription_id=" << subscription_id << ")";
            if (result == ErrorCode::SUCCESS) {
                notify_dapp_status_changed();
            } else {
                repeated = true;
                held = subscription_manager_->get_subscription_details(
                    request.dapp_identifier, request.ran_function_identifier);
            }
        } else {
            E3_LOG_ERROR(LOG_TAG) << "Failed to add subscription: " 
                                  << error_code_to_string(result);
            refusal = Refusal{result == ErrorCode::INTERNAL_ERROR ? Cause::RESOURCE_EXHAUSTED
                                                                  : Cause::UNSPECIFIED,
                              result == ErrorCode::INTERNAL_ERROR
                                  ? std::string("no free subscription identifier")
                                  : std::string(error_code_to_string(result))};
        }
    }
    
    // Create and queue response
    Pdu response_pdu(PduType::SUBSCRIPTION_RESPONSE);
    SubscriptionResponse resp;
    response_pdu.message_id = generate_message_id();
    resp.request_id = request_message_id;
    resp.dapp_identifier = request.dapp_identifier;
    resp.response_code = response_code;
    if (response_code == ResponseCode::POSITIVE) {
        resp.subscription_id = subscription_id;
        resp.ran_function_identifier = request.ran_function_identifier;
        if (!repeated) {
            resp.telemetry_identifier_list = request.telemetry_identifier_list;
            resp.control_identifier_list = request.control_identifier_list;
        } else if (held) {
            // A repeat keeps the subscription it repeats, so say what that holds.
            resp.telemetry_identifier_list = held->telemetry_ids;
            resp.control_identifier_list = held->control_ids;
        }
        // Only the SM knows the interval it keeps, so the response has one when it says so.
        if (!repeated || held) {
            const uint32_t requested = held ? held->periodicity_us
                                            : request.periodicity.value_or(0);
            ServiceModel* sm = SmRegistry::instance().get_by_ran_function(
                request.ran_function_identifier);
            const auto granted = sm ? sm->granted_periodicity(requested) : std::nullopt;
            if (granted && *granted != 0 && *granted <= MAX_PERIODICITY_US) resp.periodicity = *granted;
        }
    } else if (refusal) {
        resp.cause = refusal->cause;
        resp.detail = refusal->detail;
    }
    response_pdu.choice = resp;

    latrec_tstamp(request_message_id, LATREC_SUB_DONE, 0,
                  response_code == ResponseCode::POSITIVE ? 1 : 0);
    queue_outbound(std::move(response_pdu));
}

void E3Interface::handle_subscription_delete(const SubscriptionDelete& del, uint32_t request_message_id) {
    E3_LOG_INFO(LOG_TAG) << "Handling subscription delete from dApp " << del.dapp_identifier
                         << " for subscription " << del.subscription_id;
    
    ResponseCode response_code = ResponseCode::NEGATIVE;
    std::optional<Cause> refusal_cause;
    
    // A dApp that has not completed setup is refused as the subscription and control handlers do;
    // remove_subscription_by_id() only says whether the subscription exists.
    ErrorCode result = ErrorCode::DAPP_NOT_REGISTERED;
    if (subscription_manager_->is_dapp_registered(del.dapp_identifier)) {
        result = subscription_manager_->remove_subscription_by_id(
            del.dapp_identifier,
            del.subscription_id
        );
    }
    
    if (result == ErrorCode::SUCCESS) {
        response_code = ResponseCode::POSITIVE;
        E3_LOG_INFO(LOG_TAG) << "Subscription " << del.subscription_id << " removed for dApp " << del.dapp_identifier;
        notify_dapp_status_changed();
    } else {
        E3_LOG_ERROR(LOG_TAG) << "Failed to remove subscription: "
                              << error_code_to_string(result);
        refusal_cause = result == ErrorCode::DAPP_NOT_REGISTERED ? Cause::SETUP_REQUIRED
                                                                 : Cause::NOT_FOUND;
    }
    
    // Create and queue response
    Pdu response_pdu(PduType::SUBSCRIPTION_RESPONSE);
    SubscriptionResponse resp;
    response_pdu.message_id = generate_message_id();
    resp.request_id = request_message_id;
    resp.dapp_identifier = del.dapp_identifier;
    resp.response_code = response_code;
    if (response_code == ResponseCode::POSITIVE) {
        resp.subscription_id = del.subscription_id;
    } else {
        resp.cause = refusal_cause;
        resp.detail = refusal_cause == Cause::SETUP_REQUIRED
                          ? "complete setup before deleting a subscription"
                          : "the subscription does not exist or has ended";
    }
    response_pdu.choice = resp;
    
    queue_outbound(std::move(response_pdu));
}

void E3Interface::refuse_control(const DAppControlAction& action, uint32_t request_message_id,
                                 Cause cause, std::string detail) {
    E3_LOG_WARN(LOG_TAG) << "Refusing control of dApp " << action.dapp_identifier
                         << " for RAN function " << action.ran_function_identifier << ": "
                         << cause_to_string(cause) << " (" << detail << ")";
    Pdu pdu(PduType::CONTROL_RESPONSE);
    ControlResponse resp;
    resp.request_id = sanitize_request_message_id(request_message_id);
    resp.dapp_identifier = action.dapp_identifier;
    resp.ran_function_identifier = action.ran_function_identifier;
    resp.control_identifier = action.control_identifier;
    resp.response_code = ResponseCode::NEGATIVE;
    resp.cause = cause;
    resp.detail = std::move(detail);
    pdu.message_id = generate_message_id();
    pdu.choice = std::move(resp);
    queue_outbound(std::move(pdu));
}

void E3Interface::handle_control_action(const DAppControlAction& action, uint32_t request_message_id,
                                        uint64_t latrec_seq) {
    E3_LOG_INFO(LOG_TAG) << "Handling control action from dApp " << action.dapp_identifier
                         << " for RAN function " << action.ran_function_identifier
                         << " control " << action.control_identifier
                         << " (" << action.action_data.size() << " bytes)";

    // The RAN answers a control it cannot hand to a Service Model with a negative
    // ControlResponse, whether the dApp asked for an answer or not, so a mistake of
    // the dApp does not pass unseen. A Service Model answers for what it takes, and
    // only when asked.
    if (!subscription_manager_->is_dapp_registered(action.dapp_identifier)) {
        refuse_control(action, request_message_id, Cause::SETUP_REQUIRED,
                       "complete setup before sending a control");
        return;
    }
    ServiceModel* sm = SmRegistry::instance().get_by_ran_function(action.ran_function_identifier);
    if (sm == nullptr) {
        refuse_control(action, request_message_id, Cause::UNSUPPORTED_RAN_FUNCTION,
                       "RAN function " + std::to_string(action.ran_function_identifier) + " is not served");
        return;
    }
    {
        const std::vector<uint32_t> controls = sm->control_ids();
        if (!contains(controls, action.control_identifier)) {
            refuse_control(action, request_message_id, Cause::UNSUPPORTED_IDENTIFIER,
                           "unknown control identifier " + std::to_string(action.control_identifier));
            return;
        }
    }
    if (!sm->is_running()) {
        refuse_control(action, request_message_id, Cause::NOT_FOUND, "no subscription to this RAN function");
        return;
    }

    // Remember a control that asked for an answer before the SM sees it: it may answer
    // from another thread before handle_control_action returns.
    const uint64_t key = pending_key(action.dapp_identifier, request_message_id);
    if (action.request_ack) {
        std::unique_lock<std::mutex> lk(pending_controls_mu_);
        if (pending_controls_.size() >= MAX_PENDING_CONTROLS && pending_controls_.count(key) == 0) {
            lk.unlock();
            refuse_control(action, request_message_id, Cause::RESOURCE_EXHAUSTED,
                           "too many controls wait for an answer");
            return;
        }
        pending_controls_[key] = PendingControl{action.ran_function_identifier, action.control_identifier};
    }

    // The SM's own DECODE_E3SM_BEGIN/DONE already marks the library-to-SM
    // boundary, keyed on the SM's own inflight counter -- that pair needs
    // no bridge. What has none is whatever the SM emits in response
    // (typically a ControlResponse): its EMIT_ENTER has nothing to read unless
    // this inbound leg's key is published first, the same bridge
    // handle_indication and handle_xapp_control_action publish on the
    // dApp role.
    latrec_ctx_set(latrec_seq);
    ErrorCode result = sm->handle_control_action(request_message_id, action);
    if (result != ErrorCode::SUCCESS) {
        E3_LOG_ERROR(LOG_TAG) << "SM failed to process control action: "
                              << error_code_to_string(result);
        if (action.request_ack) {
            bool unanswered = false;
            {
                std::lock_guard<std::mutex> lk(pending_controls_mu_);
                unanswered = pending_controls_.erase(key) != 0;
            }
            if (unanswered) {
                refuse_control(action, request_message_id, Cause::UNSPECIFIED,
                               "the service model could not take the control");
            }
        }
        return;
    }
    E3_LOG_INFO(LOG_TAG) << "Control action processed by SM";
}

ErrorCode E3Interface::respond_to_control(uint32_t dapp_id, uint32_t request_id,
                                          const ControlResult& result) {
    if (result.outcome.size() > MAX_CONTROL_OUTCOME_SIZE) {
        return ErrorCode::INVALID_PARAM;
    }
    PendingControl pending;
    {
        std::lock_guard<std::mutex> lk(pending_controls_mu_);
        auto it = pending_controls_.find(pending_key(dapp_id, request_id));
        if (it == pending_controls_.end()) {
            return ErrorCode::NOT_FOUND;
        }
        pending = it->second;
        pending_controls_.erase(it);
    }
    Pdu pdu(PduType::CONTROL_RESPONSE);
    ControlResponse resp;
    resp.request_id = sanitize_request_message_id(request_id);
    resp.dapp_identifier = dapp_id;
    resp.ran_function_identifier = pending.ran_function_id;
    resp.control_identifier = pending.control_id;
    resp.response_code = result.response_code;
    resp.cause = result.cause;
    resp.detail = result.detail;
    if (!result.outcome.empty()) resp.control_outcome = result.outcome;
    pdu.message_id = generate_message_id();
    pdu.choice = std::move(resp);
    // An emit path, like the SM's outbound emitter: it stamps EMIT_ENTER itself.
    pdu.enqueue_seq = latrec_seq_next();
    latrec_tstamp(pdu.enqueue_seq, LATREC_EMIT_ENTER, latrec_ctx(), pending.ran_function_id);
    return queue_outbound(std::move(pdu));
}

void E3Interface::handle_dapp_report(const DAppReport& report) {
    E3_LOG_INFO(LOG_TAG) << "Handling dApp report from dApp " << report.dapp_identifier
                         << " for RAN function " << report.ran_function_identifier;
    
    // Forward to callback if set
    if (dapp_report_handler_) {
        dapp_report_handler_(report);
    }
}

void E3Interface::handle_release_message(const ReleaseMessage& release) {
    E3_LOG_INFO(LOG_TAG) << "Handling release message from dApp " << release.dapp_identifier;

    handle_dapp_disconnection(release.dapp_identifier);
}

void E3Interface::handle_dapp_disconnection(uint32_t dapp_id, bool link_lost) {
    E3_LOG_INFO(LOG_TAG) << "Handling dApp disconnection: " << dapp_id;
    
    // Nobody is left to answer to.
    {
        std::lock_guard<std::mutex> lk(pending_controls_mu_);
        for (auto it = pending_controls_.begin(); it != pending_controls_.end();) {
            it = (it->first >> 32) == dapp_id ? pending_controls_.erase(it) : std::next(it);
        }
    }

    // The dAppInstance it presented, if this registration presented one.
    const auto generation = subscription_manager_->dapp_generation(dapp_id);
    std::optional<E3Instance> instance;
    {
        std::lock_guard<std::mutex> lock(instances_mu_);
        if (auto bound = dapp_instances_.find(dapp_id); bound != dapp_instances_.end()) {
            if (generation && bound->second.generation == *generation) {
                instance = bound->second.instance;
            }
            dapp_instances_.erase(bound);
        }
    }

    // Get subscriptions before unregistering
    auto subscriptions = subscription_manager_->get_dapp_subscriptions(dapp_id);

    // As OCUDU: a dApp whose link closed without a release keeps its ids for its return.
    // A release, an idle removal or a newer setup with its dAppInstance keeps nothing.
    const bool keep = link_lost && instance && generation && config_.dapp_restore_grace_s > 0;
    ErrorCode result = keep
        ? subscription_manager_->park_dapp(dapp_id, *instance,
                                           std::chrono::seconds(config_.dapp_restore_grace_s), generation)
        : subscription_manager_->unregister_dapp(dapp_id);

    if (result == ErrorCode::SUCCESS) {
        E3_LOG_INFO(LOG_TAG) << "dApp " << dapp_id << " unregistered, "
                             << subscriptions.size() << " subscriptions removed";
        if (keep) {
            E3_LOG_INFO(LOG_TAG) << "dApp " << dapp_id << " keeps its ids for "
                                 << config_.dapp_restore_grace_s << " s, for a setup with its dAppInstance";
        }
        notify_dapp_status_changed();
    } else {
        E3_LOG_ERROR(LOG_TAG) << "Failed to unregister dApp " << dapp_id << ": "
                              << error_code_to_string(result);
    }
}

void E3Interface::bind_dapp_to_connection(uint32_t dapp_id, uint64_t peer) {
    if (peer == 0) {
        return;  // a connector that cannot tell its peers apart
    }
    const auto generation = subscription_manager_->dapp_generation(dapp_id);
    if (!generation) {
        return;
    }
    std::lock_guard<std::mutex> lock(bindings_mu_);
    if (auto owner = peer_bindings_.owner.find(dapp_id); owner != peer_bindings_.owner.end()) {
        // The id was handed out again: the record is of the registration before.
        if (auto old = peer_bindings_.by_peer.find(owner->second.first); old != peer_bindings_.by_peer.end()) {
            old->second.erase(dapp_id);
        }
    }
    peer_bindings_.owner[dapp_id] = {peer, *generation};
    peer_bindings_.by_peer[peer][dapp_id] = *generation;
}

std::vector<uint32_t> E3Interface::dapps_with_instance(const E3Instance& instance) {
    std::vector<std::pair<uint32_t, uint64_t>> candidates;  // dApp id, generation
    {
        std::lock_guard<std::mutex> lock(instances_mu_);
        for (const auto& [dapp_id, bound] : dapp_instances_) {
            if (bound.instance == instance) {
                candidates.emplace_back(dapp_id, bound.generation);
            }
        }
    }
    // Outside instances_mu_: the subscription manager has its own lock.
    std::vector<uint32_t> registered;
    for (const auto& [dapp_id, generation] : candidates) {
        if (subscription_manager_->dapp_generation(dapp_id) == generation) {
            registered.push_back(dapp_id);
        }
    }
    return registered;
}

bool E3Interface::connection_has_registered_dapp(uint64_t peer) {
    if (peer == 0) {
        return false;  // a connector that cannot tell its peers apart
    }
    std::vector<std::pair<uint32_t, uint64_t>> bound;  // dApp id, generation
    {
        std::lock_guard<std::mutex> lock(bindings_mu_);
        const auto dapps = peer_bindings_.by_peer.find(peer);
        if (dapps == peer_bindings_.by_peer.end()) {
            return false;
        }
        bound.assign(dapps->second.begin(), dapps->second.end());
    }
    // Outside bindings_mu_, as admit_dapp_message() does: the subscription manager has its own lock.
    for (const auto& [dapp_id, generation] : bound) {
        const auto current = subscription_manager_->dapp_generation(dapp_id);
        if (current && *current == generation) {
            return true;
        }
    }
    return false;
}

uint64_t E3Interface::connection_of(uint32_t dapp_id) {
    std::lock_guard<std::mutex> lock(bindings_mu_);
    auto owner = peer_bindings_.owner.find(dapp_id);
    return owner == peer_bindings_.owner.end() ? 0 : owner->second.first;
}

bool E3Interface::admit_dapp_message(uint64_t peer, uint32_t dapp_id) {
    if (peer == 0) {
        return true;  // a connector that cannot tell its peers apart
    }
    const auto generation = subscription_manager_->dapp_generation(dapp_id);
    if (!generation) {
        return true;  // not registered: the handler refuses it, as for any unknown id
    }
    std::lock_guard<std::mutex> lock(bindings_mu_);
    auto owner = peer_bindings_.owner.find(dapp_id);
    if (owner == peer_bindings_.owner.end() || owner->second.second != *generation) {
        return true;  // not bound to a connection: nothing to compare with
    }
    return owner->second.first == peer;
}

void E3Interface::report_refused_pdus() {
    for (size_t size : connector_->take_refused_sizes()) {
        report_if_too_long(size);
    }
}

void E3Interface::report_if_too_long(size_t size) {
    if (size <= MAX_E3_PDU_SIZE) {
        return;
    }
    E3_LOG_WARN(LOG_TAG) << "Dropped a message of " << size << " bytes: the limit is " << MAX_E3_PDU_SIZE
                         << " bytes";
    if (message_dropped_handler_) {
        message_dropped_handler_(DroppedMessage{DropReason::TOO_LONG, size, MAX_E3_PDU_SIZE});
    }
}

void E3Interface::remove_dapps_of_closed_peers() {
    std::vector<std::pair<uint32_t, uint64_t>> gone;  // dApp id, generation
    for (uint64_t peer : connector_->take_closed_peers()) {
        std::lock_guard<std::mutex> lock(bindings_mu_);
        auto bound = peer_bindings_.by_peer.find(peer);
        if (bound == peer_bindings_.by_peer.end()) {
            continue;  // no dApp was bound to it
        }
        for (const auto& [dapp_id, generation] : bound->second) {
            auto owner = peer_bindings_.owner.find(dapp_id);
            if (owner != peer_bindings_.owner.end() && owner->second.first == peer) {
                peer_bindings_.owner.erase(owner);
            }
            gone.emplace_back(dapp_id, generation);
        }
        peer_bindings_.by_peer.erase(bound);
    }
    for (const auto& [dapp_id, generation] : gone) {
        if (subscription_manager_->dapp_generation(dapp_id) != generation) {
            continue;  // released, removed as idle, or the id is someone else's now
        }
        E3_LOG_INFO(LOG_TAG) << "Connection of dApp " << dapp_id << " closed without a release";
        handle_dapp_disconnection(dapp_id, true);
    }
}

void E3Interface::request_reconnect() {
    if (config_.role != E3Role::DAPP || config_.reconnect_interval_ms == 0) {
        return;
    }
    {
        std::lock_guard<std::mutex> lk(reconnect_mu_);
        if (user_stopped_) {
            return;
        }
        reconnect_pending_ = true;
    }
    reconnect_cv_.notify_all();
}

void E3Interface::reconnect_loop() {
    const std::chrono::milliseconds interval(config_.reconnect_interval_ms);
    std::unique_lock<std::mutex> lk(reconnect_mu_);
    for (;;) {
        reconnect_cv_.wait(lk, [this] { return user_stopped_ || reconnect_pending_; });
        if (user_stopped_) {
            return;
        }
        reconnect_pending_ = false;

        // The pause is the retry interval too: a restart that fails asks again.
        if (reconnect_cv_.wait_for(lk, interval, [this] { return user_stopped_; })) {
            return;
        }
        lk.unlock();
        restart_session();
        lk.lock();
    }
}

void E3Interface::restart_session() {
    std::lock_guard<std::mutex> lifecycle(lifecycle_mu_);
    {
        std::lock_guard<std::mutex> lk(reconnect_mu_);
        if (user_stopped_) {
            return;
        }
    }
    E3_LOG_INFO(LOG_TAG) << "Registering with the RAN again";
    stop_locked();
    const ErrorCode rc = start_locked();
    if (rc != ErrorCode::SUCCESS) {
        E3_LOG_WARN(LOG_TAG) << "Could not reach the RAN: " << error_code_to_string(rc);
        request_reconnect();
    }
}

void E3Interface::remove_idle_dapps() {
    if (config_.dapp_idle_timeout_s == 0 && config_.subscribed_dapp_idle_timeout_s == 0) {
        return;
    }
    // 0 never removes a dApp for being quiet.
    const auto limit = [](uint32_t seconds) -> std::optional<std::chrono::seconds> {
        if (seconds == 0) return std::nullopt;
        return std::chrono::seconds(seconds);
    };
    for (uint32_t dapp_id : subscription_manager_->idle_dapps(
             limit(config_.dapp_idle_timeout_s), limit(config_.subscribed_dapp_idle_timeout_s))) {
        const bool subscribed = !subscription_manager_->get_dapp_subscriptions(dapp_id).empty();
        E3_LOG_INFO(LOG_TAG) << "dApp " << dapp_id << (subscribed ? " (subscribed)" : " (no subscription)")
                             << " sent nothing for "
                             << (subscribed ? config_.subscribed_dapp_idle_timeout_s
                                            : config_.dapp_idle_timeout_s)
                             << " s, releasing it";

        // The release goes first. Freeing the id lets the next setup take it, and
        // a dApp filters a release by its own id, so it must name the old owner.
        Pdu pdu(PduType::RELEASE_MESSAGE);
        ReleaseMessage release;
        release.dapp_identifier = dapp_id;
        pdu.choice = release;
        pdu.message_id = generate_message_id();
        queue_outbound(std::move(pdu));

        handle_dapp_disconnection(dapp_id);
    }
}

// =========================================================================
// SM Lifecycle Management
// =========================================================================

// ===========================================================================
// dApp-role thread bodies
// ===========================================================================

void E3Interface::setup_loop_dapp() {
    // As in setup_loop_ran: this thread takes no affinity/niceness config, so
    // its ring is opened here. It enqueues the setup response, which the dApp
    // session ring picks up.
    latrec_tls_open_as(LATREC_ROLE_SETUP);
    E3_LOG_INFO(LOG_TAG) << "Setup loop (dApp) started";

    // Encode the SetupRequest from config_'s dApp identification fields.
    auto enc = encoder_->encode_setup_request(
        generate_message_id(),
        config_.e3ap_version,
        config_.dapp_name,
        config_.dapp_version,
        name_or_unknown(config_.vendor),
        dapp_instance_
    );
    if (!enc) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to encode SetupRequest";
        std::lock_guard<std::mutex> lk(setup_complete_mu_);
        setup_complete_ = true;
        setup_succeeded_ = false;
        setup_complete_cv_.notify_all();
        return;
    }

    // Lazy-pirate REQ: send, wait for reply with timeout, retry on no reply.
    constexpr int MAX_RETRIES = 5;
    int retries = 0;
    bool got_response = false;  // the RAN answered, positively or not: nothing to resend
    bool accepted = false;      // the answer was positive: only then is the setup done
    while (!should_stop_.load() && retries < MAX_RETRIES) {
        ErrorCode rc = connector_->send_setup_request_client(enc->buffer);
        if (rc != ErrorCode::SUCCESS) {
            E3_LOG_ERROR(LOG_TAG) << "send_setup_request_client failed: "
                                  << error_code_to_string(rc);
            ++retries;
            std::this_thread::sleep_for(std::chrono::seconds(1));
            continue;
        }

        // Try a few times to receive (connector recv has its own short timeout).
        for (int attempt = 0; attempt < 4 && !should_stop_.load(); ++attempt) {
            std::vector<uint8_t> resp_buf;
            int n = connector_->recv_setup_response_client(resp_buf);
            report_refused_pdus();
            if (n > 0) {
                report_if_too_long(static_cast<size_t>(n));
                auto decoded = encoder_->decode(resp_buf.data(), static_cast<size_t>(n));
                if (!decoded) {
                    E3_LOG_ERROR(LOG_TAG) << "Failed to decode SetupResponse. If the RAN is a libe3 built before "
                                             "0.6, it speaks the old POSIX layout (three connections, "
                                             "unframed messages) and has to be upgraded together with the dApp.";
                    break;
                }
                if (decoded->type != PduType::SETUP_RESPONSE) {
                    E3_LOG_ERROR(LOG_TAG) << "Unexpected PDU on setup channel: "
                                          << pdu_type_to_string(decoded->type);
                    break;
                }
                auto* resp = std::get_if<SetupResponse>(&decoded->choice);
                if (resp) {
                    handle_setup_response(*resp);
                    got_response = true;
                    accepted = resp->response_code == ResponseCode::POSITIVE;
                }
                break;
            }
            if (n < 0) {
                E3_LOG_ERROR(LOG_TAG) << "recv_setup_response_client error";
                break;
            }
        }
        if (got_response) break;
        ++retries;
    }

    {
        std::lock_guard<std::mutex> lk(setup_complete_mu_);
        setup_complete_ = true;
        setup_succeeded_ = accepted;
    }
    setup_complete_cv_.notify_all();

    E3_LOG_INFO(LOG_TAG) << "Setup loop (dApp) finished, success="
                         << (accepted ? "yes" : "no");

    // Nothing answered, or the RAN refused: try again, as for a RAN that left.
    if (!should_stop_.load() && !dapp_id().has_value()) {
        request_reconnect();
    }
}

void E3Interface::inbound_loop_dapp() {
    apply_thread_config(config_.io_thread_affinity, config_.io_thread_niceness, LATREC_ROLE_INBOUND);
    E3_LOG_INFO(LOG_TAG) << "Inbound loop (dApp) started";

    ErrorCode result = connector_->setup_inbound_connection_client();
    if (result != ErrorCode::SUCCESS) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to setup inbound (dApp) connection: "
                              << error_code_to_string(result);
        // A RAN that left before this thread connected is gone like any other.
        if (!should_stop_.load()) on_ran_gone(DisconnectReason::CONNECTION_LOST);
        return;
    }

    std::vector<uint8_t> buffer;
    while (!should_stop_.load()) {
        int ret = connector_->receive(buffer);
        report_refused_pdus();
        if (ret <= 0) {
            if (should_stop_.load()) break;
            if (ret < 0) {
                // 0 is a timeout; a negative is a closed peer or a failed link.
                on_ran_gone(DisconnectReason::CONNECTION_LOST);
                break;
            }
            continue;
        }
        const uint64_t seq = latrec_seq_next();
        latrec_tstamp(seq, LATREC_RECV, static_cast<uint64_t>(ret), 0);
        report_if_too_long(static_cast<size_t>(ret));
        auto decoded = encoder_->decode(buffer.data(), static_cast<size_t>(ret));
        if (!decoded) {
            E3_LOG_ERROR(LOG_TAG) << "Failed to decode PDU in dApp inbound";
            latrec_tstamp(seq, LATREC_DROP, 0, LATREC_DROP_DECODE);
            continue;
        }
        Pdu& pdu = *decoded;
        latrec_tstamp(seq, LATREC_DECODE_E3AP_DONE, pdu.message_id, static_cast<uint64_t>(pdu.type));
        switch (pdu.type) {
            case PduType::SUBSCRIPTION_RESPONSE: {
                auto* r = std::get_if<SubscriptionResponse>(&pdu.choice);
                if (r) handle_subscription_response(*r);
                break;
            }
            case PduType::INDICATION_MESSAGE: {
                auto* m = std::get_if<IndicationMessage>(&pdu.choice);
                if (m) handle_indication(*m, seq);
                break;
            }
            case PduType::XAPP_CONTROL_ACTION: {
                auto* a = std::get_if<XAppControlAction>(&pdu.choice);
                if (a) {
                    a->message_id = pdu.message_id;
                    handle_xapp_control_action(*a, seq);
                }
                break;
            }
            case PduType::MESSAGE_ACK: {
                auto* a = std::get_if<MessageAck>(&pdu.choice);
                if (a) handle_message_ack(*a);
                break;
            }
            case PduType::CONTROL_RESPONSE: {
                auto* r = std::get_if<ControlResponse>(&pdu.choice);
                if (r) handle_control_response_from_ran(*r, seq);
                break;
            }
            case PduType::RELEASE_MESSAGE: {
                auto* r = std::get_if<ReleaseMessage>(&pdu.choice);
                if (r) handle_release_from_ran(*r);
                break;
            }
            default:
                E3_LOG_WARN(LOG_TAG) << "dApp received unexpected PDU type: "
                                     << pdu_type_to_string(pdu.type);
                latrec_tstamp(seq, LATREC_DROP, 0, LATREC_DROP_NO_HANDLER);
                break;
        }
    }

    E3_LOG_INFO(LOG_TAG) << "Inbound loop (dApp) stopped";
}

void E3Interface::outbound_loop_dapp() {
    apply_thread_config(config_.io_thread_affinity, config_.io_thread_niceness, LATREC_ROLE_OUTBOUND);
    E3_LOG_INFO(LOG_TAG) << "Outbound loop (dApp) started";

    signal(SIGPIPE, SIG_IGN);

    ErrorCode result = connector_->setup_outbound_connection_client();
    if (result != ErrorCode::SUCCESS) {
        E3_LOG_ERROR(LOG_TAG) << "Failed to setup outbound (dApp) connection: "
                              << error_code_to_string(result);
        if (!should_stop_.load()) on_ran_gone(DisconnectReason::CONNECTION_LOST);
        return;
    }

    while (!should_stop_.load()) {
        auto pdu_opt = response_queue_->pop(std::chrono::milliseconds(10));
        if (!pdu_opt) continue;
        latrec_tstamp(pdu_opt->enqueue_seq, LATREC_DEQUEUE, 0, static_cast<uint64_t>(pdu_opt->type));
        const ReleaseDoneGuard release_done{releases_in_flight_, pdu_opt->type == PduType::RELEASE_MESSAGE};

        auto enc = encoder_->encode(*pdu_opt);
        if (!enc) {
            E3_LOG_ERROR(LOG_TAG) << "Failed to encode dApp outbound PDU";
            latrec_tstamp(pdu_opt->enqueue_seq, LATREC_DROP, 0, LATREC_DROP_ENCODE);
            continue;
        }
        latrec_tstamp(pdu_opt->enqueue_seq, LATREC_ENCODE_E3AP_DONE, enc->buffer.size(), 0);
        latrec_ctx_set(pdu_opt->enqueue_seq);   // for the connector's LC stamps
        ErrorCode rc = connector_->send(enc->buffer);
        if (rc != ErrorCode::SUCCESS) {
            E3_LOG_ERROR(LOG_TAG) << "Failed to send dApp outbound PDU";
            const uint64_t reason = (rc == ErrorCode::CANCELLED)
                ? LATREC_DROP_SHUTDOWN : LATREC_DROP_SEND;
            latrec_tstamp(pdu_opt->enqueue_seq, LATREC_DROP, 0, reason);
        } else {
            E3_LOG_DEBUG(LOG_TAG) << "Sent dApp outbound PDU: "
                                  << pdu_type_to_string(pdu_opt->type);
            latrec_tstamp(pdu_opt->enqueue_seq, LATREC_SEND_DONE, pdu_opt->message_id, 0);
        }
    }

    E3_LOG_INFO(LOG_TAG) << "Outbound loop (dApp) stopped";
}

// ===========================================================================
// dApp-role message handlers
// ===========================================================================

void E3Interface::on_ran_gone(DisconnectReason reason) {
    if (!dapp_state_ || ran_gone_.exchange(true)) return;
    E3_LOG_WARN(LOG_TAG) << "RAN is gone ("
                         << (reason == DisconnectReason::RELEASED_BY_RAN
                                 ? "released by RAN" : "connection lost") << ")";
    dapp_state_->clear_session();
    {
        std::lock_guard<std::mutex> lk(pending_subscriptions_mutex_);
        pending_subscriptions_.clear();
    }
    {
        std::lock_guard<std::mutex> lk(setup_complete_mu_);
        setup_succeeded_ = false;
    }
    // The application asked for this end when it released, so it needs no event.
    if (release_sent_.load()) return;
    if (disconnect_handler_) {
        disconnect_handler_(reason);
    }
    request_reconnect();
}

void E3Interface::handle_release_from_ran(const ReleaseMessage& release) {
    // The RAN's PUB reaches every dApp, so a release for another dApp is not ours.
    {
        std::lock_guard<std::mutex> lk(dapp_state_->mu);
        if (!dapp_state_->assigned_dapp_id.has_value() ||
            *dapp_state_->assigned_dapp_id != release.dapp_identifier) {
            return;
        }
    }
    E3_LOG_INFO(LOG_TAG) << "RAN released dApp " << release.dapp_identifier;
    on_ran_gone(DisconnectReason::RELEASED_BY_RAN);
}

void E3Interface::handle_setup_response(const SetupResponse& resp) {
    E3_LOG_INFO(LOG_TAG) << "Handling SetupResponse rc="
                         << response_code_to_string(resp.response_code) << reason_suffix(resp);
    if (dapp_state_ && resp.response_code == ResponseCode::POSITIVE) {
        uint32_t dapp_id = resp.dapp_identifier.value_or(0);
        dapp_state_->record_setup_response(dapp_id, resp.ran_function_list);
    }
    if (resp.response_code == ResponseCode::POSITIVE) {
        // Compared only when both setups carry a ranInstance.
        if (last_ran_instance_ && resp.ran_instance && *last_ran_instance_ != *resp.ran_instance) {
            E3_LOG_WARN(LOG_TAG) << "The RAN restarted: ranInstance " << instance_to_string(*last_ran_instance_)
                                 << " is now " << instance_to_string(*resp.ran_instance);
            if (ran_restart_handler_) {
                ran_restart_handler_(*last_ran_instance_, *resp.ran_instance);
            }
        }
        last_ran_instance_ = resp.ran_instance;
    }
    if (setup_response_handler_) {
        setup_response_handler_(resp);
    }
}

void E3Interface::handle_subscription_response(const SubscriptionResponse& resp) {
    latrec_tstamp(resp.request_id, LATREC_SUB_BEGIN, 0, 0);
    if (dapp_state_) {
        std::lock_guard<std::mutex> lk(dapp_state_->mu);
        if (!dapp_state_->assigned_dapp_id.has_value() ||
            *dapp_state_->assigned_dapp_id != resp.dapp_identifier) {
            return;  // not for us
        }
    }
    E3_LOG_INFO(LOG_TAG) << "Handling SubscriptionResponse for request "
                         << resp.request_id << " rc="
                         << response_code_to_string(resp.response_code) << reason_suffix(resp);
    // Attribute the response to the request that caused it. The RAN function id
    // is optional on the wire, so it comes from the pending-op record keyed by
    // the id we sent.
    std::optional<PendingSubscriptionOp> pending;
    {
        std::lock_guard<std::mutex> lk(pending_subscriptions_mutex_);
        auto it = pending_subscriptions_.find(resp.request_id);
        if (it != pending_subscriptions_.end()) {
            pending = it->second;
            pending_subscriptions_.erase(it);
        }
    }
    if (dapp_state_ && pending && resp.response_code == ResponseCode::POSITIVE) {
        // Not under dapp_state_->mu: these helpers take it themselves.
        if (pending->is_delete) {
            dapp_state_->remove_subscription_by_rf(pending->ran_function_id);
            E3_LOG_INFO(LOG_TAG) << "Subscription to RAN function "
                                 << pending->ran_function_id << " released";
        } else if (resp.subscription_id.has_value()) {
            // The RAN started its clock before it sent this response, so a clock
            // started now ends later than the RAN's. A dApp that renews the
            // moment its own deadline passes then always reaches the RAN after
            // the old subscription is gone.
            std::optional<std::chrono::steady_clock::time_point> expires_at;
            if (pending->subscription_time_s && *pending->subscription_time_s > 0) {
                expires_at = std::chrono::steady_clock::now() +
                             std::chrono::seconds(*pending->subscription_time_s);
            }
            dapp_state_->record_subscription(pending->ran_function_id,
                                             *resp.subscription_id,
                                             expires_at);
            E3_LOG_INFO(LOG_TAG) << "Subscription " << *resp.subscription_id
                                 << " granted for RAN function "
                                 << pending->ran_function_id;
        }
    }
    if (subscription_response_handler_) {
        subscription_response_handler_(resp);
    }
}

void E3Interface::handle_indication(const IndicationMessage& msg, uint64_t latrec_seq) {
    // ZMQ PUB broadcasts to every connected SUB, so a dApp instance will
    // receive indications addressed to other dApps connected to the same RAN.
    // Filter: an indication is only for us if its dApp identifier matches
    // the one the RAN assigned us during setup.
    if (dapp_state_) {
        std::lock_guard<std::mutex> lk(dapp_state_->mu);
        if (!dapp_state_->assigned_dapp_id.has_value() ||
            *dapp_state_->assigned_dapp_id != msg.dapp_identifier) {
            latrec_tstamp(latrec_seq, LATREC_DROP, 0, LATREC_DROP_FILTERED);
            return;  // not for us
        }
    }
    latrec_tstamp(latrec_seq, LATREC_DELIVER_BEGIN, 0, 0);
    // The application's own stages key on this: it is handed the message, not
    // the seq, so publish it the way the outbound direction already does for
    // EMIT_ENTER. Without this a dApp's A9..A12 can only be paired with this
    // leg positionally, on the strength of sharing a thread.
    latrec_ctx_set(latrec_seq);
    if (indication_handler_) {
        indication_handler_(msg);
    }
    latrec_tstamp(latrec_seq, LATREC_DELIVER_DONE, 0, 0);
}

void E3Interface::handle_xapp_control_action(const XAppControlAction& action,
                                             uint64_t latrec_seq) {
    if (dapp_state_) {
        std::lock_guard<std::mutex> lk(dapp_state_->mu);
        if (!dapp_state_->assigned_dapp_id.has_value() ||
            *dapp_state_->assigned_dapp_id != action.dapp_identifier) {
            latrec_tstamp(latrec_seq, LATREC_DROP, 0, LATREC_DROP_FILTERED);
            return;
        }
    }
    // aux carries the loop's sequenceId. The ring's own seq stays the inbound
    // counter (the ctx_set bridge below depends on it), so this is what lets a
    // reader join this dApp-side leg to the RAN's BRIDGE_IN/OUT records for the
    // same procedure -- the two rings share no counter, only this id.
    latrec_tstamp(latrec_seq, LATREC_DELIVER_BEGIN, action.sequence_id, 0);
    latrec_ctx_set(latrec_seq);
    if (xapp_control_handler_) {
        xapp_control_handler_(action);
    } else if (action.request_ack) {
        // The control asked for an answer and nothing here acts on it. The control
        // names no control identifier, so use the first the RAN function advertises.
        uint32_t control_id = 1;
        for (const auto& fn : remote_ran_functions()) {
            if (fn.ran_function_identifier == action.ran_function_identifier &&
                !fn.control_identifier_list.empty()) {
                control_id = fn.control_identifier_list.front();
            }
        }
        ControlResult refused;
        refused.response_code = ResponseCode::NEGATIVE;
        refused.cause = Cause::UNSUPPORTED_RAN_FUNCTION;
        refused.detail = "this dApp does not act on xApp controls";
        queue_control_response(action.message_id, action.ran_function_identifier, control_id, refused);
    }
    latrec_tstamp(latrec_seq, LATREC_DELIVER_DONE, action.sequence_id, 0);
}

void E3Interface::remember_sent_message(uint32_t message_id) {
    const uint32_t slot = sent_messages_next_.fetch_add(1, std::memory_order_relaxed);
    sent_messages_[slot % sent_messages_.size()].store(message_id, std::memory_order_relaxed);
}

bool E3Interface::sent_by_this_dapp(uint32_t message_id) const {
    if (message_id == 0) return false;  // an empty slot
    for (const auto& sent : sent_messages_) {
        if (sent.load(std::memory_order_relaxed) == message_id) return true;
    }
    return false;
}

// A RAN sends a MessageAck to refuse a message that has no response of its own: a report,
// a release, a message that a dApp does not send, a PDU that does not decode. It names no
// dApp, so on a link that broadcasts every dApp gets it, and requestId tells whose it is.
void E3Interface::handle_message_ack(const MessageAck& ack) {
    if (!sent_by_this_dapp(ack.request_id)) {
        E3_LOG_DEBUG(LOG_TAG) << "Ignoring a MessageAck for request " << ack.request_id
                              << ", which is not a message this dApp sent";
        return;
    }
    if (ack.response_code == ResponseCode::NEGATIVE) {
        E3_LOG_WARN(LOG_TAG) << "MessageAck for request " << ack.request_id << " is negative"
                             << reason_suffix(ack);
    }
    latrec_tstamp(ack.request_id, LATREC_ACK_RECV,
                  static_cast<uint64_t>(ack.response_code), 0);
    if (message_ack_handler_) {
        message_ack_handler_(ack);
    }
}

void E3Interface::handle_control_response_from_ran(const ControlResponse& resp, uint64_t latrec_seq) {
    // A ControlResponse names its dApp, so on a link that broadcasts a dApp reads
    // only the ones that are its own.
    if (dapp_state_) {
        std::lock_guard<std::mutex> lk(dapp_state_->mu);
        if (!dapp_state_->assigned_dapp_id.has_value() ||
            *dapp_state_->assigned_dapp_id != resp.dapp_identifier) {
            latrec_tstamp(latrec_seq, LATREC_DROP, 0, LATREC_DROP_FILTERED);
            return;
        }
    }
    if (resp.response_code == ResponseCode::NEGATIVE) {
        E3_LOG_WARN(LOG_TAG) << "ControlResponse for request " << resp.request_id << " is negative"
                             << reason_suffix(resp);
    }
    // Closes the acknowledgment tail. Keyed on the answered control's id,
    // matching the LATREC_ACK_SENT the RAN-side Service Model stamps, so the
    // leg joins on a libe3 build the way it already did on backends that
    // stamped this themselves.
    latrec_tstamp(resp.request_id, LATREC_ACK_RECV,
                  static_cast<uint64_t>(resp.response_code), 0);
    if (control_response_handler_) {
        control_response_handler_(resp);
    }
}

void E3Interface::handle_control_response_from_dapp(const ControlResponse& resp) {
    if (!subscription_manager_->is_dapp_registered(resp.dapp_identifier)) {
        E3_LOG_WARN(LOG_TAG) << "Dropping ControlResponse of unregistered dApp " << resp.dapp_identifier;
        return;
    }
    if (resp.response_code == ResponseCode::NEGATIVE) {
        E3_LOG_WARN(LOG_TAG) << "ControlResponse of dApp " << resp.dapp_identifier << " for request "
                             << resp.request_id << " is negative" << reason_suffix(resp);
    }
    if (control_response_handler_) {
        control_response_handler_(resp);
    }
}

// ===========================================================================
// dApp-role accessors and outbound helpers
// ===========================================================================

std::optional<uint32_t> E3Interface::dapp_id() const noexcept {
    if (!dapp_state_) return std::nullopt;
    std::lock_guard<std::mutex> lk(dapp_state_->mu);
    return dapp_state_->assigned_dapp_id;
}

std::vector<uint32_t> E3Interface::active_subscription_ids() const {
    if (!dapp_state_) return {};
    return dapp_state_->active_subscriptions();
}

std::vector<uint32_t> E3Interface::subscribed_ran_functions() const {
    if (!dapp_state_) return {};
    return dapp_state_->subscribed_ran_functions();
}

std::vector<RanFunctionDef> E3Interface::remote_ran_functions() const {
    if (!dapp_state_) return {};
    std::lock_guard<std::mutex> lk(dapp_state_->mu);
    return dapp_state_->remote_ran_functions;
}

ErrorCode E3Interface::queue_subscription_request(
    uint32_t ran_function_id,
    std::vector<uint32_t> telemetry_ids,
    std::vector<uint32_t> control_ids,
    std::optional<uint32_t> sub_time,
    std::optional<uint32_t> periodicity,
    uint32_t* out_request_id
) {
    if (!dapp_state_) return ErrorCode::STATE_ERROR;
    auto id = dapp_id();
    if (!id) return ErrorCode::NOT_INITIALIZED;

    Pdu pdu(PduType::SUBSCRIPTION_REQUEST);
    SubscriptionRequest req;
    req.dapp_identifier = *id;
    req.ran_function_identifier = ran_function_id;
    req.telemetry_identifier_list = std::move(telemetry_ids);
    req.control_identifier_list = std::move(control_ids);
    req.subscription_time = sub_time;
    req.periodicity = periodicity;
    pdu.choice = std::move(req);
    const uint32_t mid = generate_message_id();
    pdu.message_id = mid;
    // Recorded before the send, not after: the response can only be attributed
    // to a RAN function through this entry, and the inbound thread may see it
    // before this call returns.
    remember_subscription_op(mid, ran_function_id, /*is_delete=*/false, sub_time);
    ErrorCode rc = queue_outbound(std::move(pdu));
    if (rc != ErrorCode::SUCCESS) {
        forget_subscription_op(mid);
        return rc;
    }
    if (out_request_id) {
        *out_request_id = mid;
    }
    return rc;
}

ErrorCode E3Interface::queue_subscription_delete(uint32_t ran_function_id) {
    if (!dapp_state_) return ErrorCode::STATE_ERROR;
    auto id = dapp_id();
    if (!id) return ErrorCode::NOT_INITIALIZED;
    auto sub_id = dapp_state_->subscription_id_for(ran_function_id);
    if (!sub_id) return ErrorCode::SUBSCRIPTION_NOT_FOUND;

    Pdu pdu(PduType::SUBSCRIPTION_DELETE);
    SubscriptionDelete del;
    del.dapp_identifier = *id;
    del.subscription_id = *sub_id;
    pdu.choice = del;
    const uint32_t mid = generate_message_id();
    pdu.message_id = mid;
    // The RAN answers a delete with a SubscriptionResponse too, so both
    // directions land in handle_subscription_response and are told apart here.
    remember_subscription_op(mid, ran_function_id, /*is_delete=*/true);
    ErrorCode rc = queue_outbound(std::move(pdu));
    if (rc != ErrorCode::SUCCESS) {
        forget_subscription_op(mid);
    }
    return rc;
}

ErrorCode E3Interface::queue_dapp_control_action(
    uint32_t ran_function_id,
    uint32_t control_id,
    std::vector<uint8_t> action_data,
    uint32_t sequence_id,
    uint32_t* out_message_id,
    bool request_ack
) {
    if (!dapp_state_) return ErrorCode::STATE_ERROR;
    auto id = dapp_id();
    if (!id) return ErrorCode::NOT_INITIALIZED;

    Pdu pdu(PduType::DAPP_CONTROL_ACTION);
    DAppControlAction a;
    a.dapp_identifier = *id;
    a.ran_function_identifier = ran_function_id;
    a.control_identifier = control_id;
    a.sequence_id = sequence_id;
    a.request_ack = request_ack;
    a.action_data = std::move(action_data);
    pdu.choice = std::move(a);
    const uint32_t mid = generate_message_id();
    pdu.message_id = mid;
    // Mirrors E3Agent::send_indication: this is an emit path, so it stamps
    // EMIT_ENTER itself rather than leaving it to queue_outbound, which only
    // allocates enqueue_seq for a Pdu that arrives with none.
    pdu.enqueue_seq = latrec_seq_next();
    latrec_tstamp(pdu.enqueue_seq, LATREC_EMIT_ENTER, latrec_ctx(), ran_function_id);
    ErrorCode rc = queue_outbound(std::move(pdu));
    if (rc == ErrorCode::SUCCESS && out_message_id) {
        *out_message_id = mid;
    }
    return rc;
}

ErrorCode E3Interface::queue_control_response(
    uint32_t request_id,
    uint32_t ran_function_id,
    uint32_t control_id,
    const ControlResult& result
) {
    if (!dapp_state_) return ErrorCode::STATE_ERROR;
    auto id = dapp_id();
    if (!id) return ErrorCode::NOT_INITIALIZED;
    if (result.outcome.size() > MAX_CONTROL_OUTCOME_SIZE) return ErrorCode::INVALID_PARAM;

    Pdu pdu(PduType::CONTROL_RESPONSE);
    ControlResponse resp;
    resp.request_id = sanitize_request_message_id(request_id);
    resp.dapp_identifier = *id;
    resp.ran_function_identifier = ran_function_id;
    resp.control_identifier = control_id;
    resp.response_code = result.response_code;
    resp.cause = result.cause;
    resp.detail = result.detail;
    if (!result.outcome.empty()) resp.control_outcome = result.outcome;
    pdu.choice = std::move(resp);
    pdu.message_id = generate_message_id();
    pdu.enqueue_seq = latrec_seq_next();
    latrec_tstamp(pdu.enqueue_seq, LATREC_EMIT_ENTER, latrec_ctx(), ran_function_id);
    return queue_outbound(std::move(pdu));
}

ErrorCode E3Interface::queue_dapp_report(
    uint32_t ran_function_id,
    std::vector<uint8_t> report_data,
    uint32_t sequence_id,
    uint32_t* out_message_id
) {
    // E3-SequenceID is 1..4294967295 and mandatory on a report: with 0 every
    // encode fails, so refuse it here where the caller sees it.
    if (sequence_id == 0) {
        E3_LOG_ERROR(LOG_TAG) << "dApp report refused: sequence_id must be non-zero (E3-SequenceID is 1..4294967295)";
        return ErrorCode::INVALID_PARAM;
    }

    if (!dapp_state_) return ErrorCode::STATE_ERROR;
    auto id = dapp_id();
    if (!id) return ErrorCode::NOT_INITIALIZED;

    Pdu pdu(PduType::DAPP_REPORT);
    DAppReport r;
    r.dapp_identifier = *id;
    r.ran_function_identifier = ran_function_id;
    r.sequence_id = sequence_id;
    r.report_data = std::move(report_data);
    pdu.choice = std::move(r);
    const uint32_t mid = generate_message_id();
    pdu.message_id = mid;
    ErrorCode rc = queue_outbound(std::move(pdu));
    if (rc == ErrorCode::SUCCESS && out_message_id) {
        *out_message_id = mid;
    }
    return rc;
}

ErrorCode E3Interface::queue_release_message() {
    if (!dapp_state_) return ErrorCode::STATE_ERROR;
    auto id = dapp_id();
    if (!id) return ErrorCode::NOT_INITIALIZED;

    Pdu pdu(PduType::RELEASE_MESSAGE);
    ReleaseMessage rel;
    rel.dapp_identifier = *id;
    pdu.choice = rel;
    pdu.message_id = generate_message_id();
    release_sent_.store(true);
    ErrorCode rc = queue_outbound(std::move(pdu));
    if (rc != ErrorCode::SUCCESS) release_sent_.store(false);
    return rc;
}

ErrorCode E3Interface::wait_for_setup(std::chrono::milliseconds timeout) {
    if (config_.role != E3Role::DAPP) return ErrorCode::INVALID_PARAM;
    std::unique_lock<std::mutex> lk(setup_complete_mu_);
    if (!setup_complete_cv_.wait_for(lk, timeout, [this]() { return setup_complete_; })) {
        return ErrorCode::TIMEOUT;
    }
    return setup_succeeded_ ? ErrorCode::SUCCESS : ErrorCode::CONNECTION_FAILED;
}

void E3Interface::on_sm_lifecycle_change(uint32_t ran_function_id, bool should_start) {
    if (should_start) {
        ErrorCode result = SmRegistry::instance().start_sm(ran_function_id);
        if (result != ErrorCode::SUCCESS) {
            E3_LOG_ERROR(LOG_TAG) << "Failed to start SM for RAN function " 
                                  << ran_function_id << ": " << error_code_to_string(result);
        }
    } else {
        ErrorCode result = SmRegistry::instance().stop_sm(ran_function_id);
        if (result != ErrorCode::SUCCESS) {
            E3_LOG_WARN(LOG_TAG) << "Failed to stop SM for RAN function " 
                                 << ran_function_id << ": " << error_code_to_string(result);
        }
    }
}

} // namespace libe3
