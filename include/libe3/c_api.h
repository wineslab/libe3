/*
 * C API for libe3
 * Minimal C-compatible wrappers to create an E3Agent and ServiceModel from C
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef LIBE3_C_API_H
#define LIBE3_C_API_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "libe3/error_codes.h"

/* Opaque handles */
typedef struct e3_agent_handle_s e3_agent_handle_t;
typedef struct e3_service_model_handle_s e3_service_model_handle_t;


/* Callback prototypes for a C-backed ServiceModel */
typedef e3_error_t (*e3_sm_init_cb)(void* sm_context);
typedef void      (*e3_sm_destroy_cb)(void* sm_context);
typedef e3_error_t (*e3_sm_start_cb)(void* sm_context);
typedef void      (*e3_sm_stop_cb)(void* sm_context);
typedef int       (*e3_sm_is_running_cb)(void* sm_context); /* returns 0/1 */
/**
 * @brief Interval a C Service Model keeps between two indications of a subscription.
 *
 * Called when the RAN answers a subscription request, with the periodicity the
 * subscription holds. Return the least time, in microseconds, the SM keeps between
 * two indications. Return 0 when the SM keeps no interval or does not say: the
 * response then carries no periodicity. A value above 60000000, the most the
 * grammar carries, is treated as 0.
 *
 * The value is a floor taken when the response is built; the response is not
 * sent again if the SM later speeds up.
 *
 * @param sm_context The `sm_context` of the descriptor
 * @param requested_us Periodicity of the subscription in microseconds; 0 when
 *        the dApp asked for none or for one indication per event
 * @return Microseconds between two indications, or 0 for "not reported"
 */
typedef uint32_t (*e3_sm_granted_periodicity_cb)(void* sm_context, uint32_t requested_us);

typedef e3_error_t (*e3_sm_process_control_cb)(
    e3_service_model_handle_t* sm_handle,
    void* sm_context,
    uint32_t request_message_id,
    uint32_t dapp_id,
    uint32_t ran_function_id,
    uint32_t control_id,
    const uint8_t* data,
    size_t data_len,
    /* Correlation id of the xApp procedure this control re-issues; 0 when the
       dApp decided on its own and there is no procedure to report back to. */
    uint32_t sequence_id
);

/* Callback for incoming dApp reports (dApp -> RAN). */
typedef void (*e3_dapp_report_cb)(
    uint32_t dapp_id,
    uint32_t ran_function_id,
    const uint8_t* report_data,
    size_t report_data_len,
    /* Correlation id the dApp assigned to this detection; 0 when unset. */
    uint32_t sequence_id
);

/* Callback for incoming control responses (dApp -> RAN). Pointers are valid only
   during the call. */
typedef void (*e3_control_response_cb)(
    uint32_t dapp_id,
    uint32_t request_id,       /* message id of the xApp control this answers */
    uint32_t ran_function_id,
    uint32_t control_id,
    int response_code,         /* 0 = positive, 1 = negative */
    int cause,                 /* libe3's Cause value, 0 to 14, or -1 for none */
    const char* detail,        /* NUL-terminated UTF-8, or NULL for none */
    const uint8_t* outcome,    /* service-model content, or NULL for none */
    size_t outcome_len
);

/** Callback when dApp status changes (connect, disconnect, subscribe, unsubscribe). */
typedef void (*e3_dapp_status_changed_cb)(void);

/**
 * @brief Set callback for dApp status changes.
 *
 * Called when a dApp connects, disconnects, subscribes, or unsubscribes.
 * Pass NULL as \p handler to clear the callback.
 *
 * @param agent Agent handle
 * @param handler Callback invoked on each dApp status change
 * @return \ref e3_error_t (see \ref libe3::ErrorCode; 0 == SUCCESS)
 */
e3_error_t e3_agent_set_dapp_status_changed_handler(
    e3_agent_handle_t* agent,
    e3_dapp_status_changed_cb handler
);

/** Why a message was dropped: it was longer than the limit (libe3::DropReason::TOO_LONG). */
#define E3_DROP_TOO_LONG 0

/**
 * Callback when a message is dropped for being longer than the E3-PDU limit (262144 octets).
 *
 * @param reason Why: \ref E3_DROP_TOO_LONG
 * @param size   Length of the message in octets as the peer announced or sent it, or 0 where the
 *               link cannot say
 * @param limit  The limit it was measured against
 */
