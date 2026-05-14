// Dear ImGui: standalone example application for Windows API + DirectX 11

// Learn about Dear ImGui:
// - FAQ                  https://dearimgui.com/faq
// - Getting Started      https://dearimgui.com/getting-started
// - Documentation        https://dearimgui.com/docs (same as your local docs/ folder).
// - Introduction, links and more at the top of imgui.cpp

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include <d3d11.h>
#include <cwchar>
#include <shellapi.h>
#include <tchar.h>

// Data
static ID3D11Device*            g_pd3dDevice = nullptr;
static ID3D11DeviceContext*     g_pd3dDeviceContext = nullptr;
static IDXGISwapChain*          g_pSwapChain = nullptr;
static bool                     g_SwapChainOccluded = false;
static UINT                     g_ResizeWidth = 0, g_ResizeHeight = 0;
static ID3D11RenderTargetView*  g_mainRenderTargetView = nullptr;
static bool                     g_ShowEscPopup = false;
static bool                     g_HasDroppedPly = false;
static char                     g_DroppedPlyPath[MAX_PATH] = "";

// Forward declarations of helper functions
bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// Main code
int main(int, char**)
{
    // Make process DPI aware and obtain main monitor scale
    ImGui_ImplWin32_EnableDpiAwareness();
    float main_scale = ImGui_ImplWin32_GetDpiScaleForMonitor(::MonitorFromPoint(POINT{ 0, 0 }, MONITOR_DEFAULTTOPRIMARY));

    // Create application window
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr, L"ImGui Example", nullptr };
    ::RegisterClassExW(&wc);
    HWND hwnd = ::CreateWindowW(wc.lpszClassName, L"Dear ImGui DirectX11 Example", WS_OVERLAPPEDWINDOW, 100, 100, (int)(1280 * main_scale), (int)(800 * main_scale), nullptr, nullptr, wc.hInstance, nullptr);

    // Initialize Direct3D
    if (!CreateDeviceD3D(hwnd))
    {
        CleanupDeviceD3D();
        ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    // Show the window
    ::DragAcceptFiles(hwnd, TRUE);
    ::ShowWindow(hwnd, SW_SHOWDEFAULT);
    ::UpdateWindow(hwnd);

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls

    // Setup Dear ImGui style
    ImGui::StyleColorsDark();
    //ImGui::StyleColorsLight();

    // Setup scaling
    ImGuiStyle& style = ImGui::GetStyle();
    style.ScaleAllSizes(main_scale);        // Bake a fixed style scale. (until we have a solution for dynamic style scaling, changing this requires resetting Style + calling this again)
    style.FontScaleDpi = main_scale;        // Set initial font scale. (in docking branch: using io.ConfigDpiScaleFonts=true automatically overrides this for every window depending on the current monitor)
    const float dpi_scale = main_scale;

    // Setup Platform/Renderer backends
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    // Load Fonts
    // - If fonts are not explicitly loaded, Dear ImGui will select an embedded font: either AddFontDefaultVector() or AddFontDefaultBitmap().
    //   This selection is based on (style.FontSizeBase * style.FontScaleMain * style.FontScaleDpi) reaching a small threshold.
    // - You can load multiple fonts and use ImGui::PushFont()/PopFont() to select them.
    // - If a file cannot be loaded, AddFont functions will return a nullptr. Please handle those errors in your code (e.g. use an assertion, display an error and quit).
    // - Read 'docs/FONTS.md' for more instructions and details.
    // - Use '#define IMGUI_ENABLE_FREETYPE' in your imconfig file to use FreeType for higher quality font rendering.
    // - Remember that in C/C++ if you want to include a backslash \ in a string literal you need to write a double backslash \\ !
    io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\malgun.ttf", 18.0f, nullptr, io.Fonts->GetGlyphRangesKorean());
    //style.FontSizeBase = 20.0f;
    //io.Fonts->AddFontDefaultVector();
    //io.Fonts->AddFontDefaultBitmap();
    //io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\segoeui.ttf");
    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/DroidSans.ttf");
    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/Roboto-Medium.ttf");
    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/Cousine-Regular.ttf");
    //ImFont* font = io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\ArialUni.ttf");
    //IM_ASSERT(font != nullptr);

    // Our state
    ImVec4 clear_color = ImVec4(0.973f, 0.980f, 0.988f, 1.00f);
    bool minimap_large = false;
    float movement_speed = 1.0f;
    int current_room = 401;
    bool favorite_bookmarks[12] = {};

    // Main loop
    bool done = false;
    while (!done)
    {
        // Poll and handle messages (inputs, window resize, etc.)
        // See the WndProc() function below for our to dispatch events to the Win32 backend.
        MSG msg;
        while (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE))
        {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
            if (msg.message == WM_QUIT)
                done = true;
        }
        if (done)
            break;

        // Handle window being minimized or screen locked
        if (g_SwapChainOccluded && g_pSwapChain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED)
        {
            ::Sleep(10);
            continue;
        }
        g_SwapChainOccluded = false;

        // Handle window resize (we don't resize directly in the WM_SIZE handler)
        if (g_ResizeWidth != 0 && g_ResizeHeight != 0)
        {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, g_ResizeWidth, g_ResizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            g_ResizeWidth = g_ResizeHeight = 0;
            CreateRenderTarget();
        }

        // Start the Dear ImGui frame
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ImVec2 move_vector(0.0f, 0.0f);
        if (ImGui::IsKeyDown(ImGuiKey_A) || ImGui::IsKeyDown(ImGuiKey_LeftArrow))
            move_vector.x -= 1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_D) || ImGui::IsKeyDown(ImGuiKey_RightArrow))
            move_vector.x += 1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_W) || ImGui::IsKeyDown(ImGuiKey_UpArrow))
            move_vector.y -= 1.0f;
        if (ImGui::IsKeyDown(ImGuiKey_S) || ImGui::IsKeyDown(ImGuiKey_DownArrow))
            move_vector.y += 1.0f;

        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const float base_width = 1280.0f * dpi_scale;
        const float base_height = 800.0f * dpi_scale;
        const float width_scale = viewport->WorkSize.x / base_width;
        const float height_scale = viewport->WorkSize.y / base_height;
        float resolution_scale = width_scale < height_scale ? width_scale : height_scale;
        if (resolution_scale < 0.72f)
            resolution_scale = 0.72f;
        if (resolution_scale > 1.45f)
            resolution_scale = 1.45f;
        main_scale = dpi_scale * resolution_scale;
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGuiWindowFlags root_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
        ImGui::Begin("PLY Viewer Layout", nullptr, root_flags);
        ImGui::SetWindowFontScale(resolution_scale);

        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetWindowPos();
        const ImVec2 size = ImGui::GetWindowSize();
        const ImVec2 viewer_min = origin;
        const ImVec2 viewer_max(origin.x + size.x, origin.y + size.y);
        const ImVec2 layout_size(base_width * resolution_scale, base_height * resolution_scale);
        const float layout_offset_x = size.x > layout_size.x ? (size.x - layout_size.x) * 0.5f : 0.0f;
        const float layout_offset_y = size.y > layout_size.y ? (size.y - layout_size.y) * 0.5f : 0.0f;
        const ImVec2 ui_min(viewer_min.x + layout_offset_x, viewer_min.y + layout_offset_y);
        const ImVec2 ui_max(ui_min.x + layout_size.x, ui_min.y + layout_size.y);
        const float margin = 24.0f * main_scale;
        const float right_panel_width = 230.0f * main_scale;
        const float panel_rounding = 8.0f * main_scale;
        const ImU32 background_color = IM_COL32(248, 250, 252, 255);
        const ImU32 card_color = IM_COL32(255, 255, 255, 238);
        const ImU32 main_text_color = IM_COL32(15, 23, 42, 255);
        const ImU32 sub_text_color = IM_COL32(100, 116, 139, 255);
        const ImU32 accent_color = IM_COL32(143, 202, 249, 255);
        const ImU32 border_color = IM_COL32(226, 232, 240, 230);
        const ImU32 soft_border_color = IM_COL32(226, 232, 240, 150);

        draw_list->AddRectFilled(viewer_min, viewer_max, background_color);
        draw_list->AddLine(ImVec2(viewer_min.x, viewer_min.y + 64.0f * main_scale), ImVec2(viewer_max.x, viewer_min.y + 64.0f * main_scale), IM_COL32(226, 232, 240, 180), 1.0f * main_scale);

        if (!g_HasDroppedPly)
        {
            const char* drop_title = "PLY 파일을 드래그하세요";
            ImVec2 title_size = ImGui::CalcTextSize(drop_title);
            ImVec2 center((ui_min.x + ui_max.x) * 0.5f, (ui_min.y + ui_max.y) * 0.5f);
            draw_list->AddText(ImVec2(center.x - title_size.x * 0.5f, center.y - 22.0f * main_scale), main_text_color, drop_title);
        }
        else
        {
            const char* loaded_label = "Loaded PLY";
            draw_list->AddText(ImVec2(ui_min.x + margin, ui_min.y + 22.0f * main_scale), main_text_color, loaded_label);
            draw_list->AddText(ImVec2(ui_min.x + margin + 92.0f * main_scale, ui_min.y + 22.0f * main_scale), sub_text_color, g_DroppedPlyPath);
        }

        ImVec2 fav_min(viewer_max.x - right_panel_width - margin, viewer_min.y + margin);
        ImVec2 fav_max(viewer_max.x - margin, fav_min.y + 420.0f * main_scale);
        draw_list->AddRectFilled(fav_min, fav_max, card_color, panel_rounding);
        draw_list->AddRect(fav_min, fav_max, border_color, panel_rounding, 0, 1.0f * main_scale);

        struct FavoriteRoom
        {
            int id;
            const char* name;
        };
        const FavoriteRoom favorite_rooms[] = {
            { 401, "401" },
            { 403, "지란지교" },
            { 404, "404-1" },
            { 405, "405" },
            { 409, "409" },
            { 410, "410" },
            { 411, "411" },
            { 412, "412" },
            { 413, "413" },
            { 414, "414" },
            { 415, "415" },
            { 416, "416" },
        };

        ImGui::SetCursorScreenPos(ImVec2(fav_min.x + 12.0f * main_scale, fav_min.y + 12.0f * main_scale));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.560f, 0.792f, 0.976f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.620f, 0.835f, 0.988f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.490f, 0.733f, 0.949f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.00f, 1.00f, 1.00f, 1.00f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f * main_scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * main_scale, 6.0f * main_scale));
        ImGui::Button("즐겨찾기 목록", ImVec2(fav_max.x - fav_min.x - 24.0f * main_scale, 0.0f));
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(4);

        ImGui::SetCursorScreenPos(ImVec2(fav_min.x + 12.0f * main_scale, fav_min.y + 48.0f * main_scale));
        ImGui::BeginChild("FavoritesList", ImVec2(fav_max.x - fav_min.x - 24.0f * main_scale, 360.0f * main_scale), false);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f * main_scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f * main_scale, 6.0f * main_scale));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.0f, 1.0f, 1.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.925f, 0.973f, 1.0f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.875f, 0.949f, 1.0f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.059f, 0.090f, 0.165f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.925f, 0.973f, 1.0f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.875f, 0.949f, 1.0f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(0.784f, 0.910f, 1.0f, 1.0f));

        auto draw_favorite_room = [&](int index)
        {
            ImGui::PushID(favorite_rooms[index].id);
            ImGui::PushStyleColor(ImGuiCol_Text, favorite_bookmarks[index] ? ImVec4(0.965f, 0.620f, 0.043f, 1.0f) : ImVec4(0.392f, 0.455f, 0.545f, 1.0f));
            if (ImGui::Button(favorite_bookmarks[index] ? "★" : "☆", ImVec2(32.0f * main_scale, 0.0f)))
                favorite_bookmarks[index] = !favorite_bookmarks[index];
            ImGui::PopStyleColor();
            ImGui::SameLine();
            if (ImGui::Selectable(favorite_rooms[index].name, current_room == favorite_rooms[index].id, 0, ImVec2(0.0f, 31.0f * main_scale)))
                current_room = favorite_rooms[index].id;
            ImGui::PopID();
        };

        for (int pass = 0; pass < 2; pass++)
        {
            const bool want_bookmarked = pass == 0;
            for (int i = 0; i < IM_ARRAYSIZE(favorite_rooms); i++)
                if (favorite_bookmarks[i] == want_bookmarked)
                    draw_favorite_room(i);
        }

        ImGui::PopStyleColor(7);
        ImGui::PopStyleVar(2);
        ImGui::EndChild();

        const bool show_full_minimap = minimap_large;
        ImVec2 map_min(viewer_min.x + margin, viewer_min.y + margin);
        ImVec2 map_size(show_full_minimap ? 584.0f * main_scale : 300.0f * main_scale, 170.0f * main_scale);
        ImVec2 map_max(map_min.x + map_size.x, map_min.y + map_size.y);
        draw_list->AddRectFilled(map_min, map_max, IM_COL32(255, 255, 255, 92), panel_rounding);
        draw_list->AddRect(map_min, map_max, soft_border_color, panel_rounding, 0, 1.0f * main_scale);

        const float sx = main_scale;
        const float sy = sx;
        const ImU32 room_fill = IM_COL32(229, 231, 235, 205);
        const ImU32 active_room_fill = IM_COL32(255, 255, 255, 245);
        const ImU32 office_fill = IM_COL32(250, 232, 255, 210);
        const ImU32 room_border = IM_COL32(100, 116, 139, 210);
        const ImU32 active_border = IM_COL32(143, 202, 249, 255);
        const ImU32 room_text = IM_COL32(15, 23, 42, 230);
        ImVec2 selected_room_center(42.0f, 29.0f);
        switch (current_room)
        {
        case 403: selected_room_center = ImVec2(119.0f, 29.0f); break;
        case 404: selected_room_center = ImVec2(189.0f, 29.0f); break;
        case 405: selected_room_center = ImVec2(255.0f, 29.0f); break;
        case 0: selected_room_center = ImVec2(280.0f, 66.5f); break;
        case 409: selected_room_center = ImVec2(536.0f, 119.0f); break;
        case 410: selected_room_center = ImVec2(471.0f, 119.0f); break;
        case 411: selected_room_center = ImVec2(396.0f, 119.0f); break;
        case 412: selected_room_center = ImVec2(331.0f, 119.0f); break;
        case 413: selected_room_center = ImVec2(267.0f, 119.0f); break;
        case 414: selected_room_center = ImVec2(195.0f, 119.0f); break;
        case 415: selected_room_center = ImVec2(117.0f, 119.0f); break;
        case 416: selected_room_center = ImVec2(39.0f, 119.0f); break;
        default: break;
        }
        const ImVec2 map_center((map_min.x + map_max.x) * 0.5f, (map_min.y + map_max.y) * 0.5f);
        const ImVec2 plan_min = show_full_minimap ?
            ImVec2(map_min.x + 12.0f * main_scale, map_min.y + 10.0f * main_scale) :
            ImVec2(map_center.x - selected_room_center.x * sx, map_center.y - selected_room_center.y * sy);

        auto draw_space = [&](float x, float y, float w, float h, const char* label, int room_id, bool selectable, ImU32 custom_fill = 0, float text_scale = 1.0f)
        {
            ImVec2 a(plan_min.x + x * sx, plan_min.y + y * sy);
            ImVec2 b(plan_min.x + (x + w) * sx, plan_min.y + (y + h) * sy);
            const bool hovered = io.MousePos.x >= a.x && io.MousePos.x <= b.x && io.MousePos.y >= a.y && io.MousePos.y <= b.y &&
                io.MousePos.x >= map_min.x && io.MousePos.x <= map_max.x && io.MousePos.y >= map_min.y && io.MousePos.y <= map_max.y;
            if (selectable && hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                current_room = room_id;
            const bool active = selectable && room_id == current_room;
            ImU32 fill = active ? active_room_fill : (custom_fill != 0 ? custom_fill : room_fill);
            draw_list->AddRectFilled(a, b, fill, 2.0f * main_scale);
            draw_list->AddRect(a, b, active ? active_border : (hovered && selectable ? accent_color : room_border), 2.0f * main_scale, 0, active ? 2.0f * main_scale : 1.0f * main_scale);
            ImVec2 text_size = ImGui::CalcTextSize(label);
            text_size.x *= text_scale;
            text_size.y *= text_scale;
            ImVec2 text_pos((a.x + b.x - text_size.x) * 0.5f, (a.y + b.y - text_size.y) * 0.5f);
            if (text_scale != 1.0f)
                draw_list->AddText(nullptr, ImGui::GetFontSize() * text_scale, text_pos, room_text, label);
            else
                draw_list->AddText(text_pos, room_text, label);
        };

        draw_list->PushClipRect(map_min, map_max, true);
        {
            const bool corridor_hovered =
                io.MousePos.x >= map_min.x && io.MousePos.x <= map_max.x && io.MousePos.y >= map_min.y && io.MousePos.y <= map_max.y &&
                (((io.MousePos.x >= plan_min.x + 0.0f * sx && io.MousePos.x <= plan_min.x + 560.0f * sx) && (io.MousePos.y >= plan_min.y + 58.0f * sy && io.MousePos.y <= plan_min.y + 88.0f * sy)) ||
                 ((io.MousePos.x >= plan_min.x + 286.0f * sx && io.MousePos.x <= plan_min.x + 350.0f * sx) && (io.MousePos.y >= plan_min.y + 0.0f * sy && io.MousePos.y <= plan_min.y + 88.0f * sy)) ||
                 ((io.MousePos.x >= plan_min.x + 350.0f * sx && io.MousePos.x <= plan_min.x + 560.0f * sx) && (io.MousePos.y >= plan_min.y + 45.0f * sy && io.MousePos.y <= plan_min.y + 88.0f * sy)));
            if (corridor_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                current_room = 0;

            const bool corridor_active = current_room == 0;
            const ImU32 corridor_fill = corridor_active ? active_room_fill : room_fill;
            draw_list->AddRectFilled(ImVec2(plan_min.x + 0.0f * sx, plan_min.y + 58.0f * sy), ImVec2(plan_min.x + 560.0f * sx, plan_min.y + 88.0f * sy), corridor_fill, 2.0f * main_scale);
            draw_list->AddRectFilled(ImVec2(plan_min.x + 286.0f * sx, plan_min.y + 0.0f * sy), ImVec2(plan_min.x + 350.0f * sx, plan_min.y + 88.0f * sy), corridor_fill, 2.0f * main_scale);
            draw_list->AddRectFilled(ImVec2(plan_min.x + 350.0f * sx, plan_min.y + 45.0f * sy), ImVec2(plan_min.x + 560.0f * sx, plan_min.y + 88.0f * sy), corridor_fill, 2.0f * main_scale);

            ImVec2 corridor_outline[] = {
                ImVec2(plan_min.x + 0.0f * sx, plan_min.y + 58.0f * sy),
                ImVec2(plan_min.x + 286.0f * sx, plan_min.y + 58.0f * sy),
                ImVec2(plan_min.x + 286.0f * sx, plan_min.y + 0.0f * sy),
                ImVec2(plan_min.x + 350.0f * sx, plan_min.y + 0.0f * sy),
                ImVec2(plan_min.x + 350.0f * sx, plan_min.y + 45.0f * sy),
                ImVec2(plan_min.x + 560.0f * sx, plan_min.y + 45.0f * sy),
                ImVec2(plan_min.x + 560.0f * sx, plan_min.y + 88.0f * sy),
                ImVec2(plan_min.x + 0.0f * sx, plan_min.y + 88.0f * sy),
            };
            draw_list->AddPolyline(corridor_outline, IM_ARRAYSIZE(corridor_outline), corridor_active ? active_border : (corridor_hovered ? accent_color : room_border), ImDrawFlags_Closed, corridor_active ? 2.0f * main_scale : 1.0f * main_scale);
        }
        draw_space(0, 0, 84, 58, "401", 401, true);
        draw_space(84, 0, 70, 58, "지란지교", 403, true);
        draw_space(154, 0, 70, 58, "404", 404, true);
        draw_space(224, 0, 62, 58, "405", 405, true);
        draw_space(350, 0, 76, 45, "406", 406, false, office_fill);
        draw_space(426, 0, 36, 45, "407", 407, false, office_fill);
        draw_space(462, 0, 58, 45, "사무실/부속실", 0, false, office_fill, 0.70f);
        draw_space(520, 0, 40, 45, "408", 408, false, office_fill);
        draw_space(0, 88, 78, 62, "416", 416, true);
        draw_space(78, 88, 78, 62, "415", 415, true);
        draw_space(156, 88, 78, 62, "414", 414, true);
        draw_space(234, 88, 66, 62, "413", 413, true);
        draw_space(300, 88, 62, 62, "412", 412, true);
        draw_space(362, 88, 68, 62, "411", 411, true);
        draw_space(430, 88, 82, 62, "410", 410, true);
        draw_space(512, 88, 48, 62, "409", 409, true);
        draw_list->PopClipRect();

        ImGui::SetCursorScreenPos(ImVec2(map_max.x + 8.0f * main_scale, map_min.y));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.560f, 0.792f, 0.976f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.620f, 0.835f, 0.988f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.490f, 0.733f, 0.949f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.00f, 1.00f, 1.00f, 1.00f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f * main_scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f * main_scale, 6.0f * main_scale));
        if (ImGui::Button(show_full_minimap ? "Focus" : "Full"))
            minimap_large = !minimap_large;
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(4);

        ImVec2 dpad_center(viewer_min.x + 142.0f * main_scale, viewer_max.y - 138.0f * main_scale);
        const float dpad_radius = 82.0f * main_scale;
        const float dpad_dx = io.MousePos.x - dpad_center.x;
        const float dpad_dy = io.MousePos.y - dpad_center.y;
        const bool mouse_in_dpad = (dpad_dx * dpad_dx + dpad_dy * dpad_dy) <= dpad_radius * dpad_radius;
        if (mouse_in_dpad && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            move_vector.x = (io.MousePos.x - dpad_center.x) / dpad_radius;
            move_vector.y = (io.MousePos.y - dpad_center.y) / dpad_radius;
        }

        draw_list->AddCircleFilled(dpad_center, dpad_radius, IM_COL32(15, 23, 42, 205), 64);
        draw_list->AddCircle(dpad_center, dpad_radius, IM_COL32(14, 165, 233, 255), 64, 2.0f * main_scale);
        const bool up_active = move_vector.y < -0.25f;
        const bool down_active = move_vector.y > 0.25f;
        const bool left_active = move_vector.x < -0.25f;
        const bool right_active = move_vector.x > 0.25f;
        const ImU32 key_fill = IM_COL32(255, 255, 255, 235);
        const ImU32 key_active_fill = IM_COL32(219, 242, 255, 245);
        const ImU32 key_border = IM_COL32(226, 232, 240, 245);
        const float key_half = 20.0f * main_scale;
        const float key_outer = 62.0f * main_scale;
        const float key_inner = 27.0f * main_scale;
        const float key_tip = 10.0f * main_scale;
        const ImU32 key_text = IM_COL32(15, 23, 42, 255);
        auto draw_key = [&](const char* label, int direction, bool active)
        {
            ImVec2 points[5];
            ImVec2 label_center = dpad_center;
            if (direction == 0)
            {
                points[0] = ImVec2(dpad_center.x - key_half, dpad_center.y - key_outer);
                points[1] = ImVec2(dpad_center.x + key_half, dpad_center.y - key_outer);
                points[2] = ImVec2(dpad_center.x + key_half, dpad_center.y - key_inner);
                points[3] = ImVec2(dpad_center.x, dpad_center.y - key_tip);
                points[4] = ImVec2(dpad_center.x - key_half, dpad_center.y - key_inner);
                label_center.y -= (key_outer + key_inner) * 0.5f;
            }
            else if (direction == 1)
            {
                points[0] = ImVec2(dpad_center.x + key_outer, dpad_center.y - key_half);
                points[1] = ImVec2(dpad_center.x + key_outer, dpad_center.y + key_half);
                points[2] = ImVec2(dpad_center.x + key_inner, dpad_center.y + key_half);
                points[3] = ImVec2(dpad_center.x + key_tip, dpad_center.y);
                points[4] = ImVec2(dpad_center.x + key_inner, dpad_center.y - key_half);
                label_center.x += (key_outer + key_inner) * 0.5f;
            }
            else if (direction == 2)
            {
                points[0] = ImVec2(dpad_center.x + key_half, dpad_center.y + key_outer);
                points[1] = ImVec2(dpad_center.x - key_half, dpad_center.y + key_outer);
                points[2] = ImVec2(dpad_center.x - key_half, dpad_center.y + key_inner);
                points[3] = ImVec2(dpad_center.x, dpad_center.y + key_tip);
                points[4] = ImVec2(dpad_center.x + key_half, dpad_center.y + key_inner);
                label_center.y += (key_outer + key_inner) * 0.5f;
            }
            else
            {
                points[0] = ImVec2(dpad_center.x - key_outer, dpad_center.y + key_half);
                points[1] = ImVec2(dpad_center.x - key_outer, dpad_center.y - key_half);
                points[2] = ImVec2(dpad_center.x - key_inner, dpad_center.y - key_half);
                points[3] = ImVec2(dpad_center.x - key_tip, dpad_center.y);
                points[4] = ImVec2(dpad_center.x - key_inner, dpad_center.y + key_half);
                label_center.x -= (key_outer + key_inner) * 0.5f;
            }

            draw_list->AddConvexPolyFilled(points, IM_ARRAYSIZE(points), active ? key_active_fill : key_fill);
            draw_list->AddPolyline(points, IM_ARRAYSIZE(points), active ? accent_color : key_border, ImDrawFlags_Closed, active ? 1.8f * main_scale : 1.0f * main_scale);
            ImVec2 text_size = ImGui::CalcTextSize(label);
            draw_list->AddText(ImVec2(label_center.x - text_size.x * 0.5f, label_center.y - text_size.y * 0.5f), key_text, label);
        };
        draw_key("W", 0, up_active);
        draw_key("D", 1, right_active);
        draw_key("S", 2, down_active);
        draw_key("A", 3, left_active);
        const ImU32 center_gap_color = IM_COL32(15, 23, 42, 235);
        draw_list->AddQuadFilled(
            ImVec2(dpad_center.x, dpad_center.y - 9.0f * main_scale),
            ImVec2(dpad_center.x + 9.0f * main_scale, dpad_center.y),
            ImVec2(dpad_center.x, dpad_center.y + 9.0f * main_scale),
            ImVec2(dpad_center.x - 9.0f * main_scale, dpad_center.y),
            center_gap_color);

        ImGui::SetCursorScreenPos(ImVec2(viewer_min.x + margin, viewer_max.y - 32.0f * main_scale));
        ImGui::TextColored(ImVec4(0.392f, 0.455f, 0.545f, 1.0f), "Move: %.2f, %.2f  Speed: %.1f", move_vector.x, move_vector.y, movement_speed);

        if (ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            g_ShowEscPopup = true;
            ImGui::OpenPopup("종료창");
        }
        ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + viewport->WorkSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(380.0f * main_scale, 300.0f * main_scale), ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(1.00f, 1.00f, 1.00f, 0.98f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.886f, 0.910f, 0.941f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.059f, 0.090f, 0.165f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive, ImVec4(0.973f, 0.980f, 0.988f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_TitleBg, ImVec4(0.973f, 0.980f, 0.988f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.973f, 0.980f, 0.988f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.941f, 0.965f, 1.00f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.898f, 0.933f, 1.00f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.560f, 0.792f, 0.976f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.490f, 0.733f, 0.949f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.560f, 0.792f, 0.976f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.620f, 0.835f, 0.988f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.490f, 0.733f, 0.949f, 1.00f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, panel_rounding);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f * main_scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f * main_scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f * main_scale, 8.0f * main_scale));
        if (ImGui::BeginPopupModal("종료창", &g_ShowEscPopup, ImGuiWindowFlags_NoResize))
        {
            ImGui::SetWindowFontScale(resolution_scale);
            ImGui::TextColored(ImVec4(0.392f, 0.455f, 0.545f, 1.0f), "이동속도");
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::SliderFloat("##MovementSpeed", &movement_speed, 0.1f, 10.0f, "%.1f");

            ImGui::Spacing();
            if (ImGui::Button("위치 설정", ImVec2(-1.0f, 0.0f)))
            {
            }
            if (ImGui::Button("경로 탐색", ImVec2(-1.0f, 0.0f)))
            {
            }

            ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 48.0f * main_scale);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.914f, 0.263f, 0.235f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.957f, 0.322f, 0.286f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.820f, 0.184f, 0.153f, 1.00f));
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.00f, 1.00f, 1.00f, 1.00f));
            if (ImGui::Button("종료", ImVec2(-1.0f, 0.0f)))
                done = true;
            ImGui::PopStyleColor(4);
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar(4);
        ImGui::PopStyleColor(13);

        ImGui::End();
        // Rendering
        ImGui::Render();
        const float clear_color_with_alpha[4] = { clear_color.x * clear_color.w, clear_color.y * clear_color.w, clear_color.z * clear_color.w, clear_color.w };
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color_with_alpha);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        // Present
        HRESULT hr = g_pSwapChain->Present(1, 0);   // Present with vsync
        //HRESULT hr = g_pSwapChain->Present(0, 0); // Present without vsync
        g_SwapChainOccluded = (hr == DXGI_STATUS_OCCLUDED);
    }

    // Cleanup
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    ::DestroyWindow(hwnd);
    ::UnregisterClassW(wc.lpszClassName, wc.hInstance);

    return 0;
}

