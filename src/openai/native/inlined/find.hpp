/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_NATIVE_INLINED_FIND_HPP
#define DF0_OPENAI_NATIVE_INLINED_FIND_HPP

#include "chat.hpp"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/scope.hpp"
#include "../../../named.h"
#include <concepts>

namespace df0::openai::native::inlined
{

using df0::openai::model;
using df0::openai::image_detail;

template<typename auditor_type = audit::null_auditor>
class DF0_OPENAI_EXPORT find
    : public pipeline::transformer_element<find<auditor_type>>,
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
	find(
		const std::string& what,
		const std::string& api_key,
		model model = model::gpt_5,
		float temperature = 0.0f,
		image_detail image_detail = image_detail::automatic)
		: find(what, api_key, model, temperature, image_detail,
		       audit::auditor_ref<stateless_auditor_type>{})
	{}

	explicit find(
		const std::string& what,
		const std::string& api_key,
		model model,
		float temperature,
		image_detail image_detail,
		audit::auditor_ref<auditor_type> auditor);
};

// Deduction guide for CTAD
find(const std::string&, const std::string&, model, float, image_detail) -> find<audit::null_auditor>;

template<typename auditor_type>
find<auditor_type>::find(
	const std::string& what,
	const std::string& api_key,
	model model,
	float temperature,
	image_detail image_detail,
	audit::auditor_ref<auditor_type> auditor)
	: chat<auditor_type>(
		"Your task is to find all occurrences of \"" + what + "\" in the provided text or image.\n\n"
		"1. On the first line, write only the total count of occurrences found. If none are found, write 0.\n"
		"2. On each subsequent line, provide a brief, one-sentence description of where each occurrence is located. For example: 'A red car is parked near the building on the left.' or 'The word \"processing\" appears in the first paragraph.'\n\n"
		"Do not describe the entire image or text. Focus only on the location of what you were asked to find.",
		api_key, model, temperature, image_detail, auditor)
{
	audit::scope audit_scope{this->auditor(), [&]{
		return
			"what"_v = what,
			"model"_v = model,
			"temperature"_v = temperature,
			"image_detail"_v = image_detail;
	}};
}

extern template class DF0_OPENAI_EXPORT find<df0::audit::null_auditor>;

} // namespace df0::openai::native::inlined

#endif //DF0_OPENAI_NATIVE_INLINED_FIND_HPP
