/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "libe3/c_api.h"

#include "libe3/e3_agent.hpp"
#include "libe3/sm_interface.hpp"
#include "libe3/types.hpp"
#include "libe3/error_codes.h"
#include "libe3/logger.hpp"
#include "libe3/latrec.h"

#include <string>
#include <vector>
#include <memory>
#include <cstring>

using namespace libe3;

namespace {
constexpr const char* LOG_TAG = "CApi";
}

/// What `e3_agent_handle_t` points to: the agent a C caller holds.
struct e3_agent_handle_s {
    std::unique_ptr<E3Agent> agent;  ///< The agent the handle owns
};

/// What `e3_service_model_handle_t` points to: a ServiceModel that calls back into C.
struct e3_service_model_handle_s : public ServiceModel {
    // store copied values
    std::string name_s;                          ///< Service Model name
    uint32_t version_s;                          ///< Service Model version
    uint32_t ran_function_id_s;                  ///< RAN function identifier
    std::vector<uint32_t> telemetry_ids_s;       ///< Telemetry identifiers it supports
    std::vector<uint32_t> control_ids_s;         ///< Control identifiers it supports
    std::vector<uint8_t> ran_function_data_s;    ///< Opaque RAN function data

    // callbacks
    e3_sm_init_cb sm_init = nullptr;                    ///< Called on registration
    e3_sm_destroy_cb sm_destroy = nullptr;              ///< Called on destruction
    e3_sm_start_cb sm_start = nullptr;                  ///< Called when the SM should start
    e3_sm_stop_cb sm_stop = nullptr;                    ///< Called when the SM should stop
    e3_sm_is_running_cb sm_is_running = nullptr;        ///< Called to ask whether the SM runs
    e3_sm_process_control_cb sm_process_control = nullptr; ///< Called for each control action
    e3_sm_granted_periodicity_cb sm_granted_periodicity = nullptr; ///< Asked for the interval it keeps
    void* sm_context = nullptr;                         ///< Passed to every callback

    /// Whether ownership was transferred to an agent.
    bool transferred_to_agent = false;

    /**
     * @brief Copy a descriptor
     * @param desc What the C caller described
     */
    explicit e3_service_model_handle_s(const e3_c_service_model_desc_t& desc) {
        if (desc.name) name_s = desc.name;
        version_s = desc.version;
        ran_function_id_s = desc.ran_function_id;
        if (desc.telemetry_ids && desc.telemetry_ids_len) {
            telemetry_ids_s.assign(desc.telemetry_ids, desc.telemetry_ids + desc.telemetry_ids_len);
        }
        if (desc.control_ids && desc.control_ids_len) {
            control_ids_s.assign(desc.control_ids, desc.control_ids + desc.control_ids_len);
        }
        // Copy ran_function_data if provided
        if (desc.ran_function_data && desc.ran_function_data_len) {
            ran_function_data_s.assign(desc.ran_function_data, desc.ran_function_data + desc.ran_function_data_len);
        }
        sm_init = desc.sm_init;
        sm_destroy = desc.sm_destroy;
        sm_start = desc.sm_start;
        sm_stop = desc.sm_stop;
        sm_is_running = desc.sm_is_running;
        sm_process_control = desc.sm_process_control;
        sm_context = desc.sm_context;
    }

    // ServiceModel virtuals
    std::string name() const override { return name_s; }
    uint32_t version() const override { return version_s; }
    uint32_t ran_function_id() const override { return ran_function_id_s; }
    std::vector<uint32_t> telemetry_ids() const override { return telemetry_ids_s; }
    std::vector<uint32_t> control_ids() const override { return control_ids_s; }
    std::vector<uint8_t> ran_function_data() const override { return ran_function_data_s; }
    ErrorCode init() override {
        if (sm_init) return static_cast<ErrorCode>(sm_init(sm_context));
        return ErrorCode::SUCCESS;
    }
    void destroy() override {
        if (sm_destroy) sm_destroy(sm_context);
    }
    ErrorCode start() override {
        if (sm_start) return static_cast<ErrorCode>(sm_start(sm_context));
        return ErrorCode::SUCCESS;
    }
    void stop() override {
        if (sm_stop) sm_stop(sm_context);
    }
    bool is_running() const override {
        if (sm_is_running) return sm_is_running(sm_context) != 0;
        return false;
    }

