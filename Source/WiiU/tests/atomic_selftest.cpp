// Isolates atomic read-modify-write on the Wii U (lwarx/stwcx.). Every variant runs in its own thread with a
// timeout, so one that spins forever is reported as HANG and the next variant still runs.
// Context: copying a std::shared_ptr spins forever in an lwarx/stwcx. loop, std::atomic on the stack is fine.
#include <coreinit/debug.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <pthread.h>

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <malloc.h>
#include <memory>

namespace {

struct Variant {
    const char *name;
    void (*run)();
    volatile int done;
};

alignas(64) int g_global_counter;

void stackAtomic() {
    volatile int value = 0;
    __atomic_fetch_add(&value, 1, __ATOMIC_SEQ_CST);
}
void globalAtomic() { __atomic_fetch_add(&g_global_counter, 1, __ATOMIC_SEQ_CST); }
void newIntAtomic() {
    int *p = new int(0);
    __atomic_fetch_add(p, 1, __ATOMIC_SEQ_CST);
    delete p;
}
void mallocAtomic() {
    int *p = static_cast<int *>(malloc(64));
    *p = 0;
    __atomic_fetch_add(p, 1, __ATOMIC_SEQ_CST);
    free(p);
}
void mallocOffset4Atomic() {
    // Same offset the shared_ptr use count has inside its control block.
    int *p = static_cast<int *>(malloc(64));
    p[0] = p[1] = 0;
    __atomic_fetch_add(&p[1], 1, __ATOMIC_SEQ_CST);
    free(p);
}
void memalign32Atomic() {
    int *p = static_cast<int *>(memalign(32, 64));
    *p = 0;
    __atomic_fetch_add(p, 1, __ATOMIC_SEQ_CST);
    free(p);
}
void heapRelaxedAtomic() {
    int *p = static_cast<int *>(malloc(64));
    *p = 0;
    __atomic_fetch_add(p, 1, __ATOMIC_RELAXED);
    free(p);
}
void heapAcqRel() {
    int *p = static_cast<int *>(malloc(64));
    *p = 0;
    __atomic_fetch_add(p, 1, __ATOMIC_ACQ_REL);
    free(p);
}
void heapAcquire() {
    int *p = static_cast<int *>(malloc(64));
    *p = 0;
    __atomic_fetch_add(p, 1, __ATOMIC_ACQUIRE);
    free(p);
}
void heapRelease() {
    int *p = static_cast<int *>(malloc(64));
    *p = 0;
    __atomic_fetch_add(p, 1, __ATOMIC_RELEASE);
    free(p);
}
void stackAcqRel() {
    volatile int value = 0;
    __atomic_fetch_add(&value, 1, __ATOMIC_ACQ_REL);
}
// A trap-word-equal whose condition is false: it must behave as a no-op, like it does on the console. The
// libstdc++ shared_ptr contains exactly this check (trap if the use count overflows).
void tweqNotTaken() {
    uint32_t a = 1;
    uint32_t b = 0x7FFFFFFF;
    asm volatile("tweq %0, %1" : : "r"(a), "r"(b));
}
void heapCompareExchange() {
    int *p = static_cast<int *>(malloc(64));
    *p = 0;
    int expected = 0;
    __atomic_compare_exchange_n(p, &expected, 1, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    free(p);
}
void stdAtomicOnHeap() {
    auto *a = new std::atomic<int>(0);
    a->fetch_add(1);
    delete a;
}
void sharedPtrCopy() {
    auto first = std::make_shared<int>(1);
    auto second = first;
    (void)second;
}

Variant g_variants[] = {
    {"stack __atomic_fetch_add", stackAtomic, 0},
    {"global __atomic_fetch_add", globalAtomic, 0},
    {"new int, seq_cst", newIntAtomic, 0},
    {"malloc, seq_cst", mallocAtomic, 0},
    {"malloc, offset +4, seq_cst", mallocOffset4Atomic, 0},
    {"memalign(32), seq_cst", memalign32Atomic, 0},
    {"malloc, relaxed", heapRelaxedAtomic, 0},
    {"malloc, acq_rel", heapAcqRel, 0},
    {"malloc, acquire", heapAcquire, 0},
    {"malloc, release", heapRelease, 0},
    {"stack, acq_rel", stackAcqRel, 0},
    {"tweq, condition false (patched to nop after link)", tweqNotTaken, 0},
    {"malloc, compare_exchange", heapCompareExchange, 0},
    {"std::atomic<int> on heap", stdAtomicOnHeap, 0},
    {"std::shared_ptr copy", sharedPtrCopy, 0},
};

void *runVariant(void *arg) {
    Variant *variant = static_cast<Variant *>(arg);
    variant->run();
    variant->done = 1;  // plain store, the test must not depend on the thing it tests
    return nullptr;
}

}  // namespace

int main() {
    OSReport("[atomic] start\n");
    for (Variant &variant : g_variants) {
        pthread_t thread;
        pthread_attr_t attributes;
        pthread_attr_init(&attributes);
        pthread_attr_setstacksize(&attributes, 64 * 1024);
        if (pthread_create(&thread, &attributes, runVariant, &variant) != 0) {
            OSReport("[atomic] %-30s cannot start the thread\n", variant.name);
            continue;
        }
        pthread_attr_destroy(&attributes);
        for (int wait = 0; wait < 15 && !variant.done; ++wait)
            OSSleepTicks(OSMillisecondsToTicks(100));
        OSReport("[atomic] %-30s %s\n", variant.name, variant.done ? "ok" : "HANG");
    }
    OSReport("[atomic] done\n");
    for (;;)
        OSSleepTicks(OSMillisecondsToTicks(500));
    return 0;
}
