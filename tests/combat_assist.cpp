// 不息伴侣新增：自动弹反、自动闪避的离线测试。只用本进程里的假游戏，不碰真游戏。
#include "combat_assist.hpp"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <random>
#include <windows.h>

using namespace nrfw::combat_assist;
extern "C" const uint8_t NrfwCombatUpdate[], NrfwCombatUpdateEnd[];
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); std::exit(1); } } while (0)

struct Self final : Memory {
    mutable size_t reads = 0, bytes = 0;
    bool Read(uintptr_t a, void* o, size_t n) const override { SIZE_T r = 0; ++reads; bytes += n; return ReadProcessMemory(GetCurrentProcess(), (void*)a, o, n, &r) && r == n; }
    bool Write(uintptr_t a, const void* d, size_t n) const override { SIZE_T r = 0; return WriteProcessMemory(GetCurrentProcess(), (void*)a, d, n, &r) && r == n; }
};

constexpr int kEntities = 128, kBlockCap = 32;
enum { A = 3, AI = 5, PR = 7, TR = 9, PC = 11, HP = 13, SETS = 20 };
template <class T> void Put(std::vector<uint8_t>& v, size_t off, T x) { CHECK(off + sizeof x <= v.size()); std::memcpy(v.data() + off, &x, sizeof x); }
template <class T> T Get(const std::vector<uint8_t>& v, size_t off) { T x; std::memcpy(&x, v.data() + off, sizeof x); return x; }
int64_t FP(double v) { return (int64_t)std::llround(v * 65536); }

struct Comp {
    int id, stride; std::vector<uint16_t> lookup; std::vector<std::vector<uint8_t>> blocks; std::vector<uint64_t> ptrs; uint64_t changed = 0; int count = 0;
};
struct Frame {
    std::vector<uint8_t> f, info, masks, sets, globals; std::vector<Comp> comps;
    Frame(bool verified) : f(0x400), info(kEntities * 16), masks(kEntities * 8), sets(SETS * 0x60), globals(0x1000) {
        Put<uint8_t>(f, 0x18, verified); Put<int>(f, 0x94, kEntities); Put(f, 0xA0, (uint64_t)info.data()); Put(f, 0xB0, (uint64_t)masks.data());
        Put<uint32_t>(f, 0xBC, 0); Put(f, 0xC8, (uint64_t)sets.data()); Put<int>(f, 0xD0, SETS); Put<uint32_t>(f, 0x354, 1); Put(f, 0x368, (uint64_t)globals.data());
        for (auto [id, st] : {std::pair{A, 792}, {AI, 144}, {PR, 576}, {TR, 32}, {PC, 600}, {HP, 80}}) {
            Comp c{id, st, std::vector<uint16_t>(kEntities, 0xFFFF), {}, {}};
            for (int b = 0; b < kEntities / kBlockCap; ++b) c.blocks.emplace_back(kBlockCap * (8 + st));
            comps.push_back(std::move(c));
        }
        for (auto& c : comps) {
            for (auto& b : c.blocks) c.ptrs.push_back((uint64_t)b.data());
            const size_t s = c.id * 0x60;
            Put(sets, s, c.id); Put(sets, s + 4, c.stride); Put(sets, s + 0xC, kBlockCap); Put(sets, s + 0x10, kBlockCap * (8 + c.stride)); Put(sets, s + 0x14, kBlockCap * 8);
            Put(sets, s + 0x18, (uint64_t)c.lookup.data()); Put(sets, s + 0x38, (uint64_t)c.ptrs.data()); Put(sets, s + 0x40, (int)c.ptrs.size());
            Put(sets, s + 0x48, (uint64_t)&c.changed); Put<uint8_t>(sets, s + 0x5D, 1);
        }
    }
    void Clear() { std::fill(info.begin(), info.end(), 0); std::fill(masks.begin(), masks.end(), 0); for (auto& c : comps) { c.count = 0; std::fill(c.lookup.begin(), c.lookup.end(), 0xFFFF); Put(sets, c.id * 0x60 + 0x50, 0); } }
    EntityId Make(int i) { EntityId e{i, int(0x80000000u | (i + 1))}; std::memcpy(info.data() + i * 16, &e, 8); return e; }
    uint8_t* Add(int id, EntityId e) {
        for (auto& c : comps) if (c.id == id) {
            const int d = c.count++; c.lookup[e.index] = d; Put(sets, id * 0x60 + 0x50, c.count);
            auto& b = c.blocks[d / kBlockCap]; const int s = d % kBlockCap; std::memcpy(b.data() + s * 8, &e, 8);
            masks[e.index * 8 + id / 8] |= 1 << (id % 8); auto* p = b.data() + kBlockCap * 8 + s * c.stride; std::memset(p, 0, c.stride); return p;
        }
        std::abort();
    }
    uint8_t* Of(int id, int i) { for (auto& c : comps) if (c.id == id) { int d = c.lookup[i]; return d == 0xFFFF ? nullptr : c.blocks[d / kBlockCap].data() + kBlockCap * 8 + d % kBlockCap * c.stride; } return nullptr; }
};
template <class T> void W(uint8_t* p, size_t o, T v) { std::memcpy(p + o, &v, sizeof v); }
template <class T> T R(const uint8_t* p, size_t o) { T v; std::memcpy(&v, p + o, sizeof v); return v; }

