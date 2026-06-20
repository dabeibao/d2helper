#pragma once

#include <utility>
#include <windows.h>

class Patcher {
public:
    // Return the original code
    static void * patch(void * addr, void *dest, int len = 5)
    {
        if (len < 5) {
            return nullptr;
        }
        // Create the gateway (len + 5 for the overwritten bytes + the jmp)
        void* gateway = VirtualAlloc(0, len + 5, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (gateway == nullptr) {
            return nullptr;
        }

        //Write the stolen bytes into the gateway
        memcpy(gateway, (void *)addr, len);

        // Get the gateway to destination addy
        uintptr_t  gatewayRelativeAddr = ((uintptr_t)addr - (uintptr_t)gateway) - 5;

        // Add the jmp opcode to the end of the gateway
        *(BYTE*)((uintptr_t)gateway + len) = 0xE9;

        // Add the address to the jmp
        *(uintptr_t *)((uintptr_t)gateway + len + 1) = gatewayRelativeAddr;

        // Place the hook at the destination
        doHook(addr, len, dest);
        FlushInstructionCache(GetCurrentProcess(), addr, len);

        return gateway;
    }

    static void restore(void * addr, void *code, int len)
    {
        if (code == nullptr) {
            return;
        }

        DWORD  curProtection;
        void * src = (void *)addr;

        VirtualProtect(src, len, PAGE_EXECUTE_READWRITE, &curProtection);
        memcpy(src, code, len);
        VirtualProtect(src, len, curProtection, &curProtection);

        FlushInstructionCache(GetCurrentProcess(), addr, len);

        VirtualFree(code, 0, MEM_RELEASE);
    }

private:
    static void doHook(void * src, int len, void * dest)
    {
        DWORD  curProtection;

        VirtualProtect(src, len, PAGE_EXECUTE_READWRITE, &curProtection);
        uintptr_t  relativeAddress = ((uintptr_t)dest - (uintptr_t)src) - 5;
        *(BYTE *)src = 0xE9;
        *(uintptr_t *)((uintptr_t)src + 1) = relativeAddress;
        VirtualProtect(src, len, curProtection, &curProtection);
    }
};

template <auto Fn>
class Detour {
    using FuncType = decltype(Fn);

    void * mCode;
    int mLen;

public:
    explicit Detour():
        mCode(nullptr), mLen(0)
    {
    }
    // allow to keep the patch after exit
    ~Detour() { }

    template<typename... Args>
    decltype(auto) real(Args&&... args)
    {
        return orig()(std::forward<Args>(args)...);
    }

    FuncType orig()
    {
        return (FuncType)mCode;
    }

    bool attach(FuncType fn, int len = 5)
    {
        mCode = Patcher::patch((void *)Fn, (void *)fn, len);
        if (mCode == nullptr) {
            return false;
        }
        mLen = len;
        return true;
    }

    void detach()
    {
        Patcher::restore((void *)Fn, mCode, mLen);
    }
};

