/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_HTTP_POST_H
#define DF0_HTTP_POST_H

#include "pipeline/element_base.hpp"
#include "http_export.h"
#include "audit/auditor_ref.hpp"
#include "audit/with_auditor.hpp"
#include <algorithm>
#include <concepts>
#include <exception>
#include <filesystem>
#include <istream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>

#include "content_type_by_file_extension.h"
#include "error_tags.h"
#include "httplib_wrapper.hpp"
#include "audit/entry.hpp"
#include "audit/scope.hpp"
#include "named.h"
#include "serialization_data_source.h" // IWYU pragma: keep
#include "serialization_filesystem.h" // IWYU pragma: keep
#include "serialization_message.h" // IWYU pragma: keep
#include "make_error.h"
#include "throw_if.h"

namespace df0
{

struct default_file_name
{
	std::filesystem::path v;
	explicit default_file_name(const std::filesystem::path& p)
		: v(p) {}
};

namespace audit
{
class json_stream_auditor;
}

namespace http
{

struct ssl_verify_peer { bool v; };

template<typename auditor_type = audit::null_auditor>
class DF0_HTTP_EXPORT post
    : public pipeline::transformer_element<post<auditor_type>>,
      private audit::with_auditor<auditor_type>
{
public:
	/**
	 * @brief Constructs the component with the default stateless auditing policy.
	 *
	 * This overload is available only when the configured auditor is stateless
	 * and therefore default-constructible.
	 *
	 * @tparam stateless_auditor_type Injected auditor type selected by this overload.
	 */
	template<audit::stateless_auditor stateless_auditor_type = auditor_type>
	post(
		const std::string& url,
		const std::string& oauth2_bearer_token = "",
		ssl_verify_peer ssl_verify_peer_v = {true});

	post(
		const std::string& url,
		const std::string& oauth2_bearer_token,
		ssl_verify_peer ssl_verify_peer_v,
		audit::auditor_ref<auditor_type> auditor);

	/**
	 * @brief Constructs the component with the default stateless auditing policy.
	 *
	 * This overload is available only when the configured auditor is stateless
	 * and therefore default-constructible.
	 *
	 * @tparam stateless_auditor_type Injected auditor type selected by this overload.
	 */
	template<audit::stateless_auditor stateless_auditor_type = auditor_type>
	post(
		const std::string& url,
		const std::map<std::string, std::string>& form,
		const std::string& pipe_field_name,
		const default_file_name& default_file_name,
		const std::string& oauth2_bearer_token = "",
		ssl_verify_peer ssl_verify_peer_v = {true});

	post(
		const std::string& url,
		const std::map<std::string, std::string>& form,
		const std::string& pipe_field_name,
		const default_file_name& default_file_name,
		const std::string& oauth2_bearer_token,
		ssl_verify_peer ssl_verify_peer_v,
		audit::auditor_ref<auditor_type> auditor);

	/**
	 * @brief Executes transform for the given message; consumes msg.
	 * @see df0::message_ptr
	 * @see df0::message_callbacks
	 * @param msg Message to process.
	 * @param emit_message Emission callbacks for produced messages.
	 */
	continuation operator()(message_ptr msg, const message_callbacks& emit_message);

protected:
	using audit::with_auditor<auditor_type>::auditor;

private:
	std::string m_url;
	std::optional<std::map<std::string, std::string>> m_form;
	std::string m_pipe_field_name;
	default_file_name m_default_file_name;
	std::string m_oauth2_bearer_token;
	bool m_ssl_verify_peer;
};

template<typename auditor_type>
template<audit::stateless_auditor stateless_auditor_type>
post<auditor_type>::post(
	const std::string& url,
	const std::string& oauth2_bearer_token,
	ssl_verify_peer ssl_verify_peer_v)
	: post(url,
	       oauth2_bearer_token,
	       ssl_verify_peer_v,
	       audit::auditor_ref<stateless_auditor_type>{})
{}

template<typename auditor_type>
post<auditor_type>::post(
	const std::string& url,
	const std::string& oauth2_bearer_token,
	ssl_verify_peer ssl_verify_peer_v,
	audit::auditor_ref<auditor_type> auditor)
	: audit::with_auditor<auditor_type>(auditor),
	  m_url(url),
	  m_form(std::nullopt),
	  m_pipe_field_name(),
	  m_default_file_name{std::filesystem::path{}},
	  m_oauth2_bearer_token(oauth2_bearer_token),
	  m_ssl_verify_peer(ssl_verify_peer_v.v)
{
	audit::scope audit_scope{this->auditor(), [&]{
		return
			"url"_v = url,
			"has_oauth2_bearer_token"_v = !oauth2_bearer_token.empty(),
			"ssl_verify_peer_v"_v = ssl_verify_peer_v;
	}};
}

template<typename auditor_type>
template<audit::stateless_auditor stateless_auditor_type>
post<auditor_type>::post(
	const std::string& url,
	const std::map<std::string, std::string>& form,
	const std::string& pipe_field_name,
	const default_file_name& default_file_name,
	const std::string& oauth2_bearer_token,
	ssl_verify_peer ssl_verify_peer_v)
	: post(url,
	       form,
	       pipe_field_name,
	       default_file_name,
	       oauth2_bearer_token,
	       ssl_verify_peer_v,
	       audit::auditor_ref<stateless_auditor_type>{})
{}

template<typename auditor_type>
post<auditor_type>::post(
	const std::string& url,
	const std::map<std::string, std::string>& form,
	const std::string& pipe_field_name,
	const default_file_name& default_file_name,
	const std::string& oauth2_bearer_token,
	ssl_verify_peer ssl_verify_peer_v,
	audit::auditor_ref<auditor_type> auditor)
	: audit::with_auditor<auditor_type>(auditor),
	  m_url(url),
	  m_form(form),
	  m_pipe_field_name(pipe_field_name),
	  m_default_file_name(default_file_name),
	  m_oauth2_bearer_token(oauth2_bearer_token),
	  m_ssl_verify_peer(ssl_verify_peer_v.v)
{
	audit::scope audit_scope{this->auditor(), [&]{
		return
			"url"_v = url,
			"pipe_field_name"_v = pipe_field_name,
			"default_file_name"_v = default_file_name,
			"has_oauth2_bearer_token"_v = !oauth2_bearer_token.empty(),
			"ssl_verify_peer_v"_v = ssl_verify_peer_v;
	}};
}

template<typename auditor_type>
continuation post<auditor_type>::operator()(message_ptr msg, const message_callbacks& emit_message)
try
{
	audit::scope audit_scope{this->auditor(), [&]{ return "msg"_v = msg; }};
	if (!msg->is<data_source>())
		return emit_message(std::move(msg));
	const data_source& data = msg->get<data_source>();
	std::shared_ptr<std::istream> in_stream = data.istream();

	struct parsed_url
	{
		std::string protocol;
		std::string host;
		int port;
		std::string path;
	};

	auto parse_url = [](const std::string& url_str) -> parsed_url {
		const std::string proto_end("://");
		auto proto_it = std::search(url_str.begin(), url_str.end(), proto_end.begin(), proto_end.end());
		if (proto_it == url_str.end())
			throw DF0_MAKE_ERROR("Invalid URL: " + url_str, errors::program_logic{});
		std::string protocol = {url_str.begin(), proto_it};
		std::string::const_iterator host_start = proto_it + proto_end.length();

		auto path_it = std::find(host_start, url_str.end(), '/');
		std::string host_and_port_str = {host_start, path_it};
		std::string path = {path_it, url_str.end()};
		if (path.empty()) path = "/";

		std::string host;
		int port = 0; // 0 means default port for protocol

		auto port_separator_it = std::find(host_and_port_str.begin(), host_and_port_str.end(), ':');
		if (port_separator_it != host_and_port_str.end()) {
			host = {host_and_port_str.begin(), port_separator_it};
			std::string port_str = {port_separator_it + 1, host_and_port_str.end()};
			try {
				port = std::stoi(port_str);
			} catch (const std::exception& e) {
				throw DF0_MAKE_ERROR("Invalid port in URL: " + url_str, errors::program_logic{});
			}
		} else {
			host = host_and_port_str;
		}
		return {protocol, host, port, path};
	};

	auto parsed_url = parse_url(m_url);

	if (parsed_url.protocol != "https" && parsed_url.protocol != "http")
		throw DF0_MAKE_ERROR("Unsupported protocol", parsed_url.protocol, errors::program_logic{});

	http::detail::http_client client{
		parsed_url.host,
		parsed_url.port == 0
			? (parsed_url.protocol == "https" ? 443 : 80)
			: parsed_url.port,
		parsed_url.protocol == "https",
		m_ssl_verify_peer
	};

	if (!m_oauth2_bearer_token.empty())
		client.set_oauth2_bearer_token(m_oauth2_bearer_token);

	std::stringstream data_stream;
	data_stream << in_stream->rdbuf();
	std::string body_str = data_stream.str();
	
	std::optional<http::detail::http_result> res;

	if (m_form)
	{
		std::vector<http::detail::multipart_item> items;
		for (auto f : *m_form)
			items.push_back({f.first, f.second, "", ""});

		std::optional<file_extension> extension = data.file_extension();
		std::string content_type = "application/octet-stream";
		if (!extension)
		{
			if (auto mt = data.highest_confidence_mime_type())
			{
				extension = content_type::by_file_extension::to_extension(*mt);
				content_type = mt->v;
			}
		}

		std::filesystem::path file_name_path =
			!extension
				? m_default_file_name.v
				: std::filesystem::path{std::string{"file"} + extension->string()};

		items.push_back({m_pipe_field_name, body_str, file_name_path.string(), content_type});

		res = client.post_multipart(parsed_url.path, std::move(items));
	}
	else
	{
		std::string content_type = "application/octet-stream";
		if (auto mt = data.highest_confidence_mime_type())
			content_type = mt->v;

		res = client.post(parsed_url.path, body_str, content_type);
	}

	if (!res)
		throw DF0_MAKE_ERROR("HTTP request failed", errors::network_failure{});

	DF0_THROW_IF(
		res->status < 200 || res->status > 299,
		"Server returned an error status code",
		res->status,
		res->body);

	return emit_message(data_source{
		seekable_stream_ptr{
			std::make_shared<std::stringstream>(std::move(res->body))
		}
	});
}
catch (const std::exception&)
{
	std::throw_with_nested(DF0_MAKE_ERROR(m_url));
}

extern template class DF0_HTTP_EXPORT post<df0::audit::null_auditor>;
extern template class DF0_HTTP_EXPORT post<df0::audit::json_stream_auditor>;

} // namespace http
} // namespace df0

#endif //DF0_HTTP_POST_H
