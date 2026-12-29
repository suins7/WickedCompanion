// 非官方衍生版新增文件：小地图（WickedMap，作者 suins7）。所属修改器原作者 MoonKnight (Venompool888 / venompool)，
// 官方地址 https://github.com/Venompool888/nrfw-openbeta-trainer 。永久免费，禁止倒卖，许可见根目录 LICENSE 与 NOTICE。
#include "wickedmap.hpp"
#include "wm_core.hpp"
#include <algorithm>
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <tlhelp32.h>

namespace wm {
namespace {
using namespace Gdiplus;
using G = PathGraph;
constexpr double Pi = 3.14159265358979323846; constexpr float BarH = 32; // 标题栏 28 加 4 的间隔
constexpr UINT WM_SNAP = WM_APP + 1, WM_DRAW = WM_APP + 2, WM_TOGGLE = WM_APP + 3, WM_SETUP = WM_APP + 4, WM_QUITMAP = WM_APP + 5;
Color C(uint32_t rgb, BYTE a = 255) { return Color(a, BYTE(rgb >> 16), BYTE(rgb >> 8), BYTE(rgb)); }
const Color White(255, 255, 255, 255), Black(255, 0, 0, 0), Dark(220, 15, 16, 18), TipBack(225, 18, 20, 23), PanelBack(238, 28, 31, 36), Edge(255, 200, 178, 130), Soft(255, 178, 184, 192), Gold = C(0xFFD646), Blue = C(0x5ACDFF), Turn = C(0x78EB82), KeyPink = C(0xFF4FA3), Red = C(0xE13C32);
constexpr uint32_t Back = 0xFF141619;

/// 自下而上的 32 位预乘画布。
struct Canvas {
    int w = 0, h = 0; HDC dc = nullptr; HBITMAP bmp = nullptr; HGDIOBJ old = nullptr; uint32_t* px = nullptr;
    ~Canvas() { Free(); }
    void Free() { if (dc) { SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc); } dc = nullptr; px = nullptr; w = h = 0; }
    bool Size(int nw, int nh) { nw = std::max(1, nw); nh = std::max(1, nh); if (nw == w && nh == h && px) return true; Free(); BITMAPINFO b{}; b.bmiHeader = {sizeof(BITMAPINFOHEADER), nw, -nh, 1, 32, BI_RGB, 0, 0, 0, 0, 0}; dc = CreateCompatibleDC(nullptr); if (!dc) return false; bmp = CreateDIBSection(dc, &b, DIB_RGB_COLORS, (void**)&px, nullptr, 0); if (!bmp) { DeleteDC(dc); dc = nullptr; return false; } old = SelectObject(dc, bmp); w = nw; h = nh; return true; }
    void Clear() { std::fill(px, px + size_t(w) * h, 0u); }
    void Show(HWND wnd, int x, int y) { POINT p{x, y}, s{0, 0}; SIZE z{w, h}; BLENDFUNCTION f{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA}; UpdateLayeredWindow(wnd, nullptr, &p, &z, dc, &s, 0, &f, ULW_ALPHA); }
};
void Quality(Graphics& g, float k) { g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetPixelOffsetMode(PixelOffsetModeHalf); g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); g.ScaleTransform(k, k); }

struct Fonts {
    std::unique_ptr<FontFamily> fam; std::map<std::pair<int, int>, std::unique_ptr<Font>> f; std::unique_ptr<StringFormat> fmt, one; std::unique_ptr<Bitmap> bm; std::unique_ptr<Graphics> g;
    void Init() { fam = std::make_unique<FontFamily>(L"Microsoft YaHei UI"); if (!fam->IsAvailable()) fam = std::make_unique<FontFamily>(L"Segoe UI"); fmt.reset(StringFormat::GenericTypographic()->Clone()); fmt->SetFormatFlags(fmt->GetFormatFlags() & ~StringFormatFlagsLineLimit); one.reset(fmt->Clone()); one->SetFormatFlags(one->GetFormatFlags() | StringFormatFlagsNoWrap); bm = std::make_unique<Bitmap>(4, 4, PixelFormat32bppPARGB); g = std::make_unique<Graphics>(bm.get()); g->SetTextRenderingHint(TextRenderingHintAntiAliasGridFit); }
    Font* Get(double size, bool bold) { auto& p = f[{int(size * 16 + .5), bold}]; if (!p) p = std::make_unique<Font>(fam.get(), REAL(size), bold ? FontStyleBold : FontStyleRegular, UnitPixel); return p.get(); }
    SizeF Measure(const std::wstring& s, double size, bool bold, double maxW = 0) { RectF r; g->MeasureString(s.c_str(), (INT)s.size(), Get(size, bold), RectF(0, 0, maxW > 0 ? REAL(maxW) : 10000, 10000), maxW > 0 ? fmt.get() : one.get(), &r); return {std::ceil(r.Width) + 1, r.Height}; }
    /// align：0 左，1 中，2 右；矩形是排版范围。
    void Draw(Graphics& d, const std::wstring& s, double size, bool bold, Color c, RectF r, int align = 0, bool wrap = true) { auto* f0 = wrap ? fmt.get() : one.get(); f0->SetAlignment(align == 0 ? StringAlignmentNear : align == 1 ? StringAlignmentCenter : StringAlignmentFar); SolidBrush b(c); d.DrawString(s.c_str(), (INT)s.size(), Get(size, bold), r, f0, &b); f0->SetAlignment(StringAlignmentNear); }
    void Mid(Graphics& d, const std::wstring& s, double size, Color c, double x, double y) { auto z = Measure(s, size, true); Draw(d, s, size, true, c, RectF(REAL(x - z.Width / 2), REAL(y - z.Height / 2), z.Width + 4, z.Height + 2), 0, false); }
};
Fonts& T = *new Fonts; // 和 GDI+ 一样一直用到进程结束：GDI+ 关闭后再启动，它内部缓存的默认格式会失效
bool GdiReady() { static ULONG_PTR token = 0; if (token) return true; GdiplusStartupInput in; if (GdiplusStartup(&token, &in, nullptr) != Ok) { token = 0; return false; } T.Init(); return true; }
void RoundPath(GraphicsPath& p, RectF r, float d) { d = std::min({d * 2, r.Width, r.Height}); p.AddArc(r.X, r.Y, d, d, 180, 90); p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90); p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90); p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90); p.CloseFigure(); }
void Round(Graphics& g, RectF r, float rad, Color fill, Color line = Color(0, 0, 0, 0), float lw = 1) { GraphicsPath p; RoundPath(p, r, rad); SolidBrush b(fill); g.FillPath(&b, &p); if (line.GetA()) { Pen q(line, lw); g.DrawPath(&q, &p); } }
void Dot(Graphics& g, double x, double y, double r, const Color* fill, Pen* pen) { RectF q(REAL(x - r), REAL(y - r), REAL(2 * r), REAL(2 * r)); if (fill) { SolidBrush b(*fill); g.FillEllipse(&b, q); } if (pen) g.DrawEllipse(pen, q); }
void Poly(Graphics& g, std::initializer_list<PointF> p, Color fill, Pen* pen) { SolidBrush b(fill); g.FillPolygon(&b, p.begin(), (INT)p.size()); if (pen) g.DrawPolygon(pen, p.begin(), (INT)p.size()); }
std::wstring Num(double v) { return W(R0(v)); }

