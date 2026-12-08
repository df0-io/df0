/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_JSON_SERIALIZATION_H
#define DF0_JSON_SERIALIZATION_H

#include "df0/export.hpp"
#include "serialization_base.h"
#include "json/value.hpp"

namespace df0::serialization
{

namespace detail
{

inline df0::json::value to_json_value(const value& s_val)
{
    return std::visit([](const auto& item) -> df0::json::value {
        using T = std::decay_t<decltype(item)>;

        if constexpr (std::is_same_v<T, std::nullptr_t>)
            return nullptr;
        else if constexpr (std::is_same_v<T, bool>)
            return item;
        else if constexpr (std::is_same_v<T, int>)
            return std::int64_t{item};
        else if constexpr (std::is_same_v<T, std::int64_t>)
            return item;
        else if constexpr (std::is_same_v<T, std::uint64_t>)
            return item;
        else if constexpr (std::is_same_v<T, double>)
            return item;
        else if constexpr (std::is_same_v<T, std::string>)
            return item;
        else if constexpr (std::is_same_v<T, df0::serialization::array>)
        {
            df0::json::array arr;
            for (const auto& e : item.v)
                arr.push_back(to_json_value(e));
            return arr;
        }
        else if constexpr (std::is_same_v<T, df0::serialization::object>)
        {
            df0::json::object obj;
            for (const auto& [key, e] : item.v)
                obj[std::string_view{key}] = to_json_value(e);
            return obj;
        }
    }, s_val);
}

} // namespace detail

/**
 * @brief Converts a `df0::serialization::value` to a JSON string.
 *
 * This uses the public DF-0 JSON abstraction (`df0::json`) rather than
 * depending on Boost.JSON directly. The legacy generic serialization value
 * is recursively converted and then serialized through `df0::json::serialize`.
 *
 * @param s_val The `df0::serialization::value` to convert.
 * @return A string containing the JSON representation of the value.
 */
inline std::string to_json(const value& s_val)
{
    return df0::json::serialize(detail::to_json_value(s_val));
}

} // namespace df0::serialization

#endif // DF0_JSON_SERIALIZATION_H
