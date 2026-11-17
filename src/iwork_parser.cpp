/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "iwork_parser.h"
#include "attributes.h"
#include "convert_chrono.h" // IWYU pragma: keep
#include "data_source.h"
#include "document_elements.h"
#include "error_tags.h"
#include <stack>
#include <stdlib.h>
#include <iostream>
#include "audit/auditor_ref.hpp"
#include "audit/entry.hpp"
#include "audit/scope.hpp"
#include "audit/with_auditor.hpp"
#include "named.h"
#include "serialization_message.h" // IWYU pragma: keep
#include "serialization_data_source.h" // IWYU pragma: keep
#include <stdio.h>
#include <sstream>
#include "scoped_stack_push.h"
#include "throw_if.h"
#include "zip_reader.h"
#include "entities.h"
#include <map>
#include "make_error.h"
#include <list>
#include <vector>
#include <cmath>

namespace df0
{

template class DF0_IWORK_EXPORT iwork_parser<df0::audit::null_auditor>;

} // namespace df0
