/* The in-game menu as it is drawn and clicked: real ImGui frames, no window.
 * Click targets are found by moving the mouse until ImGui reports them, so
 * the tests don't repeat the menu's layout. */
#include "recomp_runtime_ui_internal.h"
#include "imgui.h"
#include "imgui_internal.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <utility>
#include <vector>

namespace {

const char *const kMenu = "##recomp-runtime-ui";

int get_value(void *context, const RecompRuntimeUiItem *, int *out) {
    *out = *static_cast<int *>(context);
    return 1;
}

int set_value(void *context, const RecompRuntimeUiItem *, int value) {
    *static_cast<int *>(context) = value;
    return 1;
}

void begin(ImVec2 display, float font_size = 0.0f) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = display;
    io.DeltaTime = 1.0f / 60.0f;
    /* Then only text samples the font texture away from its white pixel. */
    ImGui::GetStyle().AntiAliasedLinesUseTex = false;
    if (font_size > 0.0f) {
        ImFontConfig font;
        font.SizePixels = font_size;
        io.Fonts->AddFontDefault(&font);
    }
    unsigned char *pixels = nullptr;
    int w = 0, h = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
}

void frames(RecompRuntimeUi *ui, int count = 1) {
    for (int i = 0; i < count; ++i) {
        ImGui::NewFrame();
        recomp_runtime_ui_render_imgui(ui);
        ImGui::Render();
    }
}

ImGuiWindow *menu_window() {
    ImGuiWindow *window = ImGui::FindWindowByName(kMenu);
    return window && window->Active ? window : nullptr;
}

/* Where the mouse hits the menu's button `name` (`index`: its row or tab);
 * an empty rectangle if nowhere. Moves the mouse, clicks nothing. */