    std::optional<uint32_t> granted_periodicity(uint32_t requested_us) const override {
        if (!sm_granted_periodicity) return std::nullopt;
        return sm_granted_periodicity(sm_context, requested_us);
    }

    ErrorCode handle_control_action(
        uint32_t request_message_id,
        const DAppControlAction& action
    ) override {
        if (!sm_process_control) {
            return ErrorCode::NOT_FOUND;
        }
        return static_cast<ErrorCode>(sm_process_control(
            this,
            sm_context,
            request_message_id,
            action.dapp_identifier,
            action.ran_function_identifier,
            action.control_identifier,
            action.action_data.empty() ? nullptr : action.action_data.data(),
            action.action_data.size(),
            action.sequence_id
        ));
    }

    /**
     * @brief Queue a PDU the SM emits
     * @param pdu The PDU
     * @return ErrorCode::SUCCESS if it was queued
     */
    ErrorCode emit_pdu(Pdu&& pdu) {
        return emit_outbound(std::move(pdu));
    }

    /**
     * @brief Answer a dApp control
     * @param dapp_id dApp that sent the control
     * @param request_id Message id of the control
     * @param result The answer
     * @return What ServiceModel::respond_to_control returns
     */
    ErrorCode answer_control(uint32_t dapp_id, uint32_t request_id, const ControlResult& result) {
        return respond_to_control(dapp_id, request_id, result);
    }
};

