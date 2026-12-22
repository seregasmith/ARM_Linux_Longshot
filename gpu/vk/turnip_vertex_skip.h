// SPDX-License-Identifier: GPL-3.0-or-later
// Skip groups of empty storage buffers in vertex global memory loads.
#pragma once
#include "turnip_vertex_range.h"
#include "turnip_short_pipeline.h"

namespace turnip_vertex_skip {
using turnip_vertex_range::Word;
using turnip_vertex_range::Words;
using turnip_vertex_range::op;

constexpr size_t entries = 4;
constexpr size_t stride = 142; // One unsegmented lookup including the miss label
constexpr size_t descriptor = 43; // AccessChain and ArrayLength
constexpr size_t group = entries * stride;

struct Types {
    Word u32 = 0, u64 = 0, boolean = 0, zero = 0;
    Words masks, storage, constants;
};

// Only move length queries with a global buffer array and a constant subscript.
// When length is zero, bound == base. The selected end is at most bound,
// even for a bare pointer. No address can be both >= base and < end.
inline bool load_entry(const Word* p, const Types& t) {
    turnip_vertex_range::Site site{};
    const Word *chain = p + descriptor, *merge = p + 104, *hit = merge + 7, *miss = p + stride - 2;
    return p[0] == op(SpvOpAccessChain,6) && p[6] == op(SpvOpAccessChain,6) &&
           p[12] == op(SpvOpLoad,4) && p[16] == op(SpvOpBitcast,4) &&
           turnip_vertex_range::match(p+20,t.u64,t.u32,t.boolean,t.masks,site) &&
           chain[3] < t.storage.size() && t.storage[chain[3]] &&
           chain[4] < t.constants.size() && (t.storage[chain[3]] & t.constants[chain[4]]) && chain[6] == t.u32 &&
           merge[0] == op(SpvOpSelectionMerge,3) && merge[3] == op(SpvOpBranchConditional,4) &&
           merge[4] == site.result && merge[5] == hit[1] && merge[6] == miss[1] && merge[1] == miss[1] &&
           hit[0] == op(SpvOpLabel,2) && hit[2] == op(SpvOpISub,5) && hit[7] == op(SpvOpUConvert,4) &&
           hit[11] == op(SpvOpShiftRightLogical,5) && hit[16] == op(SpvOpAccessChain,7) &&
           hit[23] == op(SpvOpLoad,4) && hit[27] == op(SpvOpReturnValue,2) && miss[0] == op(SpvOpLabel,2);
}

inline bool local_results(const Word* p, const std::vector<size_t>& last, size_t end, size_t span) {
    for (size_t i = 0; i < span; i += p[i] >> 16) {
        const auto code = p[i] & 65535;
        if (code == SpvOpSelectionMerge || code == SpvOpBranchConditional || code == SpvOpReturnValue) continue;
        Word id = p[i + (code == SpvOpLabel ? 1 : 2)];
        if (id >= last.size() || last[id] >= end) return false;
    }
    return true;
}

// With an empty binding mask, remove the matched checks on the host.
// Without one, emit the separate four-length guard experiment.
inline unsigned rewrite(const Word* w, size_t n, Words& out, uint64_t empty_bindings, SparseTable sparse = {}) {
    const bool shorten = empty_bindings || sparse.slots;
    const size_t span = sparse.slots ? stride : group;
    if (!w || n < 5 + span || w[0] != SpvMagicNumber || !w[3] || w[3] > 0x3fffff) return 0;
    Types t;
    Words decorations;
    bool vertex = false;
    size_t functions = 0;
    for (size_t i = 5; i < n;) {
        const Word* p = w+i;
        const Word len = p[0] >> 16;
        if (!len || len > n-i) return 0;
        if ((p[0] & 65535) == SpvOpEntryPoint) {
            if (vertex || len < 4 || p[1] != SpvExecutionModelVertex) return 0;
            vertex = true;
            if (shorten) decorations.resize(w[3]);
            t.masks.resize(w[3]);
            t.storage.resize(w[3]);
            t.constants.resize(w[3]);
        }
        if (vertex && !functions) {
            if (shorten && p[0] == op(SpvOpDecorate,4) && p[1] < w[3]) {
                if (p[2] == SpvDecorationDescriptorSet && p[3] == 0) decorations[p[1]] |= 1;
                if (p[2] == SpvDecorationBinding && p[3] < 64) {
                    const Word slots = (empty_bindings & (uint64_t{1} << p[3])) ? 0xffffu :
                                       p[3] == sparse.binding ? sparse.slots : 0u;
                    decorations[p[1]] |= slots << 1;
                }
            }
            if (p[0] == op(SpvOpTypeInt,4) && !p[3]) {
                if (p[2] == 32) t.u32 = p[1];
                if (p[2] == 64) t.u64 = p[1];
            }
            if (p[0] == op(SpvOpTypeBool,2)) t.boolean = p[1];
            if (p[0] == op(SpvOpConstant,5) && p[1] == t.u64 && p[4] == UINT32_MAX && p[2] < w[3])
                t.masks[p[2]] = 1;
            if (p[0] == op(SpvOpConstant,4) && p[2] < w[3]) {
                t.constants[p[2]] = !shorten ? 1u : p[3] < 16 ? 1u << p[3] : 0u;
                if (p[1] == t.u32 && !p[3]) t.zero = p[2];
            }
            if (p[0] == op(SpvOpVariable,4) && p[3] == SpvStorageClassStorageBuffer && p[2] < w[3])
                t.storage[p[2]] = !shorten ? 1u : (decorations[p[2]] & 1u) ? decorations[p[2]] >> 1 : 0u;
            if (p[0] == op(SpvOpFunction,5)) functions = i;
        }
        i += len;
    }
    if (!functions || !t.zero || !t.u64 || !t.boolean) return 0;
    // Include literals in the last-use check. A collision only rejects a group.
    std::vector<size_t> last(w[3]);
    for (size_t i = functions; i < n; ++i)
        if (w[i] < w[3]) last[w[i]] = i;
    size_t copied = 0;
    Word next = w[3];
    unsigned count = 0;
    for (size_t i = functions; n-i > span+2; i += w[i] >> 16) {
        if (w[i] != op(SpvOpLabel,2)) continue;
        const Word* p = w+i+2;
        size_t k = 0;
        while (k < span && load_entry(p+k,t)) k += stride;
        if (k != span || (p[span] & 65535) == SpvOpPhi || !local_results(p,last,i+2+span,span)) continue;
        if (!shorten && next > 0x3fffff-6) break;
        if (!count) out.clear();
        out.insert(out.end(),w+copied,p);
        if (shorten) {
            // The original miss label has no remaining users. Continue in the
            // preceding block, preserving all later searches and the miss path.
            count += unsigned(span / stride);
            copied = i+2+span;
            i += span-2;
            continue;
        }
        Word any = 0;
        for (size_t j = 0; j < group; j += stride) {
            const Word* chain = p+j+descriptor;
            out.insert(out.end(),chain,chain+10);
            const Word length = chain[7];
            if (!j) any = length;
            else {
                out.insert(out.end(),{op(SpvOpBitwiseOr,5),t.u32,next,any,length});
                any = next++;
            }
        }
        const Word live = next++, enter = next++, merge = next++;
        out.insert(out.end(),{op(SpvOpINotEqual,5),t.boolean,live,any,t.zero,
                             op(SpvOpSelectionMerge,3),merge,0,
                             op(SpvOpBranchConditional,4),live,enter,merge,op(SpvOpLabel,2),enter});
        for (size_t j = 0; j < group; j += stride) {
            out.insert(out.end(),p+j,p+j+descriptor);
            out.insert(out.end(),p+j+descriptor+10,p+j+stride);
        }
        out.insert(out.end(),{op(SpvOpBranch,2),merge,op(SpvOpLabel,2),merge});
        count += entries;
        copied = i+2+group;
        i += group-2; // The loop step advances from the last return to the miss label.
    }
    if (!count) return 0;
    out.insert(out.end(),w+copied,w+n);
    out[3] = next;
    return count;
}

inline unsigned patch(const Word* w, size_t n, Words& out) {
    return rewrite(w,n,out,0);
}

inline unsigned shorten(const Word* w, size_t n, Words& out, uint64_t empty_bindings, SparseTable sparse = {}) {
    return empty_bindings || sparse.slots ? rewrite(w,n,out,empty_bindings,sparse) : 0;
}
} // namespace turnip_vertex_skip
