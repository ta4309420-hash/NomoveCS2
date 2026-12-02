#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <d3d11.h>
#include <tchar.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <string>

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "shell32.lib")

static ID3D11Device* g_device = nullptr;
static ID3D11DeviceContext* g_context = nullptr;
static IDXGISwapChain* g_swapChain = nullptr;
static ID3D11RenderTargetView* g_mainRTV = nullptr;
static HWND g_hwnd = nullptr;

static bool g_showDemo = false;
static bool g_launchRequested = false;
static std::wstring g_launchStatus = L"Ready";
static bool g_espDemo = true;
static bool g_aimRunning = false;
static bool g_triggerRunning = false;
static bool g_signalGreen = false;
static bool g_waitingSignal = false;
static bool g_hit = false;
static int g_tab = 0;
static int g_hits = 0;
static float g_sensitivity = 1.0f;
static float g_aimReactionMs = 250.0f;
static float g_aimFov = 90.0f;
static bool g_aimAssistDemo = true;
static bool g_bunnyhopDemo = false;
static bool g_antiAimDemo = false;
static float g_bhopIntervalMs = 80.0f;
static float g_antiAimAngle = 180.0f;
static bool g_espPlayers = true;
static bool g_espItems = true;
static bool g_espGrenades = true;
static bool g_espSmoke = true;
static bool g_espMolotov = true;
static float g_grenadeFuse = 1.5f;
static float g_grenadeRadius = 120.0f;
static int g_skinChoice = 0;
static bool g_skinPreview = true;
static float g_triggerDelayMs = 100.0f;
static float g_triggerTolerance = 50.0f;
static float g_reactionMs = 0.0f;
static float g_signalAt = 0.0f;
static ImVec2 g_target(450, 260);
static ImVec2 g_fieldMin(250, 105);
static ImVec2 g_fieldMax(760, 500);