struct World {
    Frame ver{true}, pred{false}; std::vector<uint8_t> game, container; Self mem; Assist assist; Context ctx; void (*stub)(void*, void*) = nullptr;
    alignas(8) BridgeCombat box{}; EntityId hero, enemy, shot; double dt; int tick = 1000; uint32_t realMove = 0; bool procedural = true, parrying = false; double parryTime = 0, stretch = 1, cooldown = 0, buffered = 0; int presses = 0, begun = 0; EntityId ctl;
    explicit World(double hz) : game(0x100), container(0x40), dt(1 / hz) {
        Put(game, 0x10, (uint64_t)container.data()); Put(container, 0x10, (uint64_t)ver.f.data()); Put(container, 0x18, (uint64_t)pred.f.data());
        // 和真的一样：代码从另一块内存里执行，确认没有重定位。
        const size_t n = NrfwCombatUpdateEnd - NrfwCombatUpdate; auto* page = VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        CHECK(page && n < 0x1000); std::memcpy(page, NrfwCombatUpdate, n); stub = (void (*)(void*, void*))page;
        for (auto* f : {&ver, &pred}) {
            Put(f->globals, 0x10, FP(dt)); f->Clear(); hero = f->Make(5); enemy = f->Make(9); shot = f->Make(20); f->Make(30);
            W(f->Add(HP, hero), 0, FP(100)); f->Add(TR, hero); f->Add(A, hero); ctl = f->Make(40); auto* pc = f->Add(PC, ctl); W(pc, 0x1E8, hero); W(pc, 0x1BC, 16); f->Add(TR, enemy); f->Add(A, enemy);
            auto* ai = f->Add(AI, EntityId{30, int(0x80000000u | 31)}); W(ai, 0x10, hero); W(ai, 0x20, enemy);
        }
        ctx.game = (uintptr_t)game.data(); ctx.mailbox = (uintptr_t)&box; ctx.hero = hero; ctx.playerRef = 1; ctx.ids = {A, AI, PR, TR, PC, HP}; ctx.parry = ctx.dodge = true;
    }
    ~World() { VirtualFree((void*)stub, 0, MEM_RELEASE); }
    template <class Fn> void Both(Fn fn) { fn(ver); fn(pred); }
    void Pos(EntityId e, double x, double y, double z, double yaw = 0) { Both([&](Frame& f) { auto* p = f.Of(TR, e.index); W(p, 0, (int)FP(x)); W(p, 4, (int)FP(y)); W(p, 8, (int)FP(z)); W(p, 0x14, (int)FP(yaw)); }); }
    void Act(EntityId e, int64_t guid, double time, double speed = 1) { Both([&](Frame& f) { auto* p = f.Of(A, e.index); W(p, 0x250, FP(time)); W(p, 0x2A0, guid); W(p, 0x238, FP(speed)); }); }
    uint8_t* In(Frame& f) { return f.globals.data() + 0x2B0; }
    static void Button(uint8_t* p, bool real, int t) { int up = R<int>(p, 0), down = R<int>(p, 4); if (real && down <= up) down = t; if (!real && down > up) up = t; W(p, 0, up); W(p, 4, down); W(p, 8, t); }
    // 游戏的一帧：先按真实按键更新输入，再跑我们的代码。
    void Tick() {
        ++tick;
        Both([&](Frame& f) {
            Put(f.f, 0x28, tick); auto* in = In(f); Button(in + 0x94, false, tick); Button(in + 0x4C, false, tick); W(in, 0x15C, realMove);
            stub(&box, f.f.data());
        });
        // 假的弹反动作：按下的那一帧从 0 开始，之后每帧前进；结束前不接受新的弹反。
        cooldown = std::max(0.0, cooldown - dt);
        if (parrying) { parryTime += dt; if (parryTime > 0.717) parrying = false; }
        if (ParryPressed()) { ++presses; if (ctx.guard) buffered = 0.167; else if (!parrying) { parrying = true; parryTime = 0; } }
        // 必定弹反的测试更像真的：按键存 0.167 秒，冷却结束、上一个动作做完才出动作（真的游戏还更早，0.42 秒就能接）。
        if (buffered > 0 && !parrying && cooldown <= 0) { parrying = true; parryTime = 0; buffered = 0; ++begun; }
        buffered = std::max(0.0, buffered - dt);
        Both([&](Frame& f) { W(f.Of(PC, ctl.index), 0x1BC, procedural ? 16 : 0); W(f.Of(PC, ctl.index), 0x188, FP(cooldown)); auto* p = f.Of(A, hero.index); W(p, 0x298, int64_t{0}); W(p, 0x2A0, parrying ? kParryActions[3] : int64_t{0}); W(p, 0x250, FP(parryTime)); });
        CHECK(std::memcmp(ver.globals.data(), pred.globals.data(), ver.globals.size()) == 0);
    }
    bool ParryPressed() { return R<int>(In(pred), 0x98) == tick && R<int>(In(pred), 0x98) > R<int>(In(pred), 0x94); }
    bool InWindow() { const auto w = WindowOf(procedural, stretch); return parrying && parryTime >= w.start && parryTime < w.end; }
    void Rest() { parrying = false; parryTime = 0; presses = 0; for (int i = 0; i < int(0.6 / dt); ++i) { assist.Step(mem, ctx); Tick(); } presses = 0; }
    bool DodgePressed() { return R<int>(In(pred), 0x50) == tick && R<int>(In(pred), 0x50) > R<int>(In(pred), 0x4C); }
    int Yaw() { return R<int>(pred.Of(TR, hero.index), 0x14); }
};

