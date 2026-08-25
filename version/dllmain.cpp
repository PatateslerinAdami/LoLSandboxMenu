#include "pch.h"
#include <windows.h>
#include <d3d9.h>
#include "MinHook.h"
#include <cstdio>  
#include <cmath>   
#include "imgui.h"
#include "imgui_impl_dx9.h"
#include "imgui_impl_win32.h"
#include <cstdint>

#pragma comment(lib, "d3d9.lib")

#pragma comment(linker, "/export:GetFileVersionInfoA=C:\\Windows\\System32\\version.GetFileVersionInfoA")
#pragma comment(linker, "/export:GetFileVersionInfoByHandle=C:\\Windows\\System32\\version.GetFileVersionInfoByHandle")
#pragma comment(linker, "/export:GetFileVersionInfoExA=C:\\Windows\\System32\\version.GetFileVersionInfoExA")
#pragma comment(linker, "/export:GetFileVersionInfoExW=C:\\Windows\\System32\\version.GetFileVersionInfoExW")
#pragma comment(linker, "/export:GetFileVersionInfoSizeA=C:\\Windows\\System32\\version.GetFileVersionInfoSizeA")
#pragma comment(linker, "/export:GetFileVersionInfoSizeExA=C:\\Windows\\System32\\version.GetFileVersionInfoSizeExA")
#pragma comment(linker, "/export:GetFileVersionInfoSizeExW=C:\\Windows\\System32\\version.GetFileVersionInfoSizeExW")
#pragma comment(linker, "/export:GetFileVersionInfoSizeW=C:\\Windows\\System32\\version.GetFileVersionInfoSizeW")
#pragma comment(linker, "/export:GetFileVersionInfoW=C:\\Windows\\System32\\version.GetFileVersionInfoW")
#pragma comment(linker, "/export:VerFindFileA=C:\\Windows\\System32\\version.VerFindFileA")
#pragma comment(linker, "/export:VerFindFileW=C:\\Windows\\System32\\version.VerFindFileW")
#pragma comment(linker, "/export:VerInstallFileA=C:\\Windows\\System32\\version.VerInstallFileA")
#pragma comment(linker, "/export:VerInstallFileW=C:\\Windows\\System32\\version.VerInstallFileW")
#pragma comment(linker, "/export:VerLanguageNameA=C:\\Windows\\System32\\version.VerLanguageNameA")
#pragma comment(linker, "/export:VerLanguageNameW=C:\\Windows\\System32\\version.VerLanguageNameW")
#pragma comment(linker, "/export:VerQueryValueA=C:\\Windows\\System32\\version.VerQueryValueA")
#pragma comment(linker, "/export:VerQueryValueW=C:\\Windows\\System32\\version.VerQueryValueW")

#pragma pack(push, 1)
struct ModCmd_Speed {
    uint8_t packetId = 221;//idk seemed like a packet we wont use
    uint8_t commandId = 1;   
    float speed;             
    uint16_t magic = 0x1337; 
};
#pragma pack(pop)

uintptr_t moduleBase = 0;
uintptr_t hudManagerOffset = 0x02978D24;
uintptr_t gameClockOffset = 0x029791A8;
uintptr_t rendererOffset = 0x02979078;
bool showMenu = false;
bool imguiInitialized = false;
HWND gameWindow = NULL;

void* g_ClientEnet = nullptr;

int freezeHotkey = VK_F4;
bool isAssigningHotkey = false;
float preFreezeSpeed = 1.0f;

typedef bool(__thiscall* SendToServer_t)(void* thisPtr, size_t PacketSize, const void* PacketData, unsigned char channel, int Protocol);
SendToServer_t GameSendToServer = nullptr;

typedef bool(__thiscall* AppUpdate_t)(void* thisPtr);
AppUpdate_t OriginalAppUpdate = nullptr;

typedef void(__cdecl* enet_free_t)(void* memory);
enet_free_t OriginalEnetFree = nullptr;

void SendSpeedToServer(float speed) {
    if (g_ClientEnet != nullptr) {
        ModCmd_Speed pkt;
        pkt.speed = speed; 
        GameSendToServer(g_ClientEnet, sizeof(pkt), &pkt, 2, 0);
    }
}

bool __fastcall HookedAppUpdate(void* thisPtr, void* edx) {
    if (g_ClientEnet == nullptr) {
        g_ClientEnet = thisPtr;
    }
    return OriginalAppUpdate(thisPtr);
}

