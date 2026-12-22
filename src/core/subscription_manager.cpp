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
    // The id of a parked dApp is kept for its return, see park_dapp().
    const auto at = now();
    expire_parked_locked(at);
    for (auto it = held_dapp_ids_.begin(); it != held_dapp_ids_.end();) {
        it = at - it->second >= dapp_id_hold_ ? held_dapp_ids_.erase(it) : std::next(it);
    }
    uint32_t assigned_id = 0;
    for (uint32_t id = MIN_ID; id <= MAX_ID; ++id) {
        if (registered_dapps_.count(id) == 0 && held_dapp_ids_.count(id) == 0 &&
            parked_dapp_ids_.count(id) == 0) {
            assigned_id = id;
            break;
        }
    }
    if (assigned_id == 0) {
        E3_LOG_ERROR(LOG_TAG) << "No available dApp IDs (range " << MIN_ID
                              << ".." << MAX_ID << ", " << held_dapp_ids_.size()
                              << " held after their dApp went away, " << parked_dapp_ids_.size()
                              << " kept for their dApp's return)";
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

    if (registered_dapps_.count(dapp_id) == 0) {
        E3_LOG_WARN(LOG_TAG) << "dApp " << dapp_id << " not found for unregistration";
        return ErrorCode::DAPP_NOT_REGISTERED;
    }

    const std::vector<uint32_t> affected_ran_functions = remove_registration_locked(dapp_id);
    // The kept ids of a dApp that came back are of no use once it is gone.
    if (auto kept = restorable_.find(dapp_id); kept != restorable_.end()) {
        free_kept_locked(kept->second);
        restorable_.erase(kept);
    }
    // Its id is not handed out again for dapp_id_hold_.
    if (dapp_id_hold_.count() > 0) {
        held_dapp_ids_[dapp_id] = now();
    }

    E3_LOG_INFO(LOG_TAG) << "dApp " << dapp_id << " unregistered, "
                         << affected_ran_functions.size() << " subscriptions removed";

    // Notify about SM lifecycle changes (outside the lock to avoid deadlock)
    lock.unlock();
    for (uint32_t ran_func : affected_ran_functions) {
        check_sm_lifecycle(ran_func, true); // had_subscribers = true
    }

    return ErrorCode::SUCCESS;
}

ErrorCode SubscriptionManager::park_dapp(uint32_t dapp_id, const E3Instance& instance,
                                         std::chrono::milliseconds grace,
                                         std::optional<uint64_t> generation) {
    if (grace.count() <= 0) {
        if (generation && dapp_generation(dapp_id) != generation) {
            return ErrorCode::DAPP_NOT_REGISTERED;
        }
        return unregister_dapp(dapp_id);
    }
    std::unique_lock lock(mutex_);

    auto entry = registered_dapps_.find(dapp_id);
    if (entry == registered_dapps_.end() || (generation && entry->second.generation != *generation)) {
        E3_LOG_WARN(LOG_TAG) << "dApp " << dapp_id << " not found for parking";
        return ErrorCode::DAPP_NOT_REGISTERED;
    }
    const auto at = now();
    expire_parked_locked(at);

    ParkedDApp record;
    record.dapp_id = dapp_id;
    record.deadline = at + grace;
    if (auto subs = dapp_subscriptions_.find(dapp_id); subs != dapp_subscriptions_.end()) {
        for (uint32_t ran_func : subs->second) {
            const uint64_t sub_key = make_sub_key(dapp_id, ran_func);
            auto id = subscription_id_reverse_.find(sub_key);
            auto details = subscription_details_.find(sub_key);
            if (id == subscription_id_reverse_.end() || details == subscription_details_.end() ||
                is_expired(details->second, at)) {
                continue;  // a subscription whose time ran out is not given back
            }
            record.subscriptions.push_back(KeptSubscription{id->second, ran_func, details->second.telemetry_ids,
                                                            details->second.control_ids,
                                                            details->second.periodicity_us});
            reserved_subscription_ids_.insert(id->second);
        }
    }
    // What it kept from an earlier return and has not asked for again is kept too.
    if (auto kept = restorable_.find(dapp_id); kept != restorable_.end()) {
        for (auto& sub : kept->second) record.subscriptions.push_back(std::move(sub));
        restorable_.erase(kept);
    }

    const std::vector<uint32_t> affected_ran_functions = remove_registration_locked(dapp_id);
    if (auto old = parked_dapps_.find(instance); old != parked_dapps_.end()) {
        // Not expected: one instance is one registration. The older record ends now.
        free_kept_locked(old->second.subscriptions);
        parked_dapp_ids_.erase(old->second.dapp_id);
        if (dapp_id_hold_.count() > 0) held_dapp_ids_[old->second.dapp_id] = at;
        parked_dapps_.erase(old);
    }
    const size_t kept_count = record.subscriptions.size();
    parked_dapp_ids_.insert(dapp_id);
    parked_dapps_[instance] = std::move(record);

    E3_LOG_INFO(LOG_TAG) << "dApp " << dapp_id << " removed; its id and " << kept_count
                         << " subscription ids are kept for its return for " << grace.count() << " ms";

    lock.unlock();
    for (uint32_t ran_func : affected_ran_functions) {
        check_sm_lifecycle(ran_func, true);
    }
    return ErrorCode::SUCCESS;
}

