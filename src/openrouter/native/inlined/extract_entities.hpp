/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENROUTER_NATIVE_INLINED_EXTRACT_ENTITIES_HPP
#define DF0_OPENROUTER_NATIVE_INLINED_EXTRACT_ENTITIES_HPP

#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/scope.hpp"
#include "../../../named.h"
#include "chat.hpp"
#include <string>

namespace df0::openrouter::native::inlined {

using df0::openrouter::image_detail;

template <typename auditor_type = audit::null_auditor>
class extract_entities
    : public pipeline::transformer_element<extract_entities<auditor_type>>,
      public chat<auditor_type> {
public:
  template <audit::stateless_auditor stateless_auditor_type = auditor_type>
  extract_entities(const std::string &api_key,
                   const std::string &model = default_model,
                   float temperature = 0.0f,
                   image_detail image_detail = image_detail::automatic)
      : extract_entities(api_key, model, temperature, image_detail,
                         audit::auditor_ref<stateless_auditor_type>{}) {}

  explicit extract_entities(const std::string &api_key,
                            const std::string &model, float temperature,
                            image_detail image_detail,
                            audit::auditor_ref<auditor_type> auditor);
};

// Deduction guide for CTAD
extract_entities(const std::string &, const std::string &, float,
                 image_detail) -> extract_entities<audit::null_auditor>;

template <typename auditor_type>
extract_entities<auditor_type>::extract_entities(
    const std::string &api_key, const std::string &model, float temperature,
    image_detail image_detail, audit::auditor_ref<auditor_type> auditor)
    : chat<auditor_type>(
          "Your task is to find all dates, timespans, addresses, companies and "
          "person names inside every message. Show it as formatted list.",
          api_key, model, temperature, image_detail, auditor) {
  audit::scope audit_scope{this->auditor(), [&] {
                             return "model"_v = model,
                                    "temperature"_v = temperature,
                                    "image_detail"_v = image_detail;
                           }};
}

} // namespace df0::openrouter::native::inlined

#endif // DF0_OPENROUTER_NATIVE_INLINED_EXTRACT_ENTITIES_HPP
