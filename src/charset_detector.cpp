/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "charset_detector.hpp"

#include <charsetdetect.h>

#include <string>

namespace df0
{

auto charset_detector::detect(std::string_view text) const -> std::optional<std::string>
{
    csd_t handle = csd_open();
    if (handle == (csd_t)-1)
        return std::nullopt;

    csd_consider(handle, text.data(), static_cast<int>(text.size()));
    const char* result = csd_close(handle);
    if (result == nullptr)
        return std::nullopt;

    return std::string{result};
}

} // namespace df0