void Pure() {
    for (int a = 0; a < 360; ++a) {
        const double r = a * 3.14159265358979 / 180, x = std::sin(r), z = std::cos(r); const uint32_t v = EncodeDirection(x, z);
        CHECK((v & 0xFFFFFF00u) == 0xFF00u && (v & 0xFF) >= 1 && (v & 0xFF) <= 180);
        const double t = ((v & 0xFF) - 1) * 2 * 3.14159265358979 / 180; CHECK(-std::sin(t) * x + std::cos(t) * z > 0.999);
        CHECK(std::abs(EncodeYaw(x, z) / 65536.0 - std::atan2(x, z)) < 1e-4);
    }
    CHECK(std::is_sorted(std::begin(kStrikes), std::end(kStrikes), [](auto& a, auto& b) { return a.action < b.action; }));
    CHECK(std::is_sorted(std::begin(kSwings), std::end(kSwings), [](auto& a, auto& b) { return a.action < b.action; }));
    for (auto& s : kSwings) CHECK(s.count >= 2 && s.first + s.count <= std::size(kSwingSamples) && s.endMs >= s.startMs && RowsOf(kStrikes, s.action).first != RowsOf(kStrikes, s.action).second);
    CHECK(std::is_sorted(std::begin(kShots), std::end(kShots), [](auto& a, auto& b) { return a.action < b.action; }));
    CHECK(std::is_sorted(std::begin(kProjectiles), std::end(kProjectiles), [](auto& a, auto& b) { return a.guid < b.guid; }));
    Projectile p; p.vel = {20, 0, 0}; p.pos = {-4, 1, 0}; const double t = ProjectileIn(p, {}, {}); CHECK(t > 0.10 && t < 0.20);
    p.pos = {-12, 1, 0}; CHECK(ProjectileIn(p, {}, {}) < 0);          // 还远
    p.pos = {-4, 1, 3}; CHECK(ProjectileIn(p, {}, {}) < 0);           // 从旁边飞过
    CHECK(ProjectileIn(p, {}, {0, 0, 12}) >= 0);                       // 主角正跑进弹道
    p.pos = {-4, 1, 0}; CHECK(ProjectileIn(p, {}, {0, 0, 14}) < 0);   // 主角已经跑开
    p.pos = {4, 1, 0}; CHECK(ProjectileIn(p, {}, {}) < 0);            // 正在飞离
    p.pos = {-4, 6, 0}; CHECK(ProjectileIn(p, {}, {}) < 0);           // 从头顶飞过
    p = {}; p.pos = {2.5, 2, 0}; p.vel = {0, -12, 0}; CHECK(ProjectileIn(p, {}, {}) < 0); p.blast = 3; CHECK(ProjectileIn(p, {}, {}) >= 0); // 落地爆炸
    p = {}; p.vel = {std::nan(""), 0, 0}; CHECK(ProjectileIn(p, {}, {}) < 0);
    Trail tr; for (int i = 0; i < 30; ++i) tr.Add({i * 0.4, 0, 0}); const Vec h{29 * 0.4, 0, 0};
    CHECK(tr.Pick(h, {0, 0, 1}).x < -1.9 && tr.Pick(h, {1, 0, 0}).x < -1.9); // 只有来路可走
    tr.Add({100, 0, 0}); Vec side = tr.Pick({100, 0, 0}, {1, 0, 0}); CHECK(std::abs(side.x) < 1e-9 && std::abs(side.z) == 1);
    std::puts("PASS directions, projectile paths, blasts and safe roll direction");
}

