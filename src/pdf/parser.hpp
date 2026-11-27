#ifndef DF0_PDF_PARSER_HPP
#define DF0_PDF_PARSER_HPP

#include "../pdf_parser.h"

namespace df0::pdf
{

template<typename auditor_type = df0::audit::null_auditor>
using parser = ::df0::pdf_parser<auditor_type>;

} // namespace df0::pdf

#endif // DF0_PDF_PARSER_HPP
#ifndef DF0_PDF_PARSER_HPP
#define DF0_PDF_PARSER_HPP

#include "../audit/core.hpp"
#include "../pdf_parser.h"

namespace df0::pdf {
template<typename auditor_type = audit::null_auditor>
using parser = ::df0::pdf_parser<auditor_type>;
}

#endif
