// ==WindhawkMod==
// @id              win-number-virtual-desktop-switch
// @name            Win+Number Virtual Desktop Switch
// @description     Replaces Win+Number (taskbar app launch) with switching to the Nth virtual desktop, like Linux workspaces
// @version         0.1
// @author          YouthHalo
// @github          https://github.com/YouthHalo
// @homepage        https://youthhalo.github.io
// @include         explorer.exe
// @compilerOptions -lole32 -loleaut32 -luuid
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Win+Number Virtual Desktop Switch

Replaces the default Windows behavior of Win+Number (which opens the Nth
taskbar pinned application) with switching to the Nth virtual desktop workspace,
similar to how Super+Number works on Linux desktop environments like GNOME or
KDE.

## Hotkeys

| Hotkey | Action                      |
|--------|-----------------------------|
| Win+1  | Switch to virtual desktop 1 |
| Win+2  | Switch to virtual desktop 2 |
| Win+3  | Switch to virtual desktop 3 |
| ...    | ...                         |
| Win+9  | Switch to virtual desktop 9 |
| Win+0  | Switch to virtual desktop 10|

## Windows Version Support

Select your Windows version in settings for correct functionality:
- Windows 10 (Build < 20348)
- Windows 10 (Build 20348 - 21999)
- Windows 11 (Build 22000 - 22482)
- Windows 11 (Build 22621/22631/23H2)
- Windows 11 (Build 26100+ / 24H2)

## Notes

- The virtual desktops must already exist. This mod does not create new
  desktops.
- If you press Win+N and desktop N doesn't exist, nothing happens.
- The mod intercepts Win+Number globally, so the default taskbar launch
  behavior is completely replaced while the mod is active.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- WindowsVersion: win11_26100
  $name: Windows Version
  $description: Select your Windows build for correct virtual desktop API support
  $options:
    - win10_old: Windows 10 (Build < 20348)
    - win10_20348: Windows 10 (Build 20348 - 21999)
    - win11_22000: Windows 11 (Build 22000 - 22482)
    - win11_22621: Windows 11 (Build 22621/22631/23H2)
    - win11_26100: Windows 11 (Build 26100+ / 24H2)
- MaxDesktops: 10
  $name: Maximum Desktops
  $description: >-
    Number of desktops to register hotkeys for (1-10).
    Win+1 through Win+9, and Win+0 maps to desktop 10. 
    The rest will keep their default behavior, opening the n-th pinned application.
*/
// ==/WindhawkModSettings==

#include <initguid.h>
#include <objbase.h>
#include <objectarray.h>
#include <shobjidl.h>
#include <windows.h>

#define SAFE_RELEASE(p) \
    do {                \
        if (p) {        \
            (p)->Release(); \
            (p) = nullptr;  \
        }               \
    } while (0)

// Settings loaded from the mod configuration.
struct {
    int windowsVersionIndex;
    int maxDesktops;
} settings;

//=============================================================================
// COM CLSIDs and IIDs for Virtual Desktop API (undocumented)
//=============================================================================

static const CLSID CLSID_ImmersiveShell = {
    0xC2F03A33, 0x21F5, 0x47FA,
    {0xB4, 0xBB, 0x15, 0x63, 0x62, 0xA2, 0xF2, 0x39}};

static const CLSID CLSID_VirtualDesktopManagerInternal = {
    0xC5E0CDCA, 0x7B6E, 0x41B2,
    {0x9F, 0xC4, 0xD9, 0x39, 0x75, 0xCC, 0x46, 0x7B}};

//=============================================================================
// Windows Version-Specific Interface IDs
// Microsoft changes these IIDs between Windows builds.
//=============================================================================

struct VersionIIDs {
    IID managerInternal;
    IID virtualDesktop;
    bool usesHMonitor;
};