// Helper functions

bool CreateDeviceD3D(HWND hWnd)
{
    // Setup swap chain
    // This is a basic setup. Optimally could use e.g. DXGI_SWAP_EFFECT_FLIP_DISCARD and handle fullscreen mode differently. See #8979 for suggestions.
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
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
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    //createDeviceFlags |= D3D11_CREATE_DEVICE_DEBUG;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, };
    HRESULT res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res == DXGI_ERROR_UNSUPPORTED) // Try high-performance WARP software driver if hardware is not available.
        res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res != S_OK)
        return false;

    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D()
{
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

void CreateRenderTarget()
{
    ID3D11Texture2D* pBackBuffer;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
    pBackBuffer->Release();
}

void CleanupRenderTarget()
{
    if (g_mainRenderTargetView) { g_mainRenderTargetView->Release(); g_mainRenderTargetView = nullptr; }
}

// Forward declare message handler from imgui_impl_win32.cpp
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// Win32 message handler
// You can read the io.WantCaptureMouse, io.WantCaptureKeyboard flags to tell if dear imgui wants to use your inputs.
// - When io.WantCaptureMouse is true, do not dispatch mouse input data to your main application, or clear/overwrite your copy of the mouse data.
// - When io.WantCaptureKeyboard is true, do not dispatch keyboard input data to your main application, or clear/overwrite your copy of the keyboard data.
// Generally you may always pass all inputs to dear imgui, and hide them from your application based on those two flags.
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg)
    {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
            return 0;
        g_ResizeWidth = (UINT)LOWORD(lParam); // Queue resize
        g_ResizeHeight = (UINT)HIWORD(lParam);
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) // Disable ALT application menu
            return 0;
        break;
    case WM_DROPFILES:
    {
        HDROP drop = (HDROP)wParam;
        wchar_t path[MAX_PATH] = {};
        if (::DragQueryFileW(drop, 0, path, IM_ARRAYSIZE(path)) > 0)
        {
            const wchar_t* ext = wcsrchr(path, L'.');
            if (ext != nullptr && _wcsicmp(ext, L".ply") == 0)
            {
                ::WideCharToMultiByte(CP_UTF8, 0, path, -1, g_DroppedPlyPath, IM_ARRAYSIZE(g_DroppedPlyPath), nullptr, nullptr);
                g_HasDroppedPly = true;
            }
        }
        ::DragFinish(drop);
        return 0;
    }
    case WM_DESTROY:
        ::PostQuitMessage(0);
        return 0;
    }
    return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}
