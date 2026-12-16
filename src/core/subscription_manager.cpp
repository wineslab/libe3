/**
 * @file subscription_manager.cpp
 * @brief E3 Subscription Manager implementation
 *
 * Ported from the original C implementation e3_subscription_manager.c
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#include "libe3/subscription_manager.hpp"
#include "libe3/logger.hpp"

#include <algorithm>

namespace libe3 {

namespace {
constexpr const char* LOG_TAG = "SubMgr";
// E3-DAppID and the subscription id are both INTEGER (1..65535).
constexpr uint32_t MIN_ID = 1;
constexpr uint32_t MAX_ID = 65535;

// Lowest id in MIN_ID..MAX_ID that `taken` does not hold, 0 when all are in use.
template <typename Map>
uint32_t lowest_free_id(const Map& taken) {
    for (uint32_t id = MIN_ID; id <= MAX_ID; ++id) {
        if (taken.count(id) == 0) return id;
    }
    return 0;
}
}

SubscriptionManager::SubscriptionManager(SubscriptionClock clock, std::chrono::seconds dapp_id_hold)
    : clock_(std::move(clock)), dapp_id_hold_(dapp_id_hold) {
    E3_LOG_DEBUG(LOG_TAG) << "Subscription manager created";
}

SubscriptionManager::~SubscriptionManager() {
    std::unique_lock lock(mutex_);
    registered_dapps_.clear();
    dapp_subscriptions_.clear();
    ran_function_subscribers_.clear();
    subscription_ids_.clear();
    subscription_id_reverse_.clear();
    E3_LOG_DEBUG(LOG_TAG) << "Subscription manager destroyed";
}

void SubscriptionManager::set_sm_lifecycle_callback(SmLifecycleCallback callback) {
    std::unique_lock lock(mutex_);
    sm_lifecycle_callback_ = std::move(callback);
}

// =========================================================================
// dApp Registration Management
// =========================================================================

std::pair<ErrorCode, uint32_t> SubscriptionManager::register_dapp() {
    std::unique_lock lock(mutex_);

    // Hand out the lowest id that is neither in use nor held. A live id is never
    // reused, and the id of a dApp that went away stays unused for dapp_id_hold_,
    // so a late message or an xApp control that names it finds nobody.
    const auto at = now();
    for (auto it = held_dapp_ids_.begin(); it != held_dapp_ids_.end();) {
        it = at - it->second >= dapp_id_hold_ ? held_dapp_ids_.erase(it) : std::next(it);
    }
    uint32_t assigned_id = 0;
    for (uint32_t id = MIN_ID; id <= MAX_ID; ++id) {
        if (registered_dapps_.count(id) == 0 && held_dapp_ids_.count(id) == 0) {
            assigned_id = id;
            break;
        }
    }
    if (assigned_id == 0) {
        E3_LOG_ERROR(LOG_TAG) << "No available dApp IDs (range " << MIN_ID
                              << ".." << MAX_ID << ", " << held_dapp_ids_.size()
                              << " held after their dApp went away)";
        return {ErrorCode::INTERNAL_ERROR, 0};
    }

    DAppEntry entry;
    entry.dapp_identifier = assigned_id;
    entry.registered_time = at;
    entry.last_seen = entry.registered_time;
    entry.generation = ++last_generation_;
    registered_dapps_[assigned_id] = entry;

    // Initialize empty subscription set for this dApp
    dapp_subscriptions_[assigned_id] = {};
    
    E3_LOG_INFO(LOG_TAG) << "dApp registered successfully with ID " << assigned_id;
    return {ErrorCode::SUCCESS, assigned_id};
}

ErrorCode SubscriptionManager::unregister_dapp(uint32_t dapp_id) {
    std::unique_lock lock(mutex_);

    auto it = registered_dapps_.find(dapp_id);
    if (it == registered_dapps_.end()) {
        E3_LOG_WARN(LOG_TAG) << "dApp " << dapp_id << " not found for unregistration";
        return ErrorCode::DAPP_NOT_REGISTERED;
    }

    // Track affected RAN functions before removing subscriptions
    std::vector<std::pair<uint32_t, bool>> affected_ran_functions;
    
    auto sub_it = dapp_subscriptions_.find(dapp_id);
    if (sub_it != dapp_subscriptions_.end()) {
        for (uint32_t ran_func : sub_it->second) {
            // Check if it currently has subscribers (before we remove this dApp)
            auto& subscribers = ran_function_subscribers_[ran_func];
            bool had_subscribers = !subscribers.empty();
            
            // Remove this dApp from the RAN function's subscriber list
            subscribers.erase(dapp_id);
            
            // Track whether this RAN function still has subscribers
            bool still_has_subscribers = !subscribers.empty();
            if (had_subscribers && !still_has_subscribers) {
                affected_ran_functions.emplace_back(ran_func, false); // should_start = false
            }
            
            // Remove subscription ID mapping and details
            uint64_t sub_key = make_sub_key(dapp_id, ran_func);
            auto sub_id_it = subscription_id_reverse_.find(sub_key);
            if (sub_id_it != subscription_id_reverse_.end()) {
                subscription_ids_.erase(sub_id_it->second);
                subscription_id_reverse_.erase(sub_id_it);
            }
            subscription_details_.erase(sub_key);
        }
        dapp_subscriptions_.erase(sub_it);
    }

    // Remove the dApp registration. Its id is not handed out again for dapp_id_hold_.
    registered_dapps_.erase(it);
    if (dapp_id_hold_.count() > 0) {
        held_dapp_ids_[dapp_id] = now();
    }

    size_t subscriptions_removed = affected_ran_functions.size();
    E3_LOG_INFO(LOG_TAG) << "dApp " << dapp_id << " unregistered, " 
                         << subscriptions_removed << " subscriptions removed";

    // Notify about SM lifecycle changes (outside the lock to avoid deadlock)
    lock.unlock();
    for (const auto& [ran_func, should_start] : affected_ran_functions) {
        check_sm_lifecycle(ran_func, true); // had_subscribers = true
    }

    return ErrorCode::SUCCESS;
}

bool SubscriptionManager::is_dapp_registered(uint32_t dapp_id) const {
    std::shared_lock lock(mutex_);
    return registered_dapps_.count(dapp_id) > 0;
}

std::vector<uint32_t> SubscriptionManager::get_registered_dapps() const {
    std::shared_lock lock(mutex_);
    std::vector<uint32_t> result;
    result.reserve(registered_dapps_.size());
    for (const auto& [id, entry] : registered_dapps_) {
        result.push_back(id);
    }
    return result;
}

// =========================================================================
// Subscription Management
// =========================================================================

std::pair<ErrorCode, uint32_t> SubscriptionManager::add_subscription(
        uint32_t dapp_id,
        uint32_t ran_function_id,
        const std::vector<uint32_t>& telemetry_ids,
        const std::vector<uint32_t>& control_ids,
        uint32_t periodicity_us,
        uint32_t subscription_time_s) {
    std::unique_lock lock(mutex_);

    // Check if dApp is registered
    if (registered_dapps_.count(dapp_id) == 0) {
        E3_LOG_ERROR(LOG_TAG) << "dApp " << dapp_id << " not registered, cannot add subscription";
        return {ErrorCode::DAPP_NOT_REGISTERED, 0};
    }

    const auto started = now();
    const uint64_t sub_key = make_sub_key(dapp_id, ran_function_id);
    SubscriptionDetails details;
    details.telemetry_ids = telemetry_ids;
    details.control_ids = control_ids;
    details.periodicity_us = periodicity_us;
    details.subscription_time_s = subscription_time_s;
    if (subscription_time_s > 0) {
        details.expires_at = started + std::chrono::seconds(subscription_time_s);
    }

    // Check if subscription already exists
    auto& dapp_subs = dapp_subscriptions_[dapp_id];
    if (dapp_subs.count(ran_function_id) > 0) {
        uint32_t existing_sub_id = subscription_id_reverse_[sub_key];
        auto old_details = subscription_details_.find(sub_key);
        if (old_details != subscription_details_.end() &&
            is_expired(old_details->second, started)) {
            // Ran out but not swept yet: start a new one in its place. Handing
            // the old one back would have the sweep remove it right after.
            old_details->second = std::move(details);
            E3_LOG_INFO(LOG_TAG) << "Subscription renewed after expiry: dApp " << dapp_id
                                 << " -> RAN function " << ran_function_id
                                 << " (subscription_id=" << existing_sub_id
                                 << ", subscription_time_s=" << subscription_time_s << ")";
            return {ErrorCode::SUCCESS, existing_sub_id};
        }
        // Return existing subscription ID
        E3_LOG_WARN(LOG_TAG) << "dApp " << dapp_id << " already subscribed to RAN function " 
                             << ran_function_id << " (subscription_id=" << existing_sub_id << ")";
        return {ErrorCode::SUBSCRIPTION_EXISTS, existing_sub_id};
    }

    // Check if this is the first subscriber for this RAN function
    bool had_subscribers = !ran_function_subscribers_[ran_function_id].empty();

    // Assign subscription ID
    const uint32_t subscription_id = lowest_free_id(subscription_ids_);
    if (subscription_id == 0) {
        E3_LOG_ERROR(LOG_TAG) << "No available subscription IDs (range " << MIN_ID
                              << ".." << MAX_ID << ")";
        return {ErrorCode::INTERNAL_ERROR, 0};
    }
    
    // Add subscription
    dapp_subs.insert(ran_function_id);
    ran_function_subscribers_[ran_function_id].insert(dapp_id);
    
    // Add subscription ID mappings
    subscription_ids_[subscription_id] = {dapp_id, ran_function_id};
    subscription_id_reverse_[sub_key] = subscription_id;

    // Store per-subscription metadata
    subscription_details_[sub_key] = std::move(details);

    E3_LOG_INFO(LOG_TAG) << "Subscription added: dApp " << dapp_id 
                         << " -> RAN function " << ran_function_id
                         << " (subscription_id=" << subscription_id
                         << ", periodicity_us=" << periodicity_us
                         << ", subscription_time_s=" << subscription_time_s
                         << ", telemetry_ids=" << telemetry_ids.size()
                         << ", control_ids=" << control_ids.size() << ")";

    // Notify about SM lifecycle change if this is the first subscriber
    lock.unlock();
    if (!had_subscribers) {
        check_sm_lifecycle(ran_function_id, false); // had_subscribers = false
    }

    return {ErrorCode::SUCCESS, subscription_id};
}

std::vector<ExpiredSubscription> SubscriptionManager::expire_subscriptions() {
    std::vector<ExpiredSubscription> expired;
    std::vector<uint32_t> emptied_ran_functions;
    {
        std::unique_lock lock(mutex_);
        const auto at = now();
        for (auto it = subscription_details_.begin(); it != subscription_details_.end();) {
            if (!is_expired(it->second, at)) {
                ++it;
                continue;
            }
            const uint64_t sub_key = it->first;
            const auto dapp_id = static_cast<uint32_t>(sub_key >> 32);
            const auto ran_function_id = static_cast<uint32_t>(sub_key & 0xffffffffu);

            uint32_t subscription_id = 0;
            auto id_it = subscription_id_reverse_.find(sub_key);
            if (id_it != subscription_id_reverse_.end()) {
                subscription_id = id_it->second;
                subscription_ids_.erase(subscription_id);
                subscription_id_reverse_.erase(id_it);
            }
            auto dapp_it = dapp_subscriptions_.find(dapp_id);
            if (dapp_it != dapp_subscriptions_.end()) {
                dapp_it->second.erase(ran_function_id);
                // A dApp without a subscription can be released for being quiet. It gets
                // the whole idle time from now, not from its last message.
                auto entry = registered_dapps_.find(dapp_id);
                if (dapp_it->second.empty() && entry != registered_dapps_.end()) {
                    entry->second.last_seen = at;
                }
            }
            auto& subscribers = ran_function_subscribers_[ran_function_id];
            subscribers.erase(dapp_id);
            if (subscribers.empty()) {
                emptied_ran_functions.push_back(ran_function_id);
            }
            expired.push_back({dapp_id, ran_function_id, subscription_id});
            E3_LOG_INFO(LOG_TAG) << "Subscription " << subscription_id << " expired after "
                                 << it->second.subscription_time_s << " s: dApp " << dapp_id
                                 << " -> RAN function " << ran_function_id;
            it = subscription_details_.erase(it);
        }
    }

    // Outside the lock, as for the other removals.
    for (uint32_t ran_function_id : emptied_ran_functions) {
        check_sm_lifecycle(ran_function_id, true); // had_subscribers = true
    }
    return expired;
}

ErrorCode SubscriptionManager::remove_subscription(uint32_t dapp_id, uint32_t ran_function_id) {
    std::unique_lock lock(mutex_);

    auto dapp_it = dapp_subscriptions_.find(dapp_id);
    if (dapp_it == dapp_subscriptions_.end()) {
        return ErrorCode::SUBSCRIPTION_NOT_FOUND;
    }

    auto& dapp_subs = dapp_it->second;
    if (dapp_subs.erase(ran_function_id) == 0) {
        E3_LOG_WARN(LOG_TAG) << "Subscription not found for dApp " << dapp_id 
                             << " -> RAN function " << ran_function_id;
        return ErrorCode::SUBSCRIPTION_NOT_FOUND;
    }

    // Remove from reverse index
    auto& subscribers = ran_function_subscribers_[ran_function_id];
    bool had_subscribers = !subscribers.empty();
    subscribers.erase(dapp_id);
    bool still_has_subscribers = !subscribers.empty();
    
    // Remove subscription ID mappings and details
    uint64_t sub_key = make_sub_key(dapp_id, ran_function_id);
    auto sub_id_it = subscription_id_reverse_.find(sub_key);
    if (sub_id_it != subscription_id_reverse_.end()) {
        subscription_ids_.erase(sub_id_it->second);
        subscription_id_reverse_.erase(sub_id_it);
    }
    subscription_details_.erase(sub_key);

    E3_LOG_INFO(LOG_TAG) << "Subscription removed: dApp " << dapp_id 
                         << " -> RAN function " << ran_function_id;

    // Notify about SM lifecycle change if this was the last subscriber
    lock.unlock();
    if (had_subscribers && !still_has_subscribers) {
        check_sm_lifecycle(ran_function_id, true); // had_subscribers = true
    }

    return ErrorCode::SUCCESS;
}

ErrorCode SubscriptionManager::remove_subscription_by_id(uint32_t dapp_id, uint32_t subscription_id) {
    std::unique_lock lock(mutex_);
    
    // Find the subscription by ID
    auto sub_it = subscription_ids_.find(subscription_id);
    if (sub_it == subscription_ids_.end()) {
        E3_LOG_WARN(LOG_TAG) << "Subscription ID " << subscription_id << " not found";
        return ErrorCode::SUBSCRIPTION_NOT_FOUND;
    }
    
    auto [sub_dapp_id, ran_function_id] = sub_it->second;
    
    // Verify the dApp ID matches
    if (sub_dapp_id != dapp_id) {
        E3_LOG_WARN(LOG_TAG) << "Subscription ID " << subscription_id 
                             << " does not belong to dApp " << dapp_id;
        return ErrorCode::SUBSCRIPTION_NOT_FOUND;
    }
    
    // Remove from dApp subscriptions
    auto dapp_it = dapp_subscriptions_.find(dapp_id);
    if (dapp_it != dapp_subscriptions_.end()) {
        dapp_it->second.erase(ran_function_id);
    }
    
    // Remove from reverse index
    auto& subscribers = ran_function_subscribers_[ran_function_id];
    bool had_subscribers = !subscribers.empty();
    subscribers.erase(dapp_id);
    bool still_has_subscribers = !subscribers.empty();
    
    // Remove subscription ID mappings and details
    uint64_t sub_key = make_sub_key(dapp_id, ran_function_id);
    subscription_id_reverse_.erase(sub_key);
    subscription_ids_.erase(sub_it);
    subscription_details_.erase(sub_key);
    
    E3_LOG_INFO(LOG_TAG) << "Subscription " << subscription_id << " removed: dApp " << dapp_id 
                         << " -> RAN function " << ran_function_id;
    
    // Notify about SM lifecycle change if this was the last subscriber
    lock.unlock();
    if (had_subscribers && !still_has_subscribers) {
        check_sm_lifecycle(ran_function_id, true); // had_subscribers = true
    }
    
    return ErrorCode::SUCCESS;
}

bool SubscriptionManager::is_subscribed(uint32_t dapp_id, uint32_t ran_function_id) const {
    std::shared_lock lock(mutex_);
    
    auto it = dapp_subscriptions_.find(dapp_id);
    if (it == dapp_subscriptions_.end()) {
        return false;
    }
    return it->second.count(ran_function_id) > 0;
}

std::vector<uint32_t> SubscriptionManager::get_dapp_subscriptions(uint32_t dapp_id) const {
    std::shared_lock lock(mutex_);
    
    auto it = dapp_subscriptions_.find(dapp_id);
    if (it == dapp_subscriptions_.end()) {
        return {};
    }
    return std::vector<uint32_t>(it->second.begin(), it->second.end());
}

void SubscriptionManager::touch_dapp(uint32_t dapp_id) {
    std::unique_lock lock(mutex_);

    auto it = registered_dapps_.find(dapp_id);
    if (it != registered_dapps_.end()) {
        it->second.last_seen = now();
    }
}

std::optional<uint64_t> SubscriptionManager::dapp_generation(uint32_t dapp_id) const {
    std::shared_lock lock(mutex_);

    auto it = registered_dapps_.find(dapp_id);
    if (it == registered_dapps_.end()) {
        return std::nullopt;
    }
    return it->second.generation;
}

std::vector<uint32_t> SubscriptionManager::idle_dapps(
        std::optional<std::chrono::seconds> idle_for,
        std::optional<std::chrono::seconds> subscribed_idle_for) const {
    std::vector<uint32_t> idle;
    std::shared_lock lock(mutex_);

    const auto at = now();
    for (const auto& [dapp_id, entry] : registered_dapps_) {
        const auto& limit = has_live_subscription(dapp_id, at) ? subscribed_idle_for : idle_for;
        if (limit && at - entry.last_seen >= *limit) {
            idle.push_back(dapp_id);
        }
    }
    std::sort(idle.begin(), idle.end());
    return idle;
}

std::vector<uint32_t> SubscriptionManager::get_subscribed_dapps(uint32_t ran_function_id) const {
    std::shared_lock lock(mutex_);
    
    auto it = ran_function_subscribers_.find(ran_function_id);
    if (it == ran_function_subscribers_.end()) {
        return {};
    }
    std::vector<uint32_t> result;
    result.reserve(it->second.size());
    std::optional<std::chrono::steady_clock::time_point> at;
    for (uint32_t dapp_id : it->second) {
        auto details = subscription_details_.find(make_sub_key(dapp_id, ran_function_id));
        if (details != subscription_details_.end() && details->second.expires_at) {
            if (!at) at = now();
            if (is_expired(details->second, *at)) continue;
        }
        result.push_back(dapp_id);
    }
    return result;
}

std::optional<SubscriptionDetails> SubscriptionManager::get_subscription_details(
        uint32_t dapp_id, uint32_t ran_function_id) const {
    std::shared_lock lock(mutex_);

    auto it = subscription_details_.find(make_sub_key(dapp_id, ran_function_id));
    if (it == subscription_details_.end()) {
        return std::nullopt;
    }
    return it->second;
}

size_t SubscriptionManager::get_subscriber_count(uint32_t ran_function_id) const {
    std::shared_lock lock(mutex_);
    
    auto it = ran_function_subscribers_.find(ran_function_id);
    if (it == ran_function_subscribers_.end()) {
        return 0;
    }
    return it->second.size();
}

// =========================================================================
// RAN Function Management
// =========================================================================

std::vector<uint32_t> SubscriptionManager::get_active_ran_functions() const {
    std::shared_lock lock(mutex_);
    
    std::vector<uint32_t> result;
    for (const auto& [ran_func, subscribers] : ran_function_subscribers_) {
        if (!subscribers.empty()) {
            result.push_back(ran_func);
        }
    }
    return result;
}

bool SubscriptionManager::has_subscribers(uint32_t ran_function_id) const {
    std::shared_lock lock(mutex_);
    
    auto it = ran_function_subscribers_.find(ran_function_id);
    return it != ran_function_subscribers_.end() && !it->second.empty();
}

// =========================================================================
// Statistics
// =========================================================================

size_t SubscriptionManager::dapp_count() const {
    std::shared_lock lock(mutex_);
    return registered_dapps_.size();
}

size_t SubscriptionManager::subscription_count() const {
    std::shared_lock lock(mutex_);
    
    size_t count = 0;
    for (const auto& [dapp_id, subs] : dapp_subscriptions_) {
        count += subs.size();
    }
    return count;
}

void SubscriptionManager::clear() {
    std::unique_lock lock(mutex_);
    registered_dapps_.clear();
    held_dapp_ids_.clear();
    dapp_subscriptions_.clear();
    ran_function_subscribers_.clear();
    subscription_ids_.clear();
    subscription_id_reverse_.clear();
    subscription_details_.clear();
    E3_LOG_INFO(LOG_TAG) << "All registrations and subscriptions cleared";
}

// =========================================================================
// Private Methods
// =========================================================================

bool SubscriptionManager::has_live_subscription(
        uint32_t dapp_id, std::chrono::steady_clock::time_point at) const {
    auto subs = dapp_subscriptions_.find(dapp_id);
    if (subs == dapp_subscriptions_.end()) {
        return false;
    }
    for (uint32_t ran_function_id : subs->second) {
        auto details = subscription_details_.find(make_sub_key(dapp_id, ran_function_id));
        if (details == subscription_details_.end() || !is_expired(details->second, at)) {
            return true;
        }
    }
    return false;
}

void SubscriptionManager::check_sm_lifecycle(uint32_t ran_function_id, bool had_subscribers) {
    if (!sm_lifecycle_callback_) {
        return;
    }

    // Determine if we need to start or stop
    bool has_subscribers_now = has_subscribers(ran_function_id);
    
    if (!had_subscribers && has_subscribers_now) {
        // First subscriber - start SM
        E3_LOG_INFO(LOG_TAG) << "Starting SM for RAN function " << ran_function_id 
                             << " (first subscriber)";
        sm_lifecycle_callback_(ran_function_id, true);
    } else if (had_subscribers && !has_subscribers_now) {
        // Last subscriber gone - stop SM
        E3_LOG_INFO(LOG_TAG) << "Stopping SM for RAN function " << ran_function_id 
                             << " (no remaining subscribers)";
        sm_lifecycle_callback_(ran_function_id, false);
    }
}

} // namespace libe3