static void CreateRenderTarget() {
    ID3D11Texture2D* backBuffer = nullptr;
    g_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    if (backBuffer) {
        g_device->CreateRenderTargetView(backBuffer, nullptr, &g_mainRTV);
        backBuffer->Release();
    }
}
static void CleanupRenderTarget() {
    if (g_mainRTV) { g_mainRTV->Release(); g_mainRTV = nullptr; }
}
static bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT flags = 0;
#ifdef _DEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
    D3D_FEATURE_LEVEL level{};
    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
        flags, levels, 2, D3D11_SDK_VERSION, &sd, &g_swapChain, &g_device, &level, &g_context);
    if (FAILED(hr)) return false;
    CreateRenderTarget();
    return true;
}
static void CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (g_swapChain) { g_swapChain->Release(); g_swapChain = nullptr; }
    if (g_context) { g_context->Release(); g_context = nullptr; }
    if (g_device) { g_device->Release(); g_device = nullptr; }
}
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return 1;
    switch (msg) {
    case WM_SIZE:
        if (g_device && wParam != SIZE_MINIMIZED) {
            CleanupRenderTarget();
            g_swapChain->ResizeBuffers(0, (UINT)LOWORD(lParam), (UINT)HIWORD(lParam), DXGI_FORMAT_UNKNOWN, 0);
            CreateRenderTarget();
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hWnd, msg, wParam, lParam);
}
static void LaunchCS2ViaSteam() {
    // Steam protocol starts Steam if needed, then requests the CS2 app (AppID 730).
    HINSTANCE result = ShellExecuteW(nullptr, L"open", L"steam://rungameid/730",
                                     nullptr, nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)result <= 32) {
        g_launchStatus = L"Could not open Steam protocol. Check Steam installation.";
    } else {
        g_launchStatus = L"Steam launch request sent. Waiting for CS2...";
        g_launchRequested = true;
    }
}
static void ApplyTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 10.0f; s.ChildRounding = 8.0f; s.FrameRounding = 6.0f;
    s.PopupRounding = 6.0f; s.ScrollbarRounding = 8.0f; s.GrabRounding = 6.0f;
    s.WindowPadding = ImVec2(16, 14); s.FramePadding = ImVec2(10, 7);
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.035f, 0.045f, 0.075f, 1.0f);
    c[ImGuiCol_ChildBg] = ImVec4(0.055f, 0.070f, 0.105f, 1.0f);
    c[ImGuiCol_Border] = ImVec4(0.10f, 0.45f, 0.55f, 0.55f);
    c[ImGuiCol_FrameBg] = ImVec4(0.08f, 0.11f, 0.16f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.08f, 0.30f, 0.34f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.02f, 0.34f, 0.38f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.02f, 0.55f, 0.58f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.02f, 0.42f, 0.48f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.02f, 0.30f, 0.35f, 1.0f);
    c[ImGuiCol_CheckMark] = ImVec4(0.20f, 0.95f, 0.80f, 1.0f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.10f, 0.85f, 0.78f, 1.0f);
}
static void SaveConfig() {
    FILE* f = nullptr;
    fopen_s(&f, "config.ini", "w");
    if (f) { fprintf(f, "sensitivity=%.3f\nesp_demo=%d\n", g_sensitivity, g_espDemo ? 1 : 0); fclose(f); }
}
static void LoadConfig() {
    FILE* f = nullptr;
    fopen_s(&f, "config.ini", "r");
    if (!f) return;
    char key[64]; float value = 0;
    while (fscanf_s(f, "%63[^=]=%f\n", key, (unsigned)_countof(key), &value) == 2) {
        if (std::string(key) == "sensitivity") g_sensitivity = value;
        if (std::string(key) == "esp_demo") g_espDemo = value != 0;
    }
    fclose(f);
}
static void DrawField() {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 size(520, 360);
    ImVec2 end(p.x + size.x, p.y + size.y);
    dl->AddRectFilled(p, end, IM_COL32(10, 18, 31, 255), 8.0f);
    for (int x = 0; x < 13; ++x)
        dl->AddLine(ImVec2(p.x + x * 40, p.y), ImVec2(p.x + x * 40, end.y), IM_COL32(28, 48, 65, 100));
    for (int y = 0; y < 10; ++y)
        dl->AddLine(ImVec2(p.x, p.y + y * 40), ImVec2(end.x, p.y + y * 40), IM_COL32(28, 48, 65, 100));

    if (g_espDemo) {
        const ImVec2 pts[] = { {p.x+95,p.y+90}, {p.x+270,p.y+170}, {p.x+410,p.y+260} };
        for (int i = 0; i < 3; ++i) {
            ImVec2 a(pts[i].x - 20, pts[i].y - 30), b(pts[i].x + 20, pts[i].y + 30);
            if (g_espPlayers) {
                dl->AddRect(a, b, IM_COL32(40, 235, 190, 255), 2.0f, 0, 2.0f);
                dl->AddText(ImVec2(a.x - 8, a.y - 18), IM_COL32(90, 255, 215, 255), "BOT");
            }
        }
        if (g_espItems) {
            dl->AddCircleFilled(ImVec2(p.x+175,p.y+285), 7, IM_COL32(250,210,80,255));
            dl->AddText(ImVec2(p.x+188,p.y+278), IM_COL32(250,220,120,255), "ITEM");
        }
        if (g_espGrenades) {
            ImVec2 start(p.x+340,p.y+65), land(p.x+390,p.y+230);
            dl->AddCircleFilled(start, 6, IM_COL32(255,170,60,255));
            dl->AddLine(start, land, IM_COL32(255,170,60,255), 2.0f);
            dl->AddCircle(land, g_grenadeRadius*0.20f, IM_COL32(255,170,60,220), 48, 2.0f);
            dl->AddText(ImVec2(land.x-30,land.y+24), IM_COL32(255,190,100,255), "LANDING");
        }
        if (g_espSmoke) dl->AddCircle(ImVec2(p.x+110,p.y+270), 28, IM_COL32(160,180,200,220), 32, 2.0f);
        if (g_espMolotov) dl->AddCircle(ImVec2(p.x+455,p.y+95), 24, IM_COL32(255,90,40,230), 32, 2.0f);
    }
    if (g_aimRunning) {
        ImVec2 center(p.x + g_target.x - 250, p.y + g_target.y - 180);
        dl->AddCircle(center, 16, IM_COL32(255, 90, 120, 255), 32, 2.5f);
        dl->AddLine(ImVec2(center.x - 24, center.y), ImVec2(center.x + 24, center.y), IM_COL32(255,90,120,255));
        dl->AddLine(ImVec2(center.x, center.y - 24), ImVec2(center.x, center.y + 24), IM_COL32(255,90,120,255));
    }
    ImGui::Dummy(size);
    if (g_aimRunning && ImGui::IsMouseClicked(0)) {
        ImVec2 m = ImGui::GetIO().MousePos;
        if (m.x >= p.x && m.x <= end.x && m.y >= p.y && m.y <= end.y) {
            ImVec2 center(p.x + g_target.x - 250, p.y + g_target.y - 180);
            if (std::sqrt((m.x-center.x)*(m.x-center.x) + (m.y-center.y)*(m.y-center.y)) < 28.0f) {
                ++g_hits;
                g_target = ImVec2((float)(290 + rand()%430), (float)(210 + rand()%250));
            }
        }
    }
}
static void DrawUI() {
    ImGui::SetNextWindowSize(ImVec2(820, 610), ImGuiCond_FirstUseEver);
    ImGui::Begin("NOMOVECS2  //  TRAINING LAB", nullptr, ImGuiWindowFlags_NoCollapse);
    ImGui::TextColored(ImVec4(0.15f, 0.95f, 0.82f, 1), "NOMOVE"); ImGui::SameLine();
    ImGui::TextDisabled("standalone demo  |  build 0.1");
    ImGui::Separator();
    const char* tabs[] = { "Dashboard", "Aim Trainer", "ESP Demo", "Recoil", "Trigger", "Config" };
    for (int i = 0; i < 6; ++i) {
        if (i) ImGui::SameLine();
        if (ImGui::Selectable(tabs[i], g_tab == i, 0, ImVec2(118, 30))) g_tab = i;
    }
    ImGui::Separator();
    if (g_tab == 0) {
        ImGui::Text("Welcome to NomoveCS2");
        ImGui::TextWrapped("Standalone C++ / ImGui companion. It does not modify CS2 files or inject code.");
        ImGui::Spacing();
        ImGui::BeginChild("launcher_panel", ImVec2(0, 112), true);
        ImGui::Text("QUICK LAUNCH");
        ImGui::TextDisabled("Steam will be opened if needed; then Steam receives the CS2 launch request.");
        if (ImGui::Button("LAUNCH STEAM + CS2", ImVec2(220, 38))) {
            LaunchCS2ViaSteam();
        }
        ImGui::SameLine();
        if (ImGui::Button("Open Steam", ImVec2(120, 38))) {
            HINSTANCE result = ShellExecuteW(nullptr, L"open", L"steam://open/main", nullptr, nullptr, SW_SHOWNORMAL);
            if ((INT_PTR)result <= 32) g_launchStatus = L"Could not open Steam.";
            else g_launchStatus = L"Steam open request sent.";
        }
        ImGui::Text("Status: %ls", g_launchStatus.c_str());
        ImGui::EndChild();
        ImGui::Spacing();
        ImGui::BulletText("Aim Trainer — click the moving target.");
        ImGui::BulletText("ESP Demo — sample markers on a local test field.");
        ImGui::BulletText("Recoil — illustrative training curve.");
        ImGui::BulletText("Trigger — configurable reaction-time exercise.");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Text("MOVEMENT LAB (DEMO)");
        ImGui::Checkbox("Bunnyhop timing indicator", &g_bunnyhopDemo);
        ImGui::SliderFloat("Hop interval (ms)", &g_bhopIntervalMs, 20.0f, 250.0f, "%.0f ms");
        ImGui::Checkbox("Anti-aim angle visualization", &g_antiAimDemo);
        ImGui::SliderFloat("Demo angle", &g_antiAimAngle, -180.0f, 180.0f, "%.0f deg");
        ImGui::TextDisabled("These are local visual/timing demonstrations, not game inputs.");
        ImGui::TextColored(ImVec4(0.2f,0.9f,0.7f,1), "Status: READY");
    } else if (g_tab == 1) {
        ImGui::Text("AIM TRAINER — LOCAL SIMULATION");
        ImGui::SliderFloat("Sensitivity", &g_sensitivity, 0.1f, 3.0f, "%.2f");
        ImGui::Checkbox("Aim lock visualization", &g_aimAssistDemo);
        ImGui::SliderFloat("Reaction delay (ms)", &g_aimReactionMs, 1.0f, 500.0f, "%.0f ms");
        ImGui::SliderFloat("Training FOV", &g_aimFov, 10.0f, 180.0f, "%.0f deg");
        ImGui::TextDisabled("Reaction delay is simulated in this trainer; it does not control CS2.");
        if (ImGui::Button(g_aimRunning ? "Stop" : "Start", ImVec2(110, 32))) g_aimRunning = !g_aimRunning;
        ImGui::SameLine(); ImGui::Text("Hits: %d", g_hits);
        DrawField();
        ImGui::TextDisabled("Click the target inside the field. This is a local reaction exercise.");
    } else if (g_tab == 2) {
        ImGui::Text("ESP DEMONSTRATION");
        ImGui::Checkbox("Show sample markers", &g_espDemo);
        ImGui::Separator();
        ImGui::Text("ESP LAYERS — TEST SCENE");
        ImGui::Checkbox("Player markers", &g_espPlayers);
        ImGui::SameLine(); ImGui::Checkbox("Items", &g_espItems);
        ImGui::Checkbox("Grenades + predicted landing", &g_espGrenades);
        ImGui::SameLine(); ImGui::Checkbox("Smoke zones", &g_espSmoke);
        ImGui::Checkbox("Molotov zones", &g_espMolotov);
        ImGui::SliderFloat("Demo fuse time (s)", &g_grenadeFuse, 0.2f, 5.0f, "%.1f s");
        ImGui::SliderFloat("Predicted zone radius", &g_grenadeRadius, 20.0f, 250.0f, "%.0f");
        ImGui::TextWrapped("All markers and grenade predictions are generated locally for this sample scene; no CS2 data is read.");
        DrawField();
    } else if (g_tab == 3) {
        ImGui::Text("RECOIL TRAINER");
        ImGui::TextWrapped("Illustrative pattern for learning how a visual compensation curve is represented.");
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos(); ImVec2 sz(520, 300);
        dl->AddRectFilled(p, ImVec2(p.x+sz.x,p.y+sz.y), IM_COL32(10,18,31,255), 8);
        ImVec2 prev(p.x+260,p.y+20);
        for (int i=1;i<90;i++) {
            float t=i/89.0f;
            ImVec2 cur(p.x+260+std::sin(t*13.0f)*t*95.0f, p.y+20+t*250.0f);
            dl->AddLine(prev,cur,IM_COL32(60,240,195,255),2.5f); prev=cur;
        }
        ImGui::Dummy(sz);
    } else if (g_tab == 4) {
        ImGui::Text("TRIGGER REACTION — TRAINER");
        ImGui::TextWrapped("Wait for the panel to turn green, then press SPACE. This is a reaction exercise, not an in-game triggerbot.");
        ImGui::SliderFloat("Simulated activation delay", &g_triggerDelayMs, 1.0f, 500.0f, "%.0f ms");
        ImGui::SliderFloat("Timing tolerance", &g_triggerTolerance, 1.0f, 200.0f, "%.0f ms");
        if (ImGui::Button("Start test", ImVec2(130,32))) {
            g_triggerRunning = true; g_waitingSignal = true; g_signalGreen = false;
            g_signalAt = (float)ImGui::GetTime() + 1.5f + (rand()%250)/100.0f;
            g_reactionMs = 0;
        }
        ImGui::Spacing();
        if (g_triggerRunning && g_waitingSignal && (float)ImGui::GetTime() >= g_signalAt) {
            g_signalGreen = true; g_waitingSignal = false; g_signalAt = (float)ImGui::GetTime();
        }
        ImGui::PushStyleColor(ImGuiCol_ChildBg, g_signalGreen ? IM_COL32(20,130,75,255) : IM_COL32(110,35,45,255));
        ImGui::BeginChild("signal", ImVec2(520,150), true);
        ImGui::SetCursorPos(ImVec2(190,60));
        ImGui::TextColored(ImVec4(1,1,1,1), g_signalGreen ? "PRESS SPACE!" : "WAIT...");
        ImGui::EndChild(); ImGui::PopStyleColor();
        if (g_triggerRunning && g_signalGreen && ImGui::IsKeyPressed(ImGuiKey_Space)) {
            g_reactionMs = ((float)ImGui::GetTime()-g_signalAt)*1000.0f;
            g_triggerRunning = false; g_signalGreen = false;
        }
        if (g_reactionMs > 0) ImGui::Text("Reaction: %.0f ms", g_reactionMs);
        if (g_triggerRunning && !g_signalGreen && ImGui::IsKeyPressed(ImGuiKey_Space)) {
            g_triggerRunning = false; ImGui::TextColored(ImVec4(1,0.4f,0.4f,1), "Too early — try again.");
        }
    } else if (g_tab == 5) {
        ImGui::Text("VISUAL SKIN PREVIEW");
        ImGui::Checkbox("Enable local skin preview", &g_skinPreview);
        const char* skins[] = { "Classic", "Crimson", "Neon", "Arctic", "Emerald" };
        ImGui::Combo("Preview style", &g_skinChoice, skins, IM_ARRAYSIZE(skins));
        ImGui::TextWrapped("Cosmetic preview only. This does not unlock, grant, or modify CS2 inventory items.");
        ImVec4 skinColors[] = {
            ImVec4(0.65f,0.65f,0.65f,1), ImVec4(0.85f,0.12f,0.18f,1),
            ImVec4(0.10f,0.90f,0.75f,1), ImVec4(0.55f,0.80f,0.95f,1),
            ImVec4(0.15f,0.75f,0.35f,1)
        };
        ImDrawList* skinDraw = ImGui::GetWindowDrawList();
        ImVec2 skinPos = ImGui::GetCursorScreenPos();
        if (g_skinPreview) {
            skinDraw->AddRectFilled(ImVec2(skinPos.x+30,skinPos.y+25), ImVec2(skinPos.x+310,skinPos.y+95),
                ImGui::ColorConvertFloat4ToU32(skinColors[g_skinChoice]), 10.0f);
            skinDraw->AddText(ImVec2(skinPos.x+45,skinPos.y+48), IM_COL32(255,255,255,255), "WEAPON FINISH PREVIEW");
        }
        ImGui::Dummy(ImVec2(350,130));
        ImGui::Separator();
        ImGui::Text("CONFIGURATION");
        ImGui::SliderFloat("Sensitivity", &g_sensitivity, 0.1f, 3.0f, "%.2f");
        ImGui::SliderFloat("Aim reaction (ms)", &g_aimReactionMs, 1.0f, 500.0f, "%.0f");
        ImGui::SliderFloat("Trigger delay (ms)", &g_triggerDelayMs, 1.0f, 500.0f, "%.0f");
        ImGui::Checkbox("ESP demo markers", &g_espDemo);
        ImGui::Checkbox("Bunnyhop timing demo", &g_bunnyhopDemo);
        ImGui::Checkbox("Anti-aim angle demo", &g_antiAimDemo);
        if (ImGui::Button("Save config")) SaveConfig();
        ImGui::SameLine();
        if (ImGui::Button("Load config")) LoadConfig();
        ImGui::TextDisabled("Settings are stored in config.ini beside the executable.");
    }
    ImGui::End();
}
int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int) {
    srand((unsigned)time(nullptr));
    WNDCLASSEX wc{ sizeof(WNDCLASSEX), CS_CLASSDC, WndProc, 0L, 0L, hInstance, nullptr, nullptr, nullptr, nullptr, _T("NomoveCS2Window"), nullptr };
    RegisterClassEx(&wc);
    g_hwnd = CreateWindow(wc.lpszClassName, _T("NomoveCS2 Training Lab"), WS_OVERLAPPEDWINDOW,
        100, 100, 1100, 760, nullptr, nullptr, wc.hInstance, nullptr);
    if (!CreateDeviceD3D(g_hwnd)) { CleanupDeviceD3D(); UnregisterClass(wc.lpszClassName, wc.hInstance); return 1; }
    ShowWindow(g_hwnd, SW_SHOWDEFAULT); UpdateWindow(g_hwnd);
    IMGUI_CHECKVERSION(); ImGui::CreateContext(); ImGui::StyleColorsDark(); ApplyTheme();
    ImGui_ImplWin32_Init(g_hwnd); ImGui_ImplDX11_Init(g_device, g_context);
    MSG msg{};
    while (msg.message != WM_QUIT) {
        if (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessage(&msg); continue; }
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        DrawUI();
        ImGui::Render();
        const float clear[4] = { 0.025f, 0.035f, 0.055f, 1.0f };
        g_context->OMSetRenderTargets(1, &g_mainRTV, nullptr);
        g_context->ClearRenderTargetView(g_mainRTV, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swapChain->Present(1, 0);
    }
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    CleanupDeviceD3D(); DestroyWindow(g_hwnd); UnregisterClass(wc.lpszClassName, wc.hInstance);
    return 0;
}
