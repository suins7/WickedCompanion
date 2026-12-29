// 非官方衍生版新增文件：小地图（WickedMap，作者 suins7）。所属修改器原作者 MoonKnight (Venompool888 / venompool)，
// 官方地址 https://github.com/Venompool888/nrfw-openbeta-trainer 。永久免费，禁止倒卖，许可见根目录 LICENSE 与 NOTICE。
#include "wm_core.hpp"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <windows.h>
#include <tlhelp32.h>

namespace wm {
namespace {
struct ReadFail {};
constexpr int64_t RvaViewFrameType = 0x696A600, RvaComponentTypeIdType = 0x69495A0; // Il2CppClass* 所在位置
constexpr double Fp = 65536.0;
/// 战利品实体的外观编号（前 4 字节，小端）对应的实际种类。
const std::unordered_map<uint32_t, const char*> LootKinds{{0x1AA603C9, "大宝箱"}, {0x4D412B71, "特殊宝箱"}, {0x61A9660F, "中宝箱"}, {0xD7E1BFB6, "小宝箱"}, {0xEF8D2F74, "发光物品"}, {0xC9E8B08A, "特殊发光物品"}};
uint32_t FindGame() { uint32_t pid = 0; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0); if (s == INVALID_HANDLE_VALUE) return 0; PROCESSENTRY32W e{}; e.dwSize = sizeof e; for (BOOL k = Process32FirstW(s, &e); k; k = Process32NextW(s, &e)) if (!_wcsicmp(e.szExeFile, L"NoRestForTheWicked.exe")) { pid = e.th32ProcessID; break; } CloseHandle(s); return pid; }
}
void GameLink::Raw(int64_t a, void* b, size_t n) const { SIZE_T r = 0; if (a < 0x10000 || !ReadProcessMemory(h_, (void*)a, b, n, &r) || r != n) throw ReadFail{}; }
int64_t GameLink::P(int64_t a) const { auto v = Rd<int64_t>(a); if (v < 0x10000) throw ReadFail{}; return v; }
template <class T> std::vector<T> GameLink::Arr(int64_t a, int64_t n) const { if (n < 0 || n > 4000000) throw ReadFail{}; std::vector<T> r(n); if (n) Raw(a, r.data(), n * sizeof(T)); return r; }
std::string GameLink::Str(int64_t s) const { int n = Rd<int>(s + 0x10); if (n < 0 || n > 400) throw ReadFail{}; auto v = Arr<wchar_t>(s + 0x14, n); return U8({v.begin(), v.end()}); }
void GameLink::Close() { if (h_) CloseHandle(h_); h_ = nullptr; ids_.clear(); prime_.reset(); saved_.clear(); boxes_.clear(); savedAt_ = 0; }
bool GameLink::Connect() {
    if (h_) { DWORD c = 0; if (GetExitCodeProcess(h_, &c) && c == STILL_ACTIVE) return true; Close(); }
    if (!(pid_ = FindGame())) { status = "等待游戏启动"; return false; } std::wstring path; base_ = 0; HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid_); if (s == INVALID_HANDLE_VALUE) { status = GetLastError() == ERROR_ACCESS_DENIED ? "无法读取游戏（权限不足）" : "游戏正在启动"; return false; }
    MODULEENTRY32W m{}; m.dwSize = sizeof m; for (BOOL k = Module32FirstW(s, &m); k; k = Module32NextW(s, &m)) if (!_wcsicmp(m.szModule, L"GameAssembly.dll")) { base_ = (int64_t)m.modBaseAddr; path = m.szExePath; } CloseHandle(s); if (!base_) { status = "游戏正在启动"; return false; }
    path = path.substr(0, path.find_last_of(L'\\')) + L"\\NoRestForTheWicked_Data\\StreamingAssets\\build_version.json"; int build = 0;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (f != INVALID_HANDLE_VALUE) { std::string t(65536, 0); DWORD n = 0; ReadFile(f, t.data(), (DWORD)t.size(), &n, nullptr); CloseHandle(f); t.resize(n); try { auto j = Json::Parse(t); if (auto b = j.Find("BuildID")) build = b->Int(); } catch (const std::runtime_error&) {} }
    if (build != kBuild) { status = build ? "小地图还没适配游戏版本 " + std::to_string(build) : "读不到游戏版本号"; return false; }
    h_ = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, FALSE, pid_); if (!h_) { status = "无法读取游戏（权限不足）"; return false; } status = "已找到游戏，等待进入存档"; return true;
}
void GameLink::LoadTypes() {
    if (!ids_.empty()) return; auto st = P(P(base_ + RvaComponentTypeIdType) + 0xB8), fl = P(st + 0x30); auto flags = Arr<int>(fl + 0x20, Rd<int>(fl + 0x18)); auto dict = P(st + 8), ent = P(dict + 0x18); int n = Rd<int>(dict + 0x20); auto raw = Arr<int64_t>(ent + 0x20, int64_t(n) * 3); std::unordered_map<std::string, int> t;
    for (int i = 0; i < n; i++) if (int(raw[i * 3] >> 32) >= -1 && raw[i * 3 + 1] > 0x10000) { auto s = Str(raw[i * 3 + 1]); int id = (int)raw[i * 3 + 2]; if (id >= 0 && id < (int)flags.size() && id < 512) t[s.substr(s.rfind('.') + 1)] = id; }
    if (!t.contains("HeroComponent") || !t.contains("TransformComponent")) throw ReadFail{}; flags_ = std::move(flags); ids_ = std::move(t);
}
int64_t GameLink::Game() const { auto vf = P(P(P(base_ + RvaViewFrameType) + 0xB8) + 0x20); return P(P(P(vf + 0x1B0) + 0x28) + 0x448); }
GameLink::Frame GameLink::Open(int64_t f) const {
    Frame r{f, P(f + 0xD8), P(f + 0xC8), 0, Rd<int>(f + 0x94), 0, 0, {}, {}, {}}; int sh = Rd<int>(f + 0xBC); if (r.cap <= 0 || r.cap > 200000 || sh < 0 || sh > 4) throw ReadFail{}; r.words = 1 << sh;
    r.info = Arr<int>(P(f + 0xA0), r.cap * 4LL); r.mask = Arr<uint64_t>(P(f + 0xB0), int64_t(r.cap) * r.words); r.tables = Rd<int64_t>(r.store); r.perPage = Rd<int>(r.store + 0xC); return r;
}
bool GameLink::Has(const Frame& f, int e, int c) { return c >= 0 && c >> 6 < f.words && f.info[e * 4 + 1] < 0 && (f.mask[size_t(e) * f.words + (c >> 6)] >> (c & 63) & 1); }
int64_t GameLink::Comp(Frame& f, int e, int c, int size) const {
    if (flags_[c] & 2) {
        int tid = f.info[e * 4 + 3] & 0xFFFF, row = int(uint32_t(f.info[e * 4 + 3]) >> 16); auto it = f.t.find(tid);
        if (it == f.t.end()) { Tbl t; if (tid && f.tables && f.perPage > 0) { auto a = P(f.tables + tid / f.perPage * 8) + tid % f.perPage * 0xF8; Raw(a + 8, t.mask.data(), 64); Raw(a + 0x48, t.pre.data(), 16); t.cols = Rd<int>(a + 0x70); t.blockCols = Rd<int64_t>(a + 0x80); t.blockCap = Rd<int>(a + 0x9C); } it = f.t.emplace(tid, t).first; }
        auto& t = it->second; int w = c >> 6; if (t.blockCap > 0 && w < 8 && (t.mask[w] >> (c & 63) & 1)) { int col = t.pre[w] + std::popcount(t.mask[w] & ((1ull << (c & 63)) - 1)); return P(t.blockCols + (int64_t(row / t.blockCap) * t.cols + col) * 16) + int64_t(row % t.blockCap) * size; }
    }
    auto s = f.sparse + c * 0x60LL; int stride = Rd<int>(s + 4), cap = Rd<int>(s + 0xC); if (stride != size || cap <= 0) throw ReadFail{}; int d = Rd<uint16_t>(P(s + 0x18) + ((Rd<uint8_t>(s + 8) & 1) ? 0 : e) * 2LL); if (d == 0xFFFF) throw ReadFail{};
    return P(P(s + 0x38) + d / cap * 8LL) + Rd<int>(s + 0x14) + int64_t(d % cap) * stride;
}
std::unique_ptr<Snapshot> GameLink::Read(bool full) {
    if (!Connect()) return nullptr;
    try {
        LoadTypes(); auto g = Game(); if (!(Rd<int>(g + 0x2C0) & 2)) { status = "当前不是离线单人，小地图已停止读取"; return nullptr; }
        auto f = Open(P(P(P(g + 0x410) + 0x18) + 0x18)); int hero = Id("HeroComponent"), tr = Id("TransformComponent"), link = Id("LinkedEntityComponent"), box = Id("ContainerComponent"), farm = Id("FarmableResourceComponent"), pend = Id("PendingRespawnComponent"), hp = Id("SimpleHealthComponent"), spn = Id("NpcSpawnerComponent"), data = Id("EntityInstanceData128Component"), dyn = Id("DynamicallySpawnedObjectComponent"), dspn = Id("DynamicSpawnerComponent");
        std::unordered_map<int64_t, int> spots; std::unordered_map<int64_t, Snapshot::Drop> objs; auto s = std::make_unique<Snapshot>(); s->full = full; bool ok = false; std::unordered_set<int> qn;
        if (full) { s->quest = Quests(g); Saved(g); s->gate.boxes = boxes_; s->gate.saved = saved_; s->gate.quests = prime_; if (s->quest) QuestGuide::NpcIds(*s->quest, qn); }
        auto Pos = [&](int e) { auto a = Comp(f, e, tr, 32); std::array<int, 3> n; Raw(a, n.data(), 12); return V3{n[0] / Fp, n[1] / Fp, n[2] / Fp}; };
        for (int e = 0; e < f.cap; e++) {
            bool h = Has(f, e, hero), l = full && Has(f, e, link), d = full && Has(f, e, dyn) && Has(f, e, box); if (!h && !l && !d) continue;
            try {
                if (d) { std::string k; if (Has(f, e, data)) if (auto i = LootKinds.find(Rd<uint32_t>(Comp(f, e, data, 128))); i != LootKinds.end()) k = i->second; objs[Rd<int64_t>(Comp(f, e, dyn, 16))] = {Has(f, e, pend) || Rd<uint8_t>(Comp(f, e, box, 16) + 0xD) != 0, k}; }
                if (l) {
                    int gu = (int)Rd<int64_t>(Comp(f, e, link, 16)); if (Has(f, e, dspn)) if (auto made = Rd<int64_t>(Comp(f, e, dspn, 32) + 8)) spots[made] = gu;
                    bool gone = Has(f, e, pend) || (Has(f, e, box) && Rd<uint8_t>(Comp(f, e, box, 16) + 0xD) != 0) || (Has(f, e, farm) && Has(f, e, hp) && Rd<int64_t>(Comp(f, e, hp, 16)) <= 0); if (Has(f, e, data)) { if (MapData::DoorIds.contains(gu)) gone = Rd<uint8_t>(Comp(f, e, data, 128) + 0x28) != 0; bool dr = Gates::Doors.contains(gu); if (dr || Gates::Ladders.contains(gu)) s->gate.live[gu] = Rd<uint8_t>(Comp(f, e, data, 128) + (dr ? 0x28 : 0x29)) != 0; }
                    s->entities.push_back({gu, gone}); if (Gates::KeyBoxes.contains(gu)) s->gate.boxes[gu] = gone;
                    if (Has(f, e, spn)) { auto a = Comp(f, e, spn, 96); int gid = (int)Rd<int64_t>(a + 0x40), ni = Rd<int>(a + 8), nv = Rd<int>(a + 12); bool sp = Rd<uint8_t>(a + 0x5B) != 0 && ni > 0 && ni < f.cap && f.info[ni * 4 + 1] == nv && Has(f, ni, tr); if (sp && qn.contains(gu)) s->questNpcs[gu] = Pos(ni); if (MapData::MerchantIds.contains(gu)) { V3 p{}; if (sp) p = Pos(ni); s->npcs.push_back({gid, sp, p.x, p.y, p.z}); } }
                }
                if (h && !ok && Has(f, e, tr)) { std::array<int, 8> t; Raw(Comp(f, e, tr, 32), t.data(), 32); double w = t[3], qx = t[4], qy = t[5], qz = t[6]; s->x = t[0] / Fp; s->y = t[1] / Fp; s->z = t[2] / Fp; /* 标志位 1 表示存的是四元数；平时 0x14 处直接是水平朝向（弧度，正北为 0，顺时针为正） */ s->yaw = t[7] & 1 ? std::atan2(2 * (w * qy + qx * qz), w * w + qz * qz - qx * qx - qy * qy) : qy / Fp; ok = true; if (full) s->gate.items = Items(f, e); }
            } catch (ReadFail) {}
        }
        for (auto& [made, spot] : spots) if (auto o = objs.find(made); o != objs.end()) s->loot[spot] = o->second; if (!ok) { status = "等待进入存档"; return nullptr; } status = "已连接"; return s;
    } catch (ReadFail) { status = "等待进入存档"; return nullptr; }
}
/// QtnVerifiedData：只有模拟用的帧（game+0x10）才带。帧上没有时和游戏一样，从 +0x1B8 指向的帧取。
int64_t GameLink::Shared(int64_t g) const { auto q = P(g + 0x10); for (int a : {0x10, 0x18, 0x20}) try { auto f = P(q + a); auto v = Rd<int64_t>(f + 0x198); if (v <= 0x10000) v = Rd<int64_t>(P(f + 0x1B8) + 0x198); if (v > 0x10000) return v; } catch (ReadFail) {} throw ReadFail{}; }
/// 游戏自己维护的任务目标：NPC 种类、NPC 刷新点、带编号的物件三张表。
std::optional<std::vector<QuestRaw>> GameLink::Quests(int64_t g) const {
    for (int k0 = 0; k0 < 2; k0++) try { // 游戏可能正在改写，失败时再读一次
        auto v = Shared(g); std::vector<QuestRaw> r; for (int i = 0; i < 3; i++) { auto l = P(v + 0x208 + i * 8); int n = Rd<int>(l + 0x18), w = i == 1 ? 3 : 4; if (n < 0 || n > 2000) throw ReadFail{}; if (!n) continue; auto b = Arr<int64_t>(P(l + 0x10) + 0x20, n * w); for (int k = 0; k < n; k++) r.push_back({i, b[k * w + 1], (int)b[k * w + 2], b[k * w]}); } return r;
    } catch (ReadFail) {} return {};
}
/// 人物背包加上存档共用物品栏里每种物品的数量，和游戏检查钥匙时的算法一致（不含储物箱）。
std::optional<std::unordered_map<int64_t, int>> GameLink::Items(Frame& f, int hero) const {
    try {
        int inv = Id("InventoryComponent"), own = Id("InventoryOwnerComponent"), e = hero; if (!Has(f, e, inv)) { if (!Has(f, e, own)) return {}; e = Rd<int>(Comp(f, e, own, 8)); if (e <= 0 || e >= f.cap || !Has(f, e, inv)) return {}; }
        auto store = P(f.f + 0x1B0) + 0x18; std::unordered_map<int64_t, int> r; Bag(store, Rd<int64_t>(Comp(f, e, inv, 36) + 0x18), r); auto realm = Rd<int64_t>(P(f.f + 0x368) + 0xB68); int i = (int)realm; if (i > 0 && i < f.cap && f.info[i * 4 + 1] == int(realm >> 32) && Has(f, i, inv)) Bag(store, Rd<int64_t>(Comp(f, i, inv, 36) + 0x18), r); return r;
    } catch (ReadFail) { return {}; }
}
void GameLink::Bag(int64_t store, int64_t ref, std::unordered_map<int64_t, int>& r) const {
    auto ents = P(P(store) + 0x10); int idx = (int)ref, ver = int(ref >> 32); if (idx < 0 || idx >= Rd<int>(ents + 0x18)) throw ReadFail{}; auto h = Arr<int64_t>(ents + 0x20 + idx * 0x20LL, 4); if (!ver || h[0] != ver * 2LL) throw ReadFail{};
    int n = (int)h[3]; if (n < 0 || n > 5000) throw ReadFail{}; if (!n) return; constexpr int Q = 0x1F8 / 8; auto a = Arr<int64_t>(h[2], n * Q); for (int i = 0; i < n; i++) if (!(a[i * Q] & 0xFF)) r[a[i * Q + 4]] += int(uint64_t(a[i * Q + 3]) >> 32 & 0xFFFF);
}
/// 存档内容：任务状态表，以及没加载区域里门和梯子的开关记录。每 2 秒读一次。
void GameLink::Saved(int64_t g) {
    double now = NowUtc(); if (now - savedAt_ < 2 && now >= savedAt_) return; savedAt_ = now;
    for (int k0 = 0; k0 < 2; k0++) try {
        auto c = P(Shared(g) + 0x1E8), l = P(P(c + 0x28) + 0x10); int n = Rd<int>(l + 0x18); if (n < 0 || n > 100000) throw ReadFail{}; std::unordered_map<int64_t, int64_t> pr; if (n) { auto a = Arr<int64_t>(P(l + 0x10) + 0x20, n * 2LL); for (int i = 0; i < n; i++) pr[a[i * 2]] = a[i * 2 + 1]; }
        l = P(c + 0xF8); n = Rd<int>(l + 0x18); if (n < 0 || n > 200000) throw ReadFail{}; std::unordered_map<int, bool> sv, bx; if (n) { auto a = Arr<int64_t>(P(l + 0x10) + 0x20, n * 3LL); for (int i = 0; i < n; i++) { int id = (int)a[i * 3]; auto p = a[i * 3 + 1]; if (p <= 0x10000) continue; if (Gates::Doors.contains(id) || Gates::Ladders.contains(id)) sv[id] = Rd<uint8_t>(p + 0x18) != 0; else if (Gates::KeyBoxes.contains(id)) bx[id] = Rd<uint8_t>(p + 0x18) != 0; } }
        prime_ = std::move(pr); saved_ = std::move(sv); boxes_ = std::move(bx); savedOk_ = NowUtc(); return;
    } catch (ReadFail) {}
    if (NowUtc() - savedOk_ > 10) { prime_.reset(); saved_.clear(); boxes_.clear(); } // 偶尔一次读不到时沿用；持续读不到就当不知道，避免换存档后沿用旧记录
}

