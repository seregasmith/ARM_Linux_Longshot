// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "page_table_census.h"
#include "turnip_vertex_range.h"

namespace turnip_page_read {
using namespace turnip_vertex_range;

// The table allocation includes a read-only zero tail for a missed 4, 8 or 16 byte load.
// No page update reaches this tail. Keep the outer address, table and page-end guards.
constexpr uint64_t zero_offset = mkwvk::kPageTableEntries * sizeof(uint64_t);
constexpr unsigned padding = 16;

// Match only the final guest_lookup in DefineGlobalMemoryFunctions' read helper.
// The original hit returns a physical load and the miss returns a null constant.
inline bool matches(const Word* p, Word u64, const Words& zeros, const Words& uses, const Words& widths) {
    const auto physical = [&](const Word* a, Word address, Word alignment) {
        return a[0] == op(SpvOpConvertUToPtr,4) && a[3] == address &&
               a[4] == op(SpvOpAccessChain,5) && a[7] == a[2] && a[8] < zeros.size() && zeros[a[8]] &&
               a[9] == op(SpvOpLoad,6) && a[12] == a[6] &&
               a[13] == SpvMemoryAccessAlignedMask && a[14] == alignment;
    };
    return p[0] == op(SpvOpIAdd,5) && p[1] == u64 && physical(p+5,p[2],8) && p[15] == u64 &&
           p[20] == op(SpvOpINotEqual,5) && p[23] == p[16] && p[24] < zeros.size() && zeros[p[24]] == u64 &&
           p[25] == op(SpvOpSelectionMerge,3) && p[26] == p[57] && p[28] == op(SpvOpBranchConditional,4) &&
           p[29] == p[22] && p[30] == p[33] && p[31] == p[57] && p[32] == op(SpvOpLabel,2) &&
           p[34] == op(SpvOpIAdd,5) && p[35] == u64 && p[37] == p[16] && physical(p+39,p[36],4) &&
           p[49] < widths.size() && widths[p[49]] && widths[p[49]] <= padding &&
           p[54] == op(SpvOpReturnValue,2) && p[55] == p[50] && p[56] == op(SpvOpLabel,2) &&
           p[58] == op(SpvOpBranch,2) && p[59] == p[61] && p[60] == op(SpvOpLabel,2) &&
           p[62] == op(SpvOpReturnValue,2) && p[63] < zeros.size() && zeros[p[63]] == p[49] &&
           p[64] == op(SpvOpFunctionEnd,1) && p[33] < uses.size() && uses[p[33]] == 2 &&
           p[57] < uses.size() && uses[p[57]] == 3;
}

inline unsigned patch(Words& words) {
    if (words.size() < 5 || words[0] != SpvMagicNumber || !words[3] || words[3] > 0x3fffff) return 0;
    Words zeros(words[3]), uses(words[3]), widths(words[3]);
    Word u64 = 0, next = words[3];
    size_t functions = 0;
    bool vertex = false;
    for (size_t i = 5; i < words.size();) {
        Word* p = words.data()+i;
        const Word len = p[0] >> 16;
        if (!len || len > words.size()-i) return 0;
        if ((p[0] & 65535) == SpvOpEntryPoint) {
            if (vertex || len < 4 || p[1] != SpvExecutionModelVertex) return 0;
            vertex = true;
        }
        if (p[0] == op(SpvOpTypeInt,4) && p[2] == 64 && !p[3]) u64 = p[1];
        if (p[0] == op(SpvOpTypeInt,4) && p[2] == 32 && !p[3] && p[1] < widths.size()) widths[p[1]] = 4;
        if (p[0] == op(SpvOpTypeVector,4) && p[1] < widths.size() && p[2] < widths.size() &&
            widths[p[2]] == 4 && (p[3] == 2 || p[3] == 4)) widths[p[1]] = 4 * p[3];
        if ((p[0] == op(SpvOpConstantNull,3) || (p[0] == op(SpvOpConstant,4) && !p[3]) ||
             (p[0] == op(SpvOpConstant,5) && !p[3] && !p[4])) && p[2] < zeros.size()) zeros[p[2]] = p[1];
        if (!functions && p[0] == op(SpvOpFunction,5)) functions = i;
        i += len;
    }
    if (!vertex || !u64 || !functions) return 0;
    for (size_t i = functions; i < words.size(); ++i)
        if (words[i] < uses.size()) ++uses[words[i]];
    const Word tail = next++;
    Words out;
    unsigned count = 0;
    size_t copied = functions;
    for (size_t i = functions; words.size()-i >= 65; i += words[i] >> 16) {
        Word* p = words.data()+i;
        if (!matches(p,u64,zeros,uses,widths)) continue;
        if (next > 0x3fffff-2) return 0;
        if (!count++) {
            out.assign(words.begin(),words.begin()+functions);
            out.insert(out.end(),{op(SpvOpConstant,5),u64,tail,Word(zero_offset),Word(zero_offset>>32)});
        }
        const Word zero = next++, target = next++;
        out.insert(out.end(),words.data()+copied,p+25);
        out.insert(out.end(),p+34,p+39);
        out.insert(out.end(),{op(SpvOpIAdd,5),u64,zero,p[3],tail,
                              op(SpvOpSelect,6),u64,target,p[22],p[36],zero,
                              p[39],p[40],p[41],target});
        out.insert(out.end(),p+43,p+56);
        copied = i+60;
    }
    if (count) {
        out.insert(out.end(),words.data()+copied,words.data()+words.size());
        out[3] = next;
        words.swap(out);
    }
    return count;
}
} // namespace turnip_page_read