static const VersionIIDs g_versionIIDs[] = {
    // [0] Windows 10 (Build < 20348)
    {{0xF31574D6, 0xB682, 0x4CDC,
      {0xBD, 0x56, 0x18, 0x27, 0x86, 0x0A, 0xBE, 0xC6}},
     {0xFF72FFDD, 0xBE7E, 0x43FC,
      {0x9C, 0x03, 0xAD, 0x81, 0x68, 0x1E, 0x88, 0xE4}},
     false},

    // [1] Windows 10 (Build 20348 - 21999)
    {{0x094AFE11, 0x44F2, 0x4BA0,
      {0x97, 0x6F, 0x29, 0xA9, 0x7E, 0x26, 0x3E, 0xE0}},
     {0x62FDF88B, 0x11CA, 0x4AFB,
      {0x8B, 0xD8, 0x22, 0x96, 0xDF, 0xAE, 0x49, 0xE2}},
     true},

    // [2] Windows 11 (Build 22000 - 22482)
    {{0xB2F925B9, 0x5A0F, 0x4D2E,
      {0x9F, 0x4D, 0x2B, 0x15, 0x07, 0x59, 0x3C, 0x10}},
     {0x536D3495, 0xB208, 0x4CC9,
      {0xAE, 0x26, 0xDE, 0x81, 0x11, 0x27, 0x5B, 0xF8}},
     true},

    // [3] Windows 11 (Build 22621/22631/23H2)
    {{0xA3175F2D, 0x239C, 0x4BD2,
      {0x8A, 0xA0, 0xEE, 0xBA, 0x8B, 0x0B, 0x13, 0x8E}},
     {0x3F07F4BE, 0xB107, 0x441A,
      {0xAF, 0x0F, 0x39, 0xD8, 0x25, 0x29, 0x07, 0x2C}},
     false},

    // [4] Windows 11 (Build 26100+ / 24H2)
    {{0x53F5CA0B, 0x158F, 0x4124,
      {0x90, 0x0C, 0x05, 0x71, 0x58, 0x06, 0x0B, 0x27}},
     {0x3F07F4BE, 0xB107, 0x441A,
      {0xAF, 0x0F, 0x39, 0xD8, 0x25, 0x29, 0x07, 0x2C}},
     false},
};

//=============================================================================
// COM Interface Definitions (undocumented, reverse-engineered)
//=============================================================================

struct IVirtualDesktop : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE IsViewVisible(IUnknown*, BOOL*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetId(GUID*) = 0;
};

struct IVirtualDesktopManagerInternal : public IUnknown {};

//=============================================================================
// Global State
//=============================================================================

static IServiceProvider* g_pServiceProvider = nullptr;
static IVirtualDesktopManagerInternal* g_pDesktopManagerInternal = nullptr;
static bool g_bInitialized = false;

static HANDLE g_hThread = nullptr;
static DWORD g_threadId = 0;
static HANDLE g_hReadyEvent = nullptr;
static volatile bool g_stopHotkeyThread = false;
static HHOOK g_hKeyboardHook = nullptr;

#define WM_SWITCH_DESKTOP (WM_APP + 1)
#define WM_INIT_VD_API   (WM_APP + 2)

static const int VTABLE_GET_DESKTOPS = 7;
static const int VTABLE_SWITCH_DESKTOP = 9;

//=============================================================================
// Helper Functions
//=============================================================================

template <typename T>
T GetVTableFunction(void* pInterface, int index) {
    return reinterpret_cast<T>(
        (*reinterpret_cast<void***>(pInterface))[index]);
}

bool UsesHMonitorParameter() {
    return g_versionIIDs[settings.windowsVersionIndex].usesHMonitor;
}

int ParseWindowsVersion(PCWSTR str) {
    if (!str) return 4;
    if (wcscmp(str, L"win10_old") == 0) return 0;
    if (wcscmp(str, L"win10_20348") == 0) return 1;
    if (wcscmp(str, L"win11_22000") == 0) return 2;
    if (wcscmp(str, L"win11_22621") == 0) return 3;
    if (wcscmp(str, L"win11_26100") == 0) return 4;
    return 4;
}

//=============================================================================
// Virtual Desktop API Initialization
//=============================================================================

bool InitializeVirtualDesktopAPIOnce() {
    HRESULT hr = CoCreateInstance(CLSID_ImmersiveShell, nullptr,
                                  CLSCTX_LOCAL_SERVER, IID_IServiceProvider,
                                  (void**)&g_pServiceProvider);
    if (FAILED(hr) || !g_pServiceProvider) {
        Wh_Log(L"Failed to create ImmersiveShell: 0x%08X", hr);
        return false;
    }

    hr = g_pServiceProvider->QueryService(
        CLSID_VirtualDesktopManagerInternal,
        g_versionIIDs[settings.windowsVersionIndex].managerInternal,
        (void**)&g_pDesktopManagerInternal);
    if (FAILED(hr) || !g_pDesktopManagerInternal) {
        Wh_Log(L"Failed to get VirtualDesktopManagerInternal: 0x%08X", hr);
        SAFE_RELEASE(g_pServiceProvider);
        return false;
    }

    Wh_Log(L"Virtual Desktop API initialized successfully");
    return true;
}