bool low = false; int dbg = 0;
// 数据库里每一段能弹反的近战都放一遍：把主角放在武器会扫到的地方，按真实体积（0.4 米，不加余量）逐帧判定命中，
// 看命中的那一刻弹反是不是正好生效、方向对不对。mode: 0 都不动，1 攻击者边冲边转身，2 主角在走
void Swings(double hz, bool procedural, double stretch, int mode, unsigned seed, bool guard = false) {
    World w(hz); w.ctx.guard = guard; int shown = 0, after = 0, unseen = 0; double slowest = 0; w.procedural = procedural; w.stretch = stretch; w.ctx.parryWindow = stretch; std::mt19937 rng(seed); int hits = 0, good = 0, early = 0, late = 0, none = 0, quick = 0, clean = 0, angle = 0;
    auto rnd = [&] { return rng() % 10000 / 10000.0; };
    for (const auto& s : kSwings) {
        w.assist.Reset(); w.Act(w.enemy, 0, 0); w.Rest();
        const double begin = s.startMs / 1000.0, end = s.endMs / 1000.0, speed = 0.8 + rnd() * 0.5, yaw = rnd() * 6.283, h0 = rnd() * 6.283; const SwingSample* q = kSwingSamples + s.first;
        const SwingSample& pick = q[rng() % s.count]; const double k = 0.35 + 0.6 * rnd(); double lx = (pick.nx + (pick.fx - pick.nx) * k) / 10.0, lz = (pick.nz + (pick.fz - pick.nz) * k) / 10.0;
        if (Flat(lx, lz) < 0.8) { const double f = 0.8 / std::max(0.05, Flat(lx, lz)); lx = lx * f + (lx == 0 && lz == 0 ? 0 : 0); lz = lz * f; if (Flat(lx, lz) < 0.5) lz = 0.8; }
        const double sn = std::sin(yaw), cs = std::cos(yaw); const Vec hero0{50 + lx * cs + lz * sn, 5, 50 - lx * sn + lz * cs};
        const double dash = mode == 1 ? 5 * rnd() : 0, spin = mode == 1 ? (rnd() - 0.5) * 1.6 : 0, walk = mode == 2 ? 3.5 * rnd() : 0, dir = rnd() * 6.283;
        const double from = std::max(0.0, begin - 0.8 * speed); double prev = from; bool hit = false;
        // 到判定开始为止，冲刺、转身、走路都走到上面定好的位置附近；判定期间继续按同样速度移动。
        for (double t = from; t < end + 0.1 && !hit; prev = t, t += w.dt * speed) {
            const double left = (begin - t) / speed, l = std::max(0.0, left);
            const double ex = 50 - sn * dash * left, ez = 50 - cs * dash * left, ey = yaw + spin * std::min(1.0, l / 0.3), hx = hero0.x - std::sin(dir) * walk * left, hz2 = hero0.z - std::cos(dir) * walk * left;
            w.Tick(); CHECK(!w.DodgePressed()); // 游戏先算完这一帧，修改器再来读
            const int32_t heroYaw = w.Yaw(); w.Pos(w.enemy, ex, 5, ez, ey); w.Pos(w.hero, hx, 5, hz2, heroYaw / 65536.0); if (t == from) w.Pos(w.hero, hx, 5, hz2, h0);
            w.Act(w.enemy, s.action, t, speed);
            // 游戏的判定：上一帧到这一帧之间武器有没有扫到
            const auto [lo, hi] = RowsOf(kSwings, s.action);
            for (auto r = lo; r != hi && !hit; ++r) for (int i = 0; i <= 8 && !hit; ++i) { // 同一招里的每一下都算
                const double u = prev + (t - prev) * i / 8, rb = r->startMs / 1000.0, re = r->endMs / 1000.0; if (u < rb || u > re) continue;
                const SwingSample* qs = kSwingSamples + r->first; const double g = re > rb ? (u - rb) / (re - rb) * (r->count - 1) : 0; const int j = std::min(int(g), r->count - 2); const double f = g - j;
                auto mix = [&](int8_t a, int8_t b) { return (a + (b - a) * f) / 10.0; }; const double dx = hx - ex, dz = hz2 - ez, c = std::cos(ey), n = std::sin(ey);
                hit = ToSegment(dx * c - dz * n, dx * n + dz * c, mix(qs[j].nx, qs[j + 1].nx), mix(qs[j].nz, qs[j + 1].nz), mix(qs[j].fx, qs[j + 1].fx), mix(qs[j].fz, qs[j + 1].fz)) <= mix(qs[j].radius, qs[j + 1].radius) + 0.4;
            }
            if (hit && guard) { // 必定弹反：只看这一下有没有弹反动作，没有的话多快补上
                if (w.parrying) { ++shown; break; } // 游戏自己切到“弹反成功”
                w.cooldown = 0.05; w.buffered = 0; const int was = w.begun; int k = 0; // 被打中时游戏清掉存着的按键
                w.Both([&](Frame& f) { W(f.Of(PC, w.ctl.index), 0x188, FP(w.cooldown)); });
                for (; k * w.dt < 0.2 && w.begun == was; ++k) { w.Act(w.enemy, s.action, t + k * w.dt * speed, speed); w.assist.Step(w.mem, w.ctx); w.Tick(); CHECK(!w.DodgePressed()); }
                if (w.begun > was) { ++after; slowest = std::max(slowest, k * w.dt); } else ++unseen;
                break;
            }
            if (!hit) { w.assist.Step(w.mem, w.ctx); continue; }
            const double notice = (t - from) / speed; const auto win = WindowOf(procedural, stretch);
            if (notice < win.start + 4 * w.dt) { ++quick; break; } // 动作一出来就打到，谁也来不及
            ++hits; const bool front = std::cos(w.Yaw() / 65536.0 - std::atan2(ex - hx, ez - hz2)) > 0.5;
            if (std::getenv("DBG") && !w.InWindow() && ++dbg < 25) std::printf("    %lld strike %d-%d ms n=%d hit at %.3f begin %.3f presses %d parry %.3f\n", (long long)s.action, s.startMs, s.endMs, s.count, t, begin, w.presses, w.parryTime);
            if (w.InWindow() && front) ++good; else if (w.InWindow()) ++angle; else if (!w.presses) ++none; else if (w.parrying && w.parryTime < win.start) ++late; else ++early;
        }
        if (!hit) ++clean;
    }
    if (guard) {
        const int all = shown + after + unseen;
        std::printf("  %2.0f Hz guard %s: %d hits, parry move already out %.1f%%, played right after the hit %.1f%%, no move %d, slowest %.2f s\n", hz, mode == 0 ? "standing     " : mode == 1 ? "lunging enemy" : "walking hero ", all, 100.0 * shown / all, 100.0 * after / all, unseen, slowest);
        if (shown + after < all * 0.99) low = true;
        return;
    }
    std::printf("  %2.0f Hz %s x%.0f %s: %d hits, parried %.1f%% (pressed too early %d, too late %d, not pressed %d, wrong side %d); %d instant, %d missed anyway\n", hz, procedural ? "shared " : "weapon ", stretch,
                mode == 0 ? "standing     " : mode == 1 ? "lunging enemy" : "walking hero ", hits, 100.0 * good / hits, early, late, none, angle, quick, clean);
    if (good < hits * (mode == 1 ? 0.80 : 0.90)) low = true;
}

