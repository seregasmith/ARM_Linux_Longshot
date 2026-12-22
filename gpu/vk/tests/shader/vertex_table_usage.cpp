// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "gpu/vk/vertex_table_usage.h"

TEST_CASE("Vertex table occupancy follows final buffer handles, including holes and the last slot") {
    struct Slot { uint64_t buffer, range; };
    Slot slots[16]{};
    for (auto& s : slots) s.range = UINT64_MAX;
    CHECK(vertex_table_usage::mask(slots, 16) == 0);
    slots[0] = {1, 16};
    slots[2] = {2, 64};
    slots[15] = {3, UINT64_MAX};
    CHECK(vertex_table_usage::mask(slots, 16) == 0x8005);
    for (auto& s : slots) s.buffer = 1;
    CHECK(vertex_table_usage::mask(slots, 16) == 0xffff);
}
