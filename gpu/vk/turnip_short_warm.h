// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <charconv>
#include <cstdint>
#include <map>
#include <mutex>
#include <string_view>
#include <utility>

namespace turnip_vertex_skip {
// A hint can pay the build cost early. The draw must still prove the same
// bindings empty before the pipeline can enter its ShortPipeline.
template<class Handle>
class WarmShort {
    struct Slot {
        uint64_t mask;
        Handle handle{};
        bool started = false;
    };
    using Key = std::pair<uint64_t, uint64_t>;
    using Slots = std::map<Key, Slot>;
    static Slots parse(std::string_view text) {
        Slots out;
        while (!text.empty()) {
            if (text.size() < 50 || text[16] != ':' || text[33] != ':') return {};
            uint64_t fields[3]{};
            for (int i = 0; i < 3; ++i) {
                const char* first = text.data() + 17 * i;
                const auto r = std::from_chars(first, first + 16, fields[i], 16);
                if (r.ec != std::errc{} || r.ptr != first + 16) return {};
            }
            if (!fields[2] || !out.emplace(Key{fields[0], fields[1]}, Slot{fields[2]}).second) return {};
            if (text.size() == 50) break;
            if (text.size() <= 51 || text[50] != ',') return {};
            text.remove_prefix(51);
        }
        return out;
    }
    Slots slots;
    std::mutex mu;
public:
    explicit WarmShort(const char* hints) : slots(parse(hints ? hints : "")) {}
    bool enabled() const { return !slots.empty(); }

    template<class Build>
    void prepare(uint64_t program, uint64_t pipeline, Build build) {
        auto it = slots.find({program, pipeline});
        if (it == slots.end()) return;
        Slot& slot = it->second;
        {
            std::lock_guard lock(mu);
            if (slot.started) return;
            slot.started = true;
        }
        // Never block a draw on compilation. A draw that wins the race
        // follows the normal background path.
        Handle made = build(slot.mask);
        std::lock_guard lock(mu);
        slot.handle = made;
    }

    Handle take(uint64_t program, uint64_t pipeline, uint64_t live_empty) {
        auto it = slots.find({program, pipeline});
        if (it == slots.end() || it->second.mask != live_empty) return {};
        std::lock_guard lock(mu);
        return std::exchange(it->second.handle, Handle{});
    }
};
} // namespace turnip_vertex_skip