// 不能弹反的近战：绝不按
void Unparryable() {
    World w(60); int n = 0;
    for (const auto& s : kStrikes) {
        const auto [lo, hi] = RowsOf(kSwings, s.action); if (lo != hi) continue;
        w.Pos(w.hero, 0, 0, 0); w.Pos(w.enemy, 0, 0, 1.5, 3.14159);
        for (double t = std::max(0.0, s.startMs / 1000.0 - 0.5); t < s.endMs / 1000.0; t += w.dt) { w.Act(w.enemy, s.action, t); w.assist.Step(w.mem, w.ctx); w.Tick(); }
        ++n;
    }
    // 必定弹反打开时：接下来 0.8 秒内有不能弹反的一击，就不做弹反动作（站着反而能接住）
    const Swing* good = nullptr; for (auto& k : kSwings) if (k.startMs > 700 && k.startMs < 900 && k.endMs - k.startMs > 100) for (int i = 0; i < k.count; ++i) { const auto& q = kSwingSamples[k.first + i]; if (std::abs(q.fx) < 4 && q.fz > 18 && RowsOf(kSwings, k.action).second - RowsOf(kSwings, k.action).first == 1) good = &k; }
    const Strike* bad = nullptr; for (auto& s : kStrikes) if (RowsOf(kSwings, s.action).first == RowsOf(kSwings, s.action).second && s.startMs > 1000 && s.startMs < 1300) bad = &s;
    CHECK(good && bad); EntityId second;
    w.Both([&](Frame& f) { second = f.Make(50); f.Add(TR, second); f.Add(A, second); f.Make(51); auto* ai = f.Add(AI, EntityId{51, int(0x80000000u | 52)}); W(ai, 0x10, w.hero); W(ai, 0x20, second); });
    int presses[2]{};
    for (bool guard : {false, true}) {
        w.ctx.guard = guard; w.assist.Reset(); w.Act(w.enemy, 0, 0); w.Act(second, 0, 0); w.Rest(); w.Pos(w.hero, 0, 0, 0); w.Pos(w.enemy, 0, 0, 1.6, 3.14159); w.Pos(second, 1.5, 0, 0, -1.57);
        for (double t = 0; t < good->endMs / 1000.0; t += w.dt) { w.Act(w.enemy, good->action, t); w.Act(second, bad->action, t); w.assist.Step(w.mem, w.ctx); w.Tick(); }
        presses[guard] = w.presses;
    }
    CHECK(presses[0] == 1 && presses[1] == 0); w.ctx.guard = false; w.presses = 0;
    CHECK(w.presses == 0 && n > 100); std::printf("PASS %d unparryable strikes are left alone\n", n);
}