/// 区域底图，带逐级缩小的副本，避免缩小时闪烁。
struct MapImage {
    struct Level { int w, h; std::vector<uint32_t> p; }; std::vector<Level> lv; std::string file;
    bool Load(const std::string& f) {
        if (f == file) return !lv.empty(); lv.clear(); file = f; std::vector<uint8_t> b; try { b = Pak::Read("maps/" + f); } catch (const std::exception&) { return false; }
        HGLOBAL m = GlobalAlloc(GMEM_MOVEABLE, b.size()); if (!m) return false; memcpy(GlobalLock(m), b.data(), b.size()); GlobalUnlock(m); IStream* st = nullptr; if (FAILED(CreateStreamOnHGlobal(m, TRUE, &st))) { GlobalFree(m); return false; }
        { Bitmap src(st); if (src.GetLastStatus() == Ok) { Level l{(int)src.GetWidth(), (int)src.GetHeight(), {}}; l.p.resize(size_t(l.w) * l.h); BitmapData d{(UINT)l.w, (UINT)l.h, l.w * 4, PixelFormat32bppPARGB, l.p.data(), 0}; Rect r(0, 0, l.w, l.h); if (src.LockBits(&r, ImageLockModeRead | ImageLockModeUserInputBuf, PixelFormat32bppPARGB, &d) == Ok) { src.UnlockBits(&d); for (auto& p : l.p) { uint32_t a = 255 - (p >> 24); p = 0xFF000000 | ((p & 0xFF00FF) + (((Back & 0xFF00FF) * a >> 8) & 0xFF00FF)) | (((p >> 8 & 0xFF) + ((Back >> 8 & 0xFF) * a >> 8)) << 8); } lv.push_back(std::move(l)); } } }
        st->Release(); if (lv.empty()) return false;
        while (lv.back().w > 64 && lv.back().h > 64 && lv.size() < 5) { auto& a = lv.back(); Level n{a.w / 2, a.h / 2, {}}; n.p.resize(size_t(n.w) * n.h); for (int y = 0; y < n.h; y++) { auto r0 = &a.p[size_t(y) * 2 * a.w], r1 = r0 + a.w; for (int x = 0; x < n.w; x++) { uint32_t s[4] = {r0[x * 2], r0[x * 2 + 1], r1[x * 2], r1[x * 2 + 1]}, rb = 0, gg = 0; for (auto q : s) { rb += q & 0xFF00FF; gg += q >> 8 & 0xFF; } n.p[size_t(y) * n.w + x] = 0xFF000000 | (rb >> 2 & 0xFF00FF) | (gg >> 2 << 8); } } lv.push_back(std::move(n)); }
        return true;
    }
    /// 把世界坐标范围画进 n×n 的画布。
    void Draw(uint32_t* out, int n, const Region& r, double cx, double cz, double ppm, double rot) const {
        size_t li = 0; double s = r.scale; while (li + 1 < lv.size() && s > ppm * 1.4) { li++; s /= 2; } auto& l = lv[li]; double c = std::cos(-rot), d = std::sin(-rot), st = s / ppm; // 屏幕每像素在底图上走多远
        for (int y = 0; y < n; y++) {
            double sx = .5 - n / 2., sy = y + .5 - n / 2.; double u = (cx - r.x0) * s + (sx * c - sy * d) * st - .5, v = (r.z1 - cz) * s + (sx * d + sy * c) * st - .5; double du = c * st, dv = d * st; auto o = out + size_t(y) * n;
            for (int x = 0; x < n; x++, u += du, v += dv) {
                if (u < 0 || v < 0 || u >= l.w - 1 || v >= l.h - 1) { o[x] = Back; continue; } int iu = (int)u, iv = (int)v; uint32_t fu = uint32_t((u - iu) * 256), fv = uint32_t((v - iv) * 256); auto p = &l.p[size_t(iv) * l.w + iu]; uint32_t a = p[0], b = p[1], e = p[l.w], f = p[l.w + 1];
                auto mix = [](uint32_t p0, uint32_t p1, uint32_t t) { uint32_t rb = ((p0 & 0xFF00FF) * (256 - t) + (p1 & 0xFF00FF) * t) >> 8 & 0xFF00FF, gr = ((p0 >> 8 & 0xFF) * (256 - t) + (p1 >> 8 & 0xFF) * t) & 0xFF00; return rb | gr; }; o[x] = 0xFF000000 | mix(mix(a, b, fu), mix(e, f, fu), fv);
            }
        }
    }
};
/// 图标先画好存起来，每帧按小数位置贴上去。
struct Sprite { int n = 0; std::vector<uint32_t> p; };
void Blit(uint32_t* out, int n, const Sprite& s, double x, double y) {
    x -= s.n / 2.; y -= s.n / 2.; int ix = (int)std::floor(x), iy = (int)std::floor(y); uint32_t fx = uint32_t((x - ix) * 256), fy = uint32_t((y - iy) * 256); auto at = [&](int a, int b) -> uint32_t { return a < 0 || b < 0 || a >= s.n || b >= s.n ? 0 : s.p[size_t(b) * s.n + a]; };
    for (int j = 0; j <= s.n; j++) { int py = iy + j; if (py < 0 || py >= n) continue; for (int i = 0; i <= s.n; i++) { int px = ix + i; if (px < 0 || px >= n) continue; uint32_t q[4] = {at(i - 1, j - 1), at(i, j - 1), at(i - 1, j), at(i, j)}, w[4] = {fx * fy, (256 - fx) * fy, fx * (256 - fy), (256 - fx) * (256 - fy)}; if (!(q[0] | q[1] | q[2] | q[3])) continue; uint32_t c[4]{}; for (int k = 0; k < 4; k++) for (int b = 0; b < 4; b++) c[b] += (q[k] >> (b * 8) & 0xFF) * w[k]; auto& d = out[size_t(py) * n + px]; uint32_t ia = 255 - (c[3] >> 16), r = 0; for (int b = 0; b < 4; b++) r |= std::min(255u, (c[b] >> 16) + ((d >> (b * 8) & 0xFF) * ia + 127) / 255) << (b * 8); d = r; } }
}
void Fade(uint32_t& p, uint32_t a) { p = ((p & 0xFF00FF) * a >> 8 & 0xFF00FF) | ((p >> 8 & 0xFF00FF) * a & 0xFF00FF00); } // a 为 0 到 256

const wchar_t* Compass(double dx, double dz) { static const wchar_t* n[] = {L"北", L"东北", L"东", L"东南", L"南", L"西南", L"西", L"西北"}; return n[((int)std::lround(std::atan2(dx, dz) / (Pi / 4)) + 8) % 8]; }
std::wstring Where(double x, double z, double tx, double tz) {
    const Region* r = nullptr; for (auto& a : MapData::Regions) if (a.Contains(tx, tz) && (!r || a.Area() < r->Area())) r = &a; if (!r || !r->Contains(x, z)) return !r ? L"其他区域" : W(MapData::Zh(r->name)); double dx = tx - x, dz = tz - z; return std::wstring(Compass(dx, dz)) + L" " + Num(std::hypot(dx, dz)) + L" 米";
}

