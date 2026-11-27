#ifndef DF0_PST_PARSER_HPP
#define DF0_PST_PARSER_HPP

#include "../audit/core.hpp"
#include "../pst_parser.h"

namespace df0::pst {
template<typename auditor_type = audit::null_auditor>
using parser = ::df0::pst_parser<auditor_type>;
}

#endif
