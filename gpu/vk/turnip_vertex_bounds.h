// SPDX-License-Identifier: GPL-3.0-or-later
// Turnip: fold the end test of a global load in a vertex shader's storage buffer table.
// Do this on the driver's copy so prepared and freshly translated modules use the same path.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace turnip_vertex_bounds {
enum : uint32_t {
    EntryPoint = 15, TypeBool = 20, TypeInt = 21, Function = 54, FunctionParameter = 55,
    LogicalOr = 166, LogicalAnd = 167, Select = 169, IEqual = 170, UGreaterThanEqual = 174, ULessThan = 176,
};
constexpr uint32_t inst(uint32_t op, uint32_t size) { return (size << 16) | op; }

// DefineGlobalMemoryFunctions emits these six instructions in sequence. Check the operands too:
// a = min(bound, declared); end = bare ? bound : a; base <= addr; addr < end.
// The base check stays. The last comparison becomes addr < bound && (bare || addr < declared).
// Keep the original SSA definitions for any other users. The driver drops dead selects.
inline bool match(const uint32_t* p, uint32_t u64, uint32_t boolean, uint32_t addr) {
    const auto *cap = p+5, *bare = cap+6, *end = bare+5, *lower = end+6, *upper = lower+5;
    return p[0] == inst(ULessThan,5) && p[1] == boolean &&
           cap[0] == inst(Select,6) && cap[1] == u64 && cap[3] == p[2] && cap[4] == p[3] && cap[5] == p[4] &&
           bare[0] == inst(IEqual,5) && bare[1] == boolean &&
           end[0] == inst(Select,6) && end[1] == u64 && end[3] == bare[2] && end[4] == p[3] && end[5] == cap[2] &&
           lower[0] == inst(UGreaterThanEqual,5) && lower[1] == boolean && lower[3] == addr &&
           upper[0] == inst(ULessThan,5) && upper[1] == boolean && upper[3] == addr && upper[4] == end[2];
}

// Only the contiguous, single-piece table lookup from DefineGlobalMemoryFunctions.
// The declared end and size must already be available before querying the descriptor.
inline bool single_piece(const uint32_t* q, uint32_t u64) {
    const auto *length = q+5, *shift = q+10, *wide = q+15, *sum = q+19, *p = q+24;
    return q[-9] == inst(113,4) && q[-8] == u64 && q[-6] == p[14] &&
           q[-5] == inst(128,5) && q[-4] == u64 && q[-3] == p[4] && q[-1] == q[-7] &&
           q[0] == inst(65,5) && length[0] == inst(68,5) && length[3] == q[2] && !length[4] &&
           shift[0] == inst(196,5) && shift[3] == length[2] &&
           wide[0] == inst(113,4) && wide[1] == u64 && wide[3] == shift[2] &&
           sum[0] == inst(128,5) && sum[1] == u64 && sum[2] == p[3] &&
           sum[3] == p[26] && sum[4] == wide[2];
}

inline unsigned patch(const uint32_t* w, size_t n, std::vector<uint32_t>& out,
                      bool defer_length = false, unsigned* deferred = nullptr) {
    if (!w || n < 5 || w[0] != 0x07230203u) return 0;
    uint32_t next = w[3], u64 = 0, boolean = 0, addr = 0;
    bool vertex = false;
    uint32_t label = 0;
    size_t block = 0;
    unsigned skipped = 0;
    size_t copied = 0;
    unsigned count = 0;
    for (size_t i = 5; i < n;) {
        const auto* p = w+i;
        const size_t size = p[0] >> 16;
        if (!size || size > n-i) return 0;
        if ((p[0] & 65535) == EntryPoint) {
            if (size < 4 || p[1] != 0) return 0;
            vertex = true;
        }
        if (p[0] == inst(TypeInt,4) && p[2] == 64 && p[3] == 0) u64 = p[1];
        if (p[0] == inst(TypeBool,2)) boolean = p[1];
        if (p[0] == inst(Function,5)) addr = label = 0;
        if (p[0] == inst(248,2)) {
            label = p[1];
            block = i+2;
        }
        if (p[0] == inst(FunctionParameter,3) && p[1] == u64) addr = p[2];
        if (addr && vertex && n-i >= 32 && match(p,u64,boolean,addr)) {
            if (next > 0x3fffffu-3) return 0;
            const auto *bare = p+11, *upper = p+27;
            if (!count) out.clear();
            if (defer_length && label && i >= block+33 && i >= copied+24 && single_piece(p-24,u64)) {
                if (next > 0x3fffffu-6) return 0;
                // Skip OpArrayLength unless base <= address and the declared size allows it.
                // A zero size means a bare pointer. Only the binding limits those reads.
                const uint32_t query = next+3, merge = next+4, fits = next+5;
                const auto* lower = p+22;
                out.insert(out.end(),w+copied,p-24);
                out.insert(out.end(),bare,bare+5);
                out.insert(out.end(),lower,upper);
                out.insert(out.end(),{
                    inst(ULessThan,5), boolean, next, addr, p[4],
                    inst(LogicalOr,5), boolean, next+1, bare[2], next,
                    inst(LogicalAnd,5), boolean, next+2, lower[2], next+1,
                    inst(247,3), merge, 0,
                    inst(250,4), next+2, query, merge,
                    inst(248,2), query,
                });
                out.insert(out.end(),p-24,bare);
                out.insert(out.end(),bare+5,lower);
                out.insert(out.end(),{
                    inst(ULessThan,5), boolean, fits, addr, p[3],
                    inst(249,2), merge,
                    inst(248,2), merge,
                    inst(245,7), boolean, upper[2], next+2, label, fits, query,
                });
                label = merge;
                next += 6;
                ++skipped;
                ++count;
                copied = i += 32;
                continue;
            }
            out.insert(out.end(),w+copied,upper);
            out.insert(out.end(),{
                inst(ULessThan,5), boolean, next, addr, p[3],
                inst(ULessThan,5), boolean, next+1, addr, p[4],
                inst(LogicalOr,5), boolean, next+2, bare[2], next+1,
                inst(LogicalAnd,5), boolean, upper[2], next, next+2,
            });
            next += 3;
            ++count;
            copied = i += 32;
        } else {
            i += size;
        }
    }
    if (count) {
        out.insert(out.end(),w+copied,w+n);
        out[3] = next;
    }
    if (deferred) *deferred = skipped;
    return count;
}
} // namespace turnip_vertex_bounds