/// 地图画面。坐标约定：世界 X 向右、Z 向上；界面坐标以 1/96 英寸为单位。
struct MapView {
    Settings* S = nullptr; const Region* region = nullptr; double cx = 260, cz = 250, px = 0, py = 0, pz = 0, yaw = 0; bool player = false, follow = true, unlocked = true; std::wstring note, tip; Pt* hover = nullptr;
    std::vector<QuestTarget> quests; std::shared_ptr<const QuestRoute> route; std::unordered_set<int> offers; std::unordered_map<std::string, bool> gone; Gates::State gate; MapImage img; std::map<std::tuple<int, int, int, int>, Sprite> sprites;
    double Rot() const { return S->rotate && player && follow ? -yaw : S->turn * Pi / 180; }
    static const Gates::KeyInfo* KeyOf(const Pt& p) { if (p.cat != Key) return nullptr; auto i = Gates::KeyBoxes.find(p.guid); return i == Gates::KeyBoxes.end() ? nullptr : &i->second; }
    static const Gates::Gate* DoorOf(const Pt& p) { if (p.cat != Door) return nullptr; auto i = Gates::DoorOf.find(p.guid); return i == Gates::DoorOf.end() ? nullptr : i->second; }
    static Pt* KeyPt(int64_t id) { if (id) for (auto& p : MapData::Points) if (auto k = KeyOf(*p); k && k->id == id) return p.get(); return nullptr; }
    Gates::KeyState KeyNow(const Pt& p) const { auto k = KeyOf(p); return k ? Gates::StateOf(*k, gate) : Gates::KeyState::Unknown; }
    bool Taken(const Pt& p, double& left) const {
        left = 0; if (p.random) return p.opened; if (!p.takeable) return false; if (S->autoCollect) { auto k = KeyNow(p); if (k == Gates::KeyState::Have || k == Gates::KeyState::Used || k == Gates::KeyState::Missing) return true; } if (auto g = gone.find(p.id); g != gone.end()) return g->second;
        if (p.cat == Door) for (auto q : p.members) if (auto s = gate.saved.find(q->guid); s != gate.saved.end() && s->second) return true; auto t = S->taken.find(p.id); if (t == S->taken.end()) return false; if (p.once || p.cat == KeyItem || p.cat == Key) return true;
        left = S->respawn - (NowUtc() - t->second) / 60; if (left > 0) return true; left = 0; S->taken.erase(t); return false;
    }
    bool Shown(const Pt& p) const { double l; return p.rep == &p && !p.absent && !S->hidden[p.cat] && !(S->collected == Collected::Hide && Taken(p, l)); }
    PointF At(double x, double z) const { double dx = (x - cx) * S->zoom, dy = -(z - cz) * S->zoom, c = std::cos(Rot()), s = std::sin(Rot()); return {REAL(S->size / 2 + dx * c - dy * s), REAL(S->size / 2 + dx * s + dy * c)}; }
    bool Inside(PointF p, double m) const { double n = S->size; return S->shape == Shape::Square ? p.X > -m && p.Y > -m && p.X < n + m && p.Y < n + m : std::hypot(p.X - n / 2, p.Y - n / 2) < n / 2 + m; }
    bool Here(double x, double z) const { return region && region->Contains(x, z); }
    static bool Top(const Pt& p) { return p.cat == KeyItem || p.cat == Key || p.cat == Chest; }
    const Sprite& Icon(int cat, bool taken, bool top, float k, double r) {
        int rk = int(r * k * 16 + .5); auto& s = sprites[{cat, taken, rk, top}]; if (s.n) return s; double R = top ? r * 1.25 : r; s.n = (int)std::ceil((R * 2 + 4) * k) | 1; s.p.assign(size_t(s.n) * s.n, 0); Bitmap b(s.n, s.n, s.n * 4, PixelFormat32bppPARGB, (BYTE*)s.p.data()); Graphics g(&b); Quality(g, k); double c = s.n / 2. / k; Pen dp(Dark, 1.2f); Color f = taken ? Color(150, 90, 92, 96) : C(kStyles[cat].rgb); Dot(g, c, c, R, &f, &dp); if (r * 2 >= 11 && !taken) T.Mid(g, kStyles[cat].glyph, r * 2 * .62, Black, c, c); g.Flush(FlushIntentionSync); return s;
    }
    void Arrow(Graphics& g, PointF e, Color b, double m) const {
        double n = S->size, c = n / 2, vx = e.X - c, vy = e.Y - c, in = c - 2 - 11 * m, k = S->shape == Shape::Circle ? in / std::max(1e-6, std::hypot(vx, vy)) : std::min(in / std::max(1e-6, std::abs(vx)), in / std::max(1e-6, std::abs(vy))); auto st = g.Save(); g.TranslateTransform(REAL(c + vx * k), REAL(c + vy * k)); g.RotateTransform(REAL(std::atan2(vx, -vy) * 180 / Pi)); float M = (float)m; Pen dp(Dark, 1.2f), wp(White, 4); wp.SetLineJoin(LineJoinRound);
        PointF p[] = {{0, -9 * M}, {8 * M, 6 * M}, {0, 2 * M}, {-8 * M, 6 * M}}; if (m > 1) g.DrawPolygon(&wp, p, 4); Poly(g, {p[0], p[1], p[2], p[3]}, b, &dp); g.Restore(st);
    }
    static Color Fill(const QuestTarget& t) { return t.kind == QuestKind::TurnIn ? Turn : t.kind == QuestKind::New ? Gold : Blue; }
    void Pill(Graphics& g, const std::wstring& s) const { double w = S->size, y = w * (S->shape == Shape::Circle ? .09 : .03) + 4; auto z = T.Measure(s, 12, true); Round(g, RectF(REAL(w / 2 - z.Width / 2 - 8), REAL(y - 2), z.Width + 16, z.Height + 4), 8, TipBack); T.Draw(g, s, 12, true, White, RectF(REAL(w / 2 - z.Width / 2 - 2), REAL(y), z.Width + 4, z.Height + 2), 1); }
    void Quests(Graphics& g, double r) {
        if (!region || quests.empty()) return; r = std::max(r, 8.); auto rt = route && std::ranges::any_of(quests, [&](auto& t) { return t.key == route->target.key; }) ? route.get() : nullptr; Pen sel(White, 1.6f); double n = S->size;
        if (S->route && rt && rt->hasLegs) { // 路线：实线步行，虚线要跳下、攀爬或爬梯子；传送处断开
            GraphicsPath solid, dash; bool cont = false; PointF last; auto Off = [&](PointF a, PointF b) { return std::max(a.X, b.X) < -9 || std::max(a.Y, b.Y) < -9 || std::min(a.X, b.X) > n + 9 || std::min(a.Y, b.Y) > n + 9; };
            for (auto& l : rt->legs) { if (l.kind == G::Teleport || !Here(l.a.x, l.a.z) || !Here(l.b.x, l.b.z)) { cont = false; continue; } auto p = At(l.a.x, l.a.z), q = At(l.b.x, l.b.z); if (Off(p, q) || (std::abs(p.X - q.X) < .01 && std::abs(p.Y - q.Y) < .01)) { cont = cont && !Off(p, q); continue; } if (l.kind > G::Step) { dash.StartFigure(); dash.AddLine(p, q); cont = false; continue; } if (!cont || !last.Equals(p)) solid.StartFigure(); solid.AddLine(p, q); last = q; cont = true; }
            auto P = [&](Color c, float w, bool d, GraphicsPath& path) { Pen p(c, w); p.SetLineJoin(LineJoinRound); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); if (d) { REAL a[] = {1.2f, 1.8f}; p.SetDashPattern(a, 2); p.SetDashCap(DashCapRound); } g.DrawPath(&p, &path); }; P(Color(170, 8, 20, 30), 5.5f, false, solid); P(Color(170, 8, 20, 30), 5.5f, false, dash); P(Blue, 3, false, solid); P(Blue, 3, true, dash);
            Color step(255, 20, 90, 150); Pen sp(step, 1.2f); for (auto& l : rt->legs) if ((l.kind == G::Drop || l.kind == G::Climb || l.kind == G::Ladder) && std::abs(l.b.y - l.a.y) > 1 && Here(l.a.x, l.a.z)) if (auto c = At(l.a.x, l.a.z); Inside(c, 7)) { float k = l.b.y > l.a.y ? -1.f : 1.f; Dot(g, c.X, c.Y, 6, &White, &sp); Poly(g, {{c.X - 3.4f, c.Y - 1.8f * k}, {c.X + 3.4f, c.Y - 1.8f * k}, {c.X, c.Y + 3 * k}}, step, nullptr); } // 小箭头朝下是跳下，朝上是攀爬或爬梯子
        }
        if (S->route && rt) for (auto& b : rt->blocks) if (Here(b.x, b.z)) if (auto q = At(b.x, b.z); Inside(q, 9)) { Dot(g, q.X, q.Y, 8, &Red, &sel); SolidBrush w(White); g.FillRectangle(&w, q.X - 5, q.Y - 1.5f, 10.f, 3.f); }
        for (auto& t : quests) if (Here(t.x, t.z)) if (auto q = At(t.x, t.z); Inside(q, r)) { bool on = rt && t.key == rt->target.key; float k = REAL(r * (on ? 1.45 : 1.15)); Pen dp(Dark, 1.2f); Poly(g, {{q.X, q.Y - k}, {q.X + k, q.Y}, {q.X, q.Y + k}, {q.X - k, q.Y}}, Fill(t), on ? &sel : &dp); T.Mid(g, t.kind == QuestKind::TurnIn ? L"交" : t.kind == QuestKind::New ? L"接" : L"!", k * .95, Black, q.X, q.Y); }
        if (!rt || !player) return; Pt* need = nullptr; for (auto& b : rt->blocks) if (auto p = KeyPt(b.key); p && (!gate.items || KeyNow(*p) == Gates::KeyState::There)) { need = p; break; } // 路上缺钥匙时，指出钥匙的位置
        if (need && Here(need->x, need->z)) { auto q = At(need->x, need->z); if (Inside(q, -r)) Dot(g, q.X, q.Y, r * 1.25 + 4, nullptr, &sel); else Arrow(g, q, KeyPink, 1); }
        auto& tg = rt->target; std::wstring head = tg.title.empty() ? L"" : W(tg.title) + L"\n"; double gx = tg.x, gz = tg.z; bool away = false; // 目标在别的区域时先指向传送入口
        if (rt->hasLegs) { for (auto& l : rt->legs) if (l.kind == G::Teleport) { gx = l.a.x; gz = l.a.z; away = true; break; } } else if (!Here(gx, gz)) { Pill(g, head + L"在其他区域：" + Where(px, pz, gx, gz)); return; }
        if (!Here(gx, gz)) return; auto e = At(gx, gz); if (away && Inside(e, 0)) { Pen a(Color(170, 8, 20, 30), 5.5f), b(Blue, 3); Dot(g, e.X, e.Y, 7, nullptr, &a); Dot(g, e.X, e.Y, 7, nullptr, &b); } if (!Inside(e, -r)) Arrow(g, e, Fill(tg), 1.8);
        Pill(g, head + (rt->hasLegs ? L"" : L"直线 ") + Num(rt->length) + L" 米" + (std::abs(tg.y - py) > 4 ? tg.y > py ? L"，高 " + Num(tg.y - py) + L" 米" : L"，低 " + Num(py - tg.y) + L" 米" : L"") + (away ? L"（经传送口）" : L"") + (tg.exact ? L"" : L" 大概位置") + (rt->blocks.empty() ? L"" : L"\n路上有障碍：" + W(rt->blocks[0].why)) + (need ? L"\n钥匙位置：" + Where(px, pz, need->x, need->z) : L""));
    }
    /// 画到 n×n 像素的画布上，k 是每个界面单位的像素数。
    void Draw(uint32_t* out, int n, int stride, float k, std::vector<uint32_t>& buf) {
        buf.resize(size_t(n) * n); auto o = buf.data(); if (region && img.Load(region->file)) img.Draw(o, n, *region, cx, cz, S->zoom * k, Rot()); else std::fill(buf.begin(), buf.end(), Back); double r = S->icon / 2, w = S->size; if (sprites.size() > 400) sprites.clear();
        Bitmap bm(n, n, n * 4, PixelFormat32bppPARGB, (BYTE*)o); Graphics g(&bm); Quality(g, k); Pen dp(Dark, 1.2f), sel(White, 1.6f), dash(White, 1.2f), can(C(0x6EEB78), 2.2f); REAL dd[] = {2, 1.6f}; dash.SetDashPattern(dd, 2); dash.SetDashCap(DashCapFlat);
        if (S->lootSpots && region) for (auto& [id, p] : MapData::Loot) { if (MapData::Spawned.contains(id) || S->hidden[p->cat] || !region->Contains(p->x, p->z)) continue; auto q = At(p->x, p->z); Color c = C(p->cat == Chest ? 0xFFB020 : 0xFFE36E, 150); if (Inside(q, 4)) Dot(g, q.X, q.Y, 3, &c, &dp); }
        for (int pass = 0; pass < 2 && region; pass++) MapData::ForAll([&](Pt& p) {
            bool top = Top(p); if (p.rep != &p || p.absent || top != (pass == 1) || S->hidden[p.cat] || !region->Contains(p.lx, p.lz)) return; auto q = At(p.lx, p.lz); if (!Inside(q, r)) return;
            double left; bool taken = Taken(p, left); if (taken && S->collected == Collected::Hide) return; if (taken && S->collected == Collected::Keep) taken = false; double K = top ? r * 1.25 : r; g.Flush(FlushIntentionSync); Blit(o, n, Icon(p.cat, taken, top, k, r), q.X * k, q.Y * k);
            if (taken && S->icon >= 11) { if (S->timer && left > 0) T.Mid(g, Num(std::ceil(left)), S->icon * .55, White, q.X, q.Y); else T.Mid(g, kStyles[p.cat].glyph, S->icon * .62, Black, q.X, q.Y); }
            if (p.variant && !p.here) Dot(g, q.X, q.Y, K + 1, nullptr, &dash); if (&p == hover) Dot(g, q.X, q.Y, K + 3, nullptr, &sel); if (auto d = DoorOf(p); !taken && d && d->key && gate.Item(d->key) > 0) Dot(g, q.X, q.Y, K + 2, nullptr, &can); // 有钥匙，可以去开
            if (!offers.empty() && p.Npc() && std::ranges::any_of(p.members, [&](auto m) { return offers.contains(m->guid); })) { double bx = q.X + K * 1.05, by = q.Y - K * 1.05, br = std::max(4.5, K * .45); Dot(g, bx, by, br, &Gold, &dp); T.Mid(g, L"!", br * 1.7, Black, bx, by); } // 有还没接的悬赏
            if (S->height && player && std::abs(p.ly - py) > 4) { float sg = p.ly > py ? -1.f : 1.f, ax = REAL(q.X + K), ay = REAL(q.Y + sg * K * .9); Poly(g, {{ax, ay + sg * 4}, {ax - 3.5f, ay - sg}, {ax + 3.5f, ay - sg}}, White, &dp); }
        });
        if (hover) { // 钥匙和门互相连线
            std::vector<PointF> ends; if (auto hk = KeyOf(*hover)) { for (auto d : hk->doors) if (Here(d->x, d->z)) ends.push_back(At(d->x, d->z)); } else if (auto hd = DoorOf(*hover)) if (auto kp = KeyPt(hd->key); kp && Here(kp->x, kp->z)) ends.push_back(At(kp->x, kp->z));
            Pen lk(KeyPink, 1.8f); REAL a[] = {3, 2}; lk.SetDashPattern(a, 2); for (auto q : ends) { g.DrawLine(&lk, At(hover->lx, hover->lz), q); if (Inside(q, r)) Dot(g, q.X, q.Y, r + 3, nullptr, &sel); else Arrow(g, q, KeyPink, 1); }
        }
        if (S->quests) Quests(g, r);
        if (player) { auto q = At(px, pz); auto st = g.Save(); g.TranslateTransform(q.X, q.Y); g.RotateTransform(REAL((yaw + Rot()) * 180 / Pi)); Poly(g, {{0, -10}, {7, 8}, {0, 4}, {-7, 8}}, C(0xFFF6D6), &dp); g.Restore(st); }
        if (!note.empty()) { auto z = T.Measure(note, 12, true, w * .7); double y = w * .82; Round(g, RectF(REAL(w * .15 - 4), REAL(y - 3), REAL(w * .7 + 8), z.Height + 6), 4, TipBack); T.Draw(g, note, 12, true, White, RectF(REAL(w * .15), REAL(y), REAL(w * .7), z.Height + 4), 1); }
        g.Flush(FlushIntentionSync);
        // 按形状裁边，再画边框，最后乘透明度
        double half = n / 2., rad = S->shape == Shape::Circle ? half - k : 8 * k; auto Cover = [&](double x, double y) { if (S->shape == Shape::Circle) return std::clamp(rad - std::hypot(x - half, y - half) + .5, 0., 1.); double b = half - k - rad, dx = std::abs(x - half) - b, dy = std::abs(y - half) - b; double d = std::hypot(std::max(dx, 0.), std::max(dy, 0.)) + std::min(std::max(dx, dy), 0.) - rad; return std::clamp(.5 - d, 0., 1.); };
        for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { if (S->shape == Shape::Square && x > 12 * k && x < n - 12 * k && y > 12 * k && y < n - 12 * k) { x = int(n - 12 * k); continue; } double a = Cover(x + .5, y + .5); if (a < 1) Fade(o[size_t(y) * n + x], uint32_t(a * 256)); }
        Pen rim(Color(230, 196, 172, 120), 2); if (S->shape == Shape::Circle) Dot(g, w / 2, w / 2, w / 2 - 1.2, nullptr, &rim); else { GraphicsPath p; RoundPath(p, RectF(1.2f, 1.2f, REAL(w - 2.4), REAL(w - 2.4)), 8); g.DrawPath(&rim, &p); } g.Flush(FlushIntentionSync);
        uint32_t a = uint32_t(S->opacity * 256); for (int y = 0; y < n; y++) { auto d = out + size_t(y) * stride; memcpy(d, o + size_t(y) * n, size_t(n) * 4); if (a < 256) for (int x = 0; x < n; x++) Fade(d[x], a); } tip = hover ? TipOf(*hover) : L"";
    }
    std::wstring TipOf(const Pt& o) const {
        std::wstring s = o.kind == kStyles[o.cat].name ? W(o.kind) : W(std::string(kStyles[o.cat].name) + " · " + o.kind); if (o.random) s += o.opened ? (o.cat == Chest ? L"\n已打开" : L"\n已拿走") : (o.cat == Chest ? L"\n已刷新，还没打开" : L"\n已刷新，还没拿"); if (o.tier > 0) s += L"  T" + std::to_wstring(o.tier); if (std::ranges::any_of(o.members, [&](auto m) { return offers.contains(m->guid); })) s += L"\n有可以接的悬赏";
        if (o.Npc()) s += o.here ? L"\n实时位置" : L"\n大概位置"; else if (o.variant && !o.here) s += o.variant == 2 ? L"\n任务期间出现" : L"\n不一定出现"; if (o.once && o.cat != Door) s += L"\n不再刷新"; s += KeyText(o); double l; if (KeyNow(o) == Gates::KeyState::Unknown && !o.random && Taken(o, l)) s += l > 0 ? L"\n已采集，约 " + Num(std::ceil(l)) + L" 分钟后恢复" : o.cat == Door ? L"\n已打开" : L"\n已采集，或当前没有出现"; if (o.takeable && unlocked) s += o.cat == Door ? L"\n点击切换已打开" : L"\n点击切换已采集"; return s;
    }
    std::wstring KeyText(const Pt& p) const {
        if (auto k = KeyOf(p)) { std::string st = Gates::Say(KeyNow(p)); std::wstring s = st.empty() ? L"" : L"\n" + W(st); for (auto d : k->doors) { int o = Gates::IsOpen(*d, gate); s += L"\n能开的门：" + Where(p.x, p.z, d->x, d->z) + (o == 1 ? L"，已打开" : o == 0 ? L"，还没开" : L""); } return s; }
        if (p.cat == Key) return L"\n不是开门用的"; auto g = DoorOf(p); if (!g) return L""; if (!g->key) return L"\n没有对应的钥匙"; bool have = gate.Item(g->key) > 0; auto kp = KeyPt(g->key); if (!kp) return std::wstring(L"\n钥匙没有固定的拾取点") + (have ? L"\n钥匙在背包里" : L"");
        std::wstring ks; if (Gates::IsOpen(*g, gate) != 1 && gate.items) { auto st = KeyNow(*kp); ks = have ? L"，在背包里" : st == Gates::KeyState::There || st == Gates::KeyState::NotYet ? L"，" + W(Gates::Say(st)) : L"，不在背包里"; } return L"\n钥匙位置：" + Where(p.x, p.z, kp->x, kp->z) + ks;
    }
    Pt* Pick(PointF m) const { Pt* b = nullptr; double bd = S->icon * .75; if (region) MapData::ForAll([&](Pt& p) { if (!region->Contains(p.lx, p.lz) || !Shown(p)) return; auto q = At(p.lx, p.lz); double d = std::hypot(q.X - m.X, q.Y - m.Y); if (d < bd) { bd = d; b = &p; } }); return b; }
    const QuestTarget* PickQuest(PointF m) const { if (!S->quests) return nullptr; const QuestTarget* b = nullptr; double bd = std::max(S->icon, 16.) * .8; for (auto& t : quests) if (Here(t.x, t.z)) { auto q = At(t.x, t.z); double d = std::hypot(q.X - m.X, q.Y - m.Y); if (d < bd) { bd = d; b = &t; } } return b; }
};

