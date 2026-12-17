// The Linux driver-fault guard (vk_draw.cpp guarded_compute and guarded_graphics, cut) over a fake Vulkan that faults on
// demand: a fault inside the guarded call comes back as its failure and the next compile still works; one outside kills.
#include "self_run.h"
#include "source_text.h"
#include "std_all.h"
#include <setjmp.h>
#include <signal.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
using VkResult = int;
using VkPipeline = uintptr_t;
using VkPipelineCache = uintptr_t;
constexpr VkResult VK_SUCCESS = 0;
constexpr VkResult VK_ERROR_UNKNOWN = -13;
constexpr uintptr_t VK_NULL_HANDLE = 0;
struct VkComputePipelineCreateInfo { int sType = 0; };
struct VkGraphicsPipelineCreateInfo { int sType = 0; };
struct { uintptr_t device = 0x1234; } dev;
static int mode;        /* (0: compile, 1 and 2: the driver faults) */
static int calls;
static constexpr VkResult DRIVER_FAULT = -77;
static int logged;
void logf(const char *, ...) { ++logged; }
static int faults_noted;
void note_driver_fault() { ++faults_noted; }   /* (vk_draw.cpp: the preparation's watchdog counts them) */
static void fault_now() { *(volatile int *)0x40 = 1; }
/* (vk_draw.cpp's RX_VK_LOG_PIPELINE_RAM weighing: its lock held from before the driver to after it, and let go in the fault
   branch, as siglongjmp skips destructors: a fault that kept it would leave every later pipeline waiting) */
static std::mutex ram_mu;
static bool ram_held;
static int ram_begun, ram_ended, ram_released;
static bool pipeline_ram_begin() {   /* (a lock still held here is a weighing never let go: said, not waited on) */
    if (!ram_mu.try_lock()) { std::printf("fail: the weighing's lock still held at the next pipeline\n"); std::exit(12); }
    ram_held = true;
    ++ram_begun;
    return true;
}
static void pipeline_ram_end(const VkGraphicsPipelineCreateInfo *, VkResult) { ram_held = false; ++ram_ended; ram_mu.unlock(); }
static void pipeline_ram_end(const VkComputePipelineCreateInfo *, VkResult) { ram_held = false; ++ram_ended; ram_mu.unlock(); }
static void pipeline_ram_fault() { if (ram_held) { ram_held = false; ++ram_released; ram_mu.unlock(); } }
VkResult vkCreateComputePipelines(uintptr_t device, VkPipelineCache cache, unsigned count,
                                  const VkComputePipelineCreateInfo *ci, const void *allocator, VkPipeline *out) {
    if (device != dev.device || cache != 0 || count != 1 || !ci || allocator || !out) return -1;
    ++calls;
    if (mode == 1) { *out = 0xdead; fault_now(); }   /* (a handle written, then the fault: not a pipeline) */
    *out = 0xcafe;
    return VK_SUCCESS;
}
VkResult vkCreateGraphicsPipelines(uintptr_t device, VkPipelineCache cache, unsigned count,
                                   const VkGraphicsPipelineCreateInfo *ci, const void *allocator, VkPipeline *out) {
    if (device != dev.device || cache != 0 || count != 1 || !ci || allocator || !out) return -1;
    ++calls;
    if (mode == 2) { *out = 0xdead; fault_now(); }
    *out = 0xbeef;
    return VK_SUCCESS;
}
#include "cut/fault_guard_linux.inc"

static int fixture_main(int argc, char **argv) {
#ifdef __linux__
    prctl(PR_SET_DUMPABLE, 0, 0, 0, 0);   // (fault-outside ends it by SIGSEGV on purpose: without a core dump, a crash report)
#endif
    const char *what = argc > 1 ? argv[1] : "ok";
    if (!std::strcmp(what, "fault-outside")) { fault_now(); std::printf("fail: the fault returned\n"); return 8; }
    VkComputePipelineCreateInfo ci;
    VkGraphicsPipelineCreateInfo gci;
    VkPipeline pl = 0, gpl = 0;
    if (!std::strcmp(what, "ok")) {
        if (guarded_compute(0, &ci, &pl) != VK_SUCCESS || pl != 0xcafe) { std::printf("fail: compute\n"); return 3; }
        if (guarded_graphics(0, &gci, &gpl) != VK_SUCCESS || gpl != 0xbeef) { std::printf("fail: graphics\n"); return 4; }
        if (ram_begun != 2 || ram_ended != 2 || ram_released) { std::printf("fail: the weighing not begun and ended once each\n"); return 10; }
        std::printf("ok: both compiled\n");
        return 0;
    }
    if (!std::strcmp(what, "fault")) {
        mode = 1;
        if (guarded_compute(0, &ci, &pl) != DRIVER_FAULT) { std::printf("fail: the fault was not reported\n"); return 5; }
        if (pl != VK_NULL_HANDLE) { std::printf("fail: a pipeline was published\n"); return 6; }
    } else if (!std::strcmp(what, "fault-graphics")) {
        mode = 2;
        if (guarded_graphics(0, &gci, &gpl) != DRIVER_FAULT) { std::printf("fail: the fault was not reported\n"); return 5; }
        if (gpl != VK_NULL_HANDLE) { std::printf("fail: a pipeline was published\n"); return 6; }
    } else {
        std::printf("fail: unknown case %s\n", what);
        return 9;
    }
    mode = 0;
    calls = 0;
    pl = gpl = 0;
    if (ram_released != 1 || !ram_mu.try_lock()) { std::printf("fail: the weighing's lock kept after the fault\n"); return 11; }
    ram_mu.unlock();
    if (guarded_compute(0, &ci, &pl) != VK_SUCCESS || pl != 0xcafe || calls != 1) {
        std::printf("fail: the next compile after the fault did not reach the driver\n");
        return 7;
    }
    std::printf("ok: the fault was reported and the next compile made\n");
    return 0;
}

static int run_case(const char* name) {
    char exe[] = "x";
    std::string n = name;
    char* argv[] = {exe, n.data(), nullptr};
    return fixture_main(n == "-" ? 1 : 2, argv);
}

TEST_CASE("a driver fault inside a guarded call is the call's failure; outside it still kills") {
    for (const char* c : {"ok", "fault", "fault-graphics"}) {
        CAPTURE(c);
        const SelfRun r = run_self(c);
        CHECK_MESSAGE(r.status == 0, r.out);
    }
    CHECK(run_self("fault-outside").status == 128);   // (killed by SIGSEGV)
}

LS_SELF_MAIN(run_case)
