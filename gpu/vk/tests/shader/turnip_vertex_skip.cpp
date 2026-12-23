// SPDX-License-Identifier: GPL-3.0-or-later
#include "check.h"
#include "gpu/vk/turnip_vertex_uniform.h"
#include "gpu/vk/turnip_vertex_lifetime.h"
#include "gpu/vk/turnip_short_pipeline.h"
#include "gpu/vk/turnip_short_warm.h"
#include <string>
#include "gpu/vk/turnip_page_read.h"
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

TEST_CASE("A draw can skip only searches proved empty for the published pipeline") {
    turnip_vertex_skip::ShortPipeline<unsigned> variant;
    unsigned requests = 0;
    auto queue = [&] { ++requests; };
    CHECK(variant.select(0, queue) == 0);
    CHECK(requests == 0);
    CHECK(variant.select(5, queue) == 0);
    CHECK(variant.select(5, queue) == 0);
    CHECK(variant.select(7, queue) == 0);
    CHECK(requests == 1);
    variant.ready.store(42, std::memory_order_release);
    for (unsigned empty = 0; empty < 8; ++empty)
        CHECK(variant.select(empty, queue) == ((empty & 5) == 5 ? 42u : 0u));
    CHECK(requests == 1);
}

TEST_CASE("A sparse table only loses searches for its null constant slots") {
    auto src = loads(16);
    src[3] = 1500;
    src.insert(src.begin()+10, {op(SpvOpDecorate,4),19,SpvDecorationDescriptorSet,0,
                                op(SpvOpDecorate,4),19,SpvDecorationBinding,7});
    const auto first = src.size()-3-16*stride;
    Words dst;
    for (unsigned i = 0; i < 16; ++i) {
        const auto mask = uint16_t(1u << i);
        REQUIRE(shorten(src.data(),src.size(),dst,0,{mask,7}) == 1);
        auto expected = src;
        expected.erase(expected.begin()+first+i*stride,expected.begin()+first+(i+1)*stride);
        CHECK(dst == expected);
        REQUIRE(shorten(src.data(),src.size(),dst,0,{uint16_t(~mask),7}) == 15);
        CHECK(std::equal(src.begin()+first+i*stride,src.begin()+first+(i+1)*stride,dst.begin()+first));
    }
    CHECK(shorten(src.data(),src.size(),dst,0,{0x5555,6}) == 0);
    src[first+descriptor+4] = 9;
    CHECK(shorten(src.data(),src.size(),dst,0,{1,7}) == 0);
}

TEST_CASE("A new or moved live slot blocks reuse of a sparse pipeline") {
    ShortPipeline<unsigned> variant;
    unsigned builds = 0;
    auto queue = [&] { ++builds; };
    CHECK(variant.select(0,queue,{0xfffe,4}) == 0);
    variant.ready.store(11);
    CHECK(variant.select(0,queue,{0xfffe,4}) == 11);
    CHECK(variant.select(0,queue,{0xfffd,4}) == 0);
    CHECK(variant.select(0,queue,{0xfffc,4}) == 0);
    CHECK(variant.select(0,queue,{0xfffe,3}) == 0);
    CHECK(variant.select(1ull<<4,queue) == 11);
    CHECK(variant.select(0,queue) == 0);
    CHECK(builds == 1);
}

