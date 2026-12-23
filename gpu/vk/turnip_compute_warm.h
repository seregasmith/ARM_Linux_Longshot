// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <charconv>
#include <cstdint>
#include <string_view>

namespace turnip_compute {
// Keep the caller's order. Turnip grows the shared private buffer on demand.
// Validate both keys before taking either program out of the disk index.
template<class Load>
void prepare_pair(const char* hints, Load load) {
    if (!hints) return;
    const std::string_view text(hints);
    if (text.size() != 33 || text[16] != ',') return;
    uint64_t keys[2]{};
    for (int i = 0; i < 2; ++i) {
        const char* first = hints + 17 * i;
        const auto result = std::from_chars(first, first + 16, keys[i], 16);
        if (result.ec != std::errc{} || result.ptr != first + 16 || !keys[i]) return;
    }
    if (keys[0] == keys[1]) return;
    for (uint64_t key : keys) load(key);
}
} // namespace turnip_compute
