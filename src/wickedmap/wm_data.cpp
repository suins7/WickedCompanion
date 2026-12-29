// 非官方衍生版新增文件：小地图（WickedMap，作者 suins7）。所属修改器原作者 MoonKnight (Venompool888 / venompool)，
// 官方地址 https://github.com/Venompool888/nrfw-openbeta-trainer 。永久免费，禁止倒卖，许可见根目录 LICENSE 与 NOTICE。
#include "wm_data.hpp"
#include <algorithm>
#include <charconv>
#include <windows.h>
#include <compressapi.h>

namespace wm {
std::wstring W(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring r(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n); return r; }
std::string U8(const std::wstring& s) { int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr); std::string r(n, 0); WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), r.data(), n, nullptr, nullptr); return r; }
std::string R0(double v) { char b[64]; std::snprintf(b, sizeof b, "%.0f", std::round(v)); return b; }
static constexpr double kEpoch = 11644473600.0;
double NowUtc() { FILETIME f; GetSystemTimePreciseAsFileTime(&f); return ((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e7 - kEpoch; }

// ---- JSON ----
namespace {
struct Parser {
    const char *p, *e; int depth = 0;
    [[noreturn]] void Bad() { throw std::runtime_error("json"); }
    void Ws() { while (p < e && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) p++; }
    char Peek() { Ws(); if (p >= e) Bad(); return *p; }
    void Lit(const char* w) { size_t n = strlen(w); if (size_t(e - p) < n || memcmp(p, w, n)) Bad(); p += n; }
    unsigned Hex() { if (e - p < 4) Bad(); unsigned v = 0; auto r = std::from_chars(p, p + 4, v, 16); if (r.ptr != p + 4) Bad(); p += 4; return v; }
    std::string Str() {
        std::string r; if (*p++ != '"') Bad();
        while (true) {
            if (p >= e) Bad(); char c = *p++; if (c == '"') return r; if (c != '\\') { r += c; continue; } if (p >= e) Bad(); c = *p++;
            switch (c) { case 'n': r += '\n'; break; case 't': r += '\t'; break; case 'r': r += '\r'; break; case 'b': r += '\b'; break; case 'f': r += '\f'; break;
                case 'u': { unsigned v = Hex(); if (v >= 0xD800 && v < 0xDC00 && e - p >= 6 && p[0] == '\\' && p[1] == 'u') { p += 2; v = 0x10000 + ((v - 0xD800) << 10) + (Hex() - 0xDC00); } if (v < 0x80) r += char(v); else if (v < 0x800) { r += char(0xC0 | v >> 6); r += char(0x80 | (v & 63)); } else if (v < 0x10000) { r += char(0xE0 | v >> 12); r += char(0x80 | (v >> 6 & 63)); r += char(0x80 | (v & 63)); } else { r += char(0xF0 | v >> 18); r += char(0x80 | (v >> 12 & 63)); r += char(0x80 | (v >> 6 & 63)); r += char(0x80 | (v & 63)); } break; }
                default: r += c; }
        }
    }
    Json Val() {
        if (++depth > 64) Bad(); Json j; char c = Peek();
        if (c == '{') { j.type = Json::T::Obj; p++; if (Peek() == '}') p++; else while (true) { if (Peek() != '"') Bad(); auto k = Str(); if (Peek() != ':') Bad(); p++; j.o.emplace_back(std::move(k), Val()); c = Peek(); p++; if (c == '}') break; if (c != ',') Bad(); } }
        else if (c == '[') { j.type = Json::T::Arr; p++; if (Peek() == ']') p++; else while (true) { j.a.push_back(Val()); c = Peek(); p++; if (c == ']') break; if (c != ',') Bad(); } }
        else if (c == '"') { j.type = Json::T::Str; j.s = Str(); }
        else if (c == 't') { Lit("true"); j.type = Json::T::Bool; j.b = true; } else if (c == 'f') { Lit("false"); j.type = Json::T::Bool; } else if (c == 'n') Lit("null");
        else { std::string t; while (p < e && strchr("+-.eE0123456789", *p)) t += *p++; char* q; j.type = Json::T::Num; j.n = std::strtod(t.c_str(), &q); if (t.empty() || *q) Bad(); }
        depth--; return j;
    }
};
const Json kNull;
void Quote(std::string& o, const std::string& s) { o += '"'; for (char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += c; } else if ((unsigned char)c < 32) { char b[8]; std::snprintf(b, 8, "\\u%04x", c); o += b; } else o += c; } o += '"'; }
}
Json Json::Parse(std::string_view t) { if (t.starts_with("\xEF\xBB\xBF")) t.remove_prefix(3); Parser q{t.data(), t.data() + t.size()}; auto j = q.Val(); q.Ws(); if (q.p != q.e) q.Bad(); return j; }
const Json& Json::operator[](size_t i) const { return i < a.size() ? a[i] : kNull; }
const Json* Json::Find(std::string_view k) const { for (auto& [n, v] : o) if (n == k) return &v; return nullptr; }

// ---- 数据包：'WMP1'、条目数，然后每条是 名称长度、名称、原始大小、存储大小、偏移；存储大小小于原始大小的用 LZMS 压缩 ----
namespace Pak {
struct Item { uint32_t raw, stored; const uint8_t* at; }; static std::unordered_map<std::string, Item> _items;
bool Init(const void* data, size_t size) {
    auto p = (const uint8_t*)data; size_t o = 8; auto u = [&](size_t at) { uint32_t v; memcpy(&v, p + at, 4); return v; }; if (size < 8 || memcmp(p, "WMP1", 4)) return false; std::unordered_map<std::string, Item> m;
    for (uint32_t n = u(4); n; n--) { if (o + 4 > size) return false; uint32_t l = u(o); o += 4; if (l > 200 || o + l + 12 > size) return false; std::string k((const char*)p + o, l); o += l; Item i{u(o), u(o + 4), nullptr}; uint32_t at = u(o + 8); o += 12; if (at > size || i.stored > size - at) return false; i.at = p + at; m[k] = i; }
    _items = std::move(m); return true;
}
bool InitFromResource(void* mod, int id) { auto h = (HMODULE)mod; auto r = FindResourceW(h, MAKEINTRESOURCEW(id), RT_RCDATA); if (!r) return false; auto g = LoadResource(h, r); return g && Init(LockResource(g), SizeofResource(h, r)); }
std::vector<uint8_t> Read(const std::string& n) {
    auto i = _items.find(n); if (i == _items.end()) throw std::runtime_error("pak: " + n); auto& e = i->second; if (e.stored >= e.raw) return {e.at, e.at + e.raw};
    std::vector<uint8_t> r(e.raw); DECOMPRESSOR_HANDLE h; if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &h)) throw std::runtime_error("lzms"); SIZE_T got = 0; bool ok = Decompress(h, (void*)e.at, e.stored, r.data(), r.size(), &got); CloseDecompressor(h); if (!ok || got != r.size()) throw std::runtime_error("lzms: " + n); return r;
}
std::string Text(const std::string& n) { auto v = Read(n); return {v.begin(), v.end()}; }
}

