// Copyright (c) 2026 Jiraiya43
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// ARM-only integration with the private, original libhmicom: native RTTI, shared_ptr, virtual step and deletion.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <memory>

class IHmiCoroutine {
public:
    virtual ~IHmiCoroutine() {}
    virtual bool step() = 0;
    virtual bool getIsError() = 0;
};
namespace {
unsigned calls = 0, destroyed = 0;
class Job : public IHmiCoroutine {
public:
    ~Job() override { ++destroyed; }
    bool step() override {
        ++calls;
        return false;
    }
    bool getIsError() override { return false; }
};
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2 || sizeof(void*) != 4) {
        return 2;
    }
    void* lib = dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL);
    if (!lib) {
        printf("FAIL load libhmicom: %s\n", dlerror());
        return 1;
    }
    void** table = static_cast<void**>(dlsym(lib, "_ZTV25CHmiCoroutineExecuteEvent"));
    void* setter = dlsym(lib, "_ZN25CHmiCoroutineExecuteEvent12setCoroutineESt10shared_ptrI13IHmiCoroutineE");
    void* execute = dlsym(lib, "_ZN21CHmiCoroutineExecutor26onIncomingCoroutineMessageEPK9CHmiEvent");
    void* dispose = dlsym(lib, "_ZN25CHmiCoroutineExecuteEvent11deleteEventEv");
    if (!table || !setter || !execute || !dispose) {
        puts("FAIL native coroutine symbols");
        return 1;
    }
    void* event = ::operator new(0x20);
    memset(event, 0, 0x20);
    *static_cast<void***>(event) = table + 2;
    const uint32_t id = 0x1234ffff;
    memcpy(static_cast<unsigned char*>(event) + 4, &id, 4);
    std::shared_ptr<IHmiCoroutine> job(new Job);
    reinterpret_cast<void (*)(void*, const void*)>(setter)(event, &job);
    if (job.use_count() != 2) {
        puts("FAIL native shared ownership");
        return 1;
    }
    unsigned char executor[64] __attribute__((aligned(8))) = {};
    reinterpret_cast<void (*)(void*, const void*)>(execute)(executor, event);
    if (calls != 1 || job.use_count() != 1 || destroyed) {
        puts("FAIL native step/completion");
        return 1;
    }
    reinterpret_cast<void (*)(void*)>(dispose)(event);
    job.reset();
    if (destroyed != 1) {
        puts("FAIL native deletion");
        return 1;
    }
    puts("PASS native libhmicom: event RTTI, shared_ptr transfer, exactly one step(false), release and destructor");
    fflush(stdout);
    _exit(0);  // Native framework libraries stay resident in HMI; their process-global shutdown is outside this test.
}