typedef void (*e3_message_dropped_cb)(int reason, size_t size, size_t limit);

/**
 * @brief Set callback for dropped messages.
 *
 * Called on an agent thread, once per message dropped for its length. POSIX and io_uring also close
 * the connection of the peer that sent it. Pass NULL as \p handler to clear the callback.
 *
 * @param agent Agent handle
 * @param handler Callback invoked for each dropped message
 * @return \ref e3_error_t (see \ref libe3::ErrorCode; 0 == SUCCESS)
 */
e3_error_t e3_agent_set_message_dropped_handler(
    e3_agent_handle_t* agent,
    e3_message_dropped_cb handler
);

/**
 * @brief Descriptor describing a ServiceModel implemented in C.
 *
 * - `name`, `version` and `ran_function_id` identify the SM.
 * - `telemetry_ids` and `control_ids` point to arrays that will be copied
 *   by the implementation; the caller may free them after creating the SM.
 * - `ran_function_data` is required and is copied by the implementation.
 * - Callbacks are invoked by the C++ adapter and receive `user_data`.
 */
typedef struct {
    const char* name;             ///< Service Model name (null-terminated string)
    uint32_t version;             ///< Service Model version
    uint32_t ran_function_id;     ///< RAN function ID for this SM

    const uint32_t* telemetry_ids; ///< Array of supported telemetry IDs (copied by library)
    size_t telemetry_ids_len;     ///< Number of telemetry IDs

    const uint32_t* control_ids;  ///< Array of supported control IDs (copied by library)
    size_t control_ids_len;       ///< Number of control IDs

    /* Opaque RAN function data (E3SM-encoded, advertised in the setup response).
     * Required, not optional: E3AP declares ranFunctionData as a mandatory
     * OCTET STRING (SIZE (1..262144)), limited to 32768 bytes, so registration is rejected if these
     * fields describe an empty or oversized buffer. */
    const uint8_t* ran_function_data; ///< Opaque RAN function data (must be non-NULL)
    size_t ran_function_data_len;     ///< Length in bytes; must be 1..32768

    /* Callbacks */
    e3_sm_init_cb sm_init;        ///< Called on SM registration
    e3_sm_destroy_cb sm_destroy;  ///< Called on SM destruction
    e3_sm_start_cb sm_start;      ///< Called when SM should start
    e3_sm_stop_cb sm_stop;        ///< Called when SM should stop
    e3_sm_is_running_cb sm_is_running; ///< Called to query running state
    e3_sm_process_control_cb sm_process_control; ///< Called to process control actions

    void* sm_context;             ///< Opaque pointer passed to all callbacks
} e3_c_service_model_desc_t;

/* Create/destroy a C-backed ServiceModel */
/**
 * @brief Create a ServiceModel implementation backed by C callbacks.
 *
 * The returned pointer owns a C++ `ServiceModel` instance. The caller
 * retains ownership until the model is registered with an agent via
 * `e3_agent_register_sm`, at which point ownership is transferred to the
 * agent and `e3_service_model_destroy` will no longer free the object.
 *
 * @param desc Descriptor containing metadata and callback function pointers
 * @return e3_service_model_handle_t* on success, NULL on allocation error
 */
e3_service_model_handle_t* e3_service_model_create_from_c(
    const e3_c_service_model_desc_t* desc
);

/**
 * @brief Let a C-backed ServiceModel report the interval it keeps between indications.
 *
 * Without it the subscription response carries no periodicity ("not reported").
 * Call it between e3_service_model_create_from_c() and e3_agent_register_sm();
 * once the model is registered the agent owns it and this fails.
 *
 * @param sm Handle returned by e3_service_model_create_from_c()
 * @param cb Callback, or NULL to clear it
 * @return ErrorCode::SUCCESS (0), or ErrorCode::INVALID_PARAM if \p sm is NULL
 *         or already registered
 */
e3_error_t e3_service_model_set_granted_periodicity_cb(
    e3_service_model_handle_t* sm,
    e3_sm_granted_periodicity_cb cb
);

/**
 * @brief Destroy a C-backed ServiceModel handle.
 *
 * If the model has been registered with an agent (ownership transferred),
 * this function is a no-op and the agent takes responsibility for cleanup.
 */
