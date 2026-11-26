/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "odfxml/native/inlined/parser.hpp"

namespace df0::odfxml::native::inlined
{

template class parser<strict, df0::audit::null_auditor>;
template class parser<relaxed, df0::audit::null_auditor>;

} // namespace df0::odfxml::native::inlined
/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "odfxml/native/inlined/parser.hpp"

namespace df0::odfxml::native::inlined
{

template class DF0_ODF_OOXML_EXPORT parser<strict, df0::audit::null_auditor>;
template class DF0_ODF_OOXML_EXPORT parser<relaxed, df0::audit::null_auditor>;

} // namespace df0::odfxml::native::inlined