// ---- 分类 ----
const wchar_t* const kGroups[4] = {L"重要", L"资源", L"采集", L"设施"};
const Style kStyles[CatCount] = {
    {"钥匙", L"钥", 0xFF4FA3, 0}, {"关键道具", L"要", 0xFF9ACB, 0}, {"宝箱", L"箱", 0xFFB020, 0}, {"发光物品", L"光", 0xFFE36E, 0}, {"上锁的门", L"锁", 0xE07050, 0}, {"Boss门", L"王", 0xF04040, 0},
    {"木材", L"木", 0x9CCB6B, 1}, {"铜矿", L"铜", 0xE08A4F, 1}, {"铁矿", L"铁", 0xA9B4C2, 1}, {"银矿", L"银", 0xE4ECF5, 1}, {"挖掘点", L"挖", 0xC79A63, 1}, {"钓鱼点", L"鱼", 0x58B7F0, 1},
    {"草药", L"草", 0x57D68D, 2}, {"蘑菇", L"菇", 0xF2994A, 2}, {"蔬果", L"果", 0xEB6A6A, 2}, {"螃蟹", L"蟹", 0xD98CE0, 2},
    {"低语点", L"语", 0x7FE3E0, 3}, {"商人", L"商", 0xC5A3FF, 3}, {"悬赏", L"赏", 0xFF8A7A, 3}, {"篝火", L"火", 0xFF8855, 3}, {"出入口", L"入", 0x9FB8FF, 3}, {"梯子", L"梯", 0xB8A890, 3}, {"床", L"床", 0xB0C4DE, 3}, {"加工台", L"工", 0xC0C0A0, 3}, {"公共箱", L"公", 0xD0B080, 3}, {"其他", L"其", 0xBBBBBB, 3}};