TEST_CASE("Only a guarded physical read with a zero miss uses the page table tail") {
    const Words src{
        SpvMagicNumber,0x10400,0,500,0, op(SpvOpEntryPoint,5),SpvExecutionModelVertex,1,0,0,
        op(SpvOpTypeInt,4),2,32,0, op(SpvOpTypeInt,4),3,64,0, op(SpvOpTypeBool,2),4,
        op(SpvOpConstant,4),2,10,0, op(SpvOpConstant,5),3,11,0,0,
        op(SpvOpTypeVector,4),12,2,4, op(SpvOpConstantNull,3),12,13,
        op(SpvOpFunction,5),12,1,0,7, op(SpvOpLabel,2),100,
        op(SpvOpIAdd,5),3,101,70,71, op(SpvOpConvertUToPtr,4),30,102,101,
        op(SpvOpAccessChain,5),31,103,102,10, op(SpvOpLoad,6),3,104,103,SpvMemoryAccessAlignedMask,8,
        op(SpvOpINotEqual,5),4,105,104,11, op(SpvOpSelectionMerge,3),106,0,
        op(SpvOpBranchConditional,4),105,107,106, op(SpvOpLabel,2),107,
        op(SpvOpIAdd,5),3,108,104,72, op(SpvOpConvertUToPtr,4),32,109,108,
        op(SpvOpAccessChain,5),33,110,109,10, op(SpvOpLoad,6),12,111,110,SpvMemoryAccessAlignedMask,4,
        op(SpvOpReturnValue,2),111, op(SpvOpLabel,2),106, op(SpvOpBranch,2),112,
        op(SpvOpLabel,2),112, op(SpvOpReturnValue,2),13, op(SpvOpFunctionEnd,1)};
    auto words = src;
    REQUIRE(turnip_page_read::patch(words) == 1);
    CHECK(words[3] == 503);
    CHECK(std::count(words.begin(),words.end(),op(SpvOpBranchConditional,4)) == 0);
    const Words target{op(SpvOpIAdd,5),3,501,70,500,op(SpvOpSelect,6),3,502,105,108,501,
                       op(SpvOpConvertUToPtr,4),32,109,502};
    CHECK(std::search(words.begin(),words.end(),target.begin(),target.end()) != words.end());
    CHECK(turnip_page_read::patch(words) == 0);
    for (size_t field : {13,19,23,29,37,47,53,55,59,63}) {
        auto wrong = src;
        wrong[src.size()-65+field] = 99;
        CHECK(turnip_page_read::patch(wrong) == 0);
    }
}

TEST_CASE("Turnip lifetime selections require the matching early pipeline count") {
    using turnip_vertex_lifetime::valid_selection;
    CHECK(valid_selection(3, 7));
    CHECK(valid_selection(5, 9));
    CHECK_FALSE(valid_selection(3, 9));
    CHECK_FALSE(valid_selection(5, 7));
    CHECK_FALSE(valid_selection(4, 8));
    CHECK_FALSE(valid_selection(0, 0));
}