struct App;
App* gApp = nullptr;
/// 小地图的全部窗口，都在自己的线程里。
struct App {
    HINSTANCE inst = nullptr; Settings S; MapView map; QuestGuide quest; Collector col; HWND hMap = nullptr, hPanel = nullptr, hTip = nullptr, hSet = nullptr; Canvas cMap, cPanel, cTip, cSet; std::vector<uint32_t> buf; float k = 1; bool visible = false, unlocked = true, away = false, dirty = false, dev = false; std::wstring status;
    std::thread reader; std::mutex rm; std::condition_variable rcv; bool rquit = false; std::atomic<bool> pending{false}, wantRead{false};
    double tx = 260, tz = 250; int MapPx() const { return (int)std::lround(S.size * k); } int BarPx() const { return (int)std::lround(BarH * k); }

    // ---- 地图窗口 ----
    void Invalidate() { if (dirty || dev) return; dirty = true; PostMessageW(hMap, WM_DRAW, 0, 0); }
    static RectF BarBtn(int i, double size) { static const float w[3] = {42, 42, 42}; float x = float(size) - 4; for (int j = 2; j >= i; j--) x -= w[j] + 3; return {x + 3, 3, w[i], 22}; }
    void DrawMap() {
        dirty = false; int n = MapPx(), b = BarPx(); if (!cMap.Size(n, n + b)) return; std::fill(cMap.px, cMap.px + size_t(n) * b, 0u); map.Draw(cMap.px + size_t(n) * b, n, n, k, buf);
        if (unlocked) { Bitmap bm(n, b, n * 4, PixelFormat32bppPARGB, (BYTE*)cMap.px); Graphics g(&bm); Quality(g, k); Round(g, RectF(0, 0, REAL(S.size), 28), 6, Color(235, 32, 35, 40)); if (S.size >= 230) T.Draw(g, L"拖这里移动", 13, false, White, RectF(9, 5, 100, 22), 0, false); const wchar_t* t[] = {L"居中", L"设置", L"锁定"}; for (int i = 0; i < 3; i++) { auto r = BarBtn(i, S.size); Round(g, r, 4, Color(255, 62, 68, 78), Color(255, 100, 106, 118)); auto z = T.Measure(t[i], 12, false); T.Draw(g, t[i], 12, false, White, RectF(r.X + (r.Width - z.Width) / 2, r.Y + (r.Height - z.Height) / 2, z.Width + 4, z.Height), 0, false); } g.Flush(FlushIntentionSync); }
        if (dev) return; if (visible) cMap.Show(hMap, S.px, S.py); SyncTip();
    }
    RECT Screen() const { MONITORINFO m{}; m.cbSize = sizeof m; POINT p{S.px + MapPx() / 2, S.py + BarPx() + MapPx() / 2}; GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &m); return m.rcMonitor; }
    void Apply() { map.S = &S; if (!dev) { k = GetDpiForWindow(hMap) / 96.f; Invalidate(); PlacePanel(); } }
    void Dirty() { if (!dev) SetTimer(hMap, 4, 1500, nullptr); }
    void Recenter() { map.follow = true; if (map.player) { map.cx = tx; map.cz = tz; map.region = MapData::Find(map.px, map.py, map.pz); } Invalidate(); }
    void ShowRegion(const Region& r) { map.region = &r; map.follow = false; map.cx = (r.x0 + r.x1) / 2; map.cz = (r.z0 + r.z1) / 2; Invalidate(); }
    void SetUnlocked(bool u) { unlocked = map.unlocked = u; map.hover = nullptr; if (!u) Recenter(); if (!dev) { auto ex = GetWindowLongPtrW(hMap, GWL_EXSTYLE); SetWindowLongPtrW(hMap, GWL_EXSTYLE, u ? ex & ~WS_EX_TRANSPARENT : ex | WS_EX_TRANSPARENT); Invalidate(); } }
    void UpdateVisible() {
        bool want = S.enabled && !away; if (want == visible) return; visible = want; if (want) { DrawMap(); ShowWindow(hMap, SW_SHOWNOACTIVATE); SetWindowPos(hMap, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); } else { GuardReturn(); ShowWindow(hMap, SW_HIDE); map.hover = nullptr; } SyncPanel(); SyncTip(); wantRead = S.enabled && S.connect; rcv.notify_all();
    }
    void Toggle() { if (away && S.enabled && S.followGame) return; S.enabled = !S.enabled; Dirty(); Watch(true); UpdateVisible(); }
    PointF Local(int x, int y) const { return {(x - S.px) / k, (y - S.py - BarPx()) / k}; } // 屏幕像素换成地图内坐标
    bool HitMap(POINT p) const { if (!unlocked || !visible) return false; auto q = Local(p.x, p.y); return (q.X >= 0 && q.X < S.size && q.Y >= -BarH && q.Y < 0) || map.Inside(q, 0); }

    // ---- 图标说明 ----
    std::wstring tipShown;
    void DrawTip() { auto z = T.Measure(map.tip, 13, false, 280); float w = std::min(280.f, z.Width) + 20, h = z.Height + 12; if (!cTip.Size((int)std::ceil(w * k), (int)std::ceil(h * k))) return; cTip.Clear(); Bitmap bm(cTip.w, cTip.h, cTip.w * 4, PixelFormat32bppPARGB, (BYTE*)cTip.px); Graphics g(&bm); Quality(g, k); Round(g, RectF(.5f, .5f, w - 1.5f, h - 1.5f), 6, PanelBack, Edge); T.Draw(g, map.tip, 13, false, White, RectF(10, 5, 284, h), 0); g.Flush(FlushIntentionSync); }
    void SyncTip() { if (dev) return; std::wstring s = visible && map.hover ? map.tip : L""; if (s.empty()) { if (!tipShown.empty()) ShowWindow(hTip, SW_HIDE); tipShown.clear(); return; } if (s != tipShown) DrawTip(); auto r = PlaceTip(Screen(), cTip.w, cTip.h); cTip.Show(hTip, r.x, r.y); if (tipShown.empty()) { ShowWindow(hTip, SW_SHOWNOACTIVATE); SetWindowPos(hTip, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); } tipShown = s; }
    /// 放在玩家选的一侧；那一侧屏幕放不下时换到放得下的一侧。
    POINT PlaceTip(RECT a, int w, int h) const {
        int n = MapPx(), x = S.px, y = S.py + BarPx(), gap = int(4 * k), bar = unlocked ? BarPx() : 0; bool pv = panelOn, left = pv && panelPos.x < x, right = pv && !left; auto At = [&](TipSide s) -> POINT { switch (s) { case TipSide::Top: return {x + (n - w) / 2, y - bar - h - gap}; case TipSide::Bottom: return {x + (n - w) / 2, y + n + gap}; case TipSide::Left: return {(left ? panelPos.x : x) - w - gap, y + (n - h) / 2}; default: return {(right ? panelPos.x + cPanel.w : x + n) + gap, y + (n - h) / 2}; } };
        auto Fits = [&](TipSide s) { auto p = At(s); return s <= TipSide::Bottom ? p.y >= a.top && p.y + h <= a.bottom : p.x >= a.left && p.x + w <= a.right; }; TipSide use = S.tip; for (auto s : {S.tip, TipSide(int(S.tip) ^ 1), TipSide::Top, TipSide::Bottom, TipSide::Left, TipSide::Right}) if (Fits(s)) { use = s; break; } auto p = At(use); p.x = std::clamp(p.x, a.left, std::max(a.left, a.right - w)); p.y = std::clamp(p.y, a.top, std::max(a.top, a.bottom - h)); return p;
    }

    // ---- 任务图标和列表 ----
    struct Row { std::string id; std::wstring title, info; bool on; Color c; float y, h; }; std::vector<Row> rows; bool panelOn = false, listOpen = false, pLeft = false, pUp = false; float pScroll = 0, pContent = 0, pListH = 0; int pOver = -1; POINT panelPos{}; std::wstring panelSig;
    void SyncPanel() { bool want = visible && S.questIcon && S.quests; if (want == panelOn) return; panelOn = want; if (want) { panelSig.clear(); FillPanel(); ShowWindow(hPanel, SW_SHOWNOACTIVATE); SetWindowPos(hPanel, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); } else { listOpen = false; ShowWindow(hPanel, SW_HIDE); } }
    std::wstring Say(const QuestEntry& e) const {
        if (e.targets.empty()) return L"游戏没有标出地点"; if (auto& r = quest.route; r && r->target.quest == e.id) return (r->hasLegs ? L"路程 " : L"直线 ") + Num(r->length) + L" 米" + (r->blocks.empty() ? L"" : L"，路上有障碍"); auto here = MapData::Find(map.px, map.py, map.pz); double b = -1; for (auto& t : e.targets) if (here && here->Contains(t.x, t.z)) { double d = std::hypot(t.x - map.px, t.z - map.pz); if (b < 0 || d < b) b = d; } return b < 0 ? L"在别的区域" : L"直线 " + Num(b) + L" 米";
    }
    void FillPanel() {
        if (!panelOn) return; auto pick = S.questPick; int n = (int)std::ranges::count_if(quest.entries, [](auto& e) { return !e.isNew; }); std::vector<Row> v; float y = 28;
        if (listOpen) {
            auto Add = [&](const std::string& id, std::wstring t, std::wstring info, bool on, Color c) { if (on) t = L"● " + t; float h = T.Measure(t, 13, false, 218).Height + (info.empty() ? 0 : T.Measure(info, 11, false, 218).Height) + 10; v.push_back({id, t, info, on, c, y, h}); y += h + 2; };
            bool off = pick == QuestGuide::Off, picked = off || std::ranges::any_of(quest.entries, [&](auto& e) { return e.id == pick; }) || std::ranges::any_of(quest.targets, [&](auto& t) { return t.key == pick; }); auto& r = quest.route; Add("", L"自动选最近的", r && pick.empty() ? L"现在指向：" + (r->target.title.empty() ? L"可接的事" : W(r->target.title)) : L"", !picked, White); Add(QuestGuide::Off, L"不指引任务", L"不显示箭头和距离", off, White);
            for (auto& e : quest.entries) Add(e.id, (e.isNew ? L"可接：" : L"") + W(e.title), Say(e), e.id == pick, e.isNew ? Gold : Blue);
        }
        std::wstring label = n ? L"任务\n" + std::to_wstring(n) : L"任务", empty = listOpen && quest.entries.empty() ? quest.ready ? L"现在没有进行中的任务" : L"进入离线单人存档后显示任务" : L""; float content = listOpen ? y + (empty.empty() ? 0 : 26) + 5 : 0;
        std::wstring sig = label + (pick == QuestGuide::Off ? L"-" : L"+") + empty + std::to_wstring(listOpen) + std::to_wstring(pOver) + L"," + std::to_wstring((int)pScroll) + std::to_wstring(int(k * 100)); for (auto& r : v) sig += L"|" + r.title + r.info + (r.on ? L"1" : L"0"); auto s = Side(); if (sig == panelSig && s == std::pair(pLeft, pUp)) return; panelSig = sig; std::tie(pLeft, pUp) = s; rows = std::move(v); pContent = content; pListH = std::min(content, 380.f); pScroll = std::clamp(pScroll, 0.f, pContent - pListH);
        float W0 = listOpen ? 294.f : 40.f, H = listOpen ? std::max(40.f, pListH) : 40.f; if (!cPanel.Size((int)std::ceil(W0 * k), (int)std::ceil(H * k))) return; cPanel.Clear(); Bitmap bm(cPanel.w, cPanel.h, cPanel.w * 4, PixelFormat32bppPARGB, (BYTE*)cPanel.px); Graphics g(&bm); Quality(g, k);
        auto ic = IconRect(H); Pen ep(Edge, 1.5f); SolidBrush pb(PanelBack); RectF in(ic.X + 1, ic.Y + 1, 38, 38); g.FillEllipse(&pb, in); g.DrawEllipse(&ep, in); auto z = T.Measure(label, 12, true); T.Draw(g, label, 12, true, pick == QuestGuide::Off ? Soft : Gold, RectF(ic.X, ic.Y + (40 - z.Height) / 2, 40, z.Height + 2), 1, false);
        if (listOpen) { auto l = ListRect(H); Round(g, RectF(l.X + .5f, l.Y + .5f, l.Width - 1, l.Height - 1), 8, PanelBack, Edge); auto st = g.Save(); g.SetClip(RectF(l.X + 1, l.Y + 1, l.Width - 2, l.Height - 2)); g.TranslateTransform(l.X, l.Y - pScroll); T.Draw(g, L"选择要指引的任务", 12, false, Soft, RectF(14, 7, 220, 20), 0, false);
            for (int i = 0; i < (int)rows.size(); i++) { auto& r = rows[i]; if (r.on || i == pOver) Round(g, RectF(6, r.y, 236, r.h), 5, r.on ? Color(255, 38, 84, 108) : Color(255, 52, 57, 66)); float th = T.Measure(r.title, 13, false, 218).Height; T.Draw(g, r.title, 13, false, r.c, RectF(14, r.y + 4, 220, th + 2)); if (!r.info.empty()) T.Draw(g, r.info, 11, false, Soft, RectF(14, r.y + 4 + th, 220, 60)); }
            if (!empty.empty()) T.Draw(g, empty, 13, false, Soft, RectF(14, y + 2, 220, 30)); g.Restore(st); if (pContent > pListH) Round(g, RectF(l.X + 243, l.Y + 4 + pScroll / pContent * (pListH - 8), 3, pListH / pContent * (pListH - 8)), 1.5f, Soft); }
        g.Flush(FlushIntentionSync); PlacePanel();
    }
    std::pair<bool, bool> Side() const { auto m = dev ? RECT{0, 0, 1920, 1080} : Screen(); int n = MapPx(), x = S.px, y = S.py + BarPx(); return {x + n / 2 > (m.left + m.right) / 2, y + n / 2 > (m.top + m.bottom) / 2}; }
    RectF IconRect(float H) const { return {pLeft && listOpen ? 254.f : 0.f, pUp ? H - 40 : 0, 40, 40}; } RectF ListRect(float H) const { return {pLeft ? 0.f : 44.f, pUp ? H - pListH : 0, 250, pListH}; }
    /// 贴在小地图靠屏幕中间的一侧，列表向屏幕内展开。
    void PlacePanel() { if (!panelOn || dev || !cPanel.px) return; if (Side() != std::pair(pLeft, pUp)) { FillPanel(); return; } int n = MapPx(), y = S.py + BarPx(), gap = int(4 * k); panelPos = {pLeft ? S.px - cPanel.w - gap : S.px + n + gap, pUp ? y + n - cPanel.h : y}; cPanel.Show(hPanel, panelPos.x, panelPos.y); }
    int PanelHit(POINT p) const { if (!panelOn) return -9; float x = (p.x - panelPos.x) / k, y = (p.y - panelPos.y) / k, H = cPanel.h / k; if (IconRect(H).Contains(x, y)) return -2; if (!listOpen) return -9; auto l = ListRect(H); if (!l.Contains(x, y)) return -9; for (int i = 0; i < (int)rows.size(); i++) if (float yy = y - l.Y + pScroll; yy >= rows[i].y && yy < rows[i].y + rows[i].h) return i; return -1; } // -9 不在上面，-2 图标，-1 列表空白处
    void Choose(const std::string& id) { S.questPick = id; Dirty(); listOpen = false; pOver = -1; if (id == QuestGuide::Off) map.route.reset(); FillPanel(); Invalidate(); }

    // ---- 焦点保护：游戏只在自己是前台窗口时接收鼠标，所以鼠标移到小地图上时先把焦点接过来，移开后还给游戏；不注入游戏，也不拦截系统输入 ----
    std::unordered_set<DWORD> game; HWND took = nullptr; bool was = false; ULONGLONG tin = 0, tout = 0, retry = 0; int tick = 0;
    static bool Held() { for (int b : {1, 2, 4, 5, 6}) if (GetAsyncKeyState(b) & 0x8000) return true; return false; }
    static bool Raise(HWND h) { INPUT i{}; i.type = INPUT_MOUSE; SendInput(1, &i, sizeof i); return SetForegroundWindow(h); } // 空的鼠标事件不移动也不点击，只为取得切换前台窗口的许可
    void GuardReturn() { auto g = took; took = nullptr; if (g && IsWindow(g)) Raise(g); }
    void Guard() {
        HWND f = GetForegroundWindow(); if (!f) return; DWORD pid = 0; GetWindowThreadProcessId(f, &pid); if (took && f != hMap && f != hPanel) took = nullptr; // 用户自己切到了别的窗口
        bool gm = game.contains(pid); if (!gm && !took) { was = false; return; } POINT p; if (!GetCursorPos(&p)) return; bool pn = PanelHit(p) != -9, mp = !pn && HitMap(p), on = pn || mp; auto now = GetTickCount64(); if (on && !was) tin = now; if (!on && was) tout = now; was = on;
        if (gm && S.guardMouse && on && !Held() && now - tin >= (mp ? 0u : 60u) && now >= retry) { retry = now + 150; if (Raise(pn ? hPanel : hMap)) took = f; } else if (took && !on && !Held() && now - tout >= 60) GuardReturn(); // 锁定时只有任务图标能点；停留片刻才接管，避免战斗中鼠标划过时打断操作
    }
    /// 跟随游戏窗口：只看前台窗口属于哪个进程。修改器自己的窗口在前台时也显示。
    void Watch(bool now = false) {
        if (now || tick++ % 4 == 0) { game.clear(); HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); if (s != INVALID_HANDLE_VALUE) { PROCESSENTRY32W e{}; e.dwSize = sizeof e; for (BOOL b = Process32FirstW(s, &e); b; b = Process32NextW(s, &e)) if (!_wcsicmp(e.szExeFile, L"NoRestForTheWicked.exe")) game.insert(e.th32ProcessID); CloseHandle(s); } }
        HWND w = GetForegroundWindow(); DWORD pid = 0; if (!S.followGame) away = false; else if (w && GetWindowThreadProcessId(w, &pid) && pid) away = !game.contains(pid) && pid != GetCurrentProcessId(); UpdateVisible(); // 切换瞬间没有前台窗口时保持原样
    }
    Pt* over = nullptr; ULONGLONG since = 0;
    /// 锁定后鼠标直接穿过小地图，改由定时查询的位置来显示说明；停留片刻才显示，避免战斗中划过时闪出来。
    void HoverTick() { if (unlocked || !visible) return; CURSORINFO c{}; c.cbSize = sizeof c; Pt* h = nullptr; if (GetCursorInfo(&c) && (c.flags & CURSOR_SHOWING)) if (auto q = Local(c.ptScreenPos.x, c.ptScreenPos.y); map.Inside(q, 0)) h = map.Pick(q); auto now = GetTickCount64(); if (h != over) { over = h; since = now; } if (h && now - since < 120) h = nullptr; if (h != map.hover) { map.hover = h; Invalidate(); } }

    // ---- 读取游戏 ----
    struct Msg { std::unique_ptr<Snapshot> s; std::string status; };
    void ReadLoop() {
        GameLink link; std::unique_lock l(rm); for (int i = 0; !rquit; i++) { if (!wantRead) { rcv.wait_for(l, std::chrono::milliseconds(500)); continue; } l.unlock(); auto m = std::make_unique<Msg>(); try { m->s = link.Read(i % 10 == 0); } catch (const std::exception&) {} m->status = link.status; bool got = !!m->s; if (!got) i = -1; if (m->s && !m->s->full && pending.load()) m.reset(); if (m) { pending = true; if (PostMessageW(hMap, WM_SNAP, 0, (LPARAM)m.get())) (void)m.release(); } l.lock(); rcv.wait_for(l, std::chrono::milliseconds(got ? 33 : 1000), [&] { return rquit; }); }
    }
    void OnSnapshot(const Snapshot* s, const std::string& note) {
        if (!s) { bool had = map.player; status = W(note); map.note = status; map.player = false; col.Reset(); map.gone.clear(); map.gate = {}; map.hover = nullptr; if (had) { MapData::ClearLive(); } MapData::Spawned.clear(); quest.Clear(); map.quests.clear(); map.offers.clear(); map.route.reset(); FillPanel(); Invalidate(); return; }
        bool moved = !map.player || std::abs(map.px - s->x) + std::abs(map.pz - s->z) + std::abs(map.py - s->y) > .005 || std::abs(map.yaw - s->yaw) > .002; status = L"已连接"; map.note.clear(); map.player = true; map.px = tx = s->x; map.py = s->y; map.pz = tz = s->z; map.yaw = s->yaw; auto r = MapData::Find(s->x, s->y, s->z); if (map.follow) { map.region = r; map.cx = tx; map.cz = tz; } if (!r) map.note = L"这个地点没有地图数据";
        if (s->full) { if (col.Update(S, *s, map.gone)) Dirty(); map.gate = s->gate; if (map.hover && map.hover->random && !MapData::Spawned.contains(map.hover->guid)) map.hover = nullptr; } auto old = quest.route;
        if (!S.quests) quest.Clear(); else { if (s->full) quest.SetTargets(s->quest, s->gate, s->questNpcs, s->x, s->z, S.newQuests); quest.Update(s->x, s->y, s->z, S.questPick, s->gate); } SyncPanel(); if (s->full) { map.quests = quest.targets; map.offers = quest.offers; FillPanel(); } map.route = quest.route; if (moved || s->full || !old != !quest.route) Invalidate();
    }