void __cdecl HookedEnetFree(void* memory) {
    if (memory) {
        uint8_t* data = (uint8_t*)memory;
        __try {
            if (data[0] == 221) {

                uint8_t commandId = data[1];
                if (commandId == 1) { 
                    ModCmd_Speed* pkt = (ModCmd_Speed*)data;

                    if (pkt->magic == 0x1337) {
                        if (pkt->speed >= 0.0f && pkt->speed <= 10.0f) {
                            uintptr_t gameClockPtr = *(uintptr_t*)(moduleBase + gameClockOffset);
                            if (gameClockPtr != 0) {
                                double* timeMultiplier = (double*)(gameClockPtr + 0x10);
                                *timeMultiplier = (double)pkt->speed;
                            }
                        }
                    }
                }
                // at no
            }
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    OriginalEnetFree(memory);
}

typedef HRESULT(APIENTRY* EndScene_t)(IDirect3DDevice9* pDevice);
EndScene_t OriginalEndScene = nullptr;

typedef HRESULT(APIENTRY* Reset_t)(IDirect3DDevice9* pDevice, D3DPRESENT_PARAMETERS* pPresentationParameters);
Reset_t OriginalReset = nullptr;

WNDPROC OriginalWndProc = nullptr;
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

LRESULT CALLBACK HookedWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (uMsg == WM_KEYDOWN) {
        bool isAutoRepeat = (lParam & 0x40000000) != 0;

        if (wParam == VK_INSERT && !isAutoRepeat) {
            showMenu = !showMenu;
            return true;
        }

        if (isAssigningHotkey && !isAutoRepeat) {
            if (wParam != VK_ESCAPE) {
                freezeHotkey = wParam;
            }
            isAssigningHotkey = false;
            return true;
        }

        if (wParam == freezeHotkey && !isAutoRepeat && !isAssigningHotkey) {
            uintptr_t gameClockPtr = *(uintptr_t*)(moduleBase + gameClockOffset);
            if (gameClockPtr != 0) {
                double* timeMultiplier = (double*)(gameClockPtr + 0x10);
                if (*timeMultiplier > 0.01) {
                    preFreezeSpeed = (float)*timeMultiplier;
                    *timeMultiplier = 0;
                    SendSpeedToServer(0);
                }
                else {
                    *timeMultiplier = preFreezeSpeed;
                    SendSpeedToServer(preFreezeSpeed);
                }
            }
            return true;
        }
    }

    if (showMenu && imguiInitialized) {
        ImGui_ImplWin32_WndProcHandler(hWnd, uMsg, wParam, lParam);

        ImGuiIO& io = ImGui::GetIO();
        if (io.WantCaptureMouse) {
            if (uMsg == WM_LBUTTONDOWN || uMsg == WM_LBUTTONUP ||
                uMsg == WM_RBUTTONDOWN || uMsg == WM_RBUTTONUP ||
                uMsg == WM_MBUTTONDOWN || uMsg == WM_MBUTTONUP ||
                uMsg == WM_MOUSEWHEEL || uMsg == WM_MOUSEHWHEEL) {
                return TRUE;
            }
        }
        if (io.WantCaptureKeyboard) {
            if (uMsg == WM_KEYDOWN || uMsg == WM_KEYUP || uMsg == WM_SYSKEYDOWN || uMsg == WM_SYSKEYUP || uMsg == WM_CHAR) {
                return TRUE;
            }
        }
    }

    return CallWindowProc(OriginalWndProc, hWnd, uMsg, wParam, lParam);
}

HRESULT APIENTRY HookedReset(IDirect3DDevice9* pDevice, D3DPRESENT_PARAMETERS* pPresentationParameters) {
    if (imguiInitialized) {
        ImGui_ImplDX9_InvalidateDeviceObjects();
    }
    HRESULT hr = OriginalReset(pDevice, pPresentationParameters);
    if (hr >= 0 && imguiInitialized) {
        ImGui_ImplDX9_CreateDeviceObjects();
    }
    return hr;
}

HRESULT APIENTRY HookedEndScene(IDirect3DDevice9* pDevice) {
    if (!imguiInitialized) {
        ImGui::CreateContext();

        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

        ImGui_ImplWin32_Init(gameWindow);
        ImGui_ImplDX9_Init(pDevice);
        OriginalWndProc = (WNDPROC)SetWindowLongPtr(gameWindow, GWL_WNDPROC, (LONG_PTR)HookedWndProc);
        imguiInitialized = true;
    }

    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    if (showMenu) {
        ImGui::Begin("Mod Menu (Press INSERT to hide)");

        ImGui::SeparatorText("Hotkeys");
        ImGui::Text("Toggle Freeze:");
        ImGui::SameLine();

        if (isAssigningHotkey) {
            ImGui::Button("[ Press any key... ]");
        }
        else {
            char keyName[64] = "Unknown";
            UINT scanCode = MapVirtualKeyA(freezeHotkey, MAPVK_VK_TO_VSC);
            GetKeyNameTextA(scanCode << 16, keyName, sizeof(keyName));

            char buttonLabel[128];
            sprintf_s(buttonLabel, "[ %s ]##freezeKey", keyName);

            if (ImGui::Button(buttonLabel)) {
                isAssigningHotkey = true;
            }
        }

        ImGui::SeparatorText("Game Speed");
        uintptr_t gameClockPtr = *(uintptr_t*)(moduleBase + gameClockOffset);
        if (gameClockPtr != 0) {
            double* timeMultiplier = (double*)(gameClockPtr + 0x10);

            static float sliderSpeed = (float)*timeMultiplier;

            ImGui::SliderFloat("Time Scale", &sliderSpeed, 0.0f, 5.0f, "%.2fx");

            if (ImGui::IsItemDeactivatedAfterEdit()) {
                *timeMultiplier = (double)sliderSpeed;
                SendSpeedToServer(sliderSpeed);
            }

            if (!ImGui::IsItemActive()) {
                sliderSpeed = (float)*timeMultiplier;
            }

            if (ImGui::Button("Freeze (0x)")) {
                *timeMultiplier = 0;
                SendSpeedToServer(0);
            }
            ImGui::SameLine();

            if (ImGui::Button("Normal (1x)")) {
                *timeMultiplier = 1.0;
                SendSpeedToServer(1.0f);
            }
            ImGui::SameLine();

            if (ImGui::Button("Fast (3x)")) {
                *timeMultiplier = 3.0;
                SendSpeedToServer(3.0f);
            }
        }

        ImGui::SeparatorText("Camera Settings");
        uintptr_t hudManagerPtr = *(uintptr_t*)(moduleBase + hudManagerOffset);
        if (hudManagerPtr != 0) {
            uintptr_t hudCameraLogicPtr = *(uintptr_t*)(hudManagerPtr + 0x0);
            if (hudCameraLogicPtr != 0) {

                int* cameraMode = (int*)(hudCameraLogicPtr + 0x1C0);
                ImGui::RadioButton("Topdown (Normal)", cameraMode, 0); ImGui::SameLine();
                ImGui::RadioButton("FPS (Free Cam)", cameraMode, 1); ImGui::SameLine();
                ImGui::RadioButton("TPS (Third Person)", cameraMode, 2);

                float* fov = (float*)(hudCameraLogicPtr + 0x130);
                ImGui::SliderFloat("Field of View (FOV)", fov, 10.0f, 120.0f, "%.1f");

                float* freeCamSpeed = (float*)(hudCameraLogicPtr + 0x04);
                ImGui::SliderFloat("Free Cam Speed", freeCamSpeed, 100.0f, 5000.0f, "%.1f");
            }
        }

        uintptr_t globalFarClipOffset = 0x00E39610;
        float* renderDistance = (float*)(moduleBase + globalFarClipOffset);
        if (renderDistance) {
            ImGui::SliderFloat("Render Distance", renderDistance, 5000.0f, 50000.0f, "%.1f");
        }

        ImGui::End();
    }

    ImGui::EndFrame();
    ImGui::Render();
    ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());

    return OriginalEndScene(pDevice);
}