void e3_service_model_destroy(e3_service_model_handle_t* sm);

/**
 * @brief Emit an indication message from a ServiceModel to the outbound queue.
 *
 * This is intended for C-backed ServiceModels. The message is forwarded by
 * the internal publisher path.
 */
e3_error_t e3_service_model_emit_indication(
    e3_service_model_handle_t* sm,
    uint32_t dapp_id,
    uint32_t ran_function_id,
    const uint8_t* data,
    size_t data_len
);

/**
 * @brief Emit a message acknowledgment from a ServiceModel.
 *
 * DEPRECATED TO BE REMOVED. Answer a control with e3_service_model_emit_control_response.
 */
e3_error_t e3_service_model_emit_message_ack(
    e3_service_model_handle_t* sm,
    uint32_t request_id,
    int response_code
);

/**
 * @brief Answer a dApp control from a ServiceModel.
 *
 * Call it once per control, when the outcome is known: from the process-control
 * callback or later, from any thread. A ControlResponse goes out only when the dApp
 * asked for one; the RAN function and the control identifier come from the control.
 *
 * @param sm Service Model handle
 * @param dapp_id dApp that sent the control (the `dapp_id` the process-control callback received)
 * @param request_id Message id of the control (the callback's `request_message_id`)
 * @param response_code 0 = positive (applied), 1 = negative
 * @param cause Why the control was refused (negative only): the value of libe3's Cause, 0 to 14, or -1 for none
 * @param detail UTF-8 text for the cause, up to 512 bytes, or NULL for none
 * @param outcome What the Service Model reports about the control, or NULL for none
 * @param outcome_len Length of \p outcome in bytes, at most 32768
 * @return \ref e3_error_t (0 == SUCCESS). NOT_FOUND when no answer is owed: the dApp did not ask for one, or
 *         the control was answered already. INVALID_PARAM for a NULL handle or an outcome that is too long
 */
e3_error_t e3_service_model_emit_control_response(
    e3_service_model_handle_t* sm,
    uint32_t dapp_id,
    uint32_t request_id,
    int response_code,
    int cause,
    const char* detail,
    const uint8_t* outcome,
    size_t outcome_len
);

/**
 * @brief Configuration for creating an E3Agent from C.
 *
 * All string pointers are copied by the library; the caller may free them
 * after the call. Use NULL for optional strings to keep library defaults.
 *
 * Enum values: link_layer: 0=ZMQ, 1=POSIX, 2=URING. transport_layer: 0=SCTP, 1=TCP, 2=IPC.
 * encoding: 0=ASN1, 1=JSON. Use -1 for link_layer, transport_layer, encoding, log_level
 * to keep defaults. Use 0 for setup_port, subscriber_port, publisher_port to keep defaults.
 * Set `set_dapp_idle_timeout` to apply `dapp_idle_timeout_s`, `set_dapp_id_hold` to apply
 * `dapp_id_hold_s`, and `set_dapp_restore_grace` to apply `dapp_restore_grace_s`; a zeroed
 * struct keeps the defaults.
 */