#include "wm_settings_ui.inc"

    // ---- 窗口消息 ----
    int press = 0; POINT dn{}; int wx = 0, wy = 0; double dcx = 0, dcz = 0; bool tracking = false; // press：1 拖窗口，2 按在地图上，3 拖地图
    LRESULT OnMap(HWND h, UINT m, WPARAM w, LPARAM l) {
        switch (m) {
        case WM_SNAP: { std::unique_ptr<Msg> q((Msg*)l); pending = false; if (S.enabled && S.connect) OnSnapshot(q->s.get(), q->status); return 0; }
        case WM_DRAW: if (visible) DrawMap(); else dirty = false; return 0;
        case WM_TOGGLE: Toggle(); return 0; case WM_SETUP: OpenSettings(); return 0; case WM_QUITMAP: if (hSet) DestroyWindow(hSet); DestroyWindow(h); return 0;
        case WM_TIMER: if (w == 1) Guard(); else if (w == 2) Watch(); else if (w == 3) HoverTick(); else if (w == 4) { KillTimer(h, 4); S.Save(); } return 0;
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE; case WM_DPICHANGED: case WM_DISPLAYCHANGE: Apply(); return 0;
        case WM_MOUSEWHEEL: Zoom(GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1.15 : 1 / 1.15); return 0;
        case WM_LBUTTONDOWN: { GetCursorPos(&dn); dn = {S.px + GET_X_LPARAM(l), S.py + GET_Y_LPARAM(l)}; auto q = Local(dn.x, dn.y); if (q.Y < 0) { float y = q.Y + BarH; for (int i = 0; i < 3; i++) if (BarBtn(i, S.size).Contains(q.X, y)) { if (i == 0) Recenter(); else if (i == 1) OpenSettings(); else SetUnlocked(false); return 0; } press = 1; wx = S.px; wy = S.py; } else { press = 2; dcx = map.cx; dcz = map.cz; } SetCapture(h); return 0; }
        case WM_MOUSEMOVE: {
            if (!tracking) { TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; tracking = TrackMouseEvent(&t); } POINT p{S.px + GET_X_LPARAM(l), S.py + GET_Y_LPARAM(l)}; if (press == 1) { GetCursorPos(&p); POINT d = dn; S.px = wx + p.x - d.x; S.py = wy + p.y - d.y; S.placed = true; cMap.Show(hMap, S.px, S.py); PlacePanel(); return 0; }
            if (press) { double dx = (p.x - dn.x) / k, dy = (p.y - dn.y) / k; if (press == 2 && std::hypot(dx, dy) > 4) { press = 3; map.follow = false; } if (press == 3) { double c = std::cos(-map.Rot()), s = std::sin(-map.Rot()); map.cx = dcx - (dx * c - dy * s) / S.zoom; map.cz = dcz + (dx * s + dy * c) / S.zoom; map.hover = nullptr; Invalidate(); } return 0; }
            auto q = Local(p.x, p.y); auto o = q.Y >= 0 ? map.Pick(q) : nullptr; if (o != map.hover) { map.hover = o; Invalidate(); } return 0; }
        case WM_LBUTTONUP: { int was0 = press; press = 0; ReleaseCapture(); if (was0 == 1) { Apply(); Dirty(); } if (was0 != 2) return 0; auto q = Local(dn.x, dn.y); if (auto t = map.PickQuest(q)) { auto id = t->quest.empty() ? t->key : t->quest; S.questPick = S.questPick == id ? "" : id; Dirty(); FillPanel(); } else if (auto p = map.Pick(q); p && p->takeable && !p->random) { if (!S.taken.erase(p->id)) S.taken[p->id] = NowUtc(); Dirty(); map.hover = nullptr; } Invalidate(); return 0; }
        case WM_CAPTURECHANGED: if (press == 1) Dirty(); press = 0; return 0; case WM_MOUSELEAVE: tracking = false; if (map.hover) { map.hover = nullptr; Invalidate(); } return 0;
        case WM_DESTROY: GuardReturn(); S.Save(); PostQuitMessage(0); return 0;
        } return DefWindowProcW(h, m, w, l);
    }
    void Zoom(double f) { S.zoom = std::clamp(S.zoom * f, .4, 16.); Dirty(); Invalidate(); if (hSet) InvalidateRect(hSet, nullptr, FALSE); }
    LRESULT OnPanel(HWND h, UINT m, WPARAM w, LPARAM l) {
        POINT p{panelPos.x + GET_X_LPARAM(l), panelPos.y + GET_Y_LPARAM(l)};
        switch (m) { case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_LBUTTONDOWN: { int i = PanelHit(p); if (i == -2) { listOpen = !listOpen; pScroll = 0; pOver = -1; FillPanel(); } else if (i >= 0) Choose(std::string(rows[i].id)); return 0; }
        case WM_MOUSEMOVE: { TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); if (int i = std::max(-1, PanelHit(p)); i != pOver) { pOver = i; FillPanel(); } return 0; }
        case WM_MOUSELEAVE: if (pOver != -1) { pOver = -1; FillPanel(); } return 0; case WM_MOUSEWHEEL: pScroll = std::clamp(pScroll - GET_WHEEL_DELTA_WPARAM(w) / 3.f, 0.f, std::max(0.f, pContent - pListH)); FillPanel(); return 0; } return DefWindowProcW(h, m, w, l);
    }
    static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) { auto a = gApp; if (a) { if (h == a->hMap) return a->OnMap(h, m, w, l); if (h == a->hPanel) return a->OnPanel(h, m, w, l); if (h == a->hSet && a->hSet) return a->OnSettings(h, m, w, l); } return DefWindowProcW(h, m, w, l); }
    bool Create() {
        WNDCLASSEXW c{}; c.cbSize = sizeof c; c.lpfnWndProc = Proc; c.hInstance = inst; c.hCursor = LoadCursorW(nullptr, IDC_ARROW); c.lpszClassName = L"WickedMapLayer"; RegisterClassExW(&c); c.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(101)); c.lpszClassName = L"WickedMapSettings"; RegisterClassExW(&c);
        S.Load(); map.S = &S; k = GetDpiForSystem() / 96.f; RECT v{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN), 0, 0}; v.right = v.left + GetSystemMetrics(SM_CXVIRTUALSCREEN); v.bottom = v.top + GetSystemMetrics(SM_CYVIRTUALSCREEN); RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0); if (!S.placed || S.px > v.right - 60 || S.px < v.left - 60 || S.py > v.bottom - 60 || S.py < v.top - 60) { S.px = wa.right - MapPx() - int(30 * k); S.py = wa.top + int(30 * k); }
        auto Mk = [&](const wchar_t* t, DWORD ex) { return CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | ex, L"WickedMapLayer", t, WS_POPUP, S.px, S.py, 10, 10, nullptr, nullptr, inst, nullptr); }; hMap = Mk(L"恶意不息小地图", 0); hPanel = Mk(L"恶意不息小地图 任务", 0); hTip = Mk(L"恶意不息小地图 说明", WS_EX_TRANSPARENT); if (!hMap || !hPanel || !hTip) return false; map.region = &MapData::Regions[0]; Apply();
        map.note = L"未连接游戏"; wantRead = S.enabled && S.connect; Watch(true); SetTimer(hMap, 1, 15, nullptr); SetTimer(hMap, 2, 250, nullptr); SetTimer(hMap, 3, 50, nullptr); reader = std::thread([this] { ReadLoop(); }); return true;
    }
    void Finish() { { std::lock_guard l(rm); rquit = true; } rcv.notify_all(); if (reader.joinable()) reader.join(); MSG q; while (PeekMessageW(&q, nullptr, WM_SNAP, WM_SNAP, PM_REMOVE)) delete (Msg*)q.lParam; if (hPanel) DestroyWindow(hPanel); if (hTip) DestroyWindow(hTip); }
};
std::thread uiThread; std::atomic<HWND> uiWnd{nullptr}; std::atomic<bool> uiEnabled{false};
} // namespace