void Shots(double hz, unsigned seed) {
    World w(hz); std::mt19937 rng(seed); int n = 0; double lo = 9, hi = 0;
    w.Act(w.enemy, 0, 0); w.Both([&](Frame& f) { f.Add(PR, w.shot); });
    for (int round = 0; round < 6; ++round) for (const auto& info : kProjectiles) {
        if (info.healing || info.speedCm < 300) continue;
        const double v = info.speedCm / 100.0, ang = rng() % 628 / 100.0, dist = std::max(4.0, v * 0.7), g = info.gravityCm / 100.0; const double flight = dist / v;
        if (g * flight * flight > 60) continue;
        w.tick += 400; w.Tick(); const Vec h{double(rng() % 50), 3, double(rng() % 50)}; w.Pos(w.hero, h.x, h.y, h.z);
        Vec p{h.x + dist * std::sin(ang), h.y + 1, h.z + dist * std::cos(ang)}, vel{-v * std::sin(ang), g * flight / 2, -v * std::cos(ang)}; double t = 0, pressed = -1, hit = -1; int presses = 0;
        const bool moving = round % 2; w.realMove = moving ? 0xFF2D : 0;
        for (; t < flight + 0.4; t += w.dt) {
            w.Both([&](Frame& f) { auto* q = f.Of(PR, w.shot.index); W(q, 0x238, hit < 0 ? 1 : 3); W(q, 0x88, 2); W(q, 0x1C8, info.guid); W(q, 0x140, FP(p.x)); W(q, 0x148, FP(p.y)); W(q, 0x150, FP(p.z)); W(q, 0x158, FP(vel.x)); W(q, 0x160, FP(vel.y)); W(q, 0x168, FP(vel.z)); });
            Assist::Event e; w.assist.Step(w.mem, w.ctx, &e); w.Tick(); CHECK(!w.ParryPressed());
            if (w.DodgePressed()) { ++presses; if (pressed < 0) pressed = t + w.dt; const uint32_t m = R<uint32_t>(w.In(w.pred), 0x15C); CHECK(moving ? m == 0xFF2D : (m >> 8) == 0xFF && (m & 0xFF)); }
            if (hit < 0 && Flat(p.x - h.x, p.z - h.z) <= info.radiusCm / 100.0 + kHeroRadius) hit = t;
            vel.y -= g * w.dt; p.x += vel.x * w.dt; p.y += vel.y * w.dt; p.z += vel.z * w.dt;
        }
        if (presses != 1 || hit < 0 || hit - pressed < 0.117 || hit - pressed > 0.333) std::printf("  %lld v=%.1f g=%.1f r=%d blast=%d dist=%.1f presses=%d hit=%.2f pressed=%.2f\n", (long long)info.guid, v, g, info.radiusCm, info.blastCm, dist, presses, hit, pressed);
        if (hit >= 0) { lo = std::min(lo, hit - pressed); hi = std::max(hi, hit - pressed);  } ++n;
    }
    // 自己的、治疗的、没出手的、打队友的投射物都不躲
    const bool heals = std::any_of(std::begin(kProjectiles), std::end(kProjectiles), [](auto& i) { return i.healing; });
    for (int k = 0; k < 4; ++k) {
        if (k == 1 && !heals) continue;
        w.tick += 400; w.Tick(); w.Pos(w.hero, 0, 0, 0); w.Both([&](Frame& f) { auto* q = f.Of(PR, w.shot.index); std::memset(q, 0, 576); W(q, 0x238, k == 2 ? 0 : 1); W(q, 0x88, k == 0 ? 9 : 2); W(q, 0x220, k == 3 ? 1 : 0); W(q, 0x140, FP(-3)); W(q, 0x148, FP(1)); W(q, 0x158, FP(20));
            if (k == 1) for (auto& i : kProjectiles) if (i.healing) W(q, 0x1C8, i.guid); });
        for (int i = 0; i < 30; ++i) { w.assist.Step(w.mem, w.ctx); w.Tick(); CHECK(!w.DodgePressed()); }
    }
    std::printf("PASS %d projectile flights at %.0f ticks/s: one roll each, hit lands %.2f-%.2fs after the press\n", n, hz, lo, hi);
}