void CleanupVirtualDesktopAPI() {
    HWND hShell = GetShellWindow();
    if (!hShell || !IsWindow(hShell)) {
        Wh_Log(L"Explorer not available, skipping COM cleanup");
        g_pDesktopManagerInternal = nullptr;
        g_pServiceProvider = nullptr;
        g_bInitialized = false;
        return;
    }

    SAFE_RELEASE(g_pDesktopManagerInternal);
    SAFE_RELEASE(g_pServiceProvider);
    g_bInitialized = false;
}

bool InitializeVirtualDesktopAPI() {
    if (g_bInitialized) return true;
    if (InitializeVirtualDesktopAPIOnce()) {
        g_bInitialized = true;
        return true;
    }
    return false;
}

bool ReinitializeVirtualDesktopAPI() {
    CleanupVirtualDesktopAPI();
    return InitializeVirtualDesktopAPI();
}

//=============================================================================
// VTable Call Helpers
//=============================================================================

template <typename TResult>
HRESULT CallManagerInternal(int vtableIndex, TResult* outResult) {
    if (UsesHMonitorParameter()) {
        auto pfn = GetVTableFunction<
            HRESULT(STDMETHODCALLTYPE*)(void*, HMONITOR, TResult*)>(
            g_pDesktopManagerInternal, vtableIndex);
        HRESULT hr = pfn(g_pDesktopManagerInternal, nullptr, outResult);
        if (FAILED(hr) && ReinitializeVirtualDesktopAPI()) {
            pfn = GetVTableFunction<
                HRESULT(STDMETHODCALLTYPE*)(void*, HMONITOR, TResult*)>(
                g_pDesktopManagerInternal, vtableIndex);
            hr = pfn(g_pDesktopManagerInternal, nullptr, outResult);
        }
        return hr;
    } else {
        auto pfn = GetVTableFunction<
            HRESULT(STDMETHODCALLTYPE*)(void*, TResult*)>(
            g_pDesktopManagerInternal, vtableIndex);
        HRESULT hr = pfn(g_pDesktopManagerInternal, outResult);
        if (FAILED(hr) && ReinitializeVirtualDesktopAPI()) {
            pfn = GetVTableFunction<
                HRESULT(STDMETHODCALLTYPE*)(void*, TResult*)>(
                g_pDesktopManagerInternal, vtableIndex);
            hr = pfn(g_pDesktopManagerInternal, outResult);
        }
        return hr;
    }
}

template <typename TArg>
HRESULT CallManagerInternalWithArg(int vtableIndex, TArg arg) {
    if (UsesHMonitorParameter()) {
        auto pfn = GetVTableFunction<
            HRESULT(STDMETHODCALLTYPE*)(void*, HMONITOR, TArg)>(
            g_pDesktopManagerInternal, vtableIndex);
        HRESULT hr = pfn(g_pDesktopManagerInternal, nullptr, arg);
        if (FAILED(hr) && ReinitializeVirtualDesktopAPI()) {
            pfn = GetVTableFunction<
                HRESULT(STDMETHODCALLTYPE*)(void*, HMONITOR, TArg)>(
                g_pDesktopManagerInternal, vtableIndex);
            hr = pfn(g_pDesktopManagerInternal, nullptr, arg);
        }
        return hr;
    } else {
        auto pfn = GetVTableFunction<
            HRESULT(STDMETHODCALLTYPE*)(void*, TArg)>(
            g_pDesktopManagerInternal, vtableIndex);
        HRESULT hr = pfn(g_pDesktopManagerInternal, arg);
        if (FAILED(hr) && ReinitializeVirtualDesktopAPI()) {
            pfn = GetVTableFunction<
                HRESULT(STDMETHODCALLTYPE*)(void*, TArg)>(
                g_pDesktopManagerInternal, vtableIndex);
            hr = pfn(g_pDesktopManagerInternal, arg);
        }
        return hr;
    }
}

//=============================================================================
// Virtual Desktop Operations
//=============================================================================

IObjectArray* GetDesktops() {
    if (!g_pDesktopManagerInternal) return nullptr;
    IObjectArray* desktops = nullptr;
    HRESULT hr = CallManagerInternal(VTABLE_GET_DESKTOPS, &desktops);
    if (FAILED(hr) || !desktops) {
        Wh_Log(L"GetDesktops failed: 0x%08X", hr);
        return nullptr;
    }
    return desktops;
}

