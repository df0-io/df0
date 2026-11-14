#include "httplib_wrapper.hpp"

#include "httplib_patched.h"
#include "version.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace df0::http::detail
{

class http_client::impl
{
public:
    std::string host;
    int port = 0;
    bool enable_ssl = false;
    bool verify_peer = true;
    std::string oauth2_bearer_token;
    std::unique_ptr<httplib::Client> client;
    std::unique_ptr<httplib::SSLClient> ssl_client;
    httplib::Headers headers;

    void build_headers()
    {
        headers.clear();
        headers.emplace("User-Agent", std::string("DF-0/") + VERSION);
        if (!oauth2_bearer_token.empty())
            headers.emplace("Authorization", "Bearer " + oauth2_bearer_token);
    }
};

http_client::http_client(
    std::string host,
    int port,
    bool enable_ssl,
    bool verify_peer)
    : m_impl(std::make_unique<impl>())
{
    m_impl->host = std::move(host);
    m_impl->port = port;
    m_impl->enable_ssl = enable_ssl;
    m_impl->verify_peer = verify_peer;

    if (enable_ssl)
    {
        m_impl->ssl_client = std::make_unique<httplib::SSLClient>(m_impl->host, port);
        m_impl->ssl_client->enable_server_certificate_verification(verify_peer);
    }
    else
    {
        m_impl->client = std::make_unique<httplib::Client>(m_impl->host, port);
    }
}

http_client::~http_client() = default;

void http_client::set_oauth2_bearer_token(std::string token)
{
    m_impl->oauth2_bearer_token = std::move(token);
}

std::optional<http_result> http_client::post(
    const std::string& path,
    const std::string& body,
    const std::string& content_type)
{
    m_impl->build_headers();

    httplib::Result res;
    if (m_impl->ssl_client)
        res = m_impl->ssl_client->Post(path, m_impl->headers, body, content_type);
    else
        res = m_impl->client->Post(path, m_impl->headers, body, content_type);

    if (!res)
        return std::nullopt;

    return http_result{res->status, res->body};
}

std::optional<http_result> http_client::post_multipart(
    const std::string& path,
    std::vector<multipart_item> items)
{
    m_impl->build_headers();

    httplib::UploadFormDataItems upload_items;
    upload_items.reserve(items.size());
    for (auto& item : items)
    {
        upload_items.push_back({
            std::move(item.name),
            std::move(item.content),
            std::move(item.filename),
            std::move(item.content_type)
        });
    }

    httplib::Result res;
    if (m_impl->ssl_client)
        res = m_impl->ssl_client->Post(path, m_impl->headers, upload_items);
    else
        res = m_impl->client->Post(path, m_impl->headers, upload_items);

    if (!res)
        return std::nullopt;

    return http_result{res->status, res->body};
}

} // namespace df0::http::detail