ImRect target(RecompRuntimeUi *ui, const char *name, int index = -1) {
    ImGuiIO &io = ImGui::GetIO();
    ImGuiWindow *window = menu_window();
    assert(window != nullptr);
    ImGuiID id = window->ID;
    if (index >= 0) id = ImHashData(&index, sizeof index, id);
    id = ImHashStr(name, 0, id);
    const float dt = io.DeltaTime;
    io.DeltaTime = 0.00001f;   /* looking for it takes no time in the menu */
    ImRect hit(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (int row = 0; row < 90; ++row)
        for (int column = 0; column < 80; ++column) {
            const ImVec2 at((column + 0.5f) * io.DisplaySize.x / 80.0f,
                            (row + 0.5f) * io.DisplaySize.y / 90.0f);
            io.AddMousePosEvent(at.x, at.y);
            frames(ui);
            if (GImGui->HoveredId == id) hit.Add(at);
        }
    io.DeltaTime = dt;
    return hit.IsInverted() ? ImRect() : hit;
}

bool found(const ImRect &r) { return r.Max.x > 0.0f; }

void click(RecompRuntimeUi *ui, ImVec2 at) {
    ImGuiIO &io = ImGui::GetIO();
    io.AddMousePosEvent(at.x, at.y);
    frames(ui);
    io.AddMouseButtonEvent(0, true);
    frames(ui);
    io.AddMouseButtonEvent(0, false);
    frames(ui);
}

ImRect bounds(const ImVector<ImDrawVert> &vertices) {
    ImRect r(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (const ImDrawVert &v : vertices) r.Add(v.pos);
    return r;
}

/* The menu fills the display, or the game picture's rectangle when the host
 * gives it one, up to a margin; nothing is drawn outside; and once it has
 * slid in, the picture stands still. */
void render_case(ImVec2 display, float minimum_width, float minimum_height,
                 float maximum_width, float maximum_height,
                 const ImRect *picture = nullptr) {
    static const char *const modes[] = { "Standard (4:3)", "16:9", "Adaptive" };
    static const RecompRuntimeUiItem items[] = {
        { "view", "Display", "View mode", "Choose the visible game area.",
          RECOMP_RUNTIME_UI_CHOICE, 0, 2, 1, modes, 3, nullptr },
    };
    int value = 0;
    RecompRuntimeUiConfig config{};
    config.title = "Runtime UI";
    config.subtitle = "NINTENDO 64";
    config.items = items;
    config.item_count = 1;
    config.theme = "n64";
    config.callbacks.context = &value;
    config.callbacks.get_value = get_value;
    config.callbacks.set_value = set_value;

    RecompRuntimeUi *ui = recomp_runtime_ui_create(&config);
    assert(ui != nullptr);
    if (picture)
        recomp_runtime_ui_set_viewport(ui, picture->Min.x, picture->Min.y,
                                       picture->GetWidth(), picture->GetHeight());
    recomp_runtime_ui_open(ui);
    begin(display);

    frames(ui);
    ImGuiWindow *window = menu_window();
    assert(window != nullptr);
    std::fprintf(stderr, "runtime-ui test display=%.0fx%.0f window=%.0fx%.0f\n",
                 display.x, display.y, window->Size.x, window->Size.y);
    assert(window->Size.x >= minimum_width && window->Size.x <= maximum_width);
    assert(window->Size.y >= minimum_height && window->Size.y <= maximum_height);
    const ImVec2 size = window->Size;
    assert(ImGui::GetDrawData()->CmdListsCount > 0);

    frames(ui, 240);
    window = menu_window();
    assert(window != nullptr);
    assert(window->Size.x == size.x && window->Size.y == size.y);
    const ImRect area = picture ? *picture : ImRect(ImVec2(0, 0), display);
    assert(area.Contains(window->Rect()));
    assert(std::fabs(window->Rect().GetCenter().x - area.GetCenter().x) < 1.0f);
    assert(std::fabs(window->Rect().GetCenter().y - area.GetCenter().y) < 1.0f);
    const ImVector<ImDrawVert> settled = window->DrawList->VtxBuffer;
    assert(settled.Size > 0 && area.Contains(bounds(settled)));
    frames(ui);
    const ImVector<ImDrawVert> &next = menu_window()->DrawList->VtxBuffer;
    assert(next.Size == settled.Size &&
           std::memcmp(next.Data, settled.Data, settled.size_in_bytes()) == 0);

    ImGui::DestroyContext();
    recomp_runtime_ui_destroy(ui);
}

// A toast draws with the menu closed (no menu window), near the top, and
// takes no mouse. Both draw when the menu is open.
void toast_case() {
    static const RecompRuntimeUiItem items[] = {
        { "x", "Display", "X", nullptr, RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr },
    };
    int value = 0;
    RecompRuntimeUiConfig config{};
    config.items = items;
    config.item_count = 1;
    config.theme = "nes";
    config.callbacks.context = &value;
    config.callbacks.get_value = get_value;
    config.callbacks.set_value = set_value;
    RecompRuntimeUi *ui = recomp_runtime_ui_create(&config);
    assert(ui != nullptr);
    begin(ImVec2(768.0f, 720.0f));
    ImGuiIO &io = ImGui::GetIO();

    frames(ui);                                          // nothing to draw
    assert(ImGui::GetDrawData()->CmdListsCount == 0);

    recomp_runtime_ui_set_toast(ui, "DISK 1 SIDE A", "MOTOR OFF\nD AGAIN: DISK 1 SIDE B");
    frames(ui, 2);
    assert(menu_window() == nullptr);
    const ImRect toast = bounds(ImGui::GetForegroundDrawList()->VtxBuffer);
    assert(toast.Min.y > 0.0f && toast.Min.y < 60.0f && toast.GetHeight() > 30.0f);
    assert(toast.Min.x > 0.0f && toast.Max.x < 768.0f);
    assert(std::fabs(toast.GetCenter().x - 384.0f) < 2.0f);
    io.AddMousePosEvent(toast.GetCenter().x, toast.GetCenter().y);
    frames(ui, 2);
    assert(!io.WantCaptureMouse && GImGui->HoveredWindow == nullptr);

    recomp_runtime_ui_open(ui);
    frames(ui, 2);
    assert(menu_window() != nullptr);
    assert(ImGui::GetForegroundDrawList()->VtxBuffer.Size > 0);
    assert(io.WantCaptureMouse && GImGui->HoveredWindow == menu_window());

    recomp_runtime_ui_close(ui);
    recomp_runtime_ui_set_toast(ui, nullptr, nullptr);
    frames(ui);
    assert(ImGui::GetDrawData()->CmdListsCount == 0);
    ImGui::DestroyContext();
    recomp_runtime_ui_destroy(ui);
}

void nested_mouse_case() {
    static const RecompRuntimeUiItem items[] = {
        { "root", "Mods", "Root", nullptr, RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr },
        { "child", "Mods/Child", "Child item", nullptr, RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr },
        { "video", "Video", "Video item", nullptr, RECOMP_RUNTIME_UI_BOOL, 0, 1, 1, nullptr, 0, nullptr },
    };
    int value = 0;
    RecompRuntimeUiConfig config{};
    config.items = items;
    config.item_count = 3;
    config.callbacks.context = &value;
    config.callbacks.get_value = get_value;
    config.callbacks.set_value = set_value;
    RecompRuntimeUi *ui = recomp_runtime_ui_create(&config);
    assert(ui != nullptr);
    recomp_runtime_ui_open(ui);
    begin(ImVec2(1280, 720));
    frames(ui, 240);

    /* Two tabs; the first one's page has its item and the folder. */
    const ImRect mods = target(ui, "##tab", 0), video = target(ui, "##tab", 1);
    const ImRect root = target(ui, "##row", 0), folder = target(ui, "##row", 1);
    assert(found(mods) && found(video) && !found(target(ui, "##tab", 2)));
    assert(found(root) && found(folder) && !found(target(ui, "##row", 2)));
    assert(!found(target(ui, "##up")));

    click(ui, folder.GetCenter());
    assert(std::strcmp(ui->page, "Child") == 0);
    assert(ui->row_index == 0);
    recomp_runtime_ui_handle_input(ui, RECOMP_RUNTIME_UI_INPUT_ACCEPT, 1, 0);
    assert(value == 1);  // the only child is immediately usable after the click
    recomp_runtime_ui_handle_input(ui, RECOMP_RUNTIME_UI_INPUT_BACK, 1, 0);
    assert(ui->row_index == 1);  // Back still selects the parent folder
    recomp_runtime_ui_handle_input(ui, RECOMP_RUNTIME_UI_INPUT_ACCEPT, 1, 0);
    assert(std::strcmp(ui->page, "Child") == 0);

    /* The mouse over a tab changes nothing; a click opens the tab's root. */
    ImGui::GetIO().AddMousePosEvent(video.GetCenter().x, video.GetCenter().y);
    frames(ui, 3);
    assert(ui->section_index == 0 && std::strcmp(ui->page, "Child") == 0);
    click(ui, video.GetCenter());
    assert(ui->section_index == 1 && ui->page[0] == '\0');
    assert(ui->page_depth == 0 && ui->row_index == 0 && ui->in_section);
    recomp_runtime_ui_handle_input(ui, RECOMP_RUNTIME_UI_INPUT_ACCEPT, 1, 0);
    assert(value == 0);  // Video's root item is usable without backing out

    /* The mouse over a row selects it, a click changes it, and the line above
     * a folder's rows leads out of the folder. */
    click(ui, mods.GetCenter());
    assert(ui->section_index == 0 && ui->row_index == 0);
    ImGui::GetIO().AddMousePosEvent(folder.GetCenter().x, folder.GetCenter().y);
    frames(ui);
    assert(ui->row_index == 1 && value == 0);
    click(ui, root.GetCenter());
    assert(ui->row_index == 0 && value == 1 && ui->page[0] == '\0');
    click(ui, folder.GetCenter());
    const ImRect up = target(ui, "##up");
    assert(found(up) && std::strcmp(ui->page, "Child") == 0);
    click(ui, up.GetCenter());
    assert(ui->page[0] == '\0' && ui->section_index == 0 && recomp_runtime_ui_is_open(ui));

    ImGui::DestroyContext();
    recomp_runtime_ui_destroy(ui);
}

/* A click on a number's row steps it by one: back on the left arrow, which is
 * one narrow piece in the row's right half, and forward everywhere else. */
void arrow_case() {
    static const RecompRuntimeUiItem item = {
        "level", "Video", "Level", nullptr, RECOMP_RUNTIME_UI_INT, 0, 1000, 1, nullptr, 0, nullptr };
    int value = 500;
    RecompRuntimeUiConfig config{};
    config.items = &item;
    config.item_count = 1;
    config.callbacks.context = &value;
    config.callbacks.get_value = get_value;
    config.callbacks.set_value = set_value;
    RecompRuntimeUi *ui = recomp_runtime_ui_create(&config);
    recomp_runtime_ui_open(ui);
    begin(ImVec2(1280, 720));
    frames(ui, 240);
    const ImRect row = target(ui, "##row", 0);
    assert(found(row));
    float back_from = 0.0f, back_to = 0.0f;
    int pieces = 0;
    bool was_back = false;
    for (float x = row.Min.x; x <= row.Max.x; x += 4.0f) {
        value = 500;
        click(ui, ImVec2(x, row.GetCenter().y));
        assert(value == 499 || value == 501);
        const bool back = value == 499;
        if (back && !was_back) { ++pieces; back_from = x; }
        if (back) back_to = x;
        was_back = back;
    }
    assert(pieces == 1 && !was_back);
    assert(back_from > row.GetCenter().x && back_to - back_from < 60.0f);
    ImGui::DestroyContext();
    recomp_runtime_ui_destroy(ui);
}

// A paused host can redraw much faster than the guest. Confirmation remains
// usable after a human double-press delay, and still expires after three seconds.
void confirmation_cadence_case() {
    static const RecompRuntimeUiItem item = {
        "quit", "System", "Quit", nullptr, RECOMP_RUNTIME_UI_ACTION,
        0, 0, 0, nullptr, 0, nullptr };
    RecompRuntimeUiConfig config{};
    config.items = &item;
    config.item_count = 1;
    RecompRuntimeUi *ui = recomp_runtime_ui_create(&config);
    recomp_runtime_ui_open(ui);
    begin(ImVec2(1280, 720));
    auto render = [&](int count, float dt) {
        ImGui::GetIO().DeltaTime = dt;
        frames(ui, count);
    };
    assert(!recomp_runtime_ui_confirm(ui, &item, "Press again to quit"));
    render(240, 0.001f);
    assert(recomp_runtime_ui_confirm(ui, &item, "Press again to quit"));
    assert(!recomp_runtime_ui_confirm(ui, &item, "Press again to quit"));
    render(31, 0.1f);
    assert(!recomp_runtime_ui_confirm(ui, &item, "Press again to quit"));
    ImGui::DestroyContext();
    recomp_runtime_ui_destroy(ui);
}

using Points = std::set<std::pair<float, float>>;

/* The corners of the menu's letters at or below `top`. */
Points letters(float top) {
    const ImVec2 white = ImGui::GetIO().Fonts->TexUvWhitePixel;
    Points out;
    for (const ImDrawVert &v : menu_window()->DrawList->VtxBuffer)
        if (v.pos.y >= top && (v.uv.x != white.x || v.uv.y != white.y))
            out.insert({ v.pos.x, v.pos.y });
    return out;
}

ImRect bounds(const Points &points) {
    ImRect r(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (const auto &p : points) r.Add(ImVec2(p.first, p.second));
    return r;
}

/* The bottom line: the button prompts, and to the right of them the status.
 * Neither covers the other, and Resume works while a status is up. */
void footer_case(ImVec2 display, RecompRuntimeUiInputFamily family,
                 const char *accept = nullptr, const char *back = nullptr) {
    static const RecompRuntimeUiItem item = {
        "disc", "Disc", "Selected disc", "Choose a disc.",
        RECOMP_RUNTIME_UI_INT, 1, 4, 1, nullptr, 0, nullptr };
    /* The longest status the standard menu shows by itself. */
    static const char *const status = "Press again for the launcher";
    int value = 1;
    RecompRuntimeUiConfig config{};
    config.title = "Game menu";
    config.accept_label = accept;
    config.back_label = back;
    config.items = &item;
    config.item_count = 1;
    config.callbacks.context = &value;
    config.callbacks.get_value = get_value;
    config.callbacks.set_value = set_value;
    RecompRuntimeUi *ui = recomp_runtime_ui_create(&config);
    recomp_runtime_ui_open(ui);
    recomp_runtime_ui_set_input_family(ui, family);
    begin(display, 18.0f);
    frames(ui, 240);
    const ImRect resume = target(ui, "##resume");
    assert(found(resume));
    ImGui::GetIO().AddMousePosEvent(-100, -100);
    frames(ui, 2);

    const float top = resume.Min.y - display.y / 90.0f;
    const Points prompts = letters(top);
    recomp_runtime_ui_set_status(ui, status);
    frames(ui);
    Points shown;
    for (const auto &p : letters(top))
        if (!prompts.count(p)) shown.insert(p);
    assert(!prompts.empty() && !shown.empty());
    const ImRect menu = menu_window()->Rect();
    const ImRect prompt_box = bounds(prompts), status_box = bounds(shown);
    std::fprintf(stderr, "footer display=%.0fx%.0f family=%d prompts end %.0f, status from %.0f to %.0f, menu ends %.0f\n",
                 display.x, display.y, static_cast<int>(family), prompt_box.Max.x,
                 status_box.Min.x, status_box.Max.x, menu.Max.x);
    assert(menu.Contains(prompt_box) && menu.Contains(status_box));
    assert(prompt_box.Max.x < status_box.Min.x);
    /* The last prompt is the one for Resume; its target lies on it. */
    assert(resume.Min.x < prompt_box.Max.x && resume.Max.x > prompt_box.Max.x - 40.0f);

    click(ui, resume.GetCenter());
    assert(!recomp_runtime_ui_is_open(ui));
    ImGui::DestroyContext();
    recomp_runtime_ui_destroy(ui);
}

} // namespace

int main() {
    const RecompRuntimeUiInputFamily families[] = {
        RECOMP_RUNTIME_UI_FAMILY_KEYBOARD, RECOMP_RUNTIME_UI_FAMILY_PLAYSTATION };
    for (RecompRuntimeUiInputFamily family : families) {
        footer_case(ImVec2(640, 480), family);
        footer_case(ImVec2(1280, 720), family);
        footer_case(ImVec2(1200, 900), family);
    }
    footer_case(ImVec2(1280, 720), families[0], "Enter / Cross", "Esc / Circle");
    confirmation_cadence_case();
    nested_mouse_case();
    arrow_case();
    toast_case();
    render_case(ImVec2(1280.0f, 720.0f), 1180.0f, 640.0f, 1240.0f, 690.0f);
    render_case(ImVec2(3088.0f, 1440.0f), 2900.0f, 1300.0f, 3000.0f, 1360.0f);
    const ImRect picture(320.0f, 0.0f, 1600.0f, 1080.0f);
    render_case(ImVec2(1920.0f, 1080.0f), 1160.0f, 980.0f, 1230.0f, 1050.0f, &picture);
    return 0;
}
