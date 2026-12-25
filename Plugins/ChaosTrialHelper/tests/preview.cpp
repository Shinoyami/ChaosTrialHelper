// Runs the built DLL against a made-up host and game UI and renders frames to .ppm (no game needed).
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "../../../POEFixer/imgui/imgui.h"
#include "../../../POEFixer/imgui/imgui_internal.h"
#include <cstdio>
#include <cstring>
struct El { uintptr_t parent; float x, y, w, h; std::string text; bool vis = true; };
static std::map<uintptr_t, El> E;
static uintptr_t A(uintptr_t p, float x, float y, float w, float h, const char* t = "") { uintptr_t a = 0x20000000000ull + (E.size() + 1) * 0x1000; E[a] = {p, x, y, w, h, t}; return a; }
static uintptr_t g_root; static int g_life = 2400; static uint64_t g_area = 1; static bool g_town = false; static const char* g_id = "G3_10_Airlock"; static float g_x = 100; static char g_hashA[16] = "hashA";
static size_t Copy(const std::string& s, char* b, size_t n) { if (b && n) { strncpy_s(b, n, s.c_str(), _TRUNCATE); } return s.size() + 1; }
static const int W = 1600, H = 900;
static std::vector<unsigned char> px(W* H * 3);
static void Render(ImDrawData* dd, const unsigned char* atlas, int aw, int ah, const char* file) {
    for (int i = 0; i < W * H; ++i) { px[i * 3] = 38; px[i * 3 + 1] = 34; px[i * 3 + 2] = 40; }
    for (auto& [a, e] : E) if (e.vis && e.w < 1000 && e.h > 25) for (int y = (int)e.y; y < e.y + e.h && y < H; ++y) for (int x = (int)e.x; x < e.x + e.w && x < W; ++x) for (int c = 0; c < 3; ++c) px[(y * W + x) * 3 + c] = (unsigned char)(e.w < 300 ? 90 : 58);
    for (ImDrawList* dl : dd->CmdLists) for (const ImDrawCmd& cmd : dl->CmdBuffer) for (unsigned i = 0; i + 2 < cmd.ElemCount; i += 3) {
        const ImDrawVert* v[3]; for (int k = 0; k < 3; ++k) v[k] = &dl->VtxBuffer[cmd.VtxOffset + dl->IdxBuffer[cmd.IdxOffset + i + k]];
        auto ed = [](ImVec2 a, ImVec2 b, float x, float y) { return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x); };
        const float area = ed(v[0]->pos, v[1]->pos, v[2]->pos.x, v[2]->pos.y); if (area == 0) continue;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1, y1 = -1; for (auto* p : v) { x0 = min(x0, p->pos.x); y0 = min(y0, p->pos.y); x1 = max(x1, p->pos.x); y1 = max(y1, p->pos.y); }
        x0 = max(x0, cmd.ClipRect.x); y0 = max(y0, cmd.ClipRect.y); x1 = min(x1, cmd.ClipRect.z); y1 = min(y1, cmd.ClipRect.w);
        for (int y = max(0, (int)y0); y <= y1 && y < H; ++y) for (int x = max(0, (int)x0); x <= x1 && x < W; ++x) {
            const float X = x + .5f, Y = y + .5f; float w[3] = {ed(v[1]->pos, v[2]->pos, X, Y) / area, ed(v[2]->pos, v[0]->pos, X, Y) / area, 0}; w[2] = 1 - w[0] - w[1];
            if (w[0] < 0 || w[1] < 0 || w[2] < 0) continue;
            float u = 0, t = 0, c[4] = {}; for (int k = 0; k < 3; ++k) { u += w[k] * v[k]->uv.x; t += w[k] * v[k]->uv.y; for (int q = 0; q < 4; ++q) c[q] += w[k] * ((v[k]->col >> (q * 8)) & 255); }
            const unsigned char* tx = atlas + (min(ah - 1, (int)(t * ah)) * aw + min(aw - 1, (int)(u * aw))) * 4; const float al = c[3] / 255 * tx[3] / 255;
            for (int q = 0; q < 3; ++q) { auto& d = px[(y * W + x) * 3 + q]; d = (unsigned char)(d * (1 - al) + c[q] * tx[q] / 255 * al); }
        }
    }
    FILE* f; fopen_s(&f, file, "wb"); fprintf(f, "P6 %d %d 255\n", W, H); fwrite(px.data(), 1, px.size(), f); fclose(f);
}
int main(int argc, char** argv) {
    HMODULE dll = LoadLibraryA(argv[1]); if (!dll) { printf("load failed %lu\n", GetLastError()); return 1; }
    HostAbi h{}; h.version = PLUGIN_SDK_VERSION; h.size_bytes = sizeof(h);
    h.memory.read_string = [](uintptr_t a, char* o, size_t n) { return Copy((const char*)a, o, n); };
    h.game.is_attached = h.game.is_in_game = [] { return 1; }; h.game.is_foreground = [] { return 0; };
    h.game.get_snapshot = [](SnapshotAbi* s) { *s = {}; s->current_area_level = !strcmp(g_id, "G3_10") ? 78 : 45; s->area_change_counter = g_area; s->is_town = g_town; s->area_hash_addr = (uintptr_t)g_hashA; s->vitals.max_hp = g_life; s->vitals.max_es = 100; s->vitals.is_valid = 1; };
    h.entities.get_player = [](EntityInfoAbi* e, ComponentAddressesAbi* c) { *e = {}; *c = {}; c->stats = 1; e->is_valid = 1; e->grid_x = g_x; };
    h.game.get_screen_size = [](float* a, float* b) { *a = W; *b = H; };
    h.components.enumerate_stats = [](uintptr_t, PsdkStatVisitorFn cb, void* ud) { cb(236, 1200, {}, ud); cb(277, 14800, {}, ud); };
    h.get_area_id = [](char* o, int32_t n) { return (int32_t)Copy(g_town ? "G_town" : g_id, o, n) - 1; };
    h.ui.get_game_ui_root = [] { return g_root; };
    h.ui.read = [](uintptr_t a, UiElementAbi* o) -> int32_t { auto i = E.find(a); if (i == E.end()) return 0; *o = {}; o->parent_addr = i->second.parent; o->unscaled_width = i->second.w; o->unscaled_height = i->second.h; o->is_visible = i->second.vis; o->valid = 1; return 1; };
    h.ui.enumerate_children = [](uintptr_t a, PsdkUiChildVisitorFn cb, void* ud) { int n = 0; for (auto& [k, e] : E) if (e.parent == a) cb(k, n++, ud); };
    h.ui.get_text = [](uintptr_t a, char* b, size_t n) { return Copy(E[a].text, b, n); };
    h.ui.compute_screen_rect = [](uintptr_t a, float* x, float* y, float* w, float* hh) -> int32_t { auto& e = E[a]; *x = e.x; *y = e.y; *w = e.w; *hh = e.h; return 1; };
    ImGuiContext* c = ImGui::CreateContext(); ImGuiIO& io = ImGui::GetIO(); io.DisplaySize = {(float)W, (float)H}; io.IniFilename = nullptr;
    unsigned char* atlas; int aw, ah; io.Fonts->GetTexDataAsRGBA32(&atlas, &aw, &ah); h.imgui_context = c;
    g_root = A(0, 0, 0, W, H); auto panel = A(g_root, 480, 180, 760, 520); auto row = A(panel, 520, 330, 680, 180);
    uintptr_t label[3], glow[3]; for (int i = 0; i < 3; ++i) { auto card = A(row, 540.f + i * 230, 330, 170, 170); label[i] = A(card, 545.f + i * 230, 505, 160, 18, i == 0 ? "Stalking Shade II" : i == 1 ? "Resistant Monsters III" : "Blood Globules"); glow[i] = A(card, 545.f + i * 230, 335, 20, 20); E[glow[i]].vis = false; }
    using P = PluginSDK::Plugin; auto create = (P * (*)())GetProcAddress(dll, "CreatePlugin"); auto attach = (void (*)(P*, const HostAbi*, const char*))GetProcAddress(dll, "PluginSDK_AttachHost"); auto destroy = (void (*)(P*))GetProcAddress(dll, "DestroyPlugin");
    P* p = create(); attach(p, &h, argv[2]); p->OnEnable(true);
    float scroll = 0;
    auto frames = [&](int n, bool settings, const char* file) { for (int i = 0; i < n; ++i) { io.DeltaTime = 0.03f; ImGui::NewFrame(); p->DrawUI(); if (settings) { ImGui::SetNextWindowPos({500, 0}); ImGui::SetNextWindowSize({800, 900}); ImGui::Begin("Settings"); ImGui::SetScrollY(scroll); p->DrawSettings(); ImGui::End(); } ImGui::Render(); Sleep(30); } if (file) Render(ImGui::GetDrawData(), atlas, aw, ah, file); };
    auto shown = [] { bool on = false; for (ImGuiWindow* x : ImGui::GetCurrentContext()->Windows) if (strstr(x->Name, "Trial of Chaos")) on |= x->Active; return on; };
    int bad = 0; auto expect = [&](bool ok, const char* what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; };
    auto offer = [&](const char* x, const char* y, const char* z) { E[label[0]].text = x; E[label[1]].text = y; E[label[2]].text = z; E[panel].vis = true; };
    E[panel].vis = false;
    frames(25, false, "entrance.ppm"); expect(!shown(), "no window at the entrance");
    g_id = "G3_10"; ++g_area; frames(20, false, nullptr); expect(shown(), "window inside the trial");
    offer("Resistant Monsters", "Impending Doom", "Blood Globules"); frames(35, false, "offer.ppm");
    E[panel].vis = false; frames(45, false, "asks.ppm");                                       // no click seen
    offer("Resistant Monsters II", "Stalking Shade", "Prismatic Monsters"); frames(35, false, "resolved.ppm");   // tells which it was
    E[glow[1]].vis = true; frames(10, false, nullptr); E[panel].vis = false; E[glow[1]].vis = false; frames(45, false, "highlight.ppm");   // controller-like choice
    // leftmost x of anything the overlay draws in the foreground, -1: nothing
    auto overlayX = [] { float x = 1e9f; for (auto* dl : ImGui::GetDrawData()->CmdLists) if (dl == ImGui::GetForegroundDrawList()) for (auto& v : dl->VtxBuffer) x = min(x, v.pos.x); return x > 1e8f ? -1.f : x; };
    auto shift = [&](float d) { for (auto& [k, e] : E) if (k != g_root && k != panel) e.x += d; };
    offer("Drought", "Monster Speed", "Heart Tethers"); frames(35, false, nullptr); const float x0 = overlayX(); expect(x0 > 0, "overlay on an open offer");
    int late = 0; for (int i = 0; i < 20; ++i) { shift(3); frames(1, false, nullptr); late += fabsf(overlayX() - x0 - 3 * (i + 1)) > .5f; } expect(late == 0, "overlay is on the cards in every frame while they move");
    E[panel].vis = false; frames(1, false, nullptr); expect(overlayX() < 0, "overlay gone in the first frame after closing"); frames(40, false, nullptr);
    offer("Drought II", "Lessened Reach", "Volatile Fiends"); frames(35, false, nullptr); expect(overlayX() > 0, "overlay on the next offer");
    for (auto l : label) E[l].text = ""; frames(40, false, nullptr); expect(overlayX() < 0, "overlay gone when only empty cards are left"); frames(30, false, nullptr);
    offer("Pyramid Beams", "Toxic Monsters", "Time Paradox"); frames(35, false, nullptr); g_x += 80; frames(5, false, nullptr); expect(overlayX() < 0, "overlay gone after walking off, cards still in the UI");
    frames(40, false, "left_behind.ppm"); E[panel].vis = false; frames(5, false, nullptr);
    g_id = "G3_10_Airlock"; ++g_area; frames(20, false, nullptr); expect(!shown(), "no window after leaving");
    g_id = "G3_10"; ++g_area; frames(20, false, "back.ppm"); expect(shown(), "window after coming back");
    strcpy_s(g_hashA, "hashB"); g_id = "G3_10_Airlock"; ++g_area; frames(15, false, nullptr); g_id = "G3_10"; ++g_area; frames(20, false, "newrun.ppm");
    frames(5, true, "settings.ppm");
    g_town = true; ++g_area; frames(20, false, nullptr); expect(!shown(), "no window in town");
    p->OnDisable(); destroy(p); printf("ran clean\n"); return bad;
}
