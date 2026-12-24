/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENROUTER_NATIVE_INLINED_CLASSIFY_HPP
#define DF0_OPENROUTER_NATIVE_INLINED_CLASSIFY_HPP

#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/scope.hpp"
#include "../../../named.h"
#include "chat.hpp"
#include <set>
#include <sstream>
#include <string>

namespace df0::openrouter::native::inlined {

using df0::openrouter::image_detail;

namespace detail::classify {
inline std::string join(const std::set<std::string> &values) {
  std::ostringstream result;
  bool first = true;
  for (const auto &value : values) {
    if (!first)
      result << ", ";
    first = false;
    result << value;
  }
  return result.str();
}
} // namespace detail::classify

template <typename auditor_type = audit::null_auditor>
class classify : public pipeline::transformer_element<classify<auditor_type>>,
                 public chat<auditor_type> {
public:
  template <audit::stateless_auditor stateless_auditor_type = auditor_type>
  classify(const std::set<std::string> &categories, const std::string &api_key,
           const std::string &model = default_model, float temperature = 0.0f,
           image_detail image_detail = image_detail::automatic)
      : classify(categories, api_key, model, temperature, image_detail,
                 audit::auditor_ref<stateless_auditor_type>{}) {}

  explicit classify(const std::set<std::string> &categories,
                    const std::string &api_key, const std::string &model,
                    float temperature, image_detail image_detail,
                    audit::auditor_ref<auditor_type> auditor);
};

// Deduction guide for CTAD
classify(const std::set<std::string> &, const std::string &,
         const std::string &, float,
         image_detail) -> classify<audit::null_auditor>;

template <typename auditor_type>
classify<auditor_type>::classify(const std::set<std::string> &categories,
                                 const std::string &api_key,
                                 const std::string &model, float temperature,
                                 image_detail image_detail,
                                 audit::auditor_ref<auditor_type> auditor)
    : chat<auditor_type>("Your task is to classify every message to one of the "
                         "following categories: " +
                             detail::classify::join(categories) +
                             ". Answer with the category name only, exactly as "
                             "it was written.",
                         api_key, model, temperature, image_detail, auditor) {
  audit::scope audit_scope{this->auditor(), [&] {
                             return "categories"_v = categories,
                                    "model"_v = model,
                                    "temperature"_v = temperature,
                                    "image_detail"_v = image_detail;
                           }};
}

} // namespace df0::openrouter::native::inlined

#endif // DF0_OPENROUTER_NATIVE_INLINED_CLASSIFY_HPP
