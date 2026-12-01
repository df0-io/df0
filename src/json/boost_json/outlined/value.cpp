/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "value.hpp"

#include <boost/json.hpp>

#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace df0
{

template <>
struct pimpl_impl<df0::json::boost_json::outlined::object>
    : pimpl_impl_base
{
    boost::json::object storage;
    mutable std::vector<std::unique_ptr<df0::json::boost_json::outlined::value>> cache;
};

template <>
struct pimpl_impl<df0::json::boost_json::outlined::array>
    : pimpl_impl_base
{
    boost::json::array storage;
    mutable std::vector<std::unique_ptr<df0::json::boost_json::outlined::value>> cache;
};

template <>
struct pimpl_impl<df0::json::boost_json::outlined::value>
    : pimpl_impl_base
{
    boost::json::value storage;
    boost::json::value* pointer = &storage;

    mutable std::vector<std::unique_ptr<df0::json::boost_json::outlined::object>> object_cache;
    mutable std::vector<std::unique_ptr<df0::json::boost_json::outlined::array>> array_cache;

    boost::json::value& ref()
    {
        return *pointer;
    }

    const boost::json::value& ref() const
    {
        return *pointer;
    }
};

} // namespace df0

namespace df0::json::boost_json::outlined
{

// object

object::object()
    : with_pimpl<object>()
{}

object::object(std::initializer_list<std::pair<std::string_view, value>> items)
    : with_pimpl<object>()
{
    for (const auto& item : items)
        impl().storage.emplace(
            boost::json::string_view(item.first.data(), item.first.size()),
            item.second.impl().ref());
}

object::~object() = default;

object::object(const object& other)
    : with_pimpl<object>()
{
    impl().storage = other.impl().storage;
}

object::object(object&&) noexcept = default;

object& object::operator=(const object& other)
{
    if (this != &other)
    {
        impl().storage = other.impl().storage;
        impl().cache.clear();
    }
    return *this;
}

object& object::operator=(object&&) noexcept = default;

bool object::contains(std::string_view key) const
{
    return impl().storage.contains(key);
}

value& object::operator[](std::string_view key)
{
    boost::json::value& ref = impl().storage[key];

    auto v = std::make_unique<value>();
    v->impl().pointer = &ref;
    impl().cache.push_back(std::move(v));

    return *impl().cache.back();
}

const value& object::at(std::string_view key) const
{
    const boost::json::value& ref = impl().storage.at(key);

    auto v = std::make_unique<value>();
    v->impl().pointer = const_cast<boost::json::value*>(&ref);
    impl().cache.push_back(std::move(v));

    return *impl().cache.back();
}

// array

array::array()
    : with_pimpl<array>()
{}

array::array(std::initializer_list<value> items)
    : with_pimpl<array>()
{
    for (const auto& item : items)
        impl().storage.push_back(boost::json::value(item.impl().ref()));
}

array::~array() = default;

array::array(const array& other)
    : with_pimpl<array>()
{
    impl().storage = other.impl().storage;
}

array::array(array&&) noexcept = default;

array& array::operator=(const array& other)
{
    if (this != &other)
    {
        impl().storage = other.impl().storage;
        impl().cache.clear();
    }
    return *this;
}

array& array::operator=(array&&) noexcept = default;

void array::push_back(value v)
{
    impl().storage.push_back(std::move(v.impl().ref()));
}

std::size_t array::size() const
{
    return impl().storage.size();
}

value& array::operator[](std::size_t index)
{
    boost::json::value& ref = impl().storage[index];

    auto v = std::make_unique<value>();
    v->impl().pointer = &ref;
    impl().cache.push_back(std::move(v));

    return *impl().cache.back();
}

const value& array::at(std::size_t index) const
{
    const boost::json::value& ref = impl().storage.at(index);

    auto v = std::make_unique<value>();
    v->impl().pointer = const_cast<boost::json::value*>(&ref);
    impl().cache.push_back(std::move(v));

    return *impl().cache.back();
}

// value

value::value()
    : with_pimpl<value>()
{}

value::~value() = default;

value::value(const value& other)
    : with_pimpl<value>()
{
    impl().storage = other.impl().ref();
    impl().pointer = &impl().storage;
}

value::value(value&&) noexcept = default;

value& value::operator=(const value& other)
{
    if (this != &other)
    {
        impl().ref() = other.impl().ref();
        impl().object_cache.clear();
        impl().array_cache.clear();
    }
    return *this;
}

value& value::operator=(value&& other) noexcept
{
    if (this != &other)
    {
        impl().ref() = std::move(other.impl().ref());
        impl().object_cache.clear();
        impl().array_cache.clear();
    }
    return *this;
}

value::value(std::nullptr_t)
    : with_pimpl<value>()
{
    impl().storage = nullptr;
    impl().pointer = &impl().storage;
}

value::value(bool v)
    : with_pimpl<value>()
{
    impl().storage = v;
    impl().pointer = &impl().storage;
}

value::value(int v)
    : with_pimpl<value>()
{
    impl().storage = std::int64_t(v);
    impl().pointer = &impl().storage;
}

value::value(std::int64_t v)
    : with_pimpl<value>()
{
    impl().storage = v;
    impl().pointer = &impl().storage;
}

value::value(std::uint64_t v)
    : with_pimpl<value>()
{
    impl().storage = v;
    impl().pointer = &impl().storage;
}

value::value(double v)
    : with_pimpl<value>()
{
    impl().storage = v;
    impl().pointer = &impl().storage;
}

value::value(std::string s)
    : with_pimpl<value>()
{
    impl().storage = std::move(s);
    impl().pointer = &impl().storage;
}

value::value(const char* s)
    : with_pimpl<value>()
{
    impl().storage = std::string{s};
    impl().pointer = &impl().storage;
}

value::value(object o)
    : with_pimpl<value>()
{
    impl().storage = std::move(o.impl().storage);
    impl().pointer = &impl().storage;
}

value::value(array a)
    : with_pimpl<value>()
{
    impl().storage = std::move(a.impl().storage);
    impl().pointer = &impl().storage;
}

bool value::is_object() const noexcept { return impl().ref().is_object(); }
bool value::is_array() const noexcept { return impl().ref().is_array(); }
bool value::is_string() const noexcept { return impl().ref().is_string(); }
bool value::is_bool() const noexcept { return impl().ref().is_bool(); }
bool value::is_null() const noexcept { return impl().ref().is_null(); }
bool value::is_double() const noexcept { return impl().ref().is_double(); }
bool value::is_int64() const noexcept { return impl().ref().is_int64(); }

object& value::as_object()
{
    if (impl().object_cache.empty())
    {
        auto o = std::make_unique<object>();
        o->impl().storage = impl().ref().as_object();
        impl().object_cache.push_back(std::move(o));
    }
    return *impl().object_cache.back();
}

const object& value::as_object() const
{
    if (impl().object_cache.empty())
    {
        auto o = std::make_unique<object>();
        o->impl().storage = impl().ref().as_object();
        impl().object_cache.push_back(std::move(o));
    }
    return *impl().object_cache.back();
}

array& value::as_array()
{
    if (impl().array_cache.empty())
    {
        auto a = std::make_unique<array>();
        a->impl().storage = impl().ref().as_array();
        impl().array_cache.push_back(std::move(a));
    }
    return *impl().array_cache.back();
}

const array& value::as_array() const
{
    if (impl().array_cache.empty())
    {
        auto a = std::make_unique<array>();
        a->impl().storage = impl().ref().as_array();
        impl().array_cache.push_back(std::move(a));
    }
    return *impl().array_cache.back();
}

std::string value::as_string() const
{
    auto s = impl().ref().as_string();
    return std::string{s.data(), s.size()};
}

double value::as_double() const
{
    return impl().ref().as_double();
}

std::int64_t value::as_int64() const
{
    return impl().ref().as_int64();
}

bool value::as_bool() const
{
    return impl().ref().as_bool();
}

value parse(std::string_view text)
{
    value v;
    v.impl().storage = boost::json::parse(text);
    v.impl().pointer = &v.impl().storage;
    return v;
}

std::string serialize(const value& v)
{
    return boost::json::serialize(*v.impl().pointer);
}

} // namespace df0::json::boost_json::outlined
