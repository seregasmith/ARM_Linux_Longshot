// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "gpu/vk/turnip_vertex_skip.h"
#include "turnip_vertex_fixture.h"
#include <algorithm>
#include <array>

namespace {
using namespace turnip_vertex_skip;
Words loads(unsigned count) {
    auto entry = turnip_vertex_fixture::lookup();
    Words src(entry.begin(),entry.begin()+25);
    src[3] = 1000;
    src.insert(src.end(),{op(SpvOpConstant,4),2,29,0,op(SpvOpVariable,4),17,19,SpvStorageClassStorageBuffer});
    for (unsigned j = 0; j < count; ++j)
        src.insert(src.end(),{op(SpvOpConstant,4),2,60+j,j});
    src.insert(src.end(),{op(SpvOpFunction,5),6,1,0,7,op(SpvOpLabel,2),58});
    for (unsigned j = 0; j < count; ++j) {
        const Word b = 100+j*64;
        src.insert(src.end(),{op(SpvOpAccessChain,6),17,b+40,50,29,60+j,
                              op(SpvOpAccessChain,6),17,b+13,50,29,60+j,
                              op(SpvOpLoad,4),11,b+41,b+40,op(SpvOpBitcast,4),3,b+8,b+41});
        for (size_t i = 30; i+1 < entry.size(); i += entry[i] >> 16) {
            src.insert(src.end(),{entry[i],entry[i+1],entry[i+2]+b});
            for (size_t k = 3; k < (entry[i] >> 16); ++k) {
                Word v = entry[i+k];
                if (v == 20) v = 60+j;
                else if (v >= 8 && v != 9 && v != 19 && v != 23 && v != 29) v += b;
                src.push_back(v);
            }
        }
        src.insert(src.end(),{op(SpvOpSelectionMerge,3),b+43,0,op(SpvOpBranchConditional,4),b+33,b+42,b+43,
            op(SpvOpLabel,2),b+42,op(SpvOpISub,5),3,b+44,9,b+10,op(SpvOpUConvert,4),2,b+45,b+44,
            op(SpvOpShiftRightLogical,5),2,b+46,b+45,23,op(SpvOpAccessChain,7),17,b+47,19,60+j,29,b+46,
            op(SpvOpLoad,4),2,b+48,b+47,op(SpvOpReturnValue,2),b+48,op(SpvOpLabel,2),b+43});
    }
    src.insert(src.end(),{op(SpvOpReturnValue,2),29,op(SpvOpFunctionEnd,1)});
    return src;
}

TEST_CASE("Only four empty descriptors skip a group, including bare pointers") {
    const auto src = loads(4);
    Words dst;
    REQUIRE(patch(src.data(),src.size(),dst) == 4);
    REQUIRE(dst[3] == 1006);
    for (unsigned mask = 0; mask < 16; ++mask) {
        std::array<Word,1006> v{};
        unsigned lengths = 0;
        for (size_t i = 5; i < dst.size(); i += dst[i] >> 16) {
            const Word* p = dst.data()+i;
            if (p[0] == op(SpvOpArrayLength,5)) {
                REQUIRE(lengths < 4);
                CHECK(p[2] == 121+64*lengths);
                v[p[2]] = (mask & (1u << lengths)) ? 0x80000000u : 0;
                ++lengths;
            }
            if (p[0] == op(SpvOpBitwiseOr,5)) v[p[2]] = v[p[3]] | v[p[4]];
            if (p[0] == op(SpvOpINotEqual,5)) v[p[2]] = v[p[3]] != v[p[4]];
            if (p[0] == op(SpvOpBranchConditional,4)) {
                REQUIRE(lengths == 4);
                CHECK(v[p[1]] == Word(mask != 0));
                CHECK(p[2] == p[5]);
                CHECK(p[3] == dst[dst.size()-4]);
                break;
            }
        }
    }
    CHECK(std::count(dst.begin(),dst.end(),op(SpvOpArrayLength,5)) == 4);
    CHECK(std::count(dst.begin(),dst.end(),op(SpvOpUGreaterThanEqual,5)) == 4);
}

TEST_CASE("Keep tails, dynamic indices, nonvertex modules and values used after a group") {
    Words dst;
    for (unsigned count : {3,4,5,8,9}) {
        auto src = loads(count);
        CHECK(patch(src.data(),src.size(),dst) == count/4*4);
    }
    auto src = loads(4);
    CHECK(patch(src.data(),src.size()-3,dst) == 0);
    src[6] = SpvExecutionModelFragment;
    CHECK(patch(src.data(),src.size(),dst) == 0);
    src[6] = SpvExecutionModelVertex;
    src[src.size()-2] = 114;
    CHECK(patch(src.data(),src.size(),dst) == 0);
    src[src.size()-2] = 29;
    src[src.size()-3-group+descriptor+4] = 9;
    CHECK(patch(src.data(),src.size(),dst) == 0);
}

TEST_CASE("Short vertex variant removes only proven empty set-zero table loads") {
    auto src = loads(16);
    src[3] = 1500;
    src.insert(src.begin()+10, {op(SpvOpDecorate,4),19,SpvDecorationDescriptorSet,0,
                                op(SpvOpDecorate,4),19,SpvDecorationBinding,7});
    Words dst;
    constexpr uint64_t empty = 1ull << 7;
    CHECK(shorten(src.data(),src.size(),dst,0) == 0);
    CHECK(shorten(src.data(),src.size(),dst,1ull << 8) == 0);
    REQUIRE(shorten(src.data(),src.size(),dst,empty) == 16);
    auto expected = src;
    expected.erase(expected.end()-3-16*stride,expected.end()-3);
    CHECK(dst == expected); // The original miss return is intact.
    src[13] = 1;
    CHECK(shorten(src.data(),src.size(),dst,empty) == 0);
    src[13] = 0;
    src[6] = SpvExecutionModelFragment;
    CHECK(shorten(src.data(),src.size(),dst,empty) == 0);
}

TEST_CASE("Keep an unproved group and any lookup with a later user") {
    auto src = loads(8);
    src.insert(src.begin()+10, {op(SpvOpDecorate,4),19,SpvDecorationDescriptorSet,0,
                                op(SpvOpDecorate,4),19,SpvDecorationBinding,7});
    Words dst;
    const auto first = src.size()-3-2*group;
    src[first+3*stride+descriptor+4] = 9; // dynamic subscript
    REQUIRE(shorten(src.data(),src.size(),dst,1ull << 7) == 4);
    CHECK(std::equal(src.begin(),src.begin()+first+group,dst.begin()));
    src[src.size()-2] = 114+4*64; // value from the second group
    CHECK(shorten(src.data(),src.size(),dst,1ull << 7) == 0);
}
} // namespace
