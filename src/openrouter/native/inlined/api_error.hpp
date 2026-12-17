/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENROUTER_NATIVE_INLINED_API_ERROR_HPP
#define DF0_OPENROUTER_NATIVE_INLINED_API_ERROR_HPP

#include "../../../json/value.hpp"
#include "../../../make_error.h"
#include <cstdint>

namespace df0::openrouter::native::inlined::detail {
inline int error_code(const df0::json::value &error) {
  if (!error.is_object())
    return 0;
  const df0::json::object &obj = error.as_object();
  if (!obj.contains("code"))
    return 0;
  const df0::json::value &code = obj.at("code");
  if (!code.is_int64())
    return 0;
  const std::int64_t v = code.as_int64();
  return (v >= 0 && v <= 999) ? static_cast<int>(v) : 0;
}

inline void throw_if_api_error(const df0::json::object &response) {
  if (!response.contains("error"))
    return;
  const df0::json::value &error = response.at("error");
  if (!error.is_null())
    throw DF0_MAKE_ERROR("OpenRouter API returned an error", error_code(error));
}

} // namespace df0::openrouter::native::inlined::detail

#endif // DF0_OPENROUTER_NATIVE_INLINED_API_ERROR_HPP