std::optional<uint32_t> SubscriptionManager::restore_dapp(const E3Instance& instance) {
    std::unique_lock lock(mutex_);
    const auto at = now();
    expire_parked_locked(at);

    auto found = parked_dapps_.find(instance);
    if (found == parked_dapps_.end()) {
        return std::nullopt;
    }
    const uint32_t dapp_id = found->second.dapp_id;
    if (registered_dapps_.count(dapp_id) != 0) {
        return std::nullopt;  // cannot happen: a parked id is not handed out
    }

    DAppEntry entry;
    entry.dapp_identifier = dapp_id;
    entry.registered_time = at;
    entry.last_seen = at;
    entry.generation = ++last_generation_;
    registered_dapps_[dapp_id] = entry;
    dapp_subscriptions_[dapp_id] = {};

    const size_t kept_count = found->second.subscriptions.size();
    if (kept_count > 0) {
        restorable_[dapp_id] = std::move(found->second.subscriptions);
    }
    parked_dapp_ids_.erase(dapp_id);
    parked_dapps_.erase(found);

    E3_LOG_INFO(LOG_TAG) << "dApp " << dapp_id << " returned and has its id again; "
                         << kept_count << " subscription ids are kept for its requests";
    return dapp_id;
}

size_t SubscriptionManager::parked_dapp_count() const {
    std::shared_lock lock(mutex_);
    const auto at = now();
    return static_cast<size_t>(std::count_if(parked_dapps_.begin(), parked_dapps_.end(),
                                             [at](const auto& p) { return at < p.second.deadline; }));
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

    // Assign subscription ID. A returned dApp that asks again for a subscription it had gets
    // its id back. Otherwise the lowest id that is not in use and not kept for a return.
    expire_parked_locked(started);
    uint32_t subscription_id = 0;
    if (auto kept = restorable_.find(dapp_id); kept != restorable_.end()) {
        auto& subs = kept->second;
        auto same = std::find_if(subs.begin(), subs.end(), [&](const KeptSubscription& k) {
            return k.ran_function_id == ran_function_id && k.telemetry_ids == telemetry_ids &&
                   k.control_ids == control_ids && k.periodicity_us == periodicity_us;
        });
        if (same != subs.end() && subscription_ids_.count(same->subscription_id) == 0) {
            subscription_id = same->subscription_id;
            reserved_subscription_ids_.erase(subscription_id);
            subs.erase(same);
            if (subs.empty()) restorable_.erase(kept);
        }
    }
    if (subscription_id == 0) {
        for (uint32_t id = MIN_ID; id <= MAX_ID; ++id) {
            if (subscription_ids_.count(id) == 0 && reserved_subscription_ids_.count(id) == 0) {
                subscription_id = id;
                break;
            }
        }
    }
    if (subscription_id == 0) {
        E3_LOG_ERROR(LOG_TAG) << "No available subscription IDs (range " << MIN_ID
                              << ".." << MAX_ID << ", " << reserved_subscription_ids_.size()
                              << " kept for their dApp's return)";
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
    parked_dapps_.clear();
    parked_dapp_ids_.clear();
    restorable_.clear();
    reserved_subscription_ids_.clear();
    E3_LOG_INFO(LOG_TAG) << "All registrations and subscriptions cleared";
}

// =========================================================================
// Private Methods
// =========================================================================

void SubscriptionManager::expire_parked_locked(std::chrono::steady_clock::time_point at) {
    for (auto it = parked_dapps_.begin(); it != parked_dapps_.end();) {
        if (at < it->second.deadline) {
            ++it;
            continue;
        }
        // The dApp did not return. From now on its id is that of a removed dApp.
        const uint32_t dapp_id = it->second.dapp_id;
        if (dapp_id_hold_.count() > 0) {
            held_dapp_ids_[dapp_id] = it->second.deadline;
        }
        free_kept_locked(it->second.subscriptions);
        parked_dapp_ids_.erase(dapp_id);
        E3_LOG_INFO(LOG_TAG) << "dApp " << dapp_id << " did not return in time; its ids are free";
        it = parked_dapps_.erase(it);
    }
}

std::vector<uint32_t> SubscriptionManager::remove_registration_locked(uint32_t dapp_id) {
    // RAN functions that lose their last subscriber
    std::vector<uint32_t> emptied;
    auto sub_it = dapp_subscriptions_.find(dapp_id);
    if (sub_it != dapp_subscriptions_.end()) {
        for (uint32_t ran_func : sub_it->second) {
            auto& subscribers = ran_function_subscribers_[ran_func];
            const bool had_subscribers = !subscribers.empty();
            subscribers.erase(dapp_id);
            if (had_subscribers && subscribers.empty()) {
                emptied.push_back(ran_func);
            }

            // Remove subscription ID mapping and details
            const uint64_t sub_key = make_sub_key(dapp_id, ran_func);
            auto sub_id_it = subscription_id_reverse_.find(sub_key);
            if (sub_id_it != subscription_id_reverse_.end()) {
                subscription_ids_.erase(sub_id_it->second);
                subscription_id_reverse_.erase(sub_id_it);
            }
            subscription_details_.erase(sub_key);
        }
        dapp_subscriptions_.erase(sub_it);
    }
    registered_dapps_.erase(dapp_id);
    return emptied;
}

void SubscriptionManager::free_kept_locked(const std::vector<KeptSubscription>& kept) {
    for (const auto& sub : kept) {
        reserved_subscription_ids_.erase(sub.subscription_id);
    }
}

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
