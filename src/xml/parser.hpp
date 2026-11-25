#ifndef DF0_XML_PARSER_HPP
#define DF0_XML_PARSER_HPP

#include "../xml_parser.h"

namespace df0::xml
{

template<safety_policy safety_level = default_safety_level,
         typename auditor_type = df0::audit::null_auditor>
using parser = ::df0::xml_parser<safety_level, auditor_type>;

} // namespace df0::xml

#endif // DF0_XML_PARSER_HPP
