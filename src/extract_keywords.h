/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_EXTRACT_KEYWORDS_H
#define DF0_OPENAI_EXTRACT_KEYWORDS_H

#include "chat.h"
#include "audit/auditor_ref.hpp"
#include "audit/scope.hpp"
#include "named.h"
#include <concepts>

namespace df0
{
namespace openai
{

template<typename auditor_type = audit::null_auditor>
class DF0_OPENAI_EXPORT extract_keywords
    : public pipeline::transformer_element<extract_keywords<auditor_type>>,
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
	extract_keywords(
		unsigned int max_keywords,
		const std::string& api_key,
		model model = model::gpt_5,
		float temperature = 0.0f,
		image_detail image_detail = image_detail::automatic)
		: extract_keywords(max_keywords, api_key, model, temperature, image_detail,
		                   audit::auditor_ref<stateless_auditor_type>{})
	{}

	explicit extract_keywords(
		unsigned int max_keywords,
		const std::string& api_key,
		model model,
		float temperature,
		image_detail image_detail,
		audit::auditor_ref<auditor_type> auditor);
};

// Deduction guide for CTAD
extract_keywords(unsigned int, const std::string&, model, float, image_detail) -> extract_keywords<audit::null_auditor>;

template<typename auditor_type>
extract_keywords<auditor_type>::extract_keywords(
	unsigned int max_keywords,
	const std::string& api_key,
	model model,
	float temperature,
	image_detail image_detail,
	audit::auditor_ref<auditor_type> auditor)
	: chat<auditor_type>(
		"Your task is to identify and extract " +
			std::to_string(max_keywords) +
			" most important keywords or key phrases from every message. The goal is to capture the most relevant and significant terms within the text.",
		api_key, model, temperature, image_detail, auditor)
{
	audit::scope audit_scope{this->auditor(), [&]{
		return
			"max_keywords"_v = max_keywords,
			"model"_v = model,
			"temperature"_v = temperature,
			"image_detail"_v = image_detail;
	}};
}

extern template class DF0_OPENAI_EXPORT extract_keywords<df0::audit::null_auditor>;

} // namespace openai
} // namespace df0

#endif //DF0_OPENAI_EXTRACT_KEYWORDS_H
