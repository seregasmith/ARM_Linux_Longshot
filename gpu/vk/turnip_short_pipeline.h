// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <cstdint>

namespace turnip_vertex_skip {
// Limit the extra variant to one sparse table per graphics pipeline.
// A set bit proves that the final descriptor handle was null.
struct SparseTable {
    uint16_t slots = 0;
    uint16_t binding = 0;

    bool covers(SparseTable required, uint64_t empty) const {
        return !required.slots || (empty & (uint64_t{1} << required.binding)) ||
               (binding == required.binding && (slots & required.slots) == required.slots);
    }
};

// Replay owns the proof. Only the worker publishes a handle. Keep the original
// pipeline while queued, after a failed build, or if any required table is live.
template<class Handle>
struct ShortPipeline {
    uint64_t required = 0;
    SparseTable sparse{};
    std::atomic<Handle> ready{};

    template<class Queue>
    Handle select(uint64_t empty, Queue queue, SparseTable partial = {}) {
        if (!empty && !partial.slots) return {};
        if (!required && !sparse.slots) {
            sparse = partial;
            required = empty;
            queue();
            return {};
        }
        if ((empty & required) != required || !partial.covers(sparse, empty)) return {};
        return ready.load(std::memory_order_acquire);
    }
};
} // namespace turnip_vertex_skip
