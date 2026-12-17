"""Check fallback pair packet boundaries and compute/draw order without game data or a Vulkan device."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent / "py"))
from support import block

ROOT = Path(__file__).resolve().parents[1]
RUN_ALL_ARGS = ["--cxx", "{cxx}", "--headers", "{vulkan_headers}"]

FIXTURE = r"""
#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
#include <vulkan/vulkan_core.h>
#define _Static_assert static_assert
#include "rx_nvn.h"

struct Program;
"""

CASES = r"""
struct Stream {
    std::vector<uint8_t> bytes;

    template<class T>
    size_t append(uint32_t op, const T& data, uint32_t size = sizeof(T)) {
        const nvn_op_hdr h{op, uint32_t(sizeof(nvn_op_hdr)) + size};
        const size_t at = bytes.size();
        bytes.resize(at + h.size);
        std::memcpy(bytes.data() + at, &h, sizeof h);
        if (size) std::memcpy(bytes.data() + at + sizeof h, &data, size);
        return at;
    }

    bool find(const NvnState& s, FallbackPair& p) const {
        return find_next_fallback(s, bytes.data(), bytes.data() + bytes.size(), p);
    }
};

int main() {
    NvnState original;
    original.has_prog = true;
    FallbackPair pair;
    nvn_p_draw_mesh draw{};
    draw.kind = 1, draw.indirect = 0x1000, draw.max = 1;
    nvn_p_bind_bufs binds{};
    binds.ssbo = 1, binds.stage = 6, binds.first = 2, binds.n = 1;
    binds.r[0] = {0x2000, 1024};
    Stream s;
    s.append(NOP_BIND_UBO, nvn_p_bind_buf{7, 3, 0x3000, 4096});
    s.append(NOP_BIND_BUFS, binds, offsetof(nvn_p_bind_bufs, r) + sizeof(binds.r[0]));
    const size_t mesh = s.append(NOP_DRAW_MESH, draw);
    assert(s.find(original, pair));
    assert(pair.next.op == s.bytes.data() + mesh && pair.next.indirect == draw.indirect);
    assert(!pair.next.occ_pool && pair.state.bind_gen == 2 && pair.state.ssbo_gen[6] == 2);
    assert(pair.state.ubo[7][3].addr == 0x3000 && pair.state.ssbo[6][2].addr == 0x2000);
    assert(!original.bind_gen && !original.ubo[7][3].addr && !original.ssbo[6][2].addr);
    assert(!find_next_fallback(original, s.bytes.data(), s.bytes.data() + mesh + sizeof(nvn_op_hdr), pair));

    for (uint32_t stop : {NOP_SET_RT, NOP_UPDATE_UB, NOP_BARRIER, NOP_REPORT_COUNTER, NOP_RESET_COUNTER,
                          NOP_CLEAR_DS, NOP_DISPATCH, NOP_END}) {
        Stream interrupted;
        interrupted.append(stop, 0, 0);
        interrupted.append(NOP_DRAW_MESH, draw);
        assert(!interrupted.find(original, pair));
    }

    Stream truncated;
    truncated.append(NOP_BIND_BUFS, binds, offsetof(nvn_p_bind_bufs, r));
    truncated.append(NOP_DRAW_MESH, draw);
    assert(!truncated.find(original, pair));

    Stream counted;
    draw.count_addr = 0x4000;
    counted.append(NOP_DRAW_MESH, draw);
    assert(!counted.find(original, pair));
}
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cxx", default="c++")
    parser.add_argument("--headers", required=True)
    args = parser.parse_args()
    vk = ROOT / "gpu" / "vk"
    state = (vk / "vk_state.h").read_text()
    draw = (vk / "vk_draw.h").read_text()
    draw_source = (vk / "vk_draw.cpp").read_text()
    replay = (vk / "vk_replay.cpp").read_text()
    body = block(draw_source, "void draw(VkCommandBuffer cmd, NvnState& s, const DrawArgs& d) {")
    steps = ("prepared_fallback || fallback_record(cmd, p, d)", "prepare_fallback_pair(cmd, p, s, at, types,",
             "fallback_draw_records = prepared_fallback->records;", "begin_pass(cmd, at,", "OccGuard occ(cmd, d);",
             "vkCmdDrawIndirect(cmd, fallback_draw_records,")
    offsets = [body.index(step) for step in steps]
    assert offsets == sorted(offsets), "paired compute must finish before the draws and their queries"
    code = FIXTURE + "constexpr int kNvnStages = 8;\n"
    code += block(state, "struct NvnState {") + ";\nstruct FallbackPair;\n"
    code += "static uint64_t generations[8]; uint64_t* ubo_gen_for(const NvnState&) { return generations; }\n"
    for marker in ("struct DrawArgs {", "struct FallbackRotation {", "struct FallbackPair {"):
        code += block(draw, marker) + ";\n"
    for marker in ("void payload_short(", "template <class T>\nT payload(", "bool buf_unchanged(", "void replay_buffer_bind(",
                   "DrawArgs mesh_draw_args(", "bool find_next_fallback("):
        code += block(replay, marker) + "\n"
    code += CASES
    with tempfile.TemporaryDirectory(prefix="fallback-pair-") as tmp:
        cpp = Path(tmp) / "test.cpp"
        exe = Path(tmp) / "test.exe"
        cpp.write_text(code)
        subprocess.run([args.cxx, "-std=c++20", "-I", args.headers, "-I", str(vk.parent / "render"),
                        str(cpp), "-o", str(exe)], check=True)
        subprocess.run([str(exe)], check=True)


if __name__ == "__main__":
    main()
