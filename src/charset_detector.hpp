/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_CHARSET_DETECTOR_HPP
#define DF0_CHARSET_DETECTOR_HPP

#include "df0/export.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace df0
{

/**
 * @brief Detect the character encoding of a byte sequence.
 *
 * This type is the stable DF-0 boundary around a third-party charset
 * detection backend. The public header never exposes the underlying
 * third-party declarations, as required by [API-DEPENDENCY-HIDDEN].
 *
 * @note Detection is best-effort. The returned identifier is the one
 *       reported by the backend (for example "UTF-8" or "windows-1251")
 *       and can be fed to df0::charset_converter.
 */
class DF0_CORE_EXPORT charset_detector
{
public:
    /**
     * @brief Analyze the given sample and return the detected encoding.
     * @param text The byte sequence to analyze.
     * @return A detected encoding identifier on success, or std::nullopt
     *         if detection failed (for example when the sample is too
     *         short or the underlying backend could not initialize).
     */
    auto detect(std::string_view text) const -> std::optional<std::string>;
};

} // namespace df0

#endif // DF0_CHARSET_DETECTOR_HPP