void Together() {
    World w(60); const Swing* s = nullptr; for (auto& k : kSwings) if (k.startMs > 700 && k.startMs < 900 && k.endMs - k.startMs > 100 && k.endMs - k.startMs < 300) { const auto [lo, hi] = RowsOf(kSwings, k.action); if (hi - lo != 1) continue; for (int i = 0; i < k.count; ++i) { const auto& q = kSwingSamples[k.first + i]; if (std::abs(q.fx) < 4 && q.fz > 18) s = &k; } if (s) break; }
    CHECK(s); w.Both([&](Frame& f) { f.Add(PR, w.shot); }); const double at = s->startMs / 1000.0;
    auto run = [&](bool parry, bool dodge, bool arrow, bool swing, double arrowAt) {
        w.ctx.parry = parry; w.ctx.dodge = dodge; w.Both([&](Frame& f) { std::memset(f.Of(PR, w.shot.index), 0, 576); }); w.Act(w.enemy, 0, 0); w.Rest(); w.Pos(w.hero, 0, 0, 0); w.Pos(w.enemy, 0, 0, 1.6, 3.14159); int dodged = 0, both = 0;
        for (double t = 0; t < 1.6; t += w.dt) {
            w.Act(w.enemy, swing ? s->action : 0, t);
            w.Both([&](Frame& f) { auto* q = f.Of(PR, w.shot.index); std::memset(q, 0, 576); W(q, 0x238, arrow ? 1 : 0); W(q, 0x88, 2); W(q, 0x140, FP(-20 * (arrowAt - t))); W(q, 0x148, FP(1)); W(q, 0x158, FP(20)); });
            w.assist.Step(w.mem, w.ctx); w.Tick(); dodged += w.DodgePressed(); both += w.DodgePressed() && w.ParryPressed();
        }
        CHECK(!both); return std::pair{w.presses, dodged};
    };
    using P = std::pair<int, int>;
    CHECK(run(true, true, false, true, 0) == P(1, 0));        // 只有近战：只弹反，按一次
    CHECK(run(true, true, true, false, 1) == P(0, 1));        // 只有箭：只闪避
    CHECK(run(false, true, true, true, at + 0.1) == P(0, 1)); // 只开闪避，近战不触发
    CHECK(run(false, true, false, true, 0) == P(0, 0));
    CHECK(run(true, false, true, true, at + 0.1) == P(1, 0)); // 只开弹反，箭不触发
    CHECK(run(true, false, true, false, 1) == P(0, 0));
    CHECK(run(true, true, true, true, 0.35) == P(1, 1));      // 先箭后刀：先闪避再弹反
    CHECK(run(true, true, true, true, at + 0.1).second == 1); // 同时到：闪避一定按
    // 目标不是主角、主角死亡：都不动
    w.Both([&](Frame& f) { W(f.Of(AI, 30), 0x10, w.enemy); }); CHECK(run(true, true, false, true, 0) == P(0, 0));
    w.Both([&](Frame& f) { W(f.Of(A, w.enemy.index), 0x220, w.hero); }); CHECK(run(true, true, false, true, 0) == P(1, 0));
    w.Both([&](Frame& f) { W(f.Of(HP, w.hero.index), 0, int64_t{0}); }); CHECK(run(true, true, true, true, 1) == P(0, 0));
    w.Both([&](Frame& f) { W(f.Of(HP, w.hero.index), 0, FP(50)); });
    // 读不到控制器也能工作（用两套时间的共同部分）
    w.Both([&](Frame& f) { W(f.Of(PC, w.ctl.index), 0x1E8, w.enemy); }); CHECK(run(true, true, false, true, 0) == P(1, 0)); w.Both([&](Frame& f) { W(f.Of(PC, w.ctl.index), 0x1E8, w.hero); });
    // 关闭后立刻停：已经排好的那一次也不按
    w.assist.Reset(); w.Rest(); w.box.parry.tick = w.tick + 1; CHECK(Assist::Release(w.mem, w.ctx.mailbox)); w.Tick(); CHECK(!w.presses);
    // 联机（不止一个玩家）立刻不工作
    w.assist.Reset(); w.Both([&](Frame& f) { Put<uint32_t>(f.f, 0x354, 3); }); CHECK(!w.assist.Step(w.mem, w.ctx)); w.Both([&](Frame& f) { Put<uint32_t>(f.f, 0x354, 1); });
    std::puts("PASS switches are independent and cooperate; other targets, dead hero, off and co-op");
}

