/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_JSON_VALUE_HPP
#define DF0_JSON_VALUE_HPP

#include "boost_json/outlined/value.hpp"

namespace df0::json
{

using object = boost_json::outlined::object;
using array = boost_json::outlined::array;
using value = boost_json::outlined::value;

using boost_json::outlined::parse;
using boost_json::outlined::serialize;

} // namespace df0::json

#endif // DF0_JSON_VALUE_HPP