Cat CatOf(std::string_view n) { for (int i = 0; i < CatCount; i++) if (n == kStyles[i].name) return Cat(i); return Other; }

// ---- 门 ----
namespace Gates {
std::vector<Gate> All; std::unordered_map<int, KeyInfo> KeyBoxes; std::unordered_map<int, const Gate*> DoorOf; std::unordered_set<int> Doors, Ladders;
std::optional<bool> State::IsOpen(int g) const { if (auto i = live.find(g); i != live.end()) return i->second; if (auto i = saved.find(g); i != saved.end()) return i->second; return {}; }
std::vector<Cond> ReadConds(const Json& e) { std::vector<Cond> r; for (auto& c : e.a) r.push_back({c[0].Id(), c[1].Int(), c[2].Int() != 0, c[3].Int() == 1}); return r; }
void Load() {
    auto r = Json::Parse(Pak::Text("gates.json"));
    for (auto& e : r.Find("doors")->a) { Gate g{Type::Door, e[0].Num(), e[1].Num(), e[2].Num(), std::sin(e[3].Num()), std::cos(e[3].Num()), {}, {}}; for (auto& x : e[4].a) { g.variants.push_back({x[0].Int(), x[1].Int() != 0, x[2].Int(), x[3].Int(), x[4].Id(), x[5].Int() != 0, ReadConds(x[6])}); Doors.insert(x[0].Int()); } if (g.variants[0].mode == 2) g.type = Type::Bridge; for (auto& v : g.variants) if (v.key) { g.key = v.key; break; } All.push_back(std::move(g)); }
    for (auto& e : r.Find("ladders")->a) { int g = e[3].Int(); Ladders.insert(g); All.push_back({Type::Ladder, e[0].Num(), e[1].Num(), e[2].Num(), 0, 0, {{g, false, 0, 0, 0, false, {}}}, {}}); }
    for (auto& e : r.Find("teleports")->a) All.push_back({Type::Teleport, e[0].Num(), e[1].Num(), e[2].Num(), 0, 0, {}, ReadConds(e[3])});
    for (auto& g : All) for (auto& v : g.variants) DoorOf[v.guid] = &g;
    for (auto& e : r.Find("keys")->a) { KeyInfo k{e[0].Id(), e[1].Int(), ReadConds(e[2]), {}}; for (auto& g : All) if (g.key == k.id) k.doors.push_back(&g); KeyBoxes[k.box] = std::move(k); }
}
/// 同一位置可能有几个互相替换的门：先看当前加载的，再看存档里的。
static std::vector<const Variant*> Known(const Gate& g, const State& s) { std::vector<const Variant*> r; for (auto& v : g.variants) if (s.live.contains(v.guid)) r.push_back(&v); if (r.empty()) for (auto& v : g.variants) if (s.saved.contains(v.guid)) r.push_back(&v); return r; }
static bool AnyOpen(const std::vector<const Variant*>& n, const State& s) { return std::ranges::any_of(n, [&](auto v) { return s.IsOpen(v->guid) == true; }); }
static bool AllOpen(const Gate& g) { return std::ranges::all_of(g.variants, [](auto& v) { return v.open; }); }
int IsOpen(const Gate& g, const State& s) { auto n = Known(g, s); return !n.empty() ? AnyOpen(n, s) : AllOpen(g) ? 1 : -1; }
KeyState StateOf(const KeyInfo& k, const State& s) {
    size_t open = std::ranges::count_if(k.doors, [&](auto d) { return IsOpen(*d, s) == 1; }); if (!k.doors.empty() && open == k.doors.size()) return KeyState::Used; if (s.Item(k.id) > 0) return KeyState::Have;
    if (!s.items) return KeyState::Unknown; if (open > 0) return KeyState::Used; // 只剩一把时，开过其中一扇就用掉了
    if (auto b = s.boxes.find(k.box); b != s.boxes.end() && b->second) return KeyState::Missing; return Pass(k.conds, s) == 0 ? KeyState::NotYet : KeyState::There;
}
const char* Say(KeyState k) { switch (k) { case KeyState::There: return "还没拿"; case KeyState::NotYet: return "任务条件没满足，现在不出现"; case KeyState::Have: return "在背包里"; case KeyState::Used: return "门已经开了，用不到了"; case KeyState::Missing: return "已拿走，但不在背包里"; default: return ""; } }
int Pass(const std::vector<Cond>& cs, const State& s) {
    int r = 1; bool first = true; for (auto& c : cs) {
        int v = c.id == 0 || !s.quests ? -1 : ((c.id == -1 ? 0 : s.Quest(c.id)) == c.state) != c.invert;
        if (first && c.isOr) r = v; else if (c.isOr) r = r == 1 || v == 1 ? 1 : r < 0 || v < 0 ? -1 : 0; else r = r == 0 || v == 0 ? 0 : r < 0 || v < 0 ? -1 : 1; first = false;
    } return r;
}
static GateRule Rule(const Gate& g, const State& s) {
    static const std::string wait = "任务还没到这一步"; if (g.type == Type::Teleport) return Pass(g.conds, s) == 0 ? GateRule{wait, wait} : GateRule{};
    if (g.type == Type::Ladder) return s.IsOpen(g.variants[0].guid) == true ? GateRule{} : GateRule{"梯子要先从上面放下", ""}; // fwd 为向上
    auto now = Known(g, s); if (now.empty() ? AllOpen(g) : AnyOpen(now, s)) return {}; if (now.empty()) for (auto& v : g.variants) now.push_back(&v);
    auto& d = **std::ranges::find_if(now, [&, any = std::ranges::any_of(now, [](auto v) { return !v->open; })](auto v) { return !any || !v->open; }); // 存档里可能同时留有几个阶段的记录，优先按关着的那个算
    if (d.lever) return {"要先拉动机关", "要先拉动机关"}; if (d.mode == 1) return {"要先触发机关", "要先触发机关"}; if (Pass(d.conds, s) == 0) return {wait, wait};
    if (d.key && s.Item(d.key) <= 0) { std::string w = !s.items ? "锁着，需要钥匙" : "锁着，钥匙不在背包里"; return {w, w}; }
    if (d.mode == 2) return {"", "吊桥要先从对面放下"}; if (d.side == 1) return {"只能从另一侧打开", ""}; if (d.side == 2) return {"", "只能从另一侧打开"}; return {};
}
std::vector<GateRule> Rules(const State& s) { std::vector<GateRule> r; for (auto& g : All) r.push_back(Rule(g, s)); return r; }
}

