#include <windows.h>
#include <commctrl.h>
#include "Define.h"
#include "d2h_module.hpp"
#include "d2ptrs.h"
#include "log.h"
#include "macros.hpp"
#include "D2CallStub.hpp"
#include "d2vars.h"
#include "D2Utils.hpp"
#include "keyModule.hpp"
#include "Event.hpp"
#include "WinTM.hpp"
#include "hotkey.hpp"
#include "cConfigLoader.hpp"


#pragma comment(lib, "Comctl32.lib")

#define SUB_ID  (0x13768)

struct KeyConfig {
    const char *        configName;
    uint32_t            key;
    bool                (*func)(KeyConfig * config);
};

static bool doReload(KeyConfig * config);

// dll base: 5CC10000
// CPU Disasm
// Address   Hex dump          Command                                  Comments
// 5CC19300  /.  8A4F 08       MOV CL,BYTE PTR DS:[EDI+isInSleepCall]
// 5CC19303  |.  8A57 0F       MOV DL,BYTE PTR DS:[EDI+0F]
// 5CC19306  |.  80E2 40       AND DL,40
// 5CC19309  |.  E8 32FDFFFF   CALL 5CC19040
// 5CC1930E  |.  F647 0F 40    TEST BYTE PTR DS:[EDI+0F],40
// 5CC19312  \.  C3            RETN

// static Patcher keyEntryPatch = {
//     PatchJMP, "d2hackmap.dll", 0x930e, (DWORD)keydownPatch_ASM, 5,
// };

static KeyConfig keyConfigs[] = {
    {"reload", 0, doReload,},
};

static HotkeyConfig hotkeyConfig[8];
static KeyFunc keyPreFunc[8];

static KeyConfig* validKeyConfigs[1024];

static bool doReload(KeyConfig *)
{
    if (!D2Util::inGame()) {
        return false;
    }

    module_on_reload();
    D2Util::showInfo(L"d2helper reloaded");
    return true;
}

static uint32_t keyGetCombineKey(BYTE keyCode)
{
    uint32_t    newKey = keyCode;
    if (keyCode == VK_CONTROL || keyCode == VK_MENU || keyCode == VK_SHIFT) {
        newKey = 0;
    }
    if (GetKeyState(VK_CONTROL) & 0x8000) {
        newKey |= Hotkey::Ctrl;
    }
    if (GetKeyState(VK_MENU) & 0x8000) {
        newKey |= Hotkey::Alt;
    }
    if (GetKeyState(VK_SHIFT) & 0x8000) {
        newKey |= Hotkey::Shift;
    }
    return newKey;
}

static bool keyProcessHotKey(uint32_t hotkey)
{
    log_verbose("KEY: hot 0x%x\n", hotkey);
    if (hotkey == Hotkey::Invalid) {
        return false;
    }
    for (int i = 0; i < ARRAY_SIZE(hotkeyConfig); i += 1) {
        if (hotkeyConfig[i].func == nullptr) {
            break;
        }
        if (hotkeyConfig[i].hotKey != hotkey) {
            continue;
        }
        return hotkeyConfig[i].func(&hotkeyConfig[i]);
    }

    return false;
}

static bool keyDownPatch(BYTE keyCode, BYTE repeat)
{
    log_verbose("key down called, player %p\n", PLAYER);

    auto realKey = keyGetCombineKey(keyCode);
    if (!repeat) {
        bool blocked = keyProcessHotKey(realKey);
        if (blocked) {
            return true;
        }
    }
    for (int i = 0; i < ARRAY_SIZE(keyPreFunc); i += 1) {
        if (keyPreFunc[i] == nullptr) {
            break;
        }
        bool    blocked = keyPreFunc[i](realKey, repeat);
        if (blocked) {
            return blocked;
        }
    }

    if (repeat) {
        return false;
    }

    for (auto kc: validKeyConfigs) {
        if (kc == nullptr) {
            break;
        }
        if (kc->key == realKey) {
            bool ok = kc->func(kc);
            if (ok) {
                return true;
            }
        }
    }
    return false;
}

static void loadKeyConfig()
{
    int         validCount = 0;
    auto        section = CfgLoad::section("helper.key");

    for (int i = 0; i < ARRAY_SIZE(keyConfigs); i += 1) {
        KeyConfig *     kc = &keyConfigs[i];
        auto keyString = section.loadString(kc->configName);
        auto key = Hotkey::parseKey(keyString);
        if (key == Hotkey::Invalid) {
            continue;
        }
        log_verbose("Map key %d to %s\n", key, kc->configName);
        kc->key = key;
        validKeyConfigs[validCount] = kc;
        validCount += 1;
        if (validCount >= ARRAY_SIZE(validKeyConfigs) - 1) {
            break;
        }
    }
    log_verbose("Valid Keys %d\n", validCount);
    validKeyConfigs[validCount] = nullptr;
}

HWND origD2Hwnd;

// Keep the game window above the taskbar while it is active. The taskbar is a
// WS_EX_TOPMOST window, so the game window has to be topmost too.
// NOTE: D2GL detours SetWindowPos inside the game process and only forwards
// calls whose x/y/cx/cy are all zero, hence the 0,0,0,0 + style-only flags.
static bool windowTopmostEnabled;

