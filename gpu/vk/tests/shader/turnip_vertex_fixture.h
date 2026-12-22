// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gpu/vk/turnip_vertex_range.h"

namespace turnip_vertex_fixture {
using namespace turnip_vertex_range;
// Fragment of DefineGlobalMemoryFunctions. Use distinct ids for the operands
// and both comparisons so that a second user can be tested independently.
inline Words lookup() {
    return {
        SpvMagicNumber, 0x10400, 0, 100, 0,
        op(SpvOpEntryPoint,5), SpvExecutionModelVertex, 1, 0x6e69616d, 0,
        op(SpvOpTypeInt,4), 2, 32, 0, op(SpvOpTypeInt,4), 3, 64, 0,
        op(SpvOpTypeBool,2), 4, op(SpvOpConstant,5), 3, 5, 0xfffffff0, 0xffffffff,
        op(SpvOpFunction,5), 6, 1, 0, 7,
        op(SpvOpBitwiseAnd,5), 3, 10, 8, 5,
        op(SpvOpLoad,4), 11, 12, 13,
        op(SpvOpCompositeExtract,5), 2, 14, 12, 0,
        op(SpvOpUConvert,4), 3, 15, 14,
        op(SpvOpIAdd,5), 3, 16, 8, 15,
        op(SpvOpAccessChain,5), 17, 18, 19, 20,
        op(SpvOpArrayLength,5), 2, 21, 18, 0,
        op(SpvOpShiftLeftLogical,5), 2, 22, 21, 23,
        op(SpvOpUConvert,4), 3, 24, 22,
        op(SpvOpIAdd,5), 3, 25, 10, 24,
        op(SpvOpULessThan,5), 4, 26, 25, 16,
        op(SpvOpSelect,6), 3, 27, 26, 25, 16,
        op(SpvOpIEqual,5), 4, 28, 14, 29,
        op(SpvOpSelect,6), 3, 30, 28, 25, 27,
        op(SpvOpUGreaterThanEqual,5), 4, 31, 9, 10,
        op(SpvOpULessThan,5), 4, 35, 9, 30,
        op(SpvOpLogicalAnd,5), 4, 33, 31, 35,
        op(SpvOpFunctionEnd,1)
    };
}

} // namespace turnip_vertex_fixture