IVirtualDesktop* GetDesktopByIndex(int index) {
    IObjectArray* desktops = GetDesktops();
    if (!desktops) return nullptr;

    UINT count = 0;
    desktops->GetCount(&count);
    if (index < 0 || (UINT)index >= count) {
        desktops->Release();
        return nullptr;
    }

    IVirtualDesktop* desktop = nullptr;
    HRESULT hr = desktops->GetAt(
        index, g_versionIIDs[settings.windowsVersionIndex].virtualDesktop,
        (void**)&desktop);
    desktops->Release();
    if (FAILED(hr)) return nullptr;
    return desktop;
}

bool SwitchToDesktop(IVirtualDesktop* desktop) {
    if (!g_pDesktopManagerInternal || !desktop) return false;
    HRESULT hr = CallManagerInternalWithArg(VTABLE_SWITCH_DESKTOP, desktop);
    if (FAILED(hr)) Wh_Log(L"SwitchToDesktop failed: 0x%08X", hr);
    return SUCCEEDED(hr);
}

bool GoToDesktopNum(int desktopNum) {
    if (!InitializeVirtualDesktopAPI() || desktopNum <= 0) return false;

    IVirtualDesktop* targetDesktop = GetDesktopByIndex(desktopNum - 1);
    if (!targetDesktop) {
        Wh_Log(L"Desktop %d not found (may not exist yet)", desktopNum);
        return false;
    }

    bool success = SwitchToDesktop(targetDesktop);
    targetDesktop->Release();

    if (success) {
        Wh_Log(L"Switched to desktop %d", desktopNum);
    }
    return success;
}

//=============================================================================
// Low-Level Keyboard Hook
//=============================================================================

LRESULT CALLBACK LowLevelKeyboardProc(int nCode, WPARAM wParam,
                                       LPARAM lParam) {
    if (nCode == HC_ACTION) {
        KBDLLHOOKSTRUCT* pKbd = (KBDLLHOOKSTRUCT*)lParam;

        // Skip injected events to avoid recursion from our SendInput calls.
        if (!(pKbd->flags & LLKHF_INJECTED)) {
            bool winHeld = (GetAsyncKeyState(VK_LWIN) & 0x8000) ||
                           (GetAsyncKeyState(VK_RWIN) & 0x8000);

            if (winHeld) {
                if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN) {
                    int desktopNum = -1;
                    if (pKbd->vkCode >= '1' && pKbd->vkCode <= '9') {
                        desktopNum = pKbd->vkCode - '0';
                    } else if (pKbd->vkCode == '0') {
                        desktopNum = 10;
                    }

                    if (desktopNum > 0 &&
                        desktopNum <= settings.maxDesktops) {
                        // Post to our thread to switch desktops.
                        PostThreadMessage(g_threadId, WM_SWITCH_DESKTOP,
                                         (WPARAM)desktopNum, 0);

                        // Prevent Start menu from opening when Win key is
                        // released: inject a dummy key press+release so the
                        // system knows another key was used during the Win
                        // hold (the injected events have LLKHF_INJECTED and
                        // are skipped by us above).
                        INPUT inputs[2] = {};
                        inputs[0].type = INPUT_KEYBOARD;
                        inputs[0].ki.wVk = 0xFF;
                        inputs[1].type = INPUT_KEYBOARD;
                        inputs[1].ki.wVk = 0xFF;
                        inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
                        SendInput(2, inputs, sizeof(INPUT));

                        return 1;  // Consume the digit key.
                    }
                } else if (wParam == WM_KEYUP || wParam == WM_SYSKEYUP) {
                    // Also consume digit key-up while Win is held, to stop
                    // explorer from seeing a partial Win+Number sequence.
                    if (pKbd->vkCode >= '0' && pKbd->vkCode <= '9') {
                        int desktopNum = (pKbd->vkCode == '0')
                                             ? 10
                                             : (int)(pKbd->vkCode - '0');
                        if (desktopNum <= settings.maxDesktops) {
                            return 1;
                        }
                    }
                }
            }
        }
    }
    return CallNextHookEx(g_hKeyboardHook, nCode, wParam, lParam);
}

//=============================================================================
// Keyboard Hook Thread
//=============================================================================

