// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <spirv/unified1/spirv.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace turnip_vertex_lifetime {
using Word = uint32_t;
using Words = std::vector<Word>;

// Only cross pure arithmetic and ordinary reads. Other instructions, including
// memory barriers, stores, unknown calls and changes of block, end the region.
inline bool movable(const Word* p, Word glsl) {
    const Word code = p[0] & 65535, n = p[0] >> 16;
    if (n < 3) return false;
    if ((code >= SpvOpConvertFToU && code <= SpvOpBitCount) ||
        (code >= SpvOpVectorExtractDynamic && code <= SpvOpTranspose)) return true;
    // GLSL.std.450 Modf and Frexp take an output pointer.
    if (code == SpvOpExtInst)
        return n >= 6 && glsl && p[3] == glsl && p[4] >= 1 && p[4] <= 81 && p[4] != 35 && p[4] != 51;
    if (code == SpvOpLoad) return n == 4 || (n == 6 && p[4] == SpvMemoryAccessAlignedMask);
    return code == SpvOpAccessChain || code == SpvOpInBoundsAccessChain || code == SpvOpArrayLength;
}

struct Module {
    Word entry = 0, glsl = 0;
    std::vector<bool> reader;
};

// Recognize Longshot's physical-memory readers. A helper that logs a miss,
// calls another function or performs an atomic operation cannot move.
inline bool inspect(const Words& src, Module& module) {
    if (src.size() < 5 || src[0] != SpvMagicNumber || !src[3] || src[3] > 0x3fffff) return false;
    std::vector<bool> u64(src[3]);
    module.reader.resize(src[3]);
    Word fn = 0, params = 0;
    bool safe = false, physical = false, returns = false;
    for (size_t i = 5; i < src.size();) {
        const Word* p = src.data() + i;
        const Word n = p[0] >> 16, code = p[0] & 65535;
        if (!n || n > src.size() - i) return false;
        if (code == SpvOpEntryPoint) {
            if (module.entry || n < 4 || p[1] != SpvExecutionModelVertex) return false;
            module.entry = p[2];
        }
        if (code == SpvOpExtInstImport && n == 6 && !std::memcmp(p + 2, "GLSL.std.450", 13)) module.glsl = p[1];
        if (code == SpvOpTypeInt && n == 4 && p[1] < src[3] && p[2] == 64 && !p[3]) u64[p[1]] = true;
        if (code == SpvOpDecorate || code == SpvOpMemberDecorate) {
            const Word k = code == SpvOpDecorate ? 2 : 3;
            if (n <= k || p[k] == SpvDecorationVolatile || p[k] == SpvDecorationCoherent) return false;
        }
        if (code == SpvOpFunction) {
            if (n != 5 || !p[2] || p[2] >= src[3] || fn) return false;
            fn = p[2];
            params = 0;
            safe = true;
            physical = returns = false;
        } else if (fn) {
            if (code == SpvOpFunctionEnd) {
                module.reader[fn] = safe && physical && returns && params == 1;
                fn = 0;
            } else if (code == SpvOpFunctionParameter) {
                ++params;
                safe &= n == 3 && p[1] < src[3] && u64[p[1]];
            } else if (code == SpvOpReturnValue) returns = true;
            else if (code == SpvOpConvertUToPtr) physical = true;
            else if (!movable(p, module.glsl) && code != SpvOpLabel && code != SpvOpBranch &&
                     code != SpvOpBranchConditional && code != SpvOpSelectionMerge && code != SpvOpPhi &&
                     code != SpvOpLoopMerge && code != SpvOpUnreachable) safe = false;
        }
        i += n;
    }
    return module.entry && !fn;
}

// Keep each read and its unpacking instructions together until the first
// consumer. A dependent address calculation is itself a consumer. Keep the
// original order when several pending results feed the same instruction.
inline unsigned patch(const Words& src, Words& dst, unsigned expected = 72) {
    Module module;
    if (&src == &dst || !inspect(src, module)) return 0;
    struct Read {
        std::vector<size_t> offsets;
        size_t start;
    };
    std::vector<Read> pending;
    Words owner(src[3], ~0u), out(src.begin(), src.begin() + 5), needed;
    out.reserve(src.size());
    unsigned delayed = 0, live = 0;
    size_t position = 0, emitted = 0;
    auto emit = [&](size_t i) {
        out.insert(out.end(), src.begin() + i, src.begin() + i + (src[i] >> 16));
        ++emitted;
    };
    auto flush = [&](Word id) {
        auto& read = pending[id];
        if (emitted > read.start) ++delayed;
        for (size_t i : read.offsets) emit(i);
        read.offsets.clear();
        --live;
    };
    bool entry = false;
    for (size_t i = 5; i < src.size(); i += src[i] >> 16, ++position) {
        const Word* p = src.data() + i;
        const Word n = p[0] >> 16, code = p[0] & 65535;
        if (code == SpvOpFunction) entry = p[2] == module.entry;
        if (code == SpvOpFunctionEnd) entry = false;
        const bool call = code == SpvOpFunctionCall && n == 5 && p[3] < src[3] && module.reader[p[3]];
        if (entry && (call || movable(p, module.glsl))) {
            if (p[2] >= src[3]) return 0;
            // Skip the result type, result ID and literal operands.
            Word end = n;
            if (code == SpvOpCompositeExtract || code == SpvOpLoad || code == SpvOpArrayLength) end = std::min(n, 4u);
            if (code == SpvOpCompositeInsert || code == SpvOpVectorShuffle) end = std::min(n, 5u);
            needed.clear();
            for (Word j = code == SpvOpExtInst ? 5 : 3; j < end; ++j) {
                if (p[j] >= src[3]) continue;
                const Word id = owner[p[j]];
                if (id < pending.size() && !pending[id].offsets.empty()) needed.push_back(id);
            }
            if (needed.size() == 1 && (code == SpvOpCompositeExtract || code == SpvOpBitcast || code == SpvOpCopyObject)) {
                owner[p[2]] = needed.front();
                pending[needed.front()].offsets.push_back(i);
                continue;
            }
            std::sort(needed.begin(), needed.end());
            needed.erase(std::unique(needed.begin(), needed.end()), needed.end());
            for (Word id : needed) flush(id);
            if (call) {
                if (pending.size() >= expected) return 0;
                owner[p[2]] = static_cast<Word>(pending.size());
                pending.push_back({{i}, position});
                ++live;
                continue;
            }
        } else if (live) {
            for (Word j = 0; j < pending.size(); ++j)
                if (!pending[j].offsets.empty()) flush(j);
        }
        emit(i);
    }
    if (live || out.size() != src.size() || pending.size() != expected || !delayed || out == src) return 0;
    dst.swap(out);
    return delayed;
}
} // namespace turnip_vertex_lifetime