typedef struct {
    const char* ran_identifier;  ///< RAN identifier; NULL keeps the default
    int link_layer;       ///< 0=ZMQ, 1=POSIX, 2=URING (io_uring), -1=default
    int transport_layer;  ///< 0=SCTP, 1=TCP, 2=IPC, -1=default
    uint16_t setup_port;       ///< Port of the setup channel (SCTP and TCP); 0 keeps the default
    uint16_t subscriber_port;  ///< Port of the subscriber channel (SCTP and TCP); 0 keeps the default
    uint16_t publisher_port;   ///< Port of the publisher channel (SCTP and TCP); 0 keeps the default
    const char* setup_endpoint;       ///< Endpoint of the setup channel; NULL keeps the default
    const char* subscriber_endpoint;  ///< Endpoint of the subscriber channel; NULL keeps the default
    const char* publisher_endpoint;   ///< Endpoint of the publisher channel; NULL keeps the default
    int encoding;         ///< 0=ASN1, 1=JSON, 2=PROTOBUF, -1=default
    size_t io_threads;    ///< Number of I/O threads; 0=default
    int log_level;        ///< Logging level; -1=default
    const char* log_path; ///< Log file; NULL=auto (`/tmp/e3_ROLE[_ID]_EUID.log`)
    /* A flag rather than a sentinel: core 0 is a legitimate target. */
    int pin_io_threads;      ///< Pin the I/O threads when non-zero; 0=no pinning
    int io_thread_affinity;  ///< Logical core to pin to; Linux only, best-effort
    /* A flag too, because 0 is a legitimate timeout: it never removes a dApp. */
    int set_dapp_idle_timeout;    ///< Apply `dapp_idle_timeout_s` when non-zero; 0=keep the library default (1800 s)
    uint32_t dapp_idle_timeout_s; ///< Seconds without a message from a dApp with no subscription before the RAN releases and removes it; 0=never
    /* No flag: 0, the default, never removes a subscribed dApp for being quiet. */
    uint32_t subscribed_dapp_idle_timeout_s; ///< Seconds without a message from a dApp that holds a subscription before the RAN releases and removes it; 0=never (default)
    /* A flag, because 0 is a legitimate hold: it reuses an id at once. */
    int set_dapp_id_hold;    ///< Apply `dapp_id_hold_s` when non-zero; 0=keep the library default (60 s)
    uint32_t dapp_id_hold_s; ///< Seconds the id of a removed dApp stays unused before a new dApp gets it; 0=reuse at once
    /* A flag, because 0 is a legitimate grace: it keeps nothing. */
    int set_dapp_restore_grace;    ///< Apply `dapp_restore_grace_s` when non-zero; 0=keep the library default (10 s)
    uint32_t dapp_restore_grace_s; ///< Seconds the ids of a dApp whose link closed without a release are kept for its return; 0=off
} e3_config_t;

/**
 * @brief Create/destroy an `E3Agent` handle
 */
/**
 * @brief Create a new `E3Agent` with a default configuration.
 *
 * The returned handle must be destroyed with `e3_agent_destroy` when no
 * longer needed.
 *
 * @return e3_agent_handle_t* on success, NULL on allocation error
 */
e3_agent_handle_t* e3_agent_create_default();

/**
 * @brief Create a new `E3Agent` with the given configuration.
 *
 * If \p config is NULL, behaves like \ref e3_agent_create_default.
 * String fields in \p config are copied; the caller may free them after the call.
 * Use 0 or NULL for fields to keep library defaults (e.g. setup_port 0 → 9990).
 *
 * @param config Configuration (ports, endpoints, link/transport layer, etc.)
 * @return e3_agent_handle_t* on success, NULL on allocation error
 */
e3_agent_handle_t* e3_agent_create_with_config(const e3_config_t* config);

/**
 * @brief Destroy an `E3Agent` handle.
 *
 * This will free the underlying resources. If the agent is currently
 * running, callers should stop it with `e3_agent_stop` first.
 */
void e3_agent_destroy(e3_agent_handle_t* agent);

/* Agent operations */
/**
 * @brief Initialize the agent.
 *
 * Prepares internal resources; must be called before \ref e3_agent_start.
 * Returns a \ref e3_error_t (see \ref libe3::ErrorCode; 0 == SUCCESS).
 */
e3_error_t e3_agent_init(e3_agent_handle_t* agent);

/**
 * @brief Start the agent processing threads and accept dApp connections.
 *
 * Returns a \ref e3_error_t (see \ref libe3::ErrorCode; 0 == SUCCESS). A start that fails
 * part-way leaves the agent in the error state (7), and a second start then returns
 * STATE_ERROR: call \ref e3_agent_stop first. It also removes the Service Models the agent
 * registered, so register them again before the next start.
 */
e3_error_t e3_agent_start(e3_agent_handle_t* agent);

/**
 * @brief Stop the agent and release runtime resources.
 *
 * Safe to call even if the agent is not running, and safe to call twice.
 * \ref e3_agent_get_state returns 6 (`AgentState::STOPPED`) afterwards, and
 * \ref e3_agent_start starts the agent again.
 * Returns nothing; errors are ignored.
 */
void e3_agent_stop(e3_agent_handle_t* agent);

/* Query agent state */
/**
 * @brief Get the agent state as an integer matching `libe3::AgentState`.
 *
 * Useful for callers in C to inspect agent status. Returns an `int` with
 * the enum value (1 after init, 4 while running, 6 after stop);
 * `AgentState::ERROR` is returned on invalid handle.
 */
int e3_agent_get_state(e3_agent_handle_t* agent);