extern "C" {

e3_service_model_handle_t* e3_service_model_create_from_c(const e3_c_service_model_desc_t* desc) {
    if (!desc) return nullptr;
    try {
        return new e3_service_model_handle_s(*desc);
    } catch (...) {
        return nullptr;
    }
}

e3_error_t e3_service_model_set_granted_periodicity_cb(
    e3_service_model_handle_t* sm,
    e3_sm_granted_periodicity_cb cb
) {
    // Once registered the agent's threads may be reading the callback.
    if (!sm || sm->transferred_to_agent) return static_cast<int>(ErrorCode::INVALID_PARAM);
    sm->sm_granted_periodicity = cb;
    return static_cast<int>(ErrorCode::SUCCESS);
}

void e3_service_model_destroy(e3_service_model_handle_t* sm) {
    if (!sm) return;
    // If ownership was transferred to an agent, we must not delete here.
    if (sm->transferred_to_agent) return;
    delete sm;
}

e3_error_t e3_service_model_emit_indication(
    e3_service_model_handle_t* sm,
    uint32_t dapp_id,
    uint32_t ran_function_id,
    const uint8_t* data,
    size_t data_len
) {
    if (!sm) return static_cast<int>(ErrorCode::INVALID_PARAM);

    Pdu pdu(PduType::INDICATION_MESSAGE);
    // Keys the outbound leg from this boundary, so the payload copy and the Pdu
    // construction below fall inside it. aux carries the producer's own trace
    // seq, which joins its stages to this leg.
    pdu.enqueue_seq = latrec_seq_next();
    latrec_tstamp(pdu.enqueue_seq, LATREC_EMIT_ENTER, latrec_ctx(), ran_function_id);

    IndicationMessage msg;
    msg.dapp_identifier = dapp_id;
    msg.ran_function_identifier = ran_function_id;
    if (data && data_len) {
        msg.protocol_data.assign(data, data + data_len);
    }
    pdu.choice = std::move(msg);

    return static_cast<int>(sm->emit_pdu(std::move(pdu)));
}

e3_error_t e3_service_model_emit_message_ack(  // DEPRECATED TO BE REMOVED
    e3_service_model_handle_t* sm,
    uint32_t request_id,
    int response_code
) {
    if (!sm) return static_cast<int>(ErrorCode::INVALID_PARAM);

    Pdu pdu(PduType::MESSAGE_ACK);
    MessageAck ack;
    ack.request_id = request_id;
    ack.response_code = (response_code == 0) ? ResponseCode::POSITIVE : ResponseCode::NEGATIVE;
    pdu.choice = ack;

    return static_cast<int>(sm->emit_pdu(std::move(pdu)));
}

e3_error_t e3_service_model_emit_control_response(
    e3_service_model_handle_t* sm,
    uint32_t dapp_id,
    uint32_t request_id,
    int response_code,
    int cause,
    const char* detail,
    const uint8_t* outcome,
    size_t outcome_len
) {
    if (!sm) return static_cast<int>(ErrorCode::INVALID_PARAM);
    if (outcome_len > MAX_CONTROL_OUTCOME_SIZE) return static_cast<int>(ErrorCode::INVALID_PARAM);

    ControlResult result;
    result.response_code = (response_code == 0) ? ResponseCode::POSITIVE : ResponseCode::NEGATIVE;
    if (cause >= 0) result.cause = cause_from_value(cause);
    if (detail) result.detail = std::string(detail);
    if (outcome && outcome_len) result.outcome.assign(outcome, outcome + outcome_len);

    return static_cast<int>(sm->answer_control(dapp_id, request_id, result));
}

e3_agent_handle_t* e3_agent_create_default() {
    return e3_agent_create_with_config(nullptr);
}

e3_agent_handle_t* e3_agent_create_with_config(const e3_config_t* config) {
    try {
        E3Config cfg;
        if (config) {
            if (config->ran_identifier) cfg.ran_identifier = config->ran_identifier;
            if (config->link_layer >= 0 && config->link_layer <= 2)
                cfg.link_layer = static_cast<E3LinkLayer>(config->link_layer);
            if (config->transport_layer >= 0 && config->transport_layer <= 2)
                cfg.transport_layer = static_cast<E3TransportLayer>(config->transport_layer);
            if (config->setup_port != 0) cfg.setup_port = config->setup_port;
            if (config->subscriber_port != 0) cfg.subscriber_port = config->subscriber_port;
            if (config->publisher_port != 0) cfg.publisher_port = config->publisher_port;
            if (config->setup_endpoint) cfg.setup_endpoint = config->setup_endpoint;
            if (config->subscriber_endpoint) cfg.subscriber_endpoint = config->subscriber_endpoint;
            if (config->publisher_endpoint) cfg.publisher_endpoint = config->publisher_endpoint;
            if (config->encoding >= 0 && config->encoding <= 2)
                cfg.encoding = static_cast<EncodingFormat>(config->encoding);
            if (config->io_threads != 0) cfg.io_threads = config->io_threads;
            if (config->log_level >= 0) cfg.log_level = config->log_level;
            if (config->log_path) cfg.log_path = config->log_path;
            // Gated by the flag, not a sentinel: core 0 is a real target.
            if (config->pin_io_threads)
                cfg.io_thread_affinity = config->io_thread_affinity;
            // Gated by the flag, not a sentinel: 0 means "never remove a quiet dApp".
            if (config->set_dapp_idle_timeout)
                cfg.dapp_idle_timeout_s = config->dapp_idle_timeout_s;
            cfg.subscribed_dapp_idle_timeout_s = config->subscribed_dapp_idle_timeout_s;
            // Gated by the flag, not a sentinel: 0 means "reuse an id at once".
            if (config->set_dapp_id_hold)
                cfg.dapp_id_hold_s = config->dapp_id_hold_s;
            // Gated by the flag, not a sentinel: 0 means "keep nothing for a return".
            if (config->set_dapp_restore_grace)
                cfg.dapp_restore_grace_s = config->dapp_restore_grace_s;
        }
        e3_agent_handle_t* h = new e3_agent_handle_s();
        h->agent = std::make_unique<E3Agent>(std::move(cfg));
        return h;
    } catch (...) {
        return nullptr;
    }
}

void e3_agent_destroy(e3_agent_handle_t* agent) {
    if (!agent) return;
    delete agent;
}

e3_error_t e3_agent_init(e3_agent_handle_t* agent) {
    if (!agent || !agent->agent) return static_cast<int>(ErrorCode::STATE_ERROR);
    return static_cast<int>(agent->agent->init());
}

e3_error_t e3_agent_start(e3_agent_handle_t* agent) {
    if (!agent || !agent->agent) return static_cast<int>(ErrorCode::STATE_ERROR);
    return static_cast<int>(agent->agent->start());
}

void e3_agent_stop(e3_agent_handle_t* agent) {
    if (!agent || !agent->agent) return;
    agent->agent->stop();
}

e3_error_t e3_agent_register_sm(e3_agent_handle_t* agent, e3_service_model_handle_t* sm) {
    if (!agent || !agent->agent || !sm) return static_cast<int>(ErrorCode::INVALID_PARAM);

    // Screen the E3AP ranFunctionData constraint here, before the ownership
    // transfer below. register_sm() takes the unique_ptr by value, so a
    // rejection on the far side destroys the object while the caller still
    // holds the handle; rejecting first is what lets the caller keep it and
    // call e3_service_model_destroy() as this function documents.
    const size_t rfd_len = sm->ran_function_data_s.size();
    if (rfd_len == 0 || rfd_len > MAX_PROTOCOL_DATA_SIZE) {
        E3_LOG_ERROR(LOG_TAG) << "SM '" << sm->name_s << "' advertises " << rfd_len
                              << " bytes of ran_function_data; E3AP requires 1.."
                              << MAX_PROTOCOL_DATA_SIZE;
        return static_cast<int>(ErrorCode::INVALID_PARAM);
    }

    // Transfer ownership into the agent
    try {
        sm->transferred_to_agent = true;
        std::unique_ptr<ServiceModel> uptr(sm);
        return static_cast<int>(agent->agent->register_sm(std::move(uptr)));
    } catch (...) {
        return static_cast<int>(ErrorCode::INTERNAL_ERROR);
    }
}

    int e3_agent_get_state(e3_agent_handle_t* agent) {
        if (!agent || !agent->agent) return static_cast<int>(AgentState::ERROR);
        return static_cast<int>(agent->agent->state());
    }

    int e3_agent_is_running(e3_agent_handle_t* agent) {
        if (!agent || !agent->agent) return 0;
        return agent->agent->is_running() ? 1 : 0;
    }

e3_error_t e3_agent_set_dapp_report_handler(
    e3_agent_handle_t* agent,
    e3_dapp_report_cb handler
) {
    if (!agent || !agent->agent) return static_cast<int>(ErrorCode::INVALID_PARAM);

        if (!handler) {
            agent->agent->set_dapp_report_handler(DAppReportHandler{});
            return static_cast<int>(ErrorCode::SUCCESS);
        }

        agent->agent->set_dapp_report_handler(
            [handler](const DAppReport& report) {
                const uint8_t* report_data =
                    report.report_data.empty() ? nullptr : report.report_data.data();
                handler(
                    report.dapp_identifier,
                    report.ran_function_identifier,
                    report_data,
                    report.report_data.size(),
                    report.sequence_id
                );
            }
        );

        return static_cast<int>(ErrorCode::SUCCESS);
    }

    static uint32_t* copy_vector_u32_to_c(const std::vector<uint32_t>& v, size_t* out_len) {
        if (out_len) *out_len = v.size();
        if (v.empty()) return nullptr;
        uint32_t* arr = (uint32_t*)malloc(sizeof(uint32_t) * v.size());
        if (!arr) return nullptr;
        memcpy(arr, v.data(), sizeof(uint32_t) * v.size());
        return arr;
    }

    uint32_t* e3_agent_get_available_ran_functions(e3_agent_handle_t* agent, size_t* out_len) {
        if (!agent || !agent->agent) { if (out_len) *out_len = 0; return nullptr; }
        auto v = agent->agent->get_available_ran_functions();
        return copy_vector_u32_to_c(v, out_len);
    }

    uint32_t* e3_agent_get_registered_dapps(e3_agent_handle_t* agent, size_t* out_len) {
        if (!agent || !agent->agent) { if (out_len) *out_len = 0; return nullptr; }
        auto v = agent->agent->get_registered_dapps();
        return copy_vector_u32_to_c(v, out_len);
    }

    uint32_t* e3_agent_get_dapp_subscriptions(e3_agent_handle_t* agent, uint32_t dapp_id, size_t* out_len) {
        if (!agent || !agent->agent) { if (out_len) *out_len = 0; return nullptr; }
        auto v = agent->agent->get_dapp_subscriptions(dapp_id);
        return copy_vector_u32_to_c(v, out_len);
    }

    uint32_t* e3_agent_get_ran_function_subscribers(e3_agent_handle_t* agent, uint32_t ran_function_id, size_t* out_len) {
        if (!agent || !agent->agent) { if (out_len) *out_len = 0; return nullptr; }
        auto v = agent->agent->get_ran_function_subscribers(ran_function_id);
        return copy_vector_u32_to_c(v, out_len);
    }

    uint32_t* e3_agent_get_active_ran_functions(e3_agent_handle_t* agent, size_t* out_len) {
        if (!agent || !agent->agent) { if (out_len) *out_len = 0; return nullptr; }
        auto v = agent->agent->get_active_ran_functions();
        return copy_vector_u32_to_c(v, out_len);
    }

    uint32_t e3_agent_get_subscription_periodicity(
        e3_agent_handle_t* agent,
        uint32_t dapp_id,
        uint32_t ran_function_id
    ) {
        if (!agent || !agent->agent) return 0;
        return agent->agent->get_subscription_periodicity(dapp_id, ran_function_id);
    }

    uint32_t* e3_agent_get_subscription_telemetry_ids(
        e3_agent_handle_t* agent,
        uint32_t dapp_id,
        uint32_t ran_function_id,
        size_t* out_len
    ) {
        if (!agent || !agent->agent) { if (out_len) *out_len = 0; return nullptr; }
        auto v = agent->agent->get_subscription_telemetry_ids(dapp_id, ran_function_id);
        return copy_vector_u32_to_c(v, out_len);
    }

    uint32_t* e3_agent_get_subscription_control_ids(
        e3_agent_handle_t* agent,
        uint32_t dapp_id,
        uint32_t ran_function_id,
        size_t* out_len
    ) {
        if (!agent || !agent->agent) { if (out_len) *out_len = 0; return nullptr; }
        auto v = agent->agent->get_subscription_control_ids(dapp_id, ran_function_id);
        return copy_vector_u32_to_c(v, out_len);
    }

    void e3_agent_free_uint32_array(uint32_t* arr) {
        free(arr);
    }

    e3_error_t e3_agent_send_indication(
        e3_agent_handle_t* agent,
        uint32_t dapp_id,
        uint32_t ran_function_id,
        const uint8_t* data,
        size_t data_len
    ) {
        if (!agent || !agent->agent) return static_cast<int>(ErrorCode::INVALID_PARAM);
        std::vector<uint8_t> buf;
        if (data && data_len) buf.assign(data, data + data_len);
        return static_cast<int>(agent->agent->send_indication(dapp_id, ran_function_id, buf));
    }

    e3_error_t e3_agent_send_xapp_control(
        e3_agent_handle_t* agent,
        uint32_t dapp_id,
        uint32_t ran_function_id,
        const uint8_t* control_data,
        size_t control_data_len,
        uint32_t sequence_id,
        uint32_t* out_message_id,
        int request_ack
    ) {
        if (!agent || !agent->agent) return static_cast<int>(ErrorCode::INVALID_PARAM);
        std::vector<uint8_t> buf;
        if (control_data && control_data_len) buf.assign(control_data, control_data + control_data_len);
        return static_cast<int>(
            agent->agent->send_xapp_control(dapp_id, ran_function_id, buf, sequence_id,
                                            out_message_id, request_ack != 0));
    }

    e3_error_t e3_agent_send_message_ack(  // DEPRECATED TO BE REMOVED
        e3_agent_handle_t* agent,
        uint32_t request_id,
        int response_code
    ) {
        if (!agent || !agent->agent) return static_cast<int>(ErrorCode::INVALID_PARAM);
        ResponseCode rc = (response_code == 0) ? ResponseCode::POSITIVE : ResponseCode::NEGATIVE;
        return static_cast<int>(agent->agent->send_message_ack(request_id, rc));
    }

    e3_error_t e3_agent_set_control_response_handler(
        e3_agent_handle_t* agent,
        e3_control_response_cb handler
    ) {
        if (!agent || !agent->agent) return static_cast<int>(ErrorCode::INVALID_PARAM);

        if (!handler) {
            agent->agent->set_control_response_handler(ControlResponseHandler{});
            return static_cast<int>(ErrorCode::SUCCESS);
        }

        agent->agent->set_control_response_handler(
            [handler](const ControlResponse& resp) {
                const uint8_t* outcome = (resp.control_outcome && !resp.control_outcome->empty())
                                             ? resp.control_outcome->data() : nullptr;
                const size_t outcome_len = resp.control_outcome ? resp.control_outcome->size() : 0;
                handler(
                    resp.dapp_identifier,
                    resp.request_id,
                    resp.ran_function_identifier,
                    resp.control_identifier,
                    resp.response_code == ResponseCode::POSITIVE ? 0 : 1,
                    resp.cause ? static_cast<int>(*resp.cause) : -1,
                    resp.detail ? resp.detail->c_str() : nullptr,
                    outcome,
                    outcome_len
                );
            }
        );

        return static_cast<int>(ErrorCode::SUCCESS);
    }

    size_t e3_agent_dapp_count(e3_agent_handle_t* agent) {
        if (!agent || !agent->agent) return 0;
        return agent->agent->dapp_count();
    }

    size_t e3_agent_subscription_count(e3_agent_handle_t* agent) {
        if (!agent || !agent->agent) return 0;
        return agent->agent->subscription_count();
    }

const char* e3_error_to_string(e3_error_t code) {
    switch (code) {
#define X(name, val) case val: return #name;
        LIBE3_ERROR_CODE_LIST
#undef X
        default: return "UNKNOWN_ERROR_CODE";
    }
}

e3_error_t e3_agent_set_dapp_status_changed_handler(
    e3_agent_handle_t* agent,
    e3_dapp_status_changed_cb handler
) {
    if (!agent || !agent->agent) return static_cast<int>(ErrorCode::INVALID_PARAM);

    if (!handler) {
        agent->agent->set_dapp_status_changed_handler(DAppStatusChangedHandler{});
        return static_cast<int>(ErrorCode::SUCCESS);
    }

    agent->agent->set_dapp_status_changed_handler(
        [handler]() { handler(); }
    );

    return static_cast<int>(ErrorCode::SUCCESS);
}

e3_error_t e3_agent_set_message_dropped_handler(
    e3_agent_handle_t* agent,
    e3_message_dropped_cb handler
) {
    if (!agent || !agent->agent) return static_cast<int>(ErrorCode::INVALID_PARAM);

    if (!handler) {
        agent->agent->set_message_dropped_handler(DroppedMessageHandler{});
        return static_cast<int>(ErrorCode::SUCCESS);
    }

    agent->agent->set_message_dropped_handler(
        [handler](const DroppedMessage& dropped) {
            handler(static_cast<int>(dropped.reason), dropped.size, dropped.limit);
        }
    );

    return static_cast<int>(ErrorCode::SUCCESS);
}

} // extern "C"