DWORD WINAPI HotkeyThreadProc(LPVOID) {
    g_threadId = GetCurrentThreadId();
    Wh_Log(L"Hotkey thread started, thread ID: %lu", g_threadId);

    HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Wh_Log(L"CoInitializeEx result: 0x%08X", coHr);

    // Create message queue.
    MSG msg;
    PeekMessage(&msg, nullptr, 0, 0, PM_NOREMOVE);

    // Install the low-level keyboard hook.
    g_hKeyboardHook = SetWindowsHookEx(WH_KEYBOARD_LL,
                                        LowLevelKeyboardProc, nullptr, 0);
    if (!g_hKeyboardHook) {
        Wh_Log(L"Failed to install keyboard hook (error %lu)",
               GetLastError());
    } else {
        Wh_Log(L"Low-level keyboard hook installed");
    }

    SetEvent(g_hReadyEvent);

    // Initialize the Virtual Desktop API asynchronously so the message loop
    // is already running — WH_KEYBOARD_LL needs an active message pump.
    PostThreadMessage(g_threadId, WM_INIT_VD_API, 0, 0);

    // Message loop.
    while (!g_stopHotkeyThread) {
        DWORD waitResult =
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 100, QS_ALLINPUT);

        if (waitResult == WAIT_OBJECT_0) {
            while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) {
                    goto cleanup;
                }
                if (msg.message == WM_INIT_VD_API) {
                    if (!InitializeVirtualDesktopAPI()) {
                        Wh_Log(L"Virtual Desktop API failed to "
                               L"initialize (will retry on first switch)");
                    }
                }
                if (msg.message == WM_SWITCH_DESKTOP) {
                    int desktopNum = (int)msg.wParam;

                    if (!g_bInitialized &&
                        !InitializeVirtualDesktopAPI()) {
                        Wh_Log(L"Desktop switch ignored: API not "
                               L"initialized");
                        continue;
                    }

                    Wh_Log(L"Switching to desktop %d", desktopNum);
                    GoToDesktopNum(desktopNum);
                }
            }
        }
    }

cleanup:
    if (g_hKeyboardHook) {
        UnhookWindowsHookEx(g_hKeyboardHook);
        g_hKeyboardHook = nullptr;
        Wh_Log(L"Keyboard hook removed");
    }

    CleanupVirtualDesktopAPI();
    if (SUCCEEDED(coHr)) {
        CoUninitialize();
    }
    Wh_Log(L"Hotkey thread exiting");
    return 0;
}

bool StartHotkeyThread() {
    g_stopHotkeyThread = false;
    g_hReadyEvent = CreateEvent(nullptr, TRUE, FALSE, nullptr);
    if (!g_hReadyEvent) {
        Wh_Log(L"Failed to create ready event");
        return false;
    }

    g_hThread = CreateThread(nullptr, 0, HotkeyThreadProc, nullptr, 0, nullptr);
    if (!g_hThread) {
        Wh_Log(L"Failed to create hotkey thread");
        CloseHandle(g_hReadyEvent);
        g_hReadyEvent = nullptr;
        return false;
    }

    WaitForSingleObject(g_hReadyEvent, 5000);
    CloseHandle(g_hReadyEvent);
    g_hReadyEvent = nullptr;
    return true;
}

void StopHotkeyThread() {
    if (!g_hThread) return;

    g_stopHotkeyThread = true;
    if (g_threadId) {
        PostThreadMessage(g_threadId, WM_QUIT, 0, 0);
    }

    WaitForSingleObject(g_hThread, 5000);
    CloseHandle(g_hThread);
    g_hThread = nullptr;
    g_threadId = 0;
}

//=============================================================================
// Settings & Windhawk Callbacks
//=============================================================================

void LoadSettings() {
    PCWSTR versionStr = Wh_GetStringSetting(L"WindowsVersion");
    settings.windowsVersionIndex = ParseWindowsVersion(versionStr);
    Wh_FreeStringSetting(versionStr);

    settings.maxDesktops = Wh_GetIntSetting(L"MaxDesktops");
    if (settings.maxDesktops < 1) settings.maxDesktops = 1;
    if (settings.maxDesktops > 10) settings.maxDesktops = 10;

    Wh_Log(L"Settings: WindowsVersion=%d, MaxDesktops=%d",
           settings.windowsVersionIndex, settings.maxDesktops);
}

// The mod is being initialized, load settings and start the hotkey thread.
BOOL Wh_ModInit() {
    Wh_Log(L"Init");

    LoadSettings();

    if (!StartHotkeyThread()) {
        Wh_Log(L"Failed to start hotkey thread");
        return FALSE;
    }

    Wh_Log(L"Mod initialized successfully");
    return TRUE;
}

// The mod is being unloaded, stop the hotkey thread and free resources.
void Wh_ModUninit() {
    Wh_Log(L"Uninit");

    StopHotkeyThread();
}

// The mod settings were changed, reload them.
void Wh_ModSettingsChanged() {
    Wh_Log(L"SettingsChanged");

    StopHotkeyThread();
    LoadSettings();

    if (!StartHotkeyThread()) {
        Wh_Log(L"Failed to restart hotkey thread after settings change");
    }
}