// ---- 采集识别 ----
static bool Leaves(const Pt& p) { return p.once || p.cat == Chest || p.cat == Glow || p.cat == KeyItem || p.cat == Key || p.cat == Door; } // 拿走后实体会直接消失的点
bool Collector::Update(Settings& s, const Snapshot& snap, std::unordered_map<std::string, bool>& live) {
    constexpr int Stable = 6; // 区域加载后连续确认的次数，避免加载途中误判
    if (areas_.empty()) for (auto& p : MapData::Points) if (!p->area.empty()) { auto a = std::ranges::find_if(areas_, [&](auto& v) { return v.first == p->area; }); if (a == areas_.end()) { areas_.push_back({p->area, {}}); a = areas_.end() - 1; } a->second.push_back(p.get()); }
    std::unordered_map<int, bool> now; for (auto& e : snap.entities) now[e.guid] = e.gone; std::unordered_map<int, const Snapshot::Npc*> npc; for (auto& n : snap.npcs) npc[n.guid] = &n; bool changed = false; live.clear(); MapData::ClearLive();
    for (auto& [name, pts] : areas_) {
        int total = 0, hit = 0; for (auto p : pts) if (!p->variant && !p->Npc() && !Leaves(*p)) { total++; hit += now.contains(p->guid); } int& c = loaded_[name]; c = total > 0 && hit * 10 >= total * 9 ? std::min(c + 1, Stable) : 0; bool rdy = c >= Stable;
        for (auto p : pts) {
            if (p->rep != p) continue;
            if (p->Npc()) { bool any = false; for (auto q : p->members) if (auto n = npc.find(q->guid); n != npc.end()) { if (!any) { p->lx = q->x; p->ly = q->y; p->lz = q->z; } any = true; if (n->second->spawned) { p->here = true; p->lx = n->second->x; p->ly = n->second->y; p->lz = n->second->z; break; } } p->absent = !any && rdy; continue; }
            bool exists = false, left = false; for (auto q : p->members) if (auto g = now.find(q->guid); g != now.end()) { exists = true; if (!g->second) left = true; }
            if (!exists && !rdy) continue; bool variant = std::ranges::all_of(p->members, [](auto q) { return q->variant > 0; }); if (exists) p->here = true;
            if (!exists && variant && !seen_.contains(p->id)) { p->absent = true; continue; } // 这次没有出现的变体，不画也不记成已采集
            if (!p->takeable || !s.autoCollect) continue; if (!exists && !variant && !Leaves(*p)) continue; // 会刷新的资源采集后实体仍在，查不到只说明区域没载全
            live[p->id] = !left; if (left) { seen_.insert(p->id); for (auto q : p->members) changed |= s.taken.erase(q->id) > 0; } else if (!s.taken.contains(p->id)) { s.taken[p->id] = NowUtc(); changed = true; }
        }
    }
    for (auto& [g, o] : snap.loot) if (auto i = MapData::Loot.find(g); i != MapData::Loot.end()) { auto p = i->second.get(); p->opened = o.opened; if (!o.kind.empty()) { p->kind = o.kind; p->cat = o.kind.find("箱") != std::string::npos ? Chest : Glow; } MapData::Spawned[g] = p; }
    std::erase_if(MapData::Spawned, [&](auto& k) { return now.contains(k.first) && !snap.loot.contains(k.first); }); return changed; // 刷新点还在、东西却没了：已被拿走或这一轮没有刷出
}
} // namespace wm
