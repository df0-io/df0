#ifndef DF0_OCR_PARSER_HPP
#define DF0_OCR_PARSER_HPP

#include "../audit/core.hpp"
#include "../ocr_parser.h"

namespace df0::ocr {
template<typename auditor_type = audit::null_auditor>
using parser = ::df0::ocr_parser<auditor_type>;
}

#endif