// ---- 地图数据 ----
namespace MapData {
std::vector<std::unique_ptr<Pt>> Points; std::unordered_map<int, std::unique_ptr<Pt>> Loot; std::map<int, Pt*> Spawned; std::vector<Region> Regions; std::unordered_set<int> MerchantIds, DoorIds, BountyIds;
static bool Same(const Pt& a, const Pt& b) { // 商人合并：同一个人在各剧情阶段的位置，或同一家店换了人
    if (a.cat != b.cat || a.area != b.area) return false; double d = std::hypot(a.x - b.x, a.z - b.z);
    if (a.Npc()) return (a.raw == b.raw && d < 60) || (a.shop == b.shop && d < 6); if (a.cat == Chest) return d < 2.5; if (a.cat == Door) return d < 2; if (a.takeable) return a.variant > 0 && b.variant > 0 && a.kind == b.kind && d < 2; return d < 2;
}
void Load() {
    static bool done; if (done) return; done = true; Gates::Load(); auto d = Json::Parse(Pak::Text("points.json"));
    for (auto& e : d.a) {
        auto S = [&](const char* k) { auto v = e.Find(k); return v ? v->s : std::string(); }; auto N = [&](const char* k) { auto v = e.Find(k); return v ? v->Num() : 0; }; auto p = std::make_unique<Pt>();
        p->cat = CatOf(S("c")); p->kind = S("t"); p->raw = S("n"); p->shop = S("k"); p->area = S("a"); p->x = N("x"); p->y = N("y"); p->z = N("z"); p->guid = (int)N("g"); p->variant = (int)N("v"); p->tier = (int)N("tier"); p->once = N("once") == 1;
        if (p->kind == "钥匙") { p->cat = Key; if (auto k = Gates::KeyBoxes.find(p->guid); k != Gates::KeyBoxes.end() && !k->second.conds.empty()) p->variant = 2; }
        int g = kStyles[p->cat].group; p->id = std::to_string(p->guid) + "@" + R0(p->x) + "," + R0(p->z); p->takeable = g == 1 || g == 2 || p->cat == Chest || p->cat == Glow || p->cat == KeyItem || p->cat == Key || p->cat == Door;
        if (p->cat == Bounty) BountyIds.insert(p->guid); if (p->Npc()) MerchantIds.insert(p->guid); if (p->cat == Door) { DoorIds.insert(p->guid); p->once = true; } p->ResetLive(); Points.push_back(std::move(p));
    }
    std::vector<Pt*> reps; for (auto& p : Points) { for (auto r : reps) if (Same(*r, *p)) { p->rep = r; break; } if (!p->rep) { p->rep = p.get(); reps.push_back(p.get()); } p->rep->members.push_back(p.get()); }
    for (auto& e : Json::Parse(Pak::Text("loot.json")).a) { auto p = std::make_unique<Pt>(); p->guid = e[0].Int(); p->kind = e[1].s; p->cat = p->kind.find("箱") != std::string::npos ? Chest : Glow; p->x = e[2].Num(); p->y = e[3].Num(); p->z = e[4].Num(); p->area = e[5].s; p->ResetLive(); p->random = p->here = true; p->id = "loot" + std::to_string(p->guid); p->rep = p.get(); p->members = {p.get()}; int g = p->guid; Loot[g] = std::move(p); }
    for (auto& e : Json::Parse(Pak::Text("maps/regions.json")).a) { auto N = [&](const char* k) { auto v = e.Find(k); return v ? v->Num() : 0; }; Regions.push_back({e.Find("File")->s, e.Find("Name")->s, N("X0"), N("Z0"), N("X1"), N("Z1"), N("Y0"), N("Y1"), N("Scale")}); }
}
void ClearLive() { for (auto& p : Points) p->ResetLive(); }
const Region* Find(double x, double y, double z) { const Region* b = nullptr; int bo = 0; for (auto& r : Regions) if (r.Contains(x, z)) { int o = y >= r.y0 - 15 && y <= r.y1 + 15 ? 0 : 1; if (!b || o < bo || (o == bo && r.Area() < b->Area())) { b = &r; bo = o; } } return b; }
std::string Zh(const std::string& n) { // 按游戏内部代号翻译，可能和游戏里的叫法不同
    static const std::pair<const char*, const char*> names[] = {{"sewerDungeon", "下水道"}, {"shipPrologueInterior", "序章船舱"}, {"shipPrologue", "序章船只"}, {"marinWoodsTemple", "马林森林神殿"}, {"mountainPassWolfDen", "山道狼穴"}, {"hillsCave", "丘陵洞穴"}, {"coastTowerCellar", "海岸塔地窖"}, {"potionSellerCave", "药水商洞穴"}, {"LaraAndReedHouse", "拉拉和里德的家"}, {"outskirtsPlayerHousing", "郊外洞穴住所"}, {"sacramentPlayerHousing", "城内玩家住宅"}, {"sacramentTavern", "城内酒馆"}, {"sacramentWarRoom", "城内作战室"}, {"sacramentBeggarsAlley", "城内乞丐巷"}, {"sacramentInteriorRookery", "城内贫民区住处"}, {"infiniteDungeonMainEntrance", "地城入口"}, {"infiniteDungeonCheckpoint", "地城检查点"}, {"infiniteDungeonReward", "地城奖励房"}, {"infiniteDungeonBoss", "地城 Boss 房"}, {"infiniteDungeonArena", "地城竞技场"}};
    for (auto [k, v] : names) if (n.starts_with(k)) return n == k ? v : std::string(v) + "（" + n + "）"; return n;
}
}