static void loadWindowConfig()
{
    windowTopmostEnabled = CfgLoad::section("helper.key").loadBool("always_on_top", false);
    log_verbose("always_on_top = %d\n", windowTopmostEnabled);
}

static void applyWindowTopmost(bool on)
{
    if (origD2Hwnd == nullptr) {
        return;
    }

    LONG    before = GetWindowLongA(origD2Hwnd, GWL_EXSTYLE);
    SetWindowPos(origD2Hwnd, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    LONG    after = GetWindowLongA(origD2Hwnd, GWL_EXSTYLE);
    log_verbose("window topmost %s (ex 0x%08X -> 0x%08X)\n", on ? "on" : "off",
                (unsigned int)before, (unsigned int)after);
}

static int keyModuleInstall()
{
    // const char * dllName = getMapDllName();
    // keyEntryPatch.dllName = dllName;
    // BOOL ok = installPatch(&keyEntryPatch);
    // if (!ok) {
    //     log_warn("Failed to patch key entry\n");
    //     return -1;
    // }

    loadKeyConfig();
    loadWindowConfig();

    return 0;
}

static void keyModuleUninstall()
{
    //uninstallPatch(&keyEntryPatch);
}


LRESULT CALLBACK keyModuleEvent(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam,
                                UINT_PTR uidsubclass, DWORD_PTR dwRefData)
{
    static bool isInGame;

    if (windowTopmostEnabled) {
        switch (uMsg) {
        case WM_ACTIVATE:
            applyWindowTopmost(LOWORD(wParam) != WA_INACTIVE);
            break;
        case WM_ACTIVATEAPP:
            applyWindowTopmost(wParam != 0);
            break;
        case WM_SYSKEYUP:
            // D2GL resets the window to NOTOPMOST on Alt+Enter, re-assert it.
            if (wParam == VK_RETURN && GetForegroundWindow() == hWnd) {
                applyWindowTopmost(true);
            }
            break;
        default:
            break;
        }
    }

    if (!D2Util::inGame()) {
        if (isInGame) {
            isInGame = false;
            Event::trigger(Event::GameEnd, 0, 0);
            //WinTM::inst().onGameStop();
        }
        return DefSubclassProc(hWnd, uMsg, wParam, lParam);
    }

    if (!isInGame) {
        isInGame = true;
        Event::trigger(Event::GameStart, 0, 0);
        // static Timer delayTimer;
        // if (delayTimer.cb == NULL) {
        //     delayTimer.cb = [](Timer *) {
        //         D2ShowMap();
        //     };
        // }
        // WinTM::inst().addTimer(&delayTimer, 500);
    }

    bool        blocked = false;

    switch (uMsg) {
    case WM_LBUTTONDOWN:
        Event::trigger(Event::LeftMouseDown, wParam, lParam);
        break;
    case WM_RBUTTONDOWN:
        Event::trigger(Event::RightMouseDown, wParam, lParam);
        break;
    case WM_TIMER:
        WinTM::inst().onTimer(wParam, &blocked);
        break;
    case WM_SYSKEYDOWN:
    case WM_KEYDOWN:
        blocked = keyDownPatch(wParam, (lParam >> 24) & 0x40);
        break;
    case WM_DESTROY:
        log_trace("WIN destroyed\n");
        RemoveWindowSubclass(hWnd, keyModuleEvent, SUB_ID);
        break;
    default:
        break;
    }
    WinTM::inst().checkTimer();
    if (blocked) {
        return 0;
    }
    auto ret = DefSubclassProc(hWnd, uMsg, wParam, lParam);
    return ret;
}

static void keyModuleOnLoad()
{
    HWND        hWnd = D2GetHwnd();
    if (hWnd == nullptr) {
        log_warn("No window found\n");
        return;
    }

    log_trace("Window ready %p\n", hWnd);
    origD2Hwnd = hWnd;
    SetWindowSubclass(hWnd, keyModuleEvent,  SUB_ID, NULL);
    if (windowTopmostEnabled && GetForegroundWindow() == hWnd) {
        applyWindowTopmost(true);
    }
}

static void keyModuleReload()
{
    memset(validKeyConfigs, 0, sizeof(validKeyConfigs));
    memset(hotkeyConfig, 0, sizeof(hotkeyConfig));
    memset(keyPreFunc, 0, sizeof(keyPreFunc));
    loadKeyConfig();
    loadWindowConfig();
    applyWindowTopmost(windowTopmostEnabled && origD2Hwnd != nullptr && GetForegroundWindow() == origD2Hwnd);
}

void keyRegisterHotkey(uint32_t hotkey, bool (*func)(struct HotkeyConfig * config), void * ctx)
{
    for (int i = 0; i < ARRAY_SIZE(hotkeyConfig); i += 1) {
        if (hotkeyConfig[i].hotKey == Hotkey::Invalid) {
            hotkeyConfig[i].hotKey = hotkey;
            hotkeyConfig[i].func = func;
            hotkeyConfig[i].ctx = ctx;
            break;
        }
    }
}

void keyRegisterHandler(KeyFunc func)
{
    for (int i = 0; i < ARRAY_SIZE(keyPreFunc); i += 1) {
        if (keyPreFunc[i] == nullptr) {
            keyPreFunc[i] = func;
            break;
        }
    }
}

D2HModule keyModule = {
    "Key Module",
    keyModuleInstall,
    keyModuleUninstall,
    keyModuleOnLoad,
    keyModuleReload,
};
