// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "turnip_vertex_fixture.h"
#include <algorithm>
#include <array>
#include <random>

namespace {
using namespace turnip_vertex_range;

using turnip_vertex_fixture::lookup;

// Interpret the emitted instructions after the unchanged selection of the end.
bool hit(const Words& code, uint64_t base, uint64_t end, uint64_t addr) {
    std::array<uint64_t, 107> v{};
    v[10] = base;
    v[30] = end;
    v[9] = addr;
    for (size_t i = 5; i < code.size(); i += code[i] >> 16) {
        const auto* p = code.data()+i;
        if (p[0] == op(SpvOpConstant,5)) v[p[2]] = (uint64_t(p[4]) << 32) | p[3];
        if (p[0] == op(SpvOpISub,5)) v[p[2]] = v[p[3]] - v[p[4]];
        if (p[0] == op(SpvOpNot,4)) v[p[2]] = ~v[p[3]];
        if (p[0] == op(SpvOpBitwiseAnd,5) && p[2] >= 100) v[p[2]] = v[p[3]] & v[p[4]];
        if (p[0] == op(SpvOpBitwiseOr,5)) v[p[2]] = v[p[3]] | v[p[4]];
        if (p[0] == op(SpvOpULessThan,5) && p[2] == 33) return v[p[3]] < v[p[4]];
    }
    FAIL("missing offset comparison");
    return false;
}

TEST_CASE("Turnip vertex offset test agrees with both inclusive start and exclusive end") {
    const auto src = lookup();
    Words dst;
    REQUIRE(patch(src.data(),src.size(),dst) == 1);
    REQUIRE(dst[3] == 107);
    CHECK(std::count(dst.begin(),dst.end(),op(SpvOpUGreaterThanEqual,5)) == 0);
    CHECK(std::count(dst.begin(),dst.end(),op(SpvOpULessThan,5)) == 2); // cap and hit
    const auto check = [&](uint64_t raw, uint64_t mask, uint32_t size, uint32_t length) {
        const uint64_t base = raw & mask, bound = base + length;
        const uint64_t end = size ? std::min(raw + size, bound) : bound;
        for (auto addr : {base-1,base,base+1,raw,end-1,end,end+1,uint64_t{0},UINT64_MAX})
            CHECK(hit(dst,base,end,addr) == (base <= addr && addr < end));
    };
    for (uint64_t a : {uint64_t{0}, high-1, high, UINT64_MAX-15, UINT64_MAX})
        for (uint32_t size : {0u, 1u, 16u, UINT32_MAX})
            for (uint32_t length : {0u, 1u, 16u, UINT32_MAX})
                check(a,~uint64_t{15},size,length);
    std::mt19937_64 random(830);
    for (unsigned i = 0; i < 4096; ++i)
        check(random(), random() | (UINT64_MAX << 32), uint32_t(random()), uint32_t(random()));
}

TEST_CASE("Turnip leaves other stages, shared predicates and unproved bounds alone") {
    Words dst;
    auto src = lookup();
    src.insert(src.end()-1, {op(SpvOpLogicalNot,4), 4, 34, 31});
    CHECK(patch(src.data(),src.size(),dst) == 0);
    src = lookup();
    // A literal with the same value as a predicate id also makes the conservative
    // use count skip the site. No instruction reads an id removed by the patch.
    src[src.size()-9] = 32;
    src[src.size()-2] = 32;
    CHECK(patch(src.data(),src.size(),dst) == 0);
    src = lookup();
    for (size_t n = 0; n < src.size()-1; ++n)
        CHECK(patch(src.data(),n,dst) == 0);
    for (size_t i = 5; i < src.size(); i += src[i] >> 16) {
        auto other = src;
        switch (src[i] & 65535) {
        case SpvOpEntryPoint: other[i+1] = SpvExecutionModelFragment; break;
        case SpvOpConstant: other[i+4] = 0; break;
        case SpvOpUConvert: other[i+3] = 40; break;
        case SpvOpIAdd: other[i+3] = 41; break;
        case SpvOpSelect: other[i+5] = 42; break;
        case SpvOpULessThan: other[i+4] = 43; break;
        default: continue;
        }
        CHECK(patch(other.data(),other.size(),dst) == 0);
    }
    src.back() = 0;
    CHECK(patch(src.data(),src.size(),dst) == 0);
}
} // namespace
