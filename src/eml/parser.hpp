#ifndef DF0_EML_PARSER_HPP
#define DF0_EML_PARSER_HPP

#include "../audit/core.hpp"
#include "../eml_parser.h"

namespace df0::eml {
template<typename auditor_type = audit::null_auditor>
using parser = ::df0::eml_parser<auditor_type>;
}

#endif
