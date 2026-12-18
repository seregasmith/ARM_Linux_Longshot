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

TEST_CASE("Turnip queries descriptor length only for a candidate table entry") {
    using namespace turnip_vertex_bounds;
    std::vector<uint32_t> w = {
        0x07230203, 0, 0, 40, 0, inst(EntryPoint, 5), 0, 5, 0, 0,
        inst(TypeInt, 4), 1, 64, 0, inst(TypeBool, 2), 2,
        inst(Function, 5), 1, 5, 2, 6, inst(FunctionParameter, 3), 1, 7,
        inst(248,2), 17, inst(113,4), 1, 18, 11, inst(128,5), 1, 4, 19, 18,
        inst(65,5), 20, 21, 22, 23, inst(68,5), 24, 25, 21, 0,
        inst(196,5), 24, 26, 25, 27, inst(113,4), 1, 28, 26, inst(128,5), 1, 3, 15, 28,
        inst(ULessThan, 5), 2, 8, 3, 4, inst(Select, 6), 1, 9, 8, 3, 4,
        inst(IEqual, 5), 2, 10, 11, 12, inst(Select, 6), 1, 13, 10, 3, 9,
        inst(UGreaterThanEqual, 5), 2, 14, 7, 15, inst(ULessThan, 5), 2, 16, 7, 13,
        inst(LogicalAnd,5), 2, 29, 14, 16,
    };
    unsigned deferred = 0;
    std::vector<uint32_t> out;
    REQUIRE(patch(w.data(), w.size(), out, true, &deferred) == 1);
    REQUIRE(deferred == 1);
    REQUIRE(out[3] == 46);
    for (unsigned address : {9, 10, 11, 12, 14, 16}) for (unsigned size : {0, 2, 6}) {
        uint64_t id[46]{};
        id[7] = address;
        id[15] = 10;
        id[11] = size;
        id[4] = 10 + size;
        bool read = false;
        for (size_t i = 5; i < out.size(); i += out[i] >> 16) {
            const auto* p = out.data()+i;
            switch (p[0] & 65535) {
            case IEqual: id[p[2]] = id[p[3]] == id[p[4]]; break;
            case ULessThan: id[p[2]] = id[p[3]] < id[p[4]]; break;
            case UGreaterThanEqual: id[p[2]] = id[p[3]] >= id[p[4]]; break;
            case LogicalAnd: id[p[2]] = id[p[3]] && id[p[4]]; break;
            case LogicalOr: id[p[2]] = id[p[3]] || id[p[4]]; break;
            case 250:
                if (!id[p[1]]) {
                    while (i < out.size() && (out[i] != inst(248,2) || out.at(i+1) != p[3]))
                        i += out[i] >> 16;
                    REQUIRE(i < out.size());
                }
                break;
            case 68: read = true; id[3] = 14; break;
            case 245:
                CHECK(p[4] == 17);
                CHECK(p[6] == 43);
                id[p[2]] = id[read ? p[5] : p[3]];
                break;
            }
        }
        CHECK(read == (address >= 10 && (!size || address < 10+size)));
        CHECK(id[29] == (address >= 10 && address < 14 && (!size || address < 10+size)));
    }
    // A different length source must fall back to the original bounds optimization.
    *std::find(w.begin(), w.end(), inst(68,5)) = inst(65,5);
    REQUIRE(patch(w.data(), w.size(), out, true, &deferred) == 1);
    CHECK(deferred == 0);
}
