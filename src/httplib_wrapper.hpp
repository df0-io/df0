#ifndef DF0_HTTPLIB_WRAPPER_HPP
#define DF0_HTTPLIB_WRAPPER_HPP

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "df0/http/export.hpp"

namespace df0::http::detail
{

struct http_result
{
    int status = 0;
    std::string body;
};

struct multipart_item
{
    std::string name;
    std::string content;
    std::string filename;
    std::string content_type;
};

class DF0_HTTP_EXPORT http_client
{
public:
    http_client(
        std::string host,
        int port,
        bool enable_ssl,
        bool verify_peer);

    ~http_client();

    http_client(const http_client&) = delete;
    http_client& operator=(const http_client&) = delete;

    void set_oauth2_bearer_token(std::string token);

    std::optional<http_result> post(
        const std::string& path,
        const std::string& body,
        const std::string& content_type);

    std::optional<http_result> post_multipart(
        const std::string& path,
        std::vector<multipart_item> items);

private:
    class impl;
    std::unique_ptr<impl> m_impl;
};

} // namespace df0::http::detail

#endif
