/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_NATIVE_INLINED_CLASSIFY_HPP
#define DF0_OPENAI_NATIVE_INLINED_CLASSIFY_HPP

#include "chat.hpp"
#include <concepts>
#include <set>
#include <sstream>
#include <string>
#include "../../../audit/scope.hpp"
#include "../../../named.h"
#include "../../../serialization_enum.h" // IWYU pragma: keep

namespace df0::openai::native::inlined
{

using df0::openai::model;
using df0::openai::image_detail;

namespace detail::classify
{
inline std::string join(const std::set<std::string>& values)
{
    std::ostringstream result;
    bool first = true;
    for (const auto& value : values)
    {
        if (!first)
            result << ", ";
        first = false;
        result << value;
    }
    return result.str();
}
} // namespace detail::classify

template<typename auditor_type = audit::null_auditor>
class DF0_OPENAI_EXPORT classify
    : public pipeline::transformer_element<classify<auditor_type>>,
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
	classify(
		const std::set<std::string>& categories,
		const std::string& api_key,
		model model = model::gpt_5,
		float temperature = 0,
		image_detail image_detail = image_detail::automatic)
		: classify(categories, api_key, model, temperature, image_detail,
		           audit::auditor_ref<stateless_auditor_type>{})
	{}

	explicit classify(
		const std::set<std::string>& categories,
		const std::string& api_key,
		model model,
		float temperature,
		image_detail image_detail,
		audit::auditor_ref<auditor_type> auditor);
};

// Deduction guide for CTAD
classify(const std::set<std::string>&, const std::string&, model, float, image_detail) -> classify<audit::null_auditor>;

template<typename auditor_type>
classify<auditor_type>::classify(
	const std::set<std::string>& categories,
	const std::string& api_key,
	model model,
	float temperature,
	image_detail image_detail,
	audit::auditor_ref<auditor_type> auditor)
	: chat<auditor_type>(
		"Your task is to classify every message to one of the following categories: " + detail::classify::join(categories)
			+ ". Answer with the category name only, exactly as it was written.",
		api_key, model, temperature, image_detail, auditor)
{
	audit::scope audit_scope{this->auditor(), [&]{
		return
			"categories"_v = categories,
			"model"_v = model,
			"temperature"_v = temperature,
			"image_detail"_v = image_detail;
	}};
}

extern template class DF0_OPENAI_EXPORT classify<df0::audit::null_auditor>;

} // namespace df0::openai::native::inlined

#endif //DF0_OPENAI_NATIVE_INLINED_CLASSIFY_HPP