DWORD WINAPI MainThread(LPVOID lpReserved) {
    moduleBase = (uintptr_t)GetModuleHandle(NULL);

    while (gameWindow == NULL) {
        gameWindow = FindWindowA(NULL, "League of Legends (TM) Client");
        Sleep(100);
    }

    IDirect3D9* pD3D = Direct3DCreate9(D3D_SDK_VERSION);
    if (!pD3D) return 0;

    D3DPRESENT_PARAMETERS d3dpp = { 0 };
    d3dpp.Windowed = TRUE;
    d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    d3dpp.hDeviceWindow = gameWindow;

    IDirect3DDevice9* pDummyDevice = nullptr;
    if (FAILED(pD3D->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, gameWindow, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &d3dpp, &pDummyDevice))) {
        pD3D->Release();
        return 0;
    }

    void** vTable = *(void***)pDummyDevice;
    void* endSceneAddress = vTable[42];
    void* resetAddress = vTable[16];

    GameSendToServer = (SendToServer_t)(moduleBase + 0x4F77D0);
    void* appUpdateAddr = (void*)(moduleBase + 0x4F7AA0);

    MH_Initialize();
    MH_CreateHook(endSceneAddress, &HookedEndScene, (void**)&OriginalEndScene);
    MH_CreateHook(resetAddress, &HookedReset, (void**)&OriginalReset);
    MH_CreateHook(appUpdateAddr, &HookedAppUpdate, (void**)&OriginalAppUpdate);
    MH_EnableHook(MH_ALL_HOOKS);

    void** enet_free_ptr = (void**)(moduleBase + 0xE2587C);
    OriginalEnetFree = (enet_free_t)(*enet_free_ptr);

    DWORD oldProtect;
    VirtualProtect(enet_free_ptr, sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtect);
    *enet_free_ptr = (void*)HookedEnetFree;
    VirtualProtect(enet_free_ptr, sizeof(void*), oldProtect, &oldProtect);

    pDummyDevice->Release();
    pD3D->Release();

    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
        CreateThread(nullptr, 0, MainThread, hModule, 0, nullptr);
    }
    return TRUE;
}