/**
 * @file pdu_limit.hpp
 * @brief The size limit of an encoded E3AP PDU, checked the same way by every encoding
 *
 * SPDX-FileCopyrightText: Copyright (c) 2026 Northeastern University
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef LIBE3_PDU_LIMIT_HPP
#define LIBE3_PDU_LIMIT_HPP

#include "libe3/logger.hpp"
#include "libe3/types.hpp"

#include <cstddef>

namespace libe3 {

/**
 * @brief Whether an encoded PDU of @p size octets is within MAX_E3_PDU_SIZE
 * @param size The encoded size
 * @param tag Log tag of the caller
 * @param action "encode" or "decode", for the log line
 * @return true when it is; otherwise false, after a log line that names the size and the limit
 */
inline bool within_pdu_limit(size_t size, const char* tag, const char* action) {
    if (size <= MAX_E3_PDU_SIZE) {
        return true;
    }
    E3_LOG_ERROR(tag) << "Cannot " << action << " a PDU of " << size
                      << " bytes: it is longer than the limit of " << MAX_E3_PDU_SIZE << " bytes";
    return false;
}

} // namespace libe3

#endif // LIBE3_PDU_LIMIT_HPP