/**
 * @brief Query whether the agent is currently running.
 *
 * @return 1 if running, 0 otherwise (or on invalid handle)
 */
int e3_agent_is_running(e3_agent_handle_t* agent);

/**
 * @brief Set callback for incoming dApp reports (dApp -> RAN).
 *
 * Pass NULL as \p handler to clear the callback.
 *
 * @param agent Agent handle
 * @param handler Callback invoked for each incoming dApp report
 * @return \ref e3_error_t (see \ref libe3::ErrorCode; 0 == SUCCESS)
 */
e3_error_t e3_agent_set_dapp_report_handler(
    e3_agent_handle_t* agent,
    e3_dapp_report_cb handler
);

/**
 * @brief Send a message acknowledgment (e.g. ack a control/request from dApp).
 *
 * DEPRECATED TO BE REMOVED. A libe3 RAN does not read it, and a dApp does not need it.
 *
 * @param agent Agent handle
 * @param request_id ID of the request being acknowledged
 * @param response_code 0 = positive (success), 1 = negative (failure)
 * @return \ref e3_error_t (see \ref libe3::ErrorCode; 0 == SUCCESS)
 */
e3_error_t e3_agent_send_message_ack(
    e3_agent_handle_t* agent,
    uint32_t request_id,
    int response_code
);

/**
 * @brief Set callback for incoming control responses (dApp -> RAN): a dApp's answer
 *        to an xApp control that asked for one.
 *
 * Pass NULL as \p handler to clear the callback.
 *
 * @param agent Agent handle
 * @param handler Callback invoked for each incoming response
 * @return \ref e3_error_t (see \ref libe3::ErrorCode; 0 == SUCCESS)
 */
e3_error_t e3_agent_set_control_response_handler(
    e3_agent_handle_t* agent,
    e3_control_response_cb handler
);

/* Helpers to return arrays allocated by the library. Caller must free with
 * `e3_agent_free_uint32_array` when finished.
 */
/**
 * @brief Return a newly-allocated array of available RAN function IDs.
 *
 * The returned array is allocated with `malloc` and the caller must free
 * it with `e3_agent_free_uint32_array`. The number of elements is written
 * to `out_len` if non-NULL. Returns NULL and sets `out_len` to 0 if there
 * are no entries or the handle is invalid.
 */
uint32_t* e3_agent_get_available_ran_functions(e3_agent_handle_t* agent, size_t* out_len);

/**
 * @brief Return a newly-allocated array of registered dApp IDs.
 *
 * See `e3_agent_get_available_ran_functions` for ownership semantics.
 */
uint32_t* e3_agent_get_registered_dapps(e3_agent_handle_t* agent, size_t* out_len);

/**
 * @brief Return a newly-allocated array of RAN function IDs subscribed by a dApp.
 *
 * @param agent Agent handle
 * @param dapp_id dApp identifier to query
 * @param out_len receives the number of elements (set to 0 on error/empty)
 */
uint32_t* e3_agent_get_dapp_subscriptions(e3_agent_handle_t* agent, uint32_t dapp_id, size_t* out_len);

/**
 * @brief Return a newly-allocated array of dApp IDs subscribed to a RAN function.
 *
 * @param agent Agent handle
 * @param ran_function_id RAN function identifier to query
 * @param out_len receives the number of elements (set to 0 on error/empty)
 */
uint32_t* e3_agent_get_ran_function_subscribers(e3_agent_handle_t* agent, uint32_t ran_function_id, size_t* out_len);

/**
 * @brief Return a newly-allocated array of RAN function IDs that currently have
 *        at least one subscriber (RAN role).
 *
 * See `e3_agent_get_available_ran_functions` for ownership semantics.
 */
uint32_t* e3_agent_get_active_ran_functions(e3_agent_handle_t* agent, size_t* out_len);

/**
 * @brief Get the reporting periodicity a dApp requested for a RAN function.
 *
 * @return periodicity in microseconds, 0 if not set or subscription not found
 */
uint32_t e3_agent_get_subscription_periodicity(
    e3_agent_handle_t* agent,
    uint32_t dapp_id,
    uint32_t ran_function_id
);

/**
 * @brief Get the telemetry IDs a dApp requested for a RAN function.
 *
 * Caller must free the returned array with e3_agent_free_uint32_array().
 *
 * @param agent Agent handle
 * @param dapp_id dApp identifier to query
 * @param ran_function_id RAN function identifier to query
 * @param out_len receives the number of elements (set to 0 on error/empty)
 * @return newly-allocated array, or NULL if empty/error
 */