// ---- 设置 ----
Settings::Settings() { for (Cat c : {Ladder, Bed, Work, PublicBox, Exit, Fire, Other}) hidden[c] = true; }
void Settings::Clamp() { size = std::clamp(size, 140., 900.); opacity = std::clamp(opacity, .15, 1.); zoom = std::clamp(zoom, .4, 16.); icon = std::clamp(icon, 8., 32.); respawn = std::clamp(respawn, 1., 1440.); turn = std::clamp(turn, -180., 180.); if ((unsigned)tip > 3) tip = TipSide::Bottom; if ((unsigned)shape > 1) shape = Shape::Circle; if ((unsigned)collected > 2) collected = Collected::Hide; }
static std::string Iso(double t) { ULARGE_INTEGER u; u.QuadPart = uint64_t((t + kEpoch) * 1e7); FILETIME f{u.LowPart, u.HighPart}; SYSTEMTIME s; if (!FileTimeToSystemTime(&f, &s)) return ""; char b[40]; std::snprintf(b, sizeof b, "%04d-%02d-%02dT%02d:%02d:%02dZ", s.wYear, s.wMonth, s.wDay, s.wHour, s.wMinute, s.wSecond); return b; }
static double FromIso(const std::string& v) { int y, m, d, h, i; double s; if (sscanf(v.c_str(), "%d-%d-%dT%d:%d:%lf", &y, &m, &d, &h, &i, &s) != 6) return 0; SYSTEMTIME t{(WORD)y, (WORD)m, 0, (WORD)d, (WORD)h, (WORD)i, (WORD)s, 0}; FILETIME f; if (!SystemTimeToFileTime(&t, &f)) return 0; return ((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e7 - kEpoch; }
std::string Settings::ToJson() const {
    std::string o = "{"; auto k = [&](const char* n) { if (o.size() > 1) o += ','; o += '"'; o += n; o += "\":"; }; auto B = [&](const char* n, bool v) { k(n); o += v ? "true" : "false"; }; auto N = [&](const char* n, double v) { k(n); char b[40]; std::snprintf(b, sizeof b, "%.6g", v); o += b; };
    B("Enabled", enabled); N("Shape", (int)shape); N("Size", size); N("Opacity", opacity); N("Zoom", zoom); N("IconSize", icon); if (placed) { N("PixelLeft", px); N("PixelTop", py); } B("FollowGame", followGame); B("ShowLootSpots", lootSpots); B("ShowQuests", quests); B("QuestIcon", questIcon); B("GuardMouse", guardMouse); B("ShowRoute", route); B("ShowNewQuests", newQuests); k("QuestPick"); Quote(o, questPick);
    N("TipSide", (int)tip); B("RotateWithPlayer", rotate); N("Turn", turn); N("Collected", (int)collected); B("ConnectGame", connect); B("AutoCollect", autoCollect); N("RespawnMinutes", respawn); B("ShowTimer", timer); B("ShowHeight", height);
    k("Hidden"); o += '['; bool f = true; for (int i = 0; i < CatCount; i++) if (hidden[i]) { if (!f) o += ','; f = false; Quote(o, kStyles[i].name); } o += ']'; k("Taken"); o += '{'; f = true; for (auto& [a, t] : taken) { if (!f) o += ','; f = false; Quote(o, a); o += ':'; Quote(o, Iso(t)); } return o + "}}";
}
bool Settings::FromJson(std::string_view text) {
    try {
        auto j = Json::Parse(text); if (j.type != Json::T::Obj) return false; auto B = [&](const char* n, bool& v) { if (auto x = j.Find(n)) v = x->b; }; auto N = [&](const char* n, auto& v) { if (auto x = j.Find(n); x && x->type == Json::T::Num && std::isfinite(x->n)) v = static_cast<std::remove_reference_t<decltype(v)>>(static_cast<std::conditional_t<std::is_enum_v<std::remove_reference_t<decltype(v)>>, int, double>>(x->n)); };
        B("Enabled", enabled); N("Shape", shape); N("Size", size); N("Opacity", opacity); N("Zoom", zoom); N("IconSize", icon); if (j.Find("PixelLeft") && j.Find("PixelTop")) { N("PixelLeft", px); N("PixelTop", py); placed = true; }
        B("FollowGame", followGame); B("ShowLootSpots", lootSpots); B("ShowQuests", quests); B("QuestIcon", questIcon); B("GuardMouse", guardMouse); B("ShowRoute", route); B("ShowNewQuests", newQuests); if (auto x = j.Find("QuestPick")) questPick = x->s;
        N("TipSide", tip); B("RotateWithPlayer", rotate); N("Turn", turn); N("Collected", collected); B("ConnectGame", connect); B("AutoCollect", autoCollect); N("RespawnMinutes", respawn); B("ShowTimer", timer); B("ShowHeight", height);
        if (auto x = j.Find("Hidden")) { hidden.fill(false); for (auto& v : x->a) for (int i = 0; i < CatCount; i++) if (v.s == kStyles[i].name) hidden[i] = true; } if (auto x = j.Find("Taken")) { taken.clear(); for (auto& [a, t] : x->o) if (double s = FromIso(t.s); s > 0) taken[a] = s; } Clamp(); return true;
    } catch (const std::runtime_error&) { return false; }
}
static std::optional<std::string> RegGet(const wchar_t* key) { DWORD n = 0; if (RegGetValueW(HKEY_CURRENT_USER, key, L"Settings", RRF_RT_REG_SZ, nullptr, nullptr, &n)) return {}; std::wstring s(n / 2 + 1, 0); n = (DWORD)s.size() * 2; if (RegGetValueW(HKEY_CURRENT_USER, key, L"Settings", RRF_RT_REG_SZ, nullptr, s.data(), &n)) return {}; s.resize(wcslen(s.c_str())); return U8(s); }
void Settings::Load() {
    own = true; if (auto t = RegGet(L"Software\\WickedMapTrainer")) { FromJson(*t); return; }
    if (auto t = RegGet(L"Software\\WickedMap"); t && FromJson(*t)) { connect = enabled = true; if (auto j = Json::Parse(*t); j.Find("Left") && j.Find("Top") && j.Find("Left")->type == Json::T::Num && j.Find("Top")->type == Json::T::Num) { double k = GetDpiForSystem() / 96.; px = int(j.Find("Left")->n * k); py = int(j.Find("Top")->n * k); placed = true; } }
}
void Settings::Save() const { if (!own) return; auto s = W(ToJson()); RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\WickedMapTrainer", L"Settings", REG_SZ, s.c_str(), DWORD(s.size() + 1) * 2); }
} // namespace wm
