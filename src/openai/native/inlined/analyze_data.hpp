/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_NATIVE_INLINED_ANALYZE_DATA_HPP
#define DF0_OPENAI_NATIVE_INLINED_ANALYZE_DATA_HPP

#include "openai/model.hpp"
#include "openai/native/inlined/chat.hpp"
#include <concepts>
#include <string>
#include "audit/scope.hpp"
#include "named.h"
#include "serialization_enum.h" // IWYU pragma: keep

namespace df0::audit
{
class json_stream_auditor;
}

namespace df0::openai::native::inlined
{

template<typename auditor_type = audit::null_auditor>
class DF0_OPENAI_EXPORT analyze_data
    : public pipeline::transformer_element<analyze_data<auditor_type>>,
      public chat<auditor_type>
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
	analyze_data(
		const std::string& api_key,
		model model = model::gpt_5,
		float temperature = 0.0f,
		image_detail image_detail = image_detail::automatic)
		: analyze_data(api_key, model, temperature, image_detail,
		               audit::auditor_ref<stateless_auditor_type>{})
	{}

	explicit analyze_data(
		const std::string& api_key,
		model model,
		float temperature,
		image_detail image_detail,
		audit::auditor_ref<auditor_type> auditor);
};

// Deduction guide for CTAD
analyze_data(const std::string&, model, float, image_detail) -> analyze_data<audit::null_auditor>;

template<typename auditor_type>
analyze_data<auditor_type>::analyze_data(
	const std::string& api_key,
	model model,
	float temperature,
	image_detail image_detail,
	audit::auditor_ref<auditor_type> auditor)
	: chat<auditor_type>(
		"Your task is analyze data in every message and create a summary highlighting the most important insights, trends, key patterns, statistics, findings and other revelant information. Include conclusions that are usually made for type of data you will find in message.",
		api_key, model, temperature, image_detail, auditor)
{
	audit::scope audit_scope{this->auditor(), [&]{
		return
			"model"_v = model,
			"temperature"_v = temperature,
			"image_detail"_v = image_detail;
	}};
}

extern template class DF0_OPENAI_EXPORT analyze_data<df0::audit::null_auditor>;
extern template class DF0_OPENAI_EXPORT analyze_data<df0::audit::json_stream_auditor>;

} // namespace df0::openai::native::inlined

#endif // DF0_OPENAI_NATIVE_INLINED_ANALYZE_DATA_HPP