bool Enabled() { return uiEnabled; }
void Toggle() { if (HWND h = uiWnd) PostMessageW(h, WM_TOGGLE, 0, 0); }
void OpenSettings() { if (HWND h = uiWnd) { AllowSetForegroundWindow(GetCurrentProcessId()); PostMessageW(h, WM_SETUP, 0, 0); } }
bool Start(HINSTANCE inst, int res) {
    if (uiThread.joinable()) return true; if (!Pak::InitFromResource(inst, res)) return false; HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr); if (!ready) return false; std::atomic<bool> ok{false};
    uiThread = std::thread([&ok, ready, inst] {
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); bool good = GdiReady(); std::unique_ptr<App> a;
        try { if (good) { MapData::Load(); QuestGuide::LoadTargets(); a = std::make_unique<App>(); a->inst = inst; gApp = a.get(); good = a->Create(); } } catch (const std::exception&) { good = false; }
        if (good) { uiEnabled = a->S.enabled; uiWnd = a->hMap; } ok = good; SetEvent(ready); // 此后不能再碰 ok 和 ready
        if (good) { MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { DispatchMessageW(&m); uiEnabled = a->S.enabled; } } uiWnd = nullptr; uiEnabled = false; if (a) a->Finish(); gApp = nullptr; a.reset();
    });
    WaitForSingleObject(ready, INFINITE); CloseHandle(ready); if (!ok) uiThread.join(); return ok;
}
void Stop() { if (!uiThread.joinable()) return; if (HWND h = uiWnd) PostMessageW(h, WM_QUITMAP, 0, 0); uiThread.join(); }

