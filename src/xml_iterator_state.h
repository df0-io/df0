/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XML_ITERATOR_STATE_H
#define DF0_XML_ITERATOR_STATE_H

namespace df0::xml
{

/**
 * @brief Non-owning traversal state shared between XML views over one reader.
 *
 * The reader owns this state by value. Views retain only a non-owning pointer
 * to the reader and access the flag through it, avoiding heap-backed shared
 * state in the hot path.
 */
struct iterator_state
{
	/**
	 * @brief True when the underlying reader has been advanced one step ahead.
	 *
	 * Used by nested views to leave the reader positioned on the closing node
	 * so an outer iterator's next `++` does not advance the reader again.
	 */
	bool m_node_ahead_flag = false;
};

}

#endif
