#ifndef DF0_IWORK_PARSER_HPP
#define DF0_IWORK_PARSER_HPP

#include "../iwork_parser.h"

namespace df0::iwork
{

template<typename auditor_type = df0::audit::null_auditor>
using parser = ::df0::iwork_parser<auditor_type>;

} // namespace df0::iwork

#endif // DF0_IWORK_PARSER_HPP
