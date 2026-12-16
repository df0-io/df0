/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_JSON_BOOST_JSON_OUTLINED_VALUE_HPP
#define DF0_JSON_BOOST_JSON_OUTLINED_VALUE_HPP

#include "../../../pimpl.h"
#include "df0/export.hpp"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace df0::json::boost_json::outlined
{

class value;
class object;
class array;

class DF0_CORE_EXPORT object : public with_pimpl<object>
{
public:
    object();
    object(std::initializer_list<std::pair<std::string_view, value>> items);
    ~object();

    object(const object&);
    object(object&&) noexcept;
    object& operator=(const object&);
    object& operator=(object&&) noexcept;

    bool contains(std::string_view key) const;
    value& operator[](std::string_view key);
    const value& at(std::string_view key) const;

private:
    friend class value;
    using with_pimpl<object>::impl;
};

class DF0_CORE_EXPORT array : public with_pimpl<array>
{
public:
    array();
    array(std::initializer_list<value> items);
    ~array();

    array(const array&);
    array(array&&) noexcept;
    array& operator=(const array&);
    array& operator=(array&&) noexcept;

    void push_back(value v);
    std::size_t size() const;

    value& operator[](std::size_t index);
    const value& at(std::size_t index) const;

private:
    friend class value;
    using with_pimpl<array>::impl;
};

class DF0_CORE_EXPORT value : public with_pimpl<value>
{
public:
    value();
    ~value();

    value(const value&);
    value(value&&) noexcept;
    value& operator=(const value&);
    value& operator=(value&&) noexcept;

    value(std::nullptr_t);
    value(bool);
    value(int);
    value(std::int64_t);
    value(std::uint64_t);
    value(double);
    value(std::string);
    value(const char*);
    value(object);
    value(array);

    bool is_object() const noexcept;
    bool is_array() const noexcept;
    bool is_string() const noexcept;
    bool is_bool() const noexcept;
    bool is_null() const noexcept;
    bool is_double() const noexcept;
    bool is_int64() const noexcept;

    object& as_object();
    const object& as_object() const;

    array& as_array();
    const array& as_array() const;

    std::string as_string() const;
    double as_double() const;
    std::int64_t as_int64() const;
    bool as_bool() const;

private:
    friend class object;
    friend class array;
    friend DF0_CORE_EXPORT value parse(std::string_view text);
    friend DF0_CORE_EXPORT std::string serialize(const value& v);

    using with_pimpl<value>::impl;
};

DF0_CORE_EXPORT value parse(std::string_view text);
DF0_CORE_EXPORT std::string serialize(const value& v);

} // namespace df0::json::boost_json::outlined

#endif // DF0_JSON_BOOST_JSON_OUTLINED_VALUE_HPP
