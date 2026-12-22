// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <spirv/unified1/spirv.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

namespace turnip_vertex_uniform {
using Word = uint32_t;
using Words = std::vector<Word>;
constexpr Word op(Word code, Word size) { return code | (size << 16); }

// On the driver copy only. Reuse plain uniform reads in the same basic block.
// Keep the result ID so that downstream references and decorations stay valid.
inline unsigned patch(const Words& src, Words& out) {
    if (&src == &out || src.size() < 5 || src[0] != SpvMagicNumber ||
        !src[3] || src[3] > 0x3fffff) return 0;
    bool vertex = false, physical = false;
    size_t functions = 0;
    for (size_t i = 5; i < src.size();) {
        const Word* p = src.data()+i;
        const Word length = p[0] >> 16;
        if (!length || length > src.size()-i) return 0;
        switch (p[0] & 65535) {
        case SpvOpEntryPoint:
            if (vertex || length < 4 || p[1] != SpvExecutionModelVertex) return 0;
            vertex = true;
            break;
        case SpvOpDecorate:
        case SpvOpMemberDecorate: {
            unsigned k = (p[0] & 65535) == SpvOpDecorate ? 2 : 3;
            if (length <= k || p[k] == SpvDecorationBufferBlock || p[k] == SpvDecorationVolatile ||
                p[k] == SpvDecorationCoherent || p[k] == SpvDecorationAliased) return 0;
            break;
        }
        case SpvOpFunction: if (!functions) functions = i; break;
        case SpvOpConvertUToPtr: physical = true; break;
        default: break;
        }
        i += length;
    }
    if (!vertex || !physical || !functions) return 0;
    // A literal collision in the use count can only prevent a removal.
    Words uses(src[3]);
    for (Word x : src) if (x < uses.size()) ++uses[x];
    std::vector<bool> uniform(src[3]), constant(src[3]);
    for (size_t i = 5; i < functions; i += src[i] >> 16) {
        const Word* p = src.data()+i;
        if (p[0] == op(SpvOpVariable,4) && p[2] < src[3] && p[3] == SpvStorageClassUniform)
            uniform[p[2]] = true;
        if (p[0] == op(SpvOpConstant,4) && p[2] < src[3]) constant[p[2]] = true;
    }
    // Keep live ranges short. Reuse starts at the original load, not its last copy.
    constexpr size_t distance = 16;
    struct Read { Word id; size_t position; };
    std::map<std::array<Word,5>, Read> reads;
    size_t position = 0;
    unsigned removed = 0;
    size_t copied = 0;
    for (size_t i = functions; i < src.size(); i += src[i] >> 16) {
        const Word* p = src.data()+i;
        ++position;
        if (p[0] == op(SpvOpLabel,2)) reads.clear();
        // Direct Block member and constant element. No storage buffers, dynamic
        // indices, memory operands or pointers used outside the following load.
        if (src.size()-i < 10 || p[0] != op(SpvOpAccessChain,6) ||
            p[6] != op(SpvOpLoad,4) || p[9] != p[2] || p[2] >= src[3] || uses[p[2]] != 2 ||
            p[3] >= src[3] || !uniform[p[3]] || p[4] >= src[3] || !constant[p[4]] ||
            p[5] >= src[3] || !constant[p[5]]) continue;
        const std::array<Word,5> key{p[1],p[3],p[4],p[5],p[7]};
        auto& read = reads[key];
        if (!read.id || position - read.position > distance) {
            read = {p[8],position};
            continue;
        }
        if (!removed++) out.clear();
        out.insert(out.end(),src.begin()+copied,src.begin()+i);
        out.insert(out.end(),{op(SpvOpCopyObject,4),p[7],p[8],read.id});
        copied = i+10;
    }
    if (removed) out.insert(out.end(),src.begin()+copied,src.end());
    return removed;
}
} // namespace turnip_vertex_uniform