static bool Png(const Canvas& c, const std::wstring& f, uint32_t back = 0xFF3A4A3A) { std::vector<uint32_t> v(c.px, c.px + size_t(c.w) * c.h); for (auto& p : v) { uint32_t a = 255 - (p >> 24), r = 0; for (int b = 0; b < 32; b += 8) r |= std::min(255u, (p >> b & 255) + (back >> b & 255) * a / 255) << b; p = r; } Bitmap b(c.w, c.h, c.w * 4, PixelFormat32bppRGB, (BYTE*)v.data()); CLSID id; CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &id); return b.Save(f.c_str(), &id, nullptr) == Ok; }
std::string DevShots(const std::wstring& dir) {
    if (!GdiReady()) return "FAIL gdiplus\n"; std::string log; {
        MapData::Load(); QuestGuide::LoadTargets(); App a; a.dev = true; a.k = 1.5f; a.map.S = &a.S; a.S.px = 1200; a.S.py = 40; auto Shot = [&](const wchar_t* n) { auto t = GetTickCount64(); for (int i = 0; i < 10; i++) a.DrawMap(); log += U8(n) + " " + std::to_string((GetTickCount64() - t) / 10.) + " ms/frame\n"; Png(a.cMap, dir + L"\\" + n + L".png"); };
        a.map.region = &MapData::Regions[0]; a.OnSnapshot(nullptr, "等待游戏启动"); Shot(L"1_wait"); Snapshot s; s.full = true; s.x = 202.7; s.y = 41.4; s.z = 158.8; s.yaw = .7; s.quest.emplace(); s.gate.quests = QuestGuide::Sample(5); s.gate.items.emplace(); a.OnSnapshot(&s, "");
        for (int i = 0; i < 300 && !(a.quest.route && a.quest.route->hasLegs); i++) { Sleep(30); a.OnSnapshot(&s, ""); } log += a.quest.route && a.quest.route->hasLegs ? "PASS route\n" : "FAIL route\n"; Shot(L"2_circle"); a.S.shape = Shape::Square; a.S.zoom = 1.2; a.S.size = 420; Shot(L"3_square_out"); a.S.rotate = true; a.S.zoom = 6; a.unlocked = false; Shot(L"4_rotate_in"); a.S.rotate = false; a.S.shape = Shape::Circle; a.S.zoom = 3; a.S.opacity = 1; a.S.collected = Collected::Dim;
        for (auto& p : MapData::Points) if (p->rep == p.get() && a.map.region->Contains(p->x, p->z) && std::hypot(p->x - s.x, p->z - s.z) < 40) { if (p->takeable) a.S.taken[p->id] = NowUtc() - 600; } Pt* dr = nullptr; for (auto& p : MapData::Points) if (p->cat == Door && a.map.region->Contains(p->x, p->z)) if (auto g = MapView::DoorOf(*p); g && g->key && MapView::KeyPt(g->key)) { dr = p.get(); break; } Shot(L"5_dim");
        if (dr) { s.x = dr->x + 5; s.y = dr->y; s.z = dr->z; a.OnSnapshot(&s, ""); a.map.hover = dr->rep; Shot(L"6_door"); a.DrawTip(); Png(a.cTip, dir + L"\\6_tip.png"); } a.panelOn = true; a.FillPanel(); Png(a.cPanel, dir + L"\\7_icon.png"); a.listOpen = true; a.pOver = 2; a.FillPanel(); Png(a.cPanel, dir + L"\\8_list.png"); a.DevSettings(dir, Png);
        // 说明放在选定的一侧，放不下时换边，始终在屏幕内
        int bad = 0; RECT scr{0, 0, 1920, 1080}; for (int x : {0, 700, 1400}) for (int y : {0, 300, 560}) for (int t = 0; t < 4; t++) { a.S.px = x; a.S.py = y; a.S.tip = TipSide(t); a.panelOn = false; auto p = a.PlaceTip(scr, 300, 90); if (p.x < 0 || p.y < 0 || p.x + 300 > 1920 || p.y + 90 > 1080) bad++; } log += bad ? "FAIL tip\n" : "PASS tip\n"; gApp = nullptr;
    } return log;
}
} // namespace wm
