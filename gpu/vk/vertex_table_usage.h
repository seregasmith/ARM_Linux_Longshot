// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

namespace vertex_table_usage {
// A null descriptor can have range VK_WHOLE_SIZE. A non-null buffer can
// represent a bare pointer. Only the final handle determines occupancy.
template <class BufferInfo>
uint32_t mask(const BufferInfo* slots, unsigned count) {
    uint32_t bits = 0;
    for (unsigned i = 0; i < count; ++i)
        if (slots[i].buffer) bits |= uint32_t{1} << i;
    return bits;
}
} // namespace vertex_table_usage
