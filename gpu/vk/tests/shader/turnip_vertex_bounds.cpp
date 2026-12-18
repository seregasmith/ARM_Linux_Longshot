// The vertex table end check, with two distinct lengths and the bare pointer case.
#include "check.h"
#include "../../turnip_vertex_bounds.h"
#include <algorithm>
#include <array>

TEST_CASE("Turnip vertex loads keep both unsigned bounds, including an empty binding") {
    using namespace turnip_vertex_bounds;
    // The part of a vertex module the matcher reads. Inputs 3 and 4 are the two end addresses.
    std::vector<uint32_t> w = {
        0x07230203, 0, 0, 20, 0, inst(EntryPoint, 5), 0, 5, 0, 0,
        inst(TypeInt, 4), 1, 64, 0, inst(TypeBool, 2), 2,
        inst(Function, 5), 1, 5, 2, 6, inst(FunctionParameter, 3), 1, 7,
        inst(ULessThan, 5), 2, 8, 3, 4, inst(Select, 6), 1, 9, 8, 3, 4,
        inst(IEqual, 5), 2, 10, 11, 12, inst(Select, 6), 1, 13, 10, 3, 9,
        inst(UGreaterThanEqual, 5), 2, 14, 7, 15, inst(ULessThan, 5), 2, 16, 7, 13,
    };
    std::vector<uint32_t> out;
    REQUIRE(patch(w.data(), w.size(), out) == 1);
    REQUIRE(out.size() == w.size() + 15);
    CHECK(out[3] == 23);
    CHECK(std::equal(w.begin() + 4, w.end() - 5, out.begin() + 4));
    const std::array<uint64_t, 6> values{0, 1, 0xffffffff, 0x100000000, UINT64_MAX - 1, UINT64_MAX};
    for (auto bound : values) for (auto declared : values) for (auto address : values) for (bool bare : {false,true}) {
        uint64_t id[23]{};
        id[3] = bound;
        id[4] = declared;
        id[7] = address;
        id[10] = bare;
        for (size_t i = out.size() - 20; i < out.size(); i += 5) {
            const auto a = id[out.at(i+3)], b = id[out.at(i+4)];
            auto& dst = id[out.at(i+2)];
            if (out[i] == inst(ULessThan, 5)) dst = a < b;
            else if (out[i] == inst(LogicalAnd, 5)) dst = a && b;
            else if (out[i] == inst(LogicalOr, 5)) dst = a || b;
            else FAIL("unexpected instruction");
        }
        CHECK(id[16] == (address < (bare ? bound : std::min(bound, declared))));
    }
    for (size_t n = 0; n < w.size(); ++n) CHECK(patch(w.data(), n, out) == 0);
    w[6] = 4; // fragment
    CHECK(patch(w.data(), w.size(), out) == 0);
    w[6] = 0;
    w.back() = 3; // different data flow
    CHECK(patch(w.data(), w.size(), out) == 0);
}