TEST_CASE("Delay vertex reads and their unpacking only as far as the first use") {
    using turnip_vertex_lifetime::patch;
    const Words prefix{SpvMagicNumber,0,0,200,0,
        op(SpvOpEntryPoint,5),SpvExecutionModelVertex,9,0,0,op(SpvOpTypeInt,4),2,64,0,
        op(SpvOpFunction,5),3,10,0,4,op(SpvOpFunctionParameter,3),2,11,op(SpvOpLabel,2),12,
        op(SpvOpConvertUToPtr,4),15,16,11,op(SpvOpLoad,4),3,17,16,op(SpvOpReturnValue,2),17,op(SpvOpFunctionEnd,1),
        op(SpvOpFunction,5),3,9,0,4,op(SpvOpLabel,2),13};
    const Words first{op(SpvOpFunctionCall,5),3,40,10,20,op(SpvOpBitcast,4),2,50,40};
    const Words address{op(SpvOpIAdd,5),2,42,24,26};
    const Words second{op(SpvOpFunctionCall,5),3,43,10,42};
    const Words consume{op(SpvOpIAdd,5),3,41,50,25};
    const Words end{op(SpvOpIAdd,5),3,44,41,43,op(SpvOpReturn,1),op(SpvOpFunctionEnd,1)};
    auto join = [&](std::initializer_list<Words> parts) {
        Words src = prefix;
        for (const auto& part : parts) src.insert(src.end(), part.begin(), part.end());
        return src;
    };
    auto src = join({first,address,second,consume,end});
    Words out;
    REQUIRE(patch(src, out, 2) == 2);
    CHECK(out == join({address,first,consume,second,end}));
    // The address for the second read can follow the first consumer.
    REQUIRE(patch(src, out, 2, true) == 2);
    CHECK(out == join({first,consume,address,second,end}));
    const Words base{op(SpvOpIAdd,5),2,75,24,26};
    const Words offset{op(SpvOpIAdd,5),2,42,75,26};
    const Words other{op(SpvOpIAdd,5),2,76,75,27};
    const Words fence{op(SpvOpMemoryBarrier,3),23,24};
    // Keep a shared base before its first non-address use. Do not duplicate it.
    REQUIRE(patch(join({first,base,offset,other,second,consume,end}), out, 2, true));
    CHECK(out == join({base,other,first,consume,offset,second,end}));
    // Do not move any part of an address across a barrier.
    REQUIRE(patch(join({first,base,fence,offset,second,consume,end}), out, 2, true));
    CHECK(out == join({base,first,fence,consume,offset,second,end}));
    // A literal component index is not a use of the address with the same ID.
    const Words extract{op(SpvOpCompositeExtract,5),3,77,30,42};
    REQUIRE(patch(join({first,base,offset,extract,second,consume,end}), out, 2, true));
    CHECK(out == join({extract,first,consume,base,offset,second,end}));
    CHECK_FALSE(patch(src, out)); // Different read count from the selected modules.
    // Short variants can reuse the original module buffer as the destination.
    // Leave that buffer intact on a read-count mismatch.
    Words cached = prefix;
    for (Word count : {71u, 72u, 73u}) {
        Words reads = prefix;
        for (Word i = 0; i < count; ++i)
            reads.insert(reads.end(), {op(SpvOpFunctionCall,5),3,100+i,10,20});
        reads.insert(reads.end(), address.begin(), address.end());
        reads.insert(reads.end(), {op(SpvOpReturn,1),op(SpvOpFunctionEnd,1)});
        const Words before = cached;
        if (count == 72) {
            REQUIRE(patch(reads, cached, 72, true) == 72);
            CHECK(cached.size() == reads.size());
            CHECK(cached[prefix.size()] == op(SpvOpIAdd,5));
        } else {
            CHECK_FALSE(patch(reads, cached, 72, true));
            CHECK(cached == before);
        }
    }
    auto dependent = address;
    dependent[3] = 50;
    CHECK_FALSE(patch(join({first,dependent,consume,second,end}), out, 2));
    for (Word code : {SpvOpStore, SpvOpMemoryBarrier, SpvOpAtomicIAdd, SpvOpLabel, SpvOpBranch, SpvOpFunctionCall}) {
        Words boundary{op(code,4),3,90,25};
        CHECK_FALSE(patch(join({first,boundary,address,consume,second,end}), out, 2));
    }
    src[6] = SpvExecutionModelFragment;
    CHECK_FALSE(patch(src, out, 2));
    src[6] = SpvExecutionModelVertex;
    auto load = std::find(src.begin(), src.end(), op(SpvOpLoad,4));
    REQUIRE(load != src.end());
    *load = op(SpvOpStore,4);
    CHECK_FALSE(patch(src, out, 2));
}

