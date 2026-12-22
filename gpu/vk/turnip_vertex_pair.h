// SPDX-License-Identifier: GPL-3.0-or-later
// DefineGlobalMemoryFunctions reads each constant table entry as two adjacent uvec2s.
// Give Turnip one aligned uvec4 load. Leave the searches, descriptor lengths and all
// bounds calculations intact. Work on the driver copy, including prepared shaders.
#pragma once
#include <spirv/unified1/spirv.h>
#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

namespace turnip_vertex_pair {
using Word = uint32_t;
using Words = std::vector<Word>;
constexpr Word op(Word code, Word size) { return code | (size << 16); }

inline unsigned patch(const Word* w, size_t n, Words& out) {
    if (!w || n < 5 || w[0] != SpvMagicNumber || w[3] > 0x3fffff) return 0;
    Word next = w[3], u32 = 0, pair = 0, quad = 0, ptr = 0;
    size_t entry = 0, annotations = 0, functions = 0;
    std::map<Word, Word> constants, arrays, blocks, pointers, uniforms, bindings, sets;
    std::map<Word, bool> stride8, block, offset0;
    struct Site { size_t at; Word binding, index; };
    std::vector<Site> sites;
    for (size_t i = 5; i < n;) {
        const Word* p = w+i;
        const Word len = p[0] >> 16;
        if (!len || len > n-i) return 0;
        if ((p[0] & 65535) == SpvOpEntryPoint) {
            if (entry || len < 4 || p[1] != SpvExecutionModelVertex) return 0;
            entry = i;
        }
        if (p[0] == op(SpvOpTypeInt,4) && p[2] == 32 && !p[3]) u32 = p[1];
        if (p[0] == op(SpvOpTypeVector,4) && p[2] == u32) {
            if (p[3] == 2) pair = p[1];
            if (p[3] == 4) quad = p[1];
        }
        if (p[0] == op(SpvOpConstant,4) && p[1] == u32) constants[p[2]] = p[3];
        if (p[0] == op(SpvOpDecorate,3) && p[2] == SpvDecorationBlock) block[p[1]] = true;
        if (p[0] == op(SpvOpDecorate,4)) {
            if (!annotations) annotations = i;
            if (p[2] == SpvDecorationBinding) bindings[p[1]] = p[3];
            if (p[2] == SpvDecorationDescriptorSet) sets[p[1]] = p[3];
            if (p[2] == SpvDecorationArrayStride && p[3] == 8) stride8[p[1]] = true;
        }
        if (p[0] == op(SpvOpMemberDecorate,5) && !p[2] && p[3] == SpvDecorationOffset && !p[4])
            offset0[p[1]] = true;
        if (p[0] == op(SpvOpTypeArray,4) && p[2] == pair && stride8[p[1]] &&
            constants.count(p[3]) && constants[p[3]] == 8192) arrays[p[1]] = p[3];
        if (p[0] == op(SpvOpTypeStruct,3) && block[p[1]] && offset0[p[1]] && arrays.count(p[2]))
            blocks[p[1]] = p[2];
        if (p[0] == op(SpvOpTypePointer,4) && p[2] == SpvStorageClassUniform) {
            if (p[3] == quad) ptr = p[1];
            if (blocks.count(p[3])) pointers[p[1]] = p[3];
        }
        if (p[0] == op(SpvOpVariable,4) && p[3] == SpvStorageClassUniform && pointers.count(p[1]) &&
            sets.count(p[2]) && !sets[p[2]] && bindings.count(p[2])) uniforms[p[2]] = bindings[p[2]];
        if (!functions && p[0] == op(SpvOpFunction,5)) functions = i;
        // Two chains, load address, bitcast, align, load size, extract low word.
        if (functions && n-i >= 34 && p[0] == op(SpvOpAccessChain,6) && p[6] == p[0] &&
            p[3] == p[9] && uniforms.count(p[3]) && p[4] == p[10] && constants.count(p[4]) && !constants[p[4]] &&
            constants.count(p[5]) && constants.count(p[11]) && constants[p[5]] < 8192 && !(constants[p[5]] & 1) &&
            constants[p[11]] == constants[p[5]]+1 &&
            p[12] == op(SpvOpLoad,4) && p[13] == pair && p[15] == p[2] &&
            p[16] == op(SpvOpBitcast,4) && p[19] == p[14] && p[20] == op(SpvOpBitwiseAnd,5) &&
            p[25] == op(SpvOpLoad,4) && p[26] == pair && p[28] == p[8] &&
            p[29] == op(SpvOpCompositeExtract,5) && p[32] == p[27] && !p[33])
            sites.push_back({i, uniforms[p[3]], constants[p[5]]/2});
        i += len;
    }
    if (sites.empty() || !entry || !pair || !u32 || !(entry < annotations && annotations < functions)) return 0;
    Words decl, decor, interfaces;
    if (!quad) {
        quad = next++;
        decl.insert(decl.end(), {op(SpvOpTypeVector,4), quad, u32, 4});
    }
    if (!ptr) {
        ptr = next++;
        decl.insert(decl.end(), {op(SpvOpTypePointer,4), ptr, SpvStorageClassUniform, quad});
    }
    const Word length = next++, array = next++, structure = next++, type = next++;
    decl.insert(decl.end(), {op(SpvOpConstant,4), u32, length, 4096,
        op(SpvOpTypeArray,4), array, quad, length, op(SpvOpTypeStruct,3), structure, array,
        op(SpvOpTypePointer,4), type, SpvStorageClassUniform, structure});
    decor.insert(decor.end(), {op(SpvOpDecorate,4), array, SpvDecorationArrayStride, 16,
        op(SpvOpDecorate,3), structure, SpvDecorationBlock,
        op(SpvOpMemberDecorate,5), structure, 0, SpvDecorationOffset, 0});
    std::map<Word, Word> aliases, indices;
    for (auto s : sites) {
        if (!aliases.count(s.binding)) {
            const Word var = aliases[s.binding] = next++;
            decl.insert(decl.end(), {op(SpvOpVariable,4), type, var, SpvStorageClassUniform});
            decor.insert(decor.end(), {op(SpvOpDecorate,4), var, SpvDecorationDescriptorSet, 0,
                op(SpvOpDecorate,4), var, SpvDecorationBinding, s.binding});
            if (w[1] >= 0x10400) interfaces.push_back(var);
        }
        if (!indices.count(s.index)) {
            indices[s.index] = next++;
            decl.insert(decl.end(), {op(SpvOpConstant,4), u32, indices[s.index], s.index});
        }
    }
    const size_t after = entry + (w[entry] >> 16);
    if ((w[entry] >> 16) + interfaces.size() > 65535 || next + 2*sites.size() > 0x3fffff) return 0;
    out.assign(w, w+after);
    out[entry] += Word(interfaces.size()) << 16;
    out.insert(out.end(), interfaces.begin(), interfaces.end());
    out.insert(out.end(), w+after, w+annotations);
    out.insert(out.end(), decor.begin(), decor.end());
    out.insert(out.end(), w+annotations, w+functions);
    out.insert(out.end(), decl.begin(), decl.end());
    size_t copied = functions;
    for (auto s : sites) {
        const Word* p = w+s.at;
        // Keep both pointer definitions for any other uses. The driver can drop dead chains.
        out.insert(out.end(), w+copied, p+12);
        const Word address = next++, value = next++;
        out.insert(out.end(), {op(SpvOpAccessChain,6), ptr, address, aliases[s.binding], p[4], indices[s.index],
            op(SpvOpLoad,4), quad, value, address, op(SpvOpVectorShuffle,7), pair, p[14], value, value, 0, 1});
        out.insert(out.end(), p+16, p+25);
        out.insert(out.end(), {op(SpvOpVectorShuffle,7), pair, p[27], value, value, 2, 3});
        copied = s.at+29;
    }
    out.insert(out.end(), w+copied, w+n);
    out[3] = next;
    return unsigned(sites.size());
}
} // namespace turnip_vertex_pair
