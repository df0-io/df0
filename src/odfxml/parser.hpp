#ifndef DF0_ODFXML_PARSER_HPP
#define DF0_ODFXML_PARSER_HPP

#include "../odfxml_parser.h"

namespace df0::odfxml
{

template<safety_policy safety_level = default_safety_level,
         typename auditor_type = df0::audit::null_auditor>
using parser = ::df0::odfxml_parser<safety_level, auditor_type>;

} // namespace df0::odfxml

#endif // DF0_ODFXML_PARSER_HPP