uint32_t* e3_agent_get_subscription_telemetry_ids(
    e3_agent_handle_t* agent,
    uint32_t dapp_id,
    uint32_t ran_function_id,
    size_t* out_len
);

/**
 * @brief Get the control IDs a dApp requested for a RAN function.
 *
 * Caller must free the returned array with e3_agent_free_uint32_array().
 *
 * @param agent Agent handle
 * @param dapp_id dApp identifier to query
 * @param ran_function_id RAN function identifier to query
 * @param out_len receives the number of elements (set to 0 on error/empty)
 * @return newly-allocated array, or NULL if empty/error
 */
uint32_t* e3_agent_get_subscription_control_ids(
    e3_agent_handle_t* agent,
    uint32_t dapp_id,
    uint32_t ran_function_id,
    size_t* out_len
);

/**
 * @brief Free an array previously returned by the e3_agent_get_* helpers.
 */
void e3_agent_free_uint32_array(uint32_t* arr);

/**
 * @brief Send an indication message to a specific dApp.
 *
 * @param agent Agent handle
 * @param dapp_id Target dApp identifier
 * @param ran_function_id RAN function identifier
 * @param data Pointer to E3SM-encoded payload (may be NULL)
 * @param data_len Length of payload in bytes
 * @return \ref e3_error_t (see \ref libe3::ErrorCode; 0 == SUCCESS)
 */
e3_error_t e3_agent_send_indication(
    e3_agent_handle_t* agent,
    uint32_t dapp_id,
    uint32_t ran_function_id,
    const uint8_t* data,
    size_t data_len
);

/**
 * @brief Send an xApp control action to a specific dApp (e.g. from E2/SM).
 *
 * @param agent Agent handle
 * @param dapp_id Target dApp identifier
 * @param ran_function_id RAN function identifier
 * @param control_data Pointer to E3SM-encoded control payload (may be NULL if data_len is 0)
 * @param control_data_len Length of payload in bytes
 * @param sequence_id Correlation id from the E2SM-DAPP control header; the dApp
 *        carries it back on the control it re-issues, which is how the RAN
 *        matches the applied control to the xApp procedure that asked for it.
 * @param out_message_id When non-NULL, receives the message id of the control on success:
 *        the `request_id` of the ControlResponse that answers it.
 * @param request_ack Non-zero to ask the dApp for a ControlResponse; it reaches the
 *        callback of \ref e3_agent_set_control_response_handler.
 * @return \ref e3_error_t (see \ref libe3::ErrorCode; 0 == SUCCESS)
 */
e3_error_t e3_agent_send_xapp_control(
    e3_agent_handle_t* agent,
    uint32_t dapp_id,
    uint32_t ran_function_id,
    const uint8_t* control_data,
    size_t control_data_len,
    uint32_t sequence_id,
    uint32_t* out_message_id,
    int request_ack
);

/* Simple stats */
/**
 * @brief Number of registered dApps known to the agent.
 */
size_t e3_agent_dapp_count(e3_agent_handle_t* agent);

/**
 * @brief Total number of active subscriptions tracked by the agent.
 */
size_t e3_agent_subscription_count(e3_agent_handle_t* agent);

/**
 * @brief Register a `ServiceModel` implementation with the agent.
 *
 * Ownership of `sm` is transferred to the agent on success and callers
 * must not free the handle after a successful call. On failure the caller
 * retains ownership and should call `e3_service_model_destroy`.
 *
 * Fails with `E3_INVALID_PARAM` if the descriptor the handle was built
 * from carried no `ran_function_data`, or more than 32768 bytes of it, and with
 * `E3_SM_ALREADY_REGISTERED` if another SM already holds the same RAN
 * function id. It also fails with `E3_INVALID_PARAM` if the SM lists more than
 * 256 telemetry or control ids, or 64 RAN functions are already registered.
 *
 * @return e3_error_t ErrorCode value (0 == success)
 */
e3_error_t e3_agent_register_sm(
    e3_agent_handle_t* agent,
    e3_service_model_handle_t* sm
);

#ifdef __cplusplus
}
#endif

#endif // LIBE3_C_API_H
