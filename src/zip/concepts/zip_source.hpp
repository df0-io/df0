/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_CONCEPTS_ZIP_SOURCE_HPP
#define DF0_ZIP_CONCEPTS_ZIP_SOURCE_HPP

#include "../../stream/concepts/contiguous_source.hpp"

namespace df0::zip::concepts
{

/**
 * @brief Random-access contiguous-region byte source for ZIP parsing.
 *
 * Reuses `df0::stream::concepts::contiguous_source` from
 * `[API-STREAM-SOURCE-TAXONOMY]` — a ZIP source is a contiguous
 * random-access byte source with the extra ZIP-specific guarantees
 * enforced by `df0::zip::native::inlined::archive`:
 *
 * - The span returned by `read()` remains valid only until the next
 *   call into the same source.
 * - For an in-bounds offset and a non-zero @p byte_count, `read()`
 *   returns exactly `min(byte_count, size() - offset)` bytes. Callers
 *   rely on this full-range contract for central-directory and entry
 *   reads.
 *
 * @note This concept is intentionally narrower than a general streaming
 *       byte source: sources that can only satisfy short reads from a
 *       small fixed internal buffer (e.g. a polling buffered stream)
 *       must not model it.
 *
 * @note Implementations may reorganize, cache, or invalidate their
 *       backing storage between calls. Never hold a previously returned
 *       span across another call into the same source.
 */
template<typename source_type>
concept zip_source =
    ::df0::stream::concepts::contiguous_source<source_type>;

} // namespace df0::zip::concepts

#endif // DF0_ZIP_CONCEPTS_ZIP_SOURCE_HPP
