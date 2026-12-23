# Reordering global reads in the shared vertex shader

On 22 December 2026 we tested the three [entrance-view programs](geometry-and-fragments.md)
on the Odin 3. This experiment changed the order of the reads in the
SPIR-V copy sent to the driver. It left the stored modules and Mesa
unchanged.

## Dependencies

The three vertex modules gave the same static counts. In each entry
function, 67 of 72 global reads had an address derived from at least
one earlier read. The longest detected chain contained four reads.
A read can depend on an earlier result and still be independent of
its neighbour. Two reads can use the same earlier address source.

```text
Example of a shared dependency

                         ┌─ address B → read B
read A → address source ─┤
                         └─ address C → read C

B and C can exchange places. Both must follow A.
```

The diagnostic followed data through recognized arithmetic, conversions,
composite operations and loads. It did not resolve addresses at run time
or follow arbitrary control flow. These are counts of detected dependencies.
They do not give the latency of a hardware memory operation.

Of 71 adjacent pairs, 69 passed the local independence check. One
had a direct or indirect dependency, and one crossed an instruction
boundary the scheduler would not cross. The eligible pairs overlap.
A forward scan exchanged 36 disjoint pairs. It moved 185 instructions
that compute the second addresses ahead of the first calls.

The test accepted only a single vertex entry point and read-only global
helpers with a 64-bit address. It rejected volatile and coherent memory.
It stayed in the same basic block and stopped at writes, barriers and
unknown instructions. For each pair it traced the second address back
to its producers. If this trace reached the first result, it kept the
original order. Otherwise it moved the producers in their original
order, then the second call, then the first call. The number of reads,
their result IDs and the code inside the helpers stayed the same.

## Compiler counters

| Counter | Original | Reordered | Change |
|---|---:|---:|---:|
| Full registers | 48 | 48 | 0 |
| Maximum waves per core | 4 | 4 | 0 |
| Private store components | 197 | 204 | +7 |
| Private load components | 202 | 226 | +24 |
| Category 6 instructions | 533 | 564 | +31 |
| Instructions including NOPs | 17,346 | 17,438 | +92 |
| NOPs | 8,280 | 8,339 | +59 |
| Preamble instructions | 1,364 | 1,346 | −18 |
| Estimated SY stall cycles | 23,572 | 22,960 | −612 |

Turnip reports these counters through `VK_KHR_pipeline_executable_properties`.
The private load and store counts rose by 7.8% combined. Estimated SY
stalls fell by 2.6%. The same register allocation can still require
more spills. These counters do not measure memory traffic, peak live
registers, or actual stall cycles. They cannot identify which values
the compiler spilled.

## Test method

Use the same diagnostic renderer with reordering disabled and enabled.
Keep the existing cache, handheld mode, GSR 2, 1536 × 864 input and
output, and dynamic resolution off. Use the child character at the
Market and Kakariko entrances. Allow at least 45 seconds for warmup.
Measure 90 seconds per launch with `RX_VK_PASS_TIMING=2`.
Use complete 600-present reports inside the window. Require all three
programs in the timing list, no skipped draws or cold compilation,
a 1050 MHz GPU clock and clean pressure samples.

Use the [controlled pipeline creation method](pipeline-executables.md).
Force the seven selected pipelines through the early path for both
variants. Compare bound pipeline sets, creation sequence, early or
late status and private buffer sizes within each pair. The check
covers the target pipelines only. Ensure that each of the three
modules changed once in the reordered variant.

## GPU time for the three programs

Time includes all work in the draws. GPU timestamps change the frame
time. These results cannot establish an FPS improvement.

| Scene | Launch order | Original ms/frame | Reordered ms/frame | Difference |
|---|---|---:|---:|---:|
| Market | Original first | 5.2965 | 5.2485 | −0.0480 |
| Kakariko | Reordered first | 4.8890 | 4.8630 | −0.0260 |
| Market | Reordered first | 5.2080 | 5.4005 | +0.1925 |
| Kakariko | Original first | 4.7560 | 4.8510 | +0.0950 |

All 16 timing windows passed the checks. Each row uses two windows
per mode. Seven Market pipelines and eight Kakariko pipelines matched
in every pair. Seven were created early in each scene. All retained
12 MiB buffers. The order of the bound target pipelines matched in
each pair.

| Scene | Mean original ms | Mean reordered ms | Change in GPU time |
|---|---:|---:|---:|
| Market | 5.252 | 5.325 | +1.38% |
| Kakariko | 4.823 | 4.857 | +0.72% |

The repeat had about one extra draw per frame in Market and 0.3
extra draws in Kakariko with reordering. The first pair in each scene
showed a small saving. Both repeats lost time. These measurements do
not establish a repeatable gain or a precise penalty.

## Decision

Keep the original order. Test shortening the time that loaded values
remain live before trying to start more reads early. Compare the same
compiler counters and require the same pipeline controls.

The test used a private renderer. Synthetic tests covered independent
pairs, direct and indirect dependencies, and boundaries. A synthetic
72-read shader passed Vulkan 1.2 validation before and after the
rewrite. The normal and undefined-behavior checks passed. AddressSanitizer
stalled at initialization. No image-equivalence test was performed.
The two aggregate reports on the device are `vertex-read-order.md`
and `vertex-read-order-repeat.md`.
