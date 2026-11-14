#ifndef DF0_BOOST_JSON_WRAPPER_HPP
#define DF0_BOOST_JSON_WRAPPER_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace df0::detail::boost_json
{

class value;
class object;
class array;

class object
{
public:
    object();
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
    class impl;
    std::unique_ptr<impl> m_impl;
};

class array
{
public:
    array();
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
    class impl;
    std::unique_ptr<impl> m_impl;
};

class value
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
    friend value parse(std::string_view text);
    friend std::string serialize(const value& v);

    class impl;
    std::unique_ptr<impl> m_impl;
};

value parse(std::string_view text);
std::string serialize(const value& v);

} // namespace df0::detail::boost_json

#endif