TEST_CASE("Reuse only constant uniform reads in the same vertex block") {
    const Words prefix{SpvMagicNumber,0,0,200,0,
        op(SpvOpEntryPoint,5),SpvExecutionModelVertex,9,0,0,
        op(SpvOpVariable,4),1,10,SpvStorageClassUniform,
        op(SpvOpConstant,4),2,11,0,op(SpvOpConstant,4),2,12,1,
        op(SpvOpFunction,5),3,9,0,4,op(SpvOpLabel,2),13,
        op(SpvOpConvertUToPtr,4),14,15,16,
        op(SpvOpAccessChain,6),17,100,10,11,12,op(SpvOpLoad,4),18,101,100};
    const Words second{op(SpvOpAccessChain,6),17,102,10,11,12,op(SpvOpLoad,4),18,103,102};
    Words out;
    auto run = [&](Words src, Words tail) {
        src.insert(src.end(),tail.begin(),tail.end());
        return turnip_vertex_uniform::patch(src,out);
    };
    CHECK(run(prefix,second) == 1);
    CHECK(out.size() == prefix.size()+4);
    CHECK(out[prefix.size()] == op(SpvOpCopyObject,4));
    CHECK(out[out.size()-2] == 103);
    CHECK(out.back() == 101);
    auto src = prefix;
    src.insert(src.end(),{op(SpvOpLabel,2),22});
    CHECK(run(src,second) == 0);
    src = prefix;
    src.insert(src.end(),14,op(SpvOpNop,1));
    CHECK(run(src,second) == 1);
    src.push_back(op(SpvOpNop,1));
    CHECK(run(src,second) == 0);
    src = prefix;
    src[6] = SpvExecutionModelFragment;
    CHECK(run(src,second) == 0);
    src = prefix;
    src[13] = SpvStorageClassStorageBuffer;
    CHECK(run(src,second) == 0);
    src = prefix;
    src.insert(src.end(),{op(SpvOpDecorate,3),10,SpvDecorationVolatile});
    CHECK(run(src,second) == 0);
    auto tail = second;
    tail[5] = 11;
    CHECK(run(prefix,tail) == 0);
    tail[5] = 19;
    CHECK(run(prefix,tail) == 0);
    tail = second;
    tail[6] = op(SpvOpLoad,5);
    tail.push_back(SpvMemoryAccessVolatileMask);
    CHECK(run(prefix,tail) == 0);
    tail = second;
    tail.insert(tail.end(),{op(SpvOpLoad,4),18,104,102});
    CHECK(run(prefix,tail) == 0);
    tail.pop_back();
    CHECK(run(prefix,tail) == 0);
}

TEST_CASE("A warm short pipeline needs the exact program, state and live proof") {
    using namespace turnip_vertex_skip;
    WarmShort<unsigned> warm("0000000000000001:0000000000000002:0000000000000005,"
                             "0000000000000011:0000000000000012:8000000000000000");
    REQUIRE(warm.enabled());
    unsigned calls = 0;
    auto build = [&](uint64_t mask) {
        ++calls;
        CHECK(mask == 5);
        CHECK(warm.take(1, 2, 5) == 0);
        return 42u;
    };
    warm.prepare(2, 2, build);
    warm.prepare(1, 3, build);
    CHECK(calls == 0);
    warm.prepare(1, 2, build);
    warm.prepare(1, 2, build);
    CHECK(calls == 1);
    CHECK(warm.take(1, 2, 1) == 0);
    CHECK(warm.take(1, 2, 7) == 0);
    CHECK(warm.take(2, 2, 5) == 0);
    CHECK(warm.take(1, 3, 5) == 0);
    ShortPipeline<unsigned> entry;
    auto use = [&] { entry.ready.store(warm.take(1, 2, 5), std::memory_order_release); };
    CHECK(entry.select(5, use) == 0);
    CHECK(entry.select(5, use) == 42);
    CHECK(entry.select(1, use) == 0);
    CHECK(entry.select(7, use) == 42);
    CHECK(warm.take(1, 2, 5) == 0);
    warm.prepare(0x11, 0x12, [](uint64_t mask) {
        CHECK(mask == (uint64_t{1} << 63));
        return 0u;
    });
    CHECK(warm.take(0x11, 0x12, uint64_t{1} << 63) == 0);
}

TEST_CASE("Malformed warm hints disable preparation") {
    using Hints = turnip_vertex_skip::WarmShort<unsigned>;
    const std::string valid = "0123456789abcdef:0000000000000002:0000000000000005";
    CHECK(!Hints(nullptr).enabled());
    CHECK(!Hints("").enabled());
    CHECK(!Hints("1:2:5").enabled());
    CHECK(!Hints("0000000000000001:0000000000000002:0000000000000000").enabled());
    CHECK(!Hints("0000000000000001:0000000000000002:000000000000000g").enabled());
    CHECK(!Hints((valid + ",").c_str()).enabled());
    CHECK(!Hints((valid + "," + valid).c_str()).enabled());
    CHECK(!Hints((valid + ",bad").c_str()).enabled());
}
