// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "gpu/vk/turnip_vertex_pair.h"

namespace {
using namespace turnip_vertex_pair;

// One 64 KiB bank, two reads of an entry. Use nonzero indices and a nonzero binding.
Words module(Word first = 6, Word second = 7) {
    return {
        SpvMagicNumber, 0x10400, 0, 25, 0,
        op(SpvOpCapability,2), SpvCapabilityShader,
        op(SpvOpCapability,2), SpvCapabilityInt64,
        op(SpvOpMemoryModel,3), SpvAddressingModelLogical, SpvMemoryModelGLSL450,
        op(SpvOpEntryPoint,6), SpvExecutionModelVertex, 1, 0x6e69616d, 0, 2,
        op(SpvOpDecorate,4), 2, SpvDecorationBinding, 13,
        op(SpvOpDecorate,4), 2, SpvDecorationDescriptorSet, 0,
        op(SpvOpDecorate,4), 3, SpvDecorationArrayStride, 8,
        op(SpvOpDecorate,3), 4, SpvDecorationBlock,
        op(SpvOpMemberDecorate,5), 4, 0, SpvDecorationOffset, 0,
        op(SpvOpTypeVoid,2), 5, op(SpvOpTypeFunction,3), 6, 5,
        op(SpvOpTypeInt,4), 7, 32, 0, op(SpvOpTypeInt,4), 8, 64, 0,
        op(SpvOpTypeVector,4), 9, 7, 2,
        op(SpvOpConstant,4), 7, 10, 8192, op(SpvOpConstant,4), 7, 11, 0,
        op(SpvOpConstant,4), 7, 12, first, op(SpvOpConstant,4), 7, 13, second,
        op(SpvOpConstant,5), 8, 14, 0xfffffff0, 0xffffffff,
        op(SpvOpTypeArray,4), 3, 9, 10, op(SpvOpTypeStruct,3), 4, 3,
        op(SpvOpTypePointer,4), 15, SpvStorageClassUniform, 4,
        op(SpvOpTypePointer,4), 16, SpvStorageClassUniform, 9,
        op(SpvOpVariable,4), 15, 2, SpvStorageClassUniform,
        op(SpvOpFunction,5), 5, 1, 0, 6, op(SpvOpLabel,2), 17,
        op(SpvOpAccessChain,6), 16, 18, 2, 11, 12,
        op(SpvOpAccessChain,6), 16, 19, 2, 11, 13,
        op(SpvOpLoad,4), 9, 20, 18, op(SpvOpBitcast,4), 8, 21, 20,
        op(SpvOpBitwiseAnd,5), 8, 22, 21, 14,
        op(SpvOpLoad,4), 9, 23, 19, op(SpvOpCompositeExtract,5), 7, 24, 23, 0,
        op(SpvOpReturn,1), op(SpvOpFunctionEnd,1)
    };
}

TEST_CASE("Turnip reads the same four words of the same uniform binding") {
    for (Word first : {0, 6, 8190}) {
        auto src = module(first, first+1);
        Words dst;
        REQUIRE(patch(src.data(), src.size(), dst) == 1);
        Word binding = 0, index = 0, address = 0, loaded = 0;
        unsigned reads = 0, halves = 0;
        for (size_t i = 5; i < dst.size();) {
            const Word* p = dst.data()+i;
            REQUIRE((p[0] >> 16) > 0);
            REQUIRE((p[0] >> 16) <= dst.size()-i);
            if (p[0] == op(SpvOpDecorate,4) && p[2] == SpvDecorationBinding && p[1] >= src[3]) {
                CHECK(p[3] == 13);
                binding = p[1];
            }
            if (p[0] == op(SpvOpConstant,4) && p[3] == first/2 && p[2] >= src[3]) index = p[2];
            if (p[0] == op(SpvOpAccessChain,6) && p[3] == binding && p[5] == index) address = p[2];
            if (p[0] == op(SpvOpLoad,4)) {
                ++reads;
                REQUIRE(address != 0);
                CHECK(p[3] == address);
                loaded = p[2];
            }
            if (p[0] == op(SpvOpVectorShuffle,7)) {
                REQUIRE(loaded != 0);
                CHECK(p[2] == (halves ? 23u : 20u));
                CHECK(p[3] == loaded);
                CHECK(p[4] == loaded);
                CHECK(p[5] == halves*2);
                CHECK(p[6] == halves*2+1);
                ++halves;
            }
            i += p[0] >> 16;
        }
        CHECK(reads == 1);
        CHECK(halves == 2);
    }
}

TEST_CASE("Turnip skips unaligned, nonadjacent or unknown table entries") {
    Words dst;
    for (auto src : {module(1,2), module(2,4), module(8192,8193), module(4,3)})
        CHECK(patch(src.data(), src.size(), dst) == 0);
    auto src = module();
    for (size_t i = 5; i < src.size(); i += src[i] >> 16) {
        auto changed = src;
        switch (src[i] & 65535) {
        case SpvOpEntryPoint: changed[i+1] = SpvExecutionModelFragment; break;
        case SpvOpDecorate: changed[i+3] += 1; break;
        case SpvOpLoad: changed[i+3] = 0; break;
        default: continue;
        }
        if (src[i] == op(SpvOpDecorate,4) && src[i+2] == SpvDecorationBinding) continue;
        CHECK(patch(changed.data(), changed.size(), dst) == 0);
    }
    src.back() = 0;
    CHECK(patch(src.data(), src.size(), dst) == 0);
}
} // namespace
