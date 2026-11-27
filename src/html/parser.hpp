#ifndef DF0_HTML_PARSER_HPP
#define DF0_HTML_PARSER_HPP

#include "../html_parser.h"

namespace df0::html
{

template<typename auditor_type = df0::audit::null_auditor>
using parser = ::df0::html_parser<auditor_type>;

} // namespace df0::html

#endif // DF0_HTML_PARSER_HPP
#ifndef DF0_HTML_PARSER_HPP
#define DF0_HTML_PARSER_HPP

#include "../audit/core.hpp"
#include "../html_parser.h"

namespace df0::html {
template<typename auditor_type = audit::null_auditor>
using parser = ::df0::html_parser<auditor_type>;
}

#endif