void Guards() {
    World w(60); auto snap = [&] { auto v = w.pred.globals; for (auto& c : w.pred.comps) for (auto& b : c.blocks) v.insert(v.end(), b.begin(), b.end()); return v; };
    auto arm = [&] { w.box = {}; w.box.header = {1, 1}; w.box.hero = w.hero; w.box.parry = {w.tick, 0}; w.box.dodge = {w.tick, 0xFF10}; w.box.face = {77, w.tick + 3}; w.box.compTransform = TR; Put(w.pred.f, 0x28, w.tick); std::memset(w.In(w.pred), 0, 0x198); W(w.pred.Of(TR, w.hero.index), 0x14, 0); };
    arm(); w.stub(&w.box, w.pred.f.data()); CHECK(w.ParryPressed() && w.DodgePressed() && w.Yaw() == 77 && w.box.parryTicks == 1 && w.box.dodgeTicks == 1); for (auto& c : w.pred.comps) CHECK((c.changed != 0) == (c.id == TR));
    auto still = [&](auto change, auto undo) { arm(); change(); const auto b = snap(); w.stub(&w.box, w.pred.f.data()); CHECK(b == snap()); undo(); };
    auto field = [&](std::vector<uint8_t>& v, size_t off, auto bad) { const auto old = Get<decltype(bad)>(v, off); still([&] { Put(v, off, bad); }, [&] { Put(v, off, old); }); };
    still([&] { w.box.header.enabled = 0; }, [] {}); still([&] { w.box.header.playerRef = 0; }, [] {}); still([&] { w.box.header.playerRef = 5; }, [] {});
    still([&] { w.box.hero.version++; }, [] {}); still([&] { w.box.hero.index = 500; }, [] {}); still([&] { w.box.hero = {}; }, [] {});
    still([&] { w.box.parry = {w.tick + 1, 0}; w.box.dodge = {w.tick + 1, 1}; w.box.face.to = w.tick - 1; }, [] {});
    still([&] { w.box.parry = {w.tick - 1, 0}; w.box.dodge = {w.tick - 3, 1}; w.box.face.to = w.tick + 5000; }, [] {});
    field(w.pred.f, 0x94, 0); field(w.pred.f, 0x94, -1); field(w.pred.f, 0xA0, uint64_t{0}); field(w.pred.f, 0x368, uint64_t{0});
    // 朝向组件的任何一处对不上都不写朝向（按键照常）
    auto yaw = [&](std::vector<uint8_t>& v, size_t off, auto bad) { arm(); const auto old = Get<decltype(bad)>(v, off); Put(v, off, bad); w.stub(&w.box, w.pred.f.data()); CHECK(w.ParryPressed() && w.Yaw() == 0); Put(v, off, old); };
    const size_t s = TR * 0x60; yaw(w.pred.f, 0xD0, 5); yaw(w.pred.f, 0xBC, 17u); yaw(w.pred.f, 0xB0, uint64_t{0}); yaw(w.pred.f, 0xC8, uint64_t{0}); yaw(w.pred.masks, 5 * 8, uint64_t{0});
    yaw(w.pred.sets, s, 8); yaw(w.pred.sets, s + 4, 36); yaw(w.pred.sets, s + 8, 1); yaw(w.pred.sets, s + 0xC, 0); yaw(w.pred.sets, s + 0x10, 100); yaw(w.pred.sets, s + 0x14, 8); yaw(w.pred.sets, s + 0x18, uint64_t{0});
    yaw(w.pred.sets, s + 0x38, uint64_t{0}); yaw(w.pred.sets, s + 0x40, 0); yaw(w.pred.sets, s + 0x50, 0);
    arm(); W(w.pred.Of(TR, w.hero.index), 0x1C, 1); w.stub(&w.box, w.pred.f.data()); CHECK(w.Yaw() == 0); W(w.pred.Of(TR, w.hero.index), 0x1C, 0);
    // 修改器这一侧：结构对不上就不判断
    auto refuse = [&](std::vector<uint8_t>& v, size_t off, auto bad) { const auto old = Get<decltype(bad)>(v, off); Put(v, off, bad); w.assist.Reset(); CHECK(!w.assist.Step(w.mem, w.ctx)); Put(v, off, old); };
    w.assist.Reset(); CHECK(w.assist.Step(w.mem, w.ctx));
    refuse(w.pred.f, 0x18, uint8_t{1}); refuse(w.pred.f, 0x94, 0); refuse(w.pred.f, 0xA0, uint64_t{0}); refuse(w.pred.globals, 0x10, int64_t{0}); refuse(w.pred.sets, A * 0x60 + 4, 800); refuse(w.pred.sets, HP * 0x60 + 0x50, 0); refuse(w.container, 0x18, uint64_t{0}); refuse(w.pred.info, 5 * 16 + 4, 3);
    // 开销
    w.mem.reads = w.mem.bytes = 0; LARGE_INTEGER a, b, f; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); for (int i = 0; i < 1000; ++i) w.assist.Step(w.mem, w.ctx); QueryPerformanceCounter(&b);
    std::printf("PASS stub and reader refuse every changed layout; one check = %zu reads, %.1f KB, %.0f us\n", w.mem.reads / 1000, w.mem.bytes / 1024.0 / 1000, (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart);
}

int main() {
    std::printf("stub %zu bytes\n", size_t(NrfwCombatUpdateEnd - NrfwCombatUpdate));
    Pure(); Guards(); Together(); Unparryable();
    const char* only = std::getenv("HZ"); for (double hz : {60.0, 30.0}) { if (only && std::atof(only) != hz) continue; for (bool procedural : {true, false}) for (int mode = 0; mode < 3; ++mode) Swings(hz, procedural, 1, mode, 7); Swings(hz, true, 2, 1, 7); for (int mode = 0; mode < 3; ++mode) Swings(hz, true, 1, mode, 7, true); Shots(hz, 11); }
    CHECK(!low); std::puts("ALL PASS"); return 0;
}
