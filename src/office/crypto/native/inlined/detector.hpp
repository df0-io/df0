/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OFFICE_CRYPTO_NATIVE_INLINED_DETECTOR_HPP
#define DF0_OFFICE_CRYPTO_NATIVE_INLINED_DETECTOR_HPP

#include "../../../../data_source.h"
#include "../../../../ole_storage.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace df0::office::crypto::native::inlined
{

class detector
{
public:
    static bool is_encrypted(const data_source& data)
    {
        ole_storage storage{data.span()};
        if (!storage.isValid())
            return false;

        std::vector<std::string> components;
        if (!storage.getStreamsAndStoragesList(components))
            return false;

        return std::find(
                   components.begin(),
                   components.end(),
                   "\006DataSpaces") != components.end();
    }
};

} // namespace df0::office::crypto::native::inlined

#endif
