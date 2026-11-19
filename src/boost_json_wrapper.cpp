/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "boost_json_wrapper.h"
#include <boost/json.hpp>

namespace df0::serialization::detail
{

namespace
{

boost::json::value to_json_value(const value& s_val)
{
    return std::visit(
        [](auto&& arg) -> boost::json::value {
            using T = std::decay_t<decltype(arg)>;
            if constexpr (std::is_same_v<T, object>)
            {
                boost::json::object obj;
                for (const auto& [key, val] : arg.v)
                {
                    obj[key] = to_json_value(val);
                }
                return obj;
            }
            else if constexpr (std::is_same_v<T, array>)
            {
                boost::json::array arr;
                arr.reserve(arg.v.size());
                for (const auto& val : arg.v)
                {
                    arr.push_back(to_json_value(val));
                }
                return arr;
            }
            else { return boost::json::value_from(arg); }
        },
        s_val);
}

} // anonymous namespace

std::string to_json_string(const value& s_val)
{
    return boost::json::serialize(to_json_value(s_val));
}

} // namespace df0::serialization::detail
#include "boost_json_wrapper.hpp"

#include <boost/json.hpp>

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace df0::detail::boost_json
{

class object::impl
{
public:
    boost::json::object storage;
    mutable std::vector<std::unique_ptr<value>> cache;
};

class array::impl
{
public:
    boost::json::array storage;
    mutable std::vector<std::unique_ptr<value>> cache;
};

class value::impl
{
public:
    boost::json::value storage;
    boost::json::value* pointer = &storage;
    mutable std::vector<std::unique_ptr<object>> object_cache;
    mutable std::vector<std::unique_ptr<array>> array_cache;

    impl() = default;

    boost::json::value& ref() { return *pointer; }
    const boost::json::value& ref() const { return *pointer; }
};

// object

object::object() : m_impl(std::make_unique<impl>()) {}
object::~object() = default;

object::object(const object& other)
    : m_impl(std::make_unique<impl>())
{
    m_impl->value = other.m_impl->value;
}

object::object(object&&) noexcept = default;

object& object::operator=(const object& other)
{
    if (this != &other)
    {
        m_impl->storage = other.m_impl->storage;
        m_impl->cache.clear();
    }
    return *this;
}

object& object::operator=(object&&) noexcept
{
    if (this != &other)
    {
        m_impl = std::move(other.m_impl);
    }
    return *this;
}

bool object::contains(std::string_view key) const
{
    return m_impl->storage.contains(key);
}

value& object::operator[](std::string_view key)
{
    boost::json::value& ref = m_impl->storage[key];
    auto v = std::make_unique<value>();
    v->m_impl->pointer = &ref;
    m_impl->cache.push_back(std::move(v));
    return *m_impl->cache.back();
}

const value& object::at(std::string_view key) const
{
    const boost::json::value& ref = m_impl->storage.at(key);
    auto v = std::make_unique<value>();
    v->m_impl->pointer = const_cast<boost::json::value*>(&ref);
    m_impl->cache.push_back(std::move(v));
    return *m_impl->cache.back();
}

// array

array::array() : m_impl(std::make_unique<impl>()) {}
array::~array() = default;

array::array(const array& other)
    : m_impl(std::make_unique<impl>())
{
    m_impl->value = other.m_impl->value;
}

array::array(array&&) noexcept = default;

array& array::operator=(const array& other)
{
    if (this != &other)
    {
        m_impl->storage = other.m_impl->storage;
        m_impl->cache.clear();
    }
    return *this;
}

array& array::operator=(array&&) noexcept
{
    if (this != &other)
    {
        m_impl = std::move(other.m_impl);
    }
    return *this;
}

void array::push_back(value v)
{
    m_impl->storage.push_back(std::move(v.m_impl->ref()));
}

std::size_t array::size() const
{
    return m_impl->storage.size();
}

value& array::operator[](std::size_t index)
{
    boost::json::value& ref = m_impl->storage[index];
    auto v = std::make_unique<value>();
    v->m_impl->pointer = &ref;
    m_impl->cache.push_back(std::move(v));
    return *m_impl->cache.back();
}

const value& array::at(std::size_t index) const
{
    const boost::json::value& ref = m_impl->storage.at(index);
    auto v = std::make_unique<value>();
    v->m_impl->pointer = const_cast<boost::json::value*>(&ref);
    m_impl->cache.push_back(std::move(v));
    return *m_impl->cache.back();
}

// value

value::value() : m_impl(std::make_unique<impl>()) {}
value::~value() = default;

value::value(const value& other)
    : m_impl(std::make_unique<impl>())
{
    m_impl->storage = *other.m_impl->pointer;
    m_impl->pointer = &m_impl->storage;
}

value::value(value&&) noexcept = default;

value& value::operator=(const value& other)
{
    if (this != &other)
    {
        m_impl->ref() = other.m_impl->ref();
        m_impl->object_cache.clear();
        m_impl->array_cache.clear();
    }
    return *this;
}

value& value::operator=(value&& other) noexcept
{
    if (this != &other && m_impl && other.m_impl)
    {
        m_impl->ref() = std::move(other.m_impl->ref());
        m_impl->object_cache.clear();
        m_impl->array_cache.clear();
    }
    return *this;
}

value::value(std::nullptr_t) : m_impl(std::make_unique<impl>())
{
    m_impl->storage = nullptr;
}

value::value(bool v) : m_impl(std::make_unique<impl>())
{
    m_impl->storage = v;
}

value::value(int v) : m_impl(std::make_unique<impl>())
{
    m_impl->storage = std::int64_t(v);
}

value::value(std::int64_t v) : m_impl(std::make_unique<impl>())
{
    m_impl->storage = v;
}

value::value(double v) : m_impl(std::make_unique<impl>())
{
    m_impl->storage = v;
}

value::value(std::string s) : m_impl(std::make_unique<impl>())
{
    m_impl->storage = std::move(s);
}

value::value(const char* s) : m_impl(std::make_unique<impl>())
{
    m_impl->storage = std::string(s);
}

value::value(object o) : m_impl(std::make_unique<impl>())
{
    m_impl->storage = std::move(o.m_impl->storage);
}

value::value(array a) : m_impl(std::make_unique<impl>())
{
    m_impl->storage = std::move(a.m_impl->storage);
}

bool value::is_object() const noexcept { return m_impl->ref().is_object(); }
bool value::is_array() const noexcept { return m_impl->ref().is_array(); }
bool value::is_string() const noexcept { return m_impl->ref().is_string(); }
bool value::is_bool() const noexcept { return m_impl->ref().is_bool(); }
bool value::is_null() const noexcept { return m_impl->ref().is_null(); }
bool value::is_double() const noexcept { return m_impl->ref().is_double(); }
bool value::is_int64() const noexcept { return m_impl->ref().is_int64(); }

object& value::as_object()
{
    if (m_impl->object_cache.empty())
    {
        auto o = std::make_unique<object>();
        o->m_impl->value = m_impl->ref().as_object();
        m_impl->object_cache.push_back(std::move(o));
    }
    return *m_impl->object_cache.back();
}

const object& value::as_object() const
{
    if (m_impl->object_cache.empty())
    {
        auto o = std::make_unique<object>();
        o->m_impl->value = m_impl->ref().as_object();
        m_impl->object_cache.push_back(std::move(o));
    }
    return *m_impl->object_cache.back();
}

array& value::as_array()
{
    if (m_impl->array_cache.empty())
    {
        auto a = std::make_unique<array>();
        a->m_impl->value = m_impl->ref().as_array();
        m_impl->array_cache.push_back(std::move(a));
    }
    return *m_impl->array_cache.back();
}

const array& value::as_array() const
{
    if (m_impl->array_cache.empty())
    {
        auto a = std::make_unique<array>();
        a->m_impl->value = m_impl->ref().as_array();
        m_impl->array_cache.push_back(std::move(a));
    }
    return *m_impl->array_cache.back();
}

std::string value::as_string() const
{
    auto s = m_impl->ref().as_string();
    return std::string(s.data(), s.size());
}

double value::as_double() const
{
    return m_impl->ref().as_double();
}

std::int64_t value::as_int64() const
{
    return m_impl->ref().as_int64();
}

bool value::as_bool() const
{
    return m_impl->ref().as_bool();
}

value parse(std::string_view text)
{
    value v;
    v.m_impl->storage = boost::json::parse(text);
    v.m_impl->pointer = &v.m_impl->storage;
    return v;
}

std::string serialize(const value& v)
{
    return boost::json::serialize(*v.m_impl->pointer);
}

} // namespace df0::detail::boost_json
