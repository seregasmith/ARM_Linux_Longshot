// SPDX-License-Identifier: GPL-3.0-or-later
// Turnip Adreno 830. Replace the two address comparisons of a vertex table lookup
// with one offset comparison. Only the driver copy changes, never the stored module.
#pragma once
#include <spirv/unified1/spirv.h>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace turnip_vertex_range {
using Word = uint32_t;
using Words = std::vector<Word>;
constexpr Word op(Word code, Word size) { return code | (size << 16); }
constexpr uint64_t high = uint64_t{1} << 63;

// DefineGlobalMemoryFunctions, one unsegmented entry. Both lengths are zero-extended
// uint32_t. The aligned base is at most UINT32_MAX below the original address.
// Thus (end - base) modulo 2^64 is less than 2^33, even when either end wraps:
// the selected end is always one of the two sums. A wrap is exactly a transition
// from bit 63 set in base to bit 63 clear in end. Force a miss in that case.
// Otherwise an address below base already subtracts to a value >= end - base.
struct Site {
    size_t at;
    Word base, end, address, result;
};

inline bool match(const Word* p, Word u64, Word u32, Word boolean, const Words& masks, Site& s) {
    const auto *size = p+14, *declared = size+4, *chain = declared+5, *length = chain+5;
    const auto *shift = length+5, *bytes = shift+5, *bound = bytes+4;
    const auto *less = bound+5, *cap = less+5, *bare = cap+6, *end = bare+5;
    const auto *lower = end+6, *upper = lower+5, *both = upper+5;
    if (p[0] != op(SpvOpBitwiseAnd,5) || p[1] != u64 || p[4] >= masks.size() || !masks[p[4]] ||
        p[5] != op(SpvOpLoad,4) || p[9] != op(SpvOpCompositeExtract,5) ||
        size[0] != op(SpvOpUConvert,4) || size[1] != u64 || size[3] != p[11] || p[10] != u32 ||
        declared[0] != op(SpvOpIAdd,5) || declared[1] != u64 || declared[3] != p[3] || declared[4] != size[2] ||
        chain[0] != op(SpvOpAccessChain,5) || length[0] != op(SpvOpArrayLength,5) || length[3] != chain[2] ||
        shift[0] != op(SpvOpShiftLeftLogical,5) || shift[1] != u32 || shift[3] != length[2] ||
        bytes[0] != op(SpvOpUConvert,4) || bytes[1] != u64 || bytes[3] != shift[2] ||
        bound[0] != op(SpvOpIAdd,5) || bound[1] != u64 || bound[3] != p[2] || bound[4] != bytes[2] ||
        less[0] != op(SpvOpULessThan,5) || less[3] != bound[2] || less[4] != declared[2] ||
        cap[0] != op(SpvOpSelect,6) || cap[3] != less[2] || cap[4] != bound[2] || cap[5] != declared[2] ||
        bare[0] != op(SpvOpIEqual,5) || bare[3] != size[3] ||
        end[0] != op(SpvOpSelect,6) || end[3] != bare[2] || end[4] != bound[2] || end[5] != cap[2] ||
        lower[0] != op(SpvOpUGreaterThanEqual,5) || lower[1] != boolean || lower[4] != p[2] ||
        upper[0] != op(SpvOpULessThan,5) || upper[1] != boolean || upper[3] != lower[3] || upper[4] != end[2] ||
        both[0] != op(SpvOpLogicalAnd,5) || both[1] != boolean || both[3] != lower[2] || both[4] != upper[2])
        return false;
    s.base = p[2];
    s.end = end[2];
    s.address = lower[3];
    s.result = both[2];
    return true;
}

inline unsigned patch(const Word* w, size_t n, Words& out) {
    constexpr size_t prefix = 69; // from the base mask through the final OpSelect
    if (!w || n < 5 || w[0] != SpvMagicNumber || !w[3] || w[3] > 0x3fffff) return 0;
    Word u32 = 0, u64 = 0, boolean = 0;
    bool vertex = false;
    size_t functions = 0;
    Words masks;
    std::vector<Site> sites;
    for (size_t i = 5; i < n;) {
        const Word* p = w+i;
        const Word len = p[0] >> 16;
        if (!len || len > n-i) return 0;
        if ((p[0] & 65535) == SpvOpEntryPoint) {
            if (vertex || len < 4 || p[1] != SpvExecutionModelVertex) return 0;
            vertex = true;
        }
        if (p[0] == op(SpvOpTypeInt,4) && !p[3]) {
            if (p[2] == 32) u32 = p[1];
            if (p[2] == 64) u64 = p[1];
        }
        if (p[0] == op(SpvOpTypeBool,2)) boolean = p[1];
        if (p[0] == op(SpvOpConstant,5) && p[1] == u64 && p[4] == UINT32_MAX && p[2] < w[3]) {
            if (masks.empty()) masks.resize(w[3]);
            masks[p[2]] = 1;
        }
        if (!functions && p[0] == op(SpvOpFunction,5)) functions = i;
        if (functions && vertex && u64 && u32 && boolean && n-i >= prefix+15 && p[0] == op(SpvOpBitwiseAnd,5)) {
            Site site{i+prefix, 0, 0, 0, 0};
            if (match(p,u64,u32,boolean,masks,site)) sites.push_back(site);
        }
        i += len;
    }
    if (sites.empty() || w[3]+1+6*sites.size() > 0x3fffff) return 0;
    // Keep comparisons with any other users. Counting literal words too can only
    // cause a conservative skip. Each id occurs in its definition and the AND.
    Words uses(w[3]);
    for (size_t i = 5; i < n; ++i)
        if (w[i] < w[3]) ++uses[w[i]];
    Word next = w[3], sign = next++;
    size_t copied = functions;
    unsigned count = 0;
    for (const Site& s : sites) {
        const Word *p = w+s.at;
        if (p[2] >= uses.size() || p[7] >= uses.size() || uses[p[2]] != 2 || uses[p[7]] != 2) continue;
        if (!count) {
            out.assign(w, w+functions);
            out.insert(out.end(), {op(SpvOpConstant,5), u64, sign, 0, Word(high >> 32)});
        }
        out.insert(out.end(), w+copied, p);
        const Word offset = next++, span = next++, inverted = next++, wrap = next++, flag = next++, guarded = next++;
        out.insert(out.end(), {
            op(SpvOpISub,5), u64, offset, s.address, s.base,
            op(SpvOpISub,5), u64, span, s.end, s.base,
            op(SpvOpNot,4), u64, inverted, s.end,
            op(SpvOpBitwiseAnd,5), u64, wrap, s.base, inverted,
            op(SpvOpBitwiseAnd,5), u64, flag, wrap, sign,
            op(SpvOpBitwiseOr,5), u64, guarded, offset, flag,
            op(SpvOpULessThan,5), boolean, s.result, guarded, span});
        copied = s.at+15;
        ++count;
    }
    if (!count) return 0;
    out.insert(out.end(), w+copied, w+n);
    out[3] = next;
    return count;
}
} // namespace turnip_vertex_range
