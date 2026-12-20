// SPDX-License-Identifier: GPL-3.0-or-later
// (longshot) What vk_draw.cpp calls in vk_draw_mesh_batch.cpp (MeshBatch, mesh_batch.h: on MoltenVK or Turnip, a pass's mesh fallback draws in
// that pass, their dispatches first): the batch's switch and its tally
#pragma once

#include <atomic>
#include <cstdint>
#include "mesh_batch.h"
#include "mac_paths.h"

namespace mkwvk {

struct MeshBatchTally {   // (draw_mesh_batch_report)
    std::atomic<int64_t> batches{0}, members{0}, splits{0}, slots{0}, slot_mb{0};
    std::atomic<int64_t> refused[mesh_batch::kRefusals]{};
};
extern MeshBatchTally mesh_batch_tally;

int mesh_batch_members();
#if LS_MAC_PATHS || (defined(__linux__) && defined(__aarch64__))
inline constexpr bool kMeshBatchPaths = true;
bool mesh_batch_on();
#else
inline constexpr bool kMeshBatchPaths = false;
inline bool mesh_batch_on() { return false; }
#endif
int mesh_batch_most();

} // namespace mkwvk
