// 不息伴侣新增（非官方，2026-12-30）：近战自动弹反、远程自动闪避。
// Added by the unofficial Wicked Companion edition. Same license as the trainer: 100% free, see LICENSE and NOTICE.
//
// 分工：
//   - 这个文件在修改器里运行，只读游戏内存，判断“多久以后会被打中”，算出要在第几帧按弹反、第几帧按闪避。
//   - combat_assist.S 在游戏模拟里运行，按帧号写本地玩家的输入。写的都是一帧就作废的数据。
// 近战只触发弹反，远程（投射物）只触发闪避；两个开关互不依赖，同一时刻只按一个，闪避优先。
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

namespace nrfw::combat_assist {

// ---- 游戏数据 ----------------------------------------------------------------
struct Strike { int64_t action; uint16_t startMs, endMs, reachCm; };
struct Shot { int64_t action; uint16_t releaseMs, speedCm; };
struct ProjectileInfo { int64_t guid; uint16_t speedCm, radiusCm, blastCm, gravityCm; uint8_t healing; };
// 能弹反的近战攻击：每一招的武器在判定期间扫过的位置
struct Swing { int64_t action; uint16_t startMs, endMs; uint32_t first; uint16_t count; };
struct SwingSample { int8_t nx, nz, fx, fz, radius; };
#include "combat_data.inc"
#include "parry_data.inc"

inline const ProjectileInfo* FindProjectile(int64_t guid) {
    const auto it = std::lower_bound(std::begin(kProjectiles), std::end(kProjectiles), guid,
                                     [](const ProjectileInfo& p, int64_t g) { return p.guid < g; });
    return it != std::end(kProjectiles) && it->guid == guid ? &*it : nullptr;
}
template <class T, size_t N>
std::pair<const T*, const T*> RowsOf(const T (&rows)[N], int64_t action) {
    const T* lo = std::lower_bound(rows, rows + N, action, [](const T& r, int64_t g) { return r.action < g; });
    const T* hi = lo;
    while (hi != rows + N && hi->action == action) ++hi;
    return {lo, hi};
}
inline bool IsDodgeAction(int64_t action) {
    return action != 0 && std::find(std::begin(kDodgeActions), std::end(kDodgeActions), action) != std::end(kDodgeActions);
}

// 主角各种武器的弹反动作（和修改器“弹反窗口”用的是同一组编号）
inline constexpr int64_t kParryActions[] = {
    892619491985787317LL, 1005934511851352315LL, 1918842452171573627LL, 1956619381356224791LL, 2429117898545971080LL, 2460775646520287535LL,
    2462412253510092238LL, 3045711165214716607LL, 3170660010771199391LL, 3287772362593057235LL, 3557510381876495013LL, 4402750680365504350LL};
inline bool IsParryAction(int64_t action) { return action != 0 && std::find(std::begin(kParryActions), std::end(kParryActions), action) != std::end(kParryActions); }

// ---- 判断（纯计算，单元测试直接调用） ---------------------------------------------
struct Vec { double x = 0, y = 0, z = 0; };
inline double Flat(double x, double z) { return std::sqrt(x * x + z * z); }

inline constexpr double kMaxHeightGap = 4.0;
inline constexpr double kParryLook = 0.45;       // 提前多久开始算这一招什么时候碰到主角
inline constexpr double kParryLength = 0.8;       // 弹反动作全长
inline constexpr double kParryCover = 0.50;       // 必定弹反时，一个弹反动作能管多久（最短的动作 0.55 秒）
inline constexpr double kAnswerFor = 0.25;        // 被打中后，最多用多久补上弹反动作
inline constexpr double kParryRest = 0.20;       // 按过一次以后，这段时间不再按（游戏自己的冷却是 0.175 秒）
inline constexpr double kSwingMargin = 0.15;     // 按真实体积碰不到、但只差这么一点时，也当作会碰到
inline constexpr double kBodyRadius = 0.40;      // 主角的真实半径
inline constexpr double kMaxTurn = 0.7;          // 攻击者命中前还会转身瞄准主角：最多按 40 度算
inline constexpr double kDodgeLead = 0.30;     // 翻滚 0.117 秒后开始无敌，到 0.5 秒结束
inline constexpr double kDodgeCooldown = 0.50;
inline constexpr double kDodgeNoParry = 0.40;  // 闪避开始后这段时间不按弹反
inline constexpr double kHeroRadius = 0.5;
inline constexpr double kHitMargin = 0.35;
inline constexpr double kHeroBelow = 0.6, kHeroAbove = 2.4;
inline constexpr double kMaxShotFlight = 0.20; // 近处的快箭：离手到命中不足这个时间才按动作预判
inline constexpr double kDefaultShotSpeed = 30.0;

struct Attack {            // 正在挥动、目标是主角的近战攻击者
    int64_t action = 0;
    double time = 0, speed = 1;
    Vec pos, vel;
    bool hasYaw = false;
    double yaw = 0;
};
// 弹反生效的时间：按下以后 start 到 end 秒之间被打中就算弹反。
struct ParryWindow {
    double start = 0.100, end = 0.158;
    // 瞄准窗口中间。窗口被拉宽时不用等太久，留出余量即可。
    double Aim() const { return start + std::min((end - start) / 2, 0.10); }
};
// 游戏有两套时间：按操作手感统一的一套，和每种武器动作自带的一套（盾更宽，取共同部分）。
// mult 是“弹反窗口”滑块的倍数，只拉长结束时间。
inline ParryWindow WindowOf(bool procedural, double mult) {
    ParryWindow w = procedural ? ParryWindow{0.042, 0.158} : ParryWindow{0.100, 0.217};
    if (mult > 1 && mult <= 3) w.end = w.start + (w.end - w.start) * mult;
    return w;
}
struct Shooter {           // 正在瞄准主角、还没出手的远程攻击者
    int64_t action = 0;
    double time = 0, speed = 1;
    Vec pos;
    bool hasYaw = false;
    double yaw = 0;
};
struct Projectile {
    Vec pos, vel;
    double gravity = 0, radius = 0, blast = 0;
    bool homing = false;   // 会追踪主角
};

inline double ToSegment(double px, double pz, double ax, double az, double bx, double bz) {
    const double dx = bx - ax, dz = bz - az, len = dx * dx + dz * dz;
    const double k = len > 1e-9 ? std::clamp(((px - ax) * dx + (pz - az) * dz) / len, 0.0, 1.0) : 0;
    return Flat(px - ax - dx * k, pz - az - dz * k);
}

// 近战：武器几秒后碰到主角。只返回不早于 earliest 的（更早的已经来不及弹反）；碰不到返回负数。
inline double SwingIn(const Attack& a, const Vec& hero, const Vec& heroVel, double earliest) {
    if (std::abs(a.pos.y - hero.y) > kMaxHeightGap) return -1;
    const double speed = a.speed > 0.05 && a.speed < 20 ? a.speed : 1.0;
    const double aim = std::atan2(hero.x - a.pos.x, hero.z - a.pos.z);
    double turn = a.hasYaw ? std::remainder(aim - a.yaw, 2 * 3.14159265358979323846) : 0;
    double best = -1;
    const auto [lo, hi] = RowsOf(kSwings, a.action);
    for (auto r = lo; r != hi; ++r) {
        const double begin = r->startMs / 1000.0, end = r->endMs / 1000.0;
        if ((begin - a.time) / speed > kParryLook || a.time > end) continue;
        const SwingSample* s = kSwingSamples + r->first;
        // 先用现在的朝向和真实体积算；碰不到时放宽一点；再碰不到，假设攻击者会继续转向主角。
        for (int pass = 0; pass < 3; ++pass) {
            const double body = kBodyRadius + (pass == 1 ? kSwingMargin : 0);
            if (pass == 2 && (!a.hasYaw || std::abs(turn) < 0.05 || begin <= a.time)) break;
            const double yaw = !a.hasYaw ? aim : a.yaw + (pass == 2 ? std::clamp(turn, -kMaxTurn, kMaxTurn) : 0);
            const double sn = std::sin(yaw), cs = std::cos(yaw);
            double hit = -1;
            // 相邻两个样本之间再分 4 份，快速横扫也不会从主角身上跳过去。
            const int steps = (r->count - 1) * 4;
            for (int i = 0; i <= steps && hit < 0; ++i) {
                const double when = begin + (end - begin) * i / steps, in = (when - a.time) / speed;
                if (in < 0) continue;
                if (in > kParryLook) break;
                const SwingSample &p = s[i / 4], &q = s[std::min(i / 4 + 1, r->count - 1)];
                const double f = (i % 4) / 4.0;
                auto mix = [&](int8_t x, int8_t y) { return (x + (y - x) * f) / 10.0; };
                // 攻击者前冲按现在的速度估计，最多算 0.15 秒。
                const double ahead = std::min(in, 0.15);
                const double dx = hero.x + heroVel.x * ahead - a.pos.x - a.vel.x * ahead, dz = hero.z + heroVel.z * ahead - a.pos.z - a.vel.z * ahead;
                const double lx = dx * cs - dz * sn, lz = dx * sn + dz * cs;
                if (ToSegment(lx, lz, mix(p.nx, q.nx), mix(p.nz, q.nz), mix(p.fx, q.fx), mix(p.fz, q.fz)) <=
                    mix(p.radius, q.radius) + body) hit = in;
            }
            if (hit < 0) continue;
            if (hit >= earliest && (best < 0 || hit < best)) best = hit;
            break; // 太早的那一下来不及了，不用另一种朝向再算
        }
    }
    return best;
}

// 投射物：几秒后碰到主角；kDodgeLead 之内碰不到返回负数。主角按当前速度移动。
inline double ProjectileIn(const Projectile& p, const Vec& hero, const Vec& heroVel) {
    const double speed = std::sqrt(p.vel.x * p.vel.x + p.vel.y * p.vel.y + p.vel.z * p.vel.z);
    if (!(speed > 0.5) || speed > 400) return -1;
    if (p.homing) {
        const double dx = hero.x - p.pos.x, dy = hero.y + 1 - p.pos.y, dz = hero.z - p.pos.z;
        const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d > 0.01 && (dx * p.vel.x + dy * p.vel.y + dz * p.vel.z) / (d * speed) > 0.7) {
            const double t = std::max(0.0, d - p.radius - kHeroRadius) / speed;
            if (t <= kDodgeLead) return t;
        }
    }
    const double margin = std::min(kHitMargin, speed * 0.03); // 慢的投射物不提前太多，免得无敌时间用完
    Vec pos = p.pos, vel = p.vel, h = hero;
    // 步长不超过 0.2 米，快箭也不会从主角身上跳过去。
    const double step = std::min(0.01, 0.2 / speed);
    for (double t = 0; t <= kDodgeLead; t += step) {
        const double flat = Flat(pos.x - h.x, pos.z - h.z), dy = pos.y - h.y;
        if (dy > -kHeroBelow - p.radius && dy < kHeroAbove + p.radius && flat <= p.radius + kHeroRadius + margin) return t;
        // 会爆炸的落到主角脚下的高度就算落地。
        if (p.blast > 0 && vel.y < 0 && dy <= 0.1 && dy > -1.5 && flat <= p.blast + kHeroRadius) return t;
        vel.y -= p.gravity * step;
        pos.x += vel.x * step; pos.y += vel.y * step; pos.z += vel.z * step;
        h.x += heroVel.x * step; h.z += heroVel.z * step;
    }
    return -1;
}

// 还没离手的近距离射击：几秒后命中；不需要预判时返回负数。
inline double ShotIn(const Shooter& s, const Vec& hero) {
    const double dx = hero.x - s.pos.x, dz = hero.z - s.pos.z, dist = Flat(dx, dz);
    if (std::abs(s.pos.y - hero.y) > 8) return -1;
    if (s.hasYaw && dist > 1 && std::cos(std::atan2(dx, dz) - s.yaw) < 0.7) return -1;
    const double rate = s.speed > 0.05 && s.speed < 20 ? s.speed : 1.0;
    double best = -1;
    const auto [lo, hi] = RowsOf(kShots, s.action);
    for (auto r = lo; r != hi; ++r) {
        const double left = (r->releaseMs / 1000.0 - s.time) / rate;
        const double flight = std::max(0.0, dist - kHeroRadius) / (r->speedCm ? r->speedCm / 100.0 : kDefaultShotSpeed);
        if (left < 0 || flight > kMaxShotFlight || left + flight > kDodgeLead) continue;
        if (best < 0 || left + flight < best) best = left + flight;
    }
    return best;
}

// 世界方向 -> 游戏的移动输入（2 度一格，255 为推满）。
inline uint32_t EncodeDirection(double dx, double dz) {
    double deg = std::atan2(-dx, dz) * 180.0 / 3.14159265358979323846;
    if (deg < 0) deg += 360;
    return 0xFF00u | static_cast<uint32_t>(static_cast<int>(std::lround(deg / 2)) % 180 + 1);
}
inline int32_t EncodeYaw(double dx, double dz) { return static_cast<int32_t>(std::lround(std::atan2(dx, dz) * 65536.0)); }

// 主角刚走过的地方一定能站人，翻滚优先朝那里去，避免滚下悬崖。
class Trail {
public:
    void Add(const Vec& p) {
        if (!points_.empty()) {
            const auto& b = points_.back();
            const double d = Flat(p.x - b.x, p.z - b.z);
            if (d < 0.3) return;
            if (d > 6) points_.clear(); // 传送
        }
        points_.push_back(p);
        if (points_.size() > 80) points_.pop_front();
    }
    void Clear() { points_.clear(); }
    // 返回朝向（未归一化）。没有合适的点时垂直于弹道。
    Vec Pick(const Vec& hero, const Vec& threatDir) const {
        const double tl = Flat(threatDir.x, threatDir.z);
        Vec best{}; double score = -1;
        for (const auto& p : points_) {
            const double dx = p.x - hero.x, dz = p.z - hero.z, d = Flat(dx, dz);
            if (d < 2 || d > 5 || std::abs(p.y - hero.y) > 0.8) continue;
            const double side = tl > 0.01 ? std::abs(dx * threatDir.z - dz * threatDir.x) / (d * tl) : 1;
            if (side > score) { score = side; best = {dx, 0, dz}; }
        }
        if (score >= 0) return best;
        return tl > 0.01 ? Vec{threatDir.z, 0, -threatDir.x} : Vec{1, 0, 0};
    }
private:
    std::deque<Vec> points_;
};

// ---- 信箱（和 combat_assist.S 的偏移一致） ----------------------------------------
struct EntityId {
    int32_t index = 0, version = 0;
    bool operator==(const EntityId&) const = default;
    bool Live() const { return index >= 0 && version < 0; }
};
struct Header { uint32_t enabled = 0; int32_t playerRef = 0; };
struct Parry { int32_t tick = 0; uint32_t reserved = 0; };
struct Dodge { int32_t tick = 0; uint32_t direction = 0; };
struct Face { int32_t yaw = 0, to = 0; };
struct alignas(8) BridgeCombat {
    Header header;              // +0x00
    EntityId hero;              // +0x08
    Parry parry;                // +0x10
    Dodge dodge;                // +0x18
    Face face;                  // +0x20
    int32_t compTransform;      // +0x28
    uint32_t reserved;          // +0x2C
    uint32_t parryTicks;        // +0x30 诊断：桩里实际写了多少次
    uint32_t dodgeTicks;        // +0x34
};
static_assert(sizeof(Header) == 8 && sizeof(Parry) == 8 && sizeof(Dodge) == 8 && sizeof(Face) == 8);
static_assert(offsetof(BridgeCombat, hero) == 0x08 && offsetof(BridgeCombat, parry) == 0x10 &&
              offsetof(BridgeCombat, dodge) == 0x18 && offsetof(BridgeCombat, face) == 0x20 &&
              offsetof(BridgeCombat, compTransform) == 0x28 && offsetof(BridgeCombat, parryTicks) == 0x30 &&
              offsetof(BridgeCombat, dodgeTicks) == 0x34 && sizeof(BridgeCombat) == 0x38);

// ---- 读游戏 ------------------------------------------------------------------
struct Memory {
    virtual ~Memory() = default;
    virtual bool Read(uintptr_t address, void* out, size_t size) const = 0;
    virtual bool Write(uintptr_t address, const void* data, size_t size) const = 0;
    template <class T> bool Get(uintptr_t a, T& v) const { return Read(a, &v, sizeof v); }
    template <class T> bool Put(uintptr_t a, const T& v) const { return Write(a, &v, sizeof v); }
    bool Ptr(uintptr_t a, uintptr_t& v) const {
        uint64_t t = 0;
        if (!Get(a, t) || t < 0x10000 || t >= 0x7FFFFFFFFFFFull) return false;
        v = static_cast<uintptr_t>(t); return true;
    }
};

struct Components {
    int32_t action = -1, ai = -1, projectile = -1, transform = -1, controller = -1, health = -1;
    bool Valid() const { return action > 0 && ai > 0 && projectile > 0 && transform > 0 && controller > 0 && health > 0; }
    bool operator==(const Components&) const = default;
};

struct Context {
    uintptr_t game = 0;       // QuantumGame*
    uintptr_t mailbox = 0;    // 远程 BridgeCombat 地址
    EntityId hero;
    int32_t playerRef = 0;
    Components ids;
    bool parry = false, dodge = false;
    double parryWindow = 1;   // “弹反窗口”滑块的倍数
    bool guard = false;       // 站着也必定弹反（parry_guard.hpp）。按键只是为了做出弹反动作
    bool Active() const { return game && mailbox && hero.Live() && playerRef >= 1 && playerRef <= 4 && ids.Valid() && (parry || dodge); }
};

inline constexpr int32_t kActionStride = 792, kAiStride = 144, kProjectileStride = 576, kTransformStride = 32, kControllerStride = 600;

class Assist {
public:
    struct Event { enum Kind { None, Parry, DodgeProjectile, DodgeShot } kind = None; int64_t id = 0; double in = 0, distance = 0; };

    // 判断一次。返回 false 表示这次读不到（正在切换场景等），什么都不写。
    bool Step(const Memory& m, const Context& c, Event* event = nullptr) {
        if (event) *event = {};
        if (!c.Active()) return false;
        if (c.mailbox != ctx_.mailbox || c.game != ctx_.game || !(c.hero == ctx_.hero)) Reset();
        ctx_ = c;
        if (!Open(m)) return false;
        if (tick_ < lastTick_ - 120) Reset();            // 换了一局，帧号从头开始
        const int32_t now = std::max(tick_, lastTick_);  // 预测帧回滚时帧号会短暂变小

        Vec hero;
        int64_t hp = 0;
        if (!Position(m, c.hero, hero, nullptr) || !Field(m, c.ids.health, 0, c.hero, 0, hp)) return false;
        if (hp <= 0) { lastTick_ = now; return true; }
        hp_ = hp;
        if (now > lastTick_) {
            Vec v{};
            const double dt = (now - lastTick_) * dt_;
            if (lastTick_ > 0 && dt < 0.5) {
                v = {(hero.x - lastPos_.x) / dt, 0, (hero.z - lastPos_.z) / dt};
                if (Flat(v.x, v.z) > 15) v = {};
            }
            vel_ = v; lastPos_ = hero; lastTick_ = now;
            trail_.Add(hero);
        }
        if (!ReadActions(m)) return false;
        if (!Publish(m)) return false;

        const double sinceDodge = dodgeTick_ > 0 ? (now - dodgeTick_) * dt_ : 99;
        if (c.dodge && sinceDodge > kDodgeCooldown && !(IsDodgeAction(heroAction_) && heroTime_ < 0.45)) TryDodge(m, now, hero, event);
        if (c.parry) TryParry(m, now, hero, event);
        return true;
    }

    // 关闭：立刻让游戏里的那一段停下。
    static bool Release(const Memory& m, uintptr_t mailbox) { return m.Put(mailbox, Header{}); }

    void Reset() {
        trail_.Clear(); vel_ = {}; lastPos_ = {}; lastTick_ = 0; dodgeTick_ = 0; parryTick_ = 0; motion_.clear();
        answerUntil_ = 0; cooldown_ = 0; lastHp_ = 0;
        published_ = false;
    }

private:
    struct Set { bool tried = false, ok = false; int32_t stride = 0, cap = 0, off = 0, count = 0; uintptr_t lookup = 0; std::vector<uint64_t> blocks; };
    struct Actor { EntityId id; int64_t base = 0, action = 0; double time = 0, speed = 1; EntityId target; };
    struct Track { EntityId id; int32_t tick = 0, last = 0; Vec pos, vel; };

    bool Open(const Memory& m) {
        uintptr_t container = 0, globals = 0;
        uint8_t head[0x40]{}, verified = 1;
        uint32_t players = 0;
        int64_t dt = 0;
        if (!m.Ptr(ctx_.game + 0x10, container) || !m.Ptr(container + 0x18, frame_) ||
            !m.Get(frame_ + 0x18, verified) || verified != 0 || !m.Get(frame_ + 0x28, tick_) || tick_ <= 2 ||
            !m.Get(frame_ + 0x354, players) || players != 1u << (ctx_.playerRef - 1) ||
            !m.Read(frame_ + 0x94, head, sizeof head) || !m.Ptr(frame_ + 0x368, globals) || !m.Get(globals + 0x10, dt)) return false;
        auto at = [&](size_t off, auto& v) { std::memcpy(&v, head + (off - 0x94), sizeof v); };
        at(0x94, capacity_); at(0xA0, info_); at(0xB0, masks_); at(0xBC, shift_); at(0xC8, sparse_); at(0xD0, sets_);
        dt_ = dt / 65536.0;
        if (!(dt_ > 0.004 && dt_ < 0.11)) return false;
        input_ = globals + 0x2B0 + size_t(ctx_.playerRef - 1) * 0x198;
        for (auto& s : cache_) s.tried = false;
        int32_t version = 0;
        return capacity_ > 0 && capacity_ <= 65535 && shift_ <= 16 && sets_ > 0 && sets_ <= 4096 && info_ > 0xFFFF && masks_ > 0xFFFF &&
               sparse_ > 0xFFFF && ctx_.hero.index < capacity_ && m.Get(info_ + size_t(ctx_.hero.index) * 16 + 4, version) &&
               version == ctx_.hero.version;
    }

    // 组件编号 -> 稀疏集。同一次判断里只读一次。
    const Set* Load(const Memory& m, int32_t id, int32_t stride) {
        Set& s = cache_[static_cast<size_t>(id == ctx_.ids.action ? 0 : id == ctx_.ids.ai ? 1 : id == ctx_.ids.projectile ? 2 :
                                            id == ctx_.ids.transform ? 3 : id == ctx_.ids.controller ? 4 : 5)];
        if (s.tried) return s.ok ? &s : nullptr;
        s.tried = true; s.ok = false;
        if (id <= 0 || id >= sets_) return nullptr;
        uint8_t raw[0x60];
        if (!m.Read(sparse_ + size_t(id) * 0x60, raw, sizeof raw)) return nullptr;
        auto at = [&](size_t off, auto& v) { std::memcpy(&v, raw + off, sizeof v); };
        int32_t comp = 0, flags = 0, size = 0, blocks = 0; uint64_t lookup = 0, array = 0;
        at(0, comp); at(4, s.stride); at(8, flags); at(0x0C, s.cap); at(0x10, size); at(0x14, s.off); at(0x18, lookup); at(0x38, array); at(0x40, blocks); at(0x50, s.count);
        if (comp != id || (flags & 1) || (stride ? s.stride != stride : s.stride < 8) || s.cap <= 0 || s.cap > 4096 || s.count < 0 || s.count > 65535 ||
            s.off < s.cap * 8 || int64_t(size) < s.off + int64_t(s.cap) * s.stride || blocks < 0 || blocks > 8192) return nullptr;
        s.blocks.clear();
        if (s.count > 0) {
            const int32_t used = (s.count + s.cap - 1) / s.cap;
            if (used > blocks || lookup < 0x10000 || array < 0x10000) return nullptr;
            s.blocks.resize(static_cast<size_t>(used));
            if (!m.Read(static_cast<uintptr_t>(array), s.blocks.data(), s.blocks.size() * 8)) return nullptr;
        }
        s.lookup = static_cast<uintptr_t>(lookup);
        s.ok = true;
        return &s;
    }

    uintptr_t Find(const Memory& m, const Set& s, EntityId e) const {
        uint16_t dense = 0xFFFF;
        if (!e.Live() || e.index >= capacity_ || s.count == 0 || !m.Get(s.lookup + size_t(e.index) * 2, dense) || dense >= s.count) return 0;
        const uint64_t block = s.blocks[size_t(dense / s.cap)];
        const size_t slot = size_t(dense % s.cap);
        EntityId owner;
        if (block < 0x10000 || !m.Get(static_cast<uintptr_t>(block) + slot * 8, owner) || !(owner == e)) return 0;
        return static_cast<uintptr_t>(block) + size_t(s.off) + slot * size_t(s.stride);
    }

    template <class T> bool Field(const Memory& m, int32_t id, int32_t stride, EntityId e, size_t off, T& v) {
        const Set* s = Load(m, id, stride);
        if (!s || off + sizeof v > size_t(s->stride)) return false;
        const uintptr_t a = Find(m, *s, e);
        return a && m.Get(a + off, v);
    }

    bool Position(const Memory& m, EntityId e, Vec& pos, Shooter* yaw) {
        std::array<int32_t, 8> t{};
        if (!Field(m, ctx_.ids.transform, kTransformStride, e, 0, t)) return false;
        pos = {t[0] / 65536.0, t[1] / 65536.0, t[2] / 65536.0};
        if (yaw) { yaw->hasYaw = !(t[7] & 1); yaw->yaw = t[5] / 65536.0; }
        return true;
    }

    // 逐块读一个组件的全部实体。fn(实体, 数据)
    template <class Fn> bool ForEach(const Memory& m, int32_t id, int32_t stride, Fn fn) {
        const Set* s = Load(m, id, stride);
        if (!s) return false;
        for (size_t b = 0; b < s->blocks.size(); ++b) {
            const int32_t n = std::min(s->cap, s->count - int32_t(b) * s->cap);
            buffer_.resize(size_t(s->off) + size_t(n) * size_t(s->stride));
            if (s->blocks[b] < 0x10000 || !m.Read(static_cast<uintptr_t>(s->blocks[b]), buffer_.data(), buffer_.size())) return false;
            for (int32_t i = 0; i < n; ++i) {
                EntityId e; std::memcpy(&e, buffer_.data() + size_t(i) * 8, 8);
                if (e.Live() && e.index < capacity_) fn(e, buffer_.data() + s->off + size_t(i) * size_t(s->stride));
            }
        }
        return true;
    }

    template <class T> static T At(const uint8_t* p, size_t off) { T v; std::memcpy(&v, p + off, sizeof v); return v; }
    static double Fp(int64_t v) { return static_cast<double>(v) / 65536.0; }
    static Vec Vec3(const uint8_t* p, size_t off) { return {Fp(At<int64_t>(p, off)), Fp(At<int64_t>(p, off + 8)), Fp(At<int64_t>(p, off + 16))}; }

    static bool Has(const auto& rows, int64_t action) { if (!action) return false; const auto [lo, hi] = RowsOf(rows, action); return lo != hi; }

    // 一遍读完所有动作，只留下正在做近战或远程攻击的，再确认目标是主角。
    bool ReadActions(const Memory& m) {
        actors_.clear(); heroAction_ = 0; heroTime_ = 0; heroParry_ = false;
        bool unsure = false;
        if (!ForEach(m, ctx_.ids.action, kActionStride, [&](EntityId e, const uint8_t* p) {
                const int64_t base = At<int64_t>(p, 0x298), action = At<int64_t>(p, 0x2A0);
                const double time = Fp(At<int64_t>(p, 0x250));
                if (e == ctx_.hero) { heroAction_ = IsDodgeAction(base) ? base : action; heroTime_ = time; heroParry_ = IsParryAction(base) || IsParryAction(action); return; }
                const bool upper = Has(kStrikes, action) || Has(kShots, action);
                if (!upper && !Has(kStrikes, base) && !Has(kShots, base)) return;
                Actor a{e, base, upper ? action : base, time, Fp(At<int64_t>(p, 0x238)), At<EntityId>(p, 0x220)};
                if (time < 0 || time > 120) return;
                unsure |= !(a.target == ctx_.hero);
                actors_.push_back(a);
            })) return false;
        if (unsure) {
            // 动作里没记目标时看 AI 正在追谁。
            hunters_.clear();
            if (!ForEach(m, ctx_.ids.ai, kAiStride, [&](EntityId e, const uint8_t* p) {
                    if (!(At<EntityId>(p, 0x10) == ctx_.hero)) return;
                    hunters_.push_back(e); hunters_.push_back(At<EntityId>(p, 0x20));
                })) return false;
            std::erase_if(actors_, [&](const Actor& a) {
                return !(a.target == ctx_.hero) && std::find(hunters_.begin(), hunters_.end(), a.id) == hunters_.end();
            });
        }
        return true;
    }

    bool Publish(const Memory& m) {
        if (published_) return true;
        // 先清空时间窗口，最后才打开。
        BridgeCombat b{};
        b.hero = ctx_.hero; b.compTransform = ctx_.ids.transform;
        if (!Release(m, ctx_.mailbox) || !m.Put(ctx_.mailbox, b) ||
            !m.Put(ctx_.mailbox, Header{1, ctx_.playerRef})) return false;
        published_ = true;
        return true;
    }

    void TryDodge(const Memory& m, int32_t now, const Vec& hero, Event* event) {
        double best = -1, distance = 0; Vec dir{}; int64_t id = 0; auto kind = Event::DodgeProjectile;
        ForEach(m, ctx_.ids.projectile, kProjectileStride, [&](EntityId, const uint8_t* p) {
            if (At<int32_t>(p, 0x238) != 1 || (At<int32_t>(p, 0x88) & 1) || At<int32_t>(p, 0x220) == 1) return;
            const int64_t guid = At<int64_t>(p, 0x1C8);
            const ProjectileInfo* info = FindProjectile(guid);
            if (info && info->healing) return;
            Projectile q;
            q.pos = Vec3(p, 0x140); q.vel = Vec3(p, 0x158);
            q.gravity = Fp(At<int64_t>(p, 0x1D8)) + (info ? info->gravityCm / 100.0 : 0);
            q.radius = info ? info->radiusCm / 100.0 : 0.2;
            q.blast = info ? info->blastCm / 100.0 : 0;
            q.homing = At<EntityId>(p, 0x1D0) == ctx_.hero && !p[0x23C];
            const double in = ProjectileIn(q, hero, vel_);
            if (in >= 0 && (best < 0 || in < best)) { best = in; dir = q.vel; id = guid; distance = Flat(q.pos.x - hero.x, q.pos.z - hero.z); kind = Event::DodgeProjectile; }
        });
        for (const auto& a : actors_) {
            // 同时带近战判定的动作不预判：近战永远不触发闪避，真放出投射物后再按投射物躲。
            if (!Has(kShots, a.action) || Has(kStrikes, a.action)) continue;
            Shooter s; s.action = a.action; s.time = a.time; s.speed = a.speed;
            if (!Position(m, a.id, s.pos, &s)) continue;
            const double in = ShotIn(s, hero);
            if (in >= 0 && (best < 0 || in < best)) { best = in; dir = {hero.x - s.pos.x, 0, hero.z - s.pos.z}; id = a.action; distance = Flat(dir.x, dir.z); kind = Event::DodgeShot; }
        }
        if (best < 0) return;
        // 玩家自己推着方向就照玩家的方向滚。
        uint32_t move = 0, direction = 0;
        if (!m.Get(input_ + 0x15C, move)) return;
        if (!((move & 0xFF) && ((move >> 8) & 0xFF) >= 64)) {
            const Vec to = trail_.Pick(hero, dir);
            direction = EncodeDirection(to.x, to.z);
        }
        const int32_t at = now + 2;
        // 排好还没按的弹反让给闪避。
        if (parryTick_ >= at) {
            if (!m.Put(ctx_.mailbox + offsetof(BridgeCombat, parry), Parry{})) return;
            parryTick_ = 0;
        }
        m.Put(ctx_.mailbox + offsetof(BridgeCombat, face), Face{});
        if (!m.Put(ctx_.mailbox + offsetof(BridgeCombat, dodge), Dodge{at, direction})) return;
        dodgeTick_ = at;
        if (event) *event = {kind, id, best, distance};
    }

    void TryParry(const Memory& m, int32_t now, const Vec& hero, Event* event) {
        if (dodgeTick_ > 0 && now < dodgeTick_ + static_cast<int32_t>(std::ceil(kDodgeNoParry / dt_))) return;
        if (IsDodgeAction(heroAction_) && heroTime_ < 0.45) return; // 玩家自己在翻滚
        // 现在用的是哪一套弹反时间。读不到就用两套的共同部分。
        ParryWindow w;
        double cooldown = 0;
        ForEach(m, ctx_.ids.controller, kControllerStride, [&](EntityId, const uint8_t* p) {
            if (!(At<EntityId>(p, 0x1E8) == ctx_.hero)) return;
            cooldown = Fp(At<int64_t>(p, 0x188));
            w = WindowOf((At<int32_t>(p, 0x1BC) & 0x10) != 0, ctx_.parryWindow);
        });
        // 主角每次被打中，游戏都会重设弹反冷却；冷却突然变长就是刚被打中。
        const bool struck = ctx_.guard && cooldown > cooldown_ + 1e-4 && hp_ >= lastHp_;
        cooldown_ = cooldown; lastHp_ = hp_;
        if (ctx_.guard && Answer(m, now, hero, struck, event)) return;
        const int32_t soonest = 2;
        // 必定弹反时动作全程有效，再晚按也来得及做出动作。
        const double earliest = ctx_.guard ? 0 : soonest * dt_ + w.start + dt_ / 2;
        double best = -1, distance = 0; int64_t id = 0; EntityId foe;
        for (const auto& a : actors_) {
            if (!Has(kSwings, a.action)) continue;
            Shooter at;
            if (!Position(m, a.id, at.pos, &at)) continue;
            const Attack k{a.action, a.time, a.speed, at.pos, Motion(a.id, now, at.pos), at.hasYaw, at.yaw};
            const double in = SwingIn(k, hero, vel_, earliest);
            if (in >= 0 && (best < 0 || in < best)) { best = in; foe = a.id; id = a.action; distance = Flat(at.pos.x - hero.x, at.pos.z - hero.z); }
        }
        if (ctx_.guard) {
            // 游戏标为“不能弹反”的攻击，只有不在弹反动作里才会被必定弹反接住，所以快打到时不按。
            for (const auto& a : actors_) {
                const auto [lo, hi] = RowsOf(kStrikes, a.action);
                const auto [plo, phi] = RowsOf(kSwings, a.action);
                for (auto s = lo; s != hi; ++s) {
                    if (std::any_of(plo, phi, [&](const Swing& p) { return p.startMs == s->startMs; })) continue;
                    const double speed = a.speed > 0.05 && a.speed < 20 ? a.speed : 1.0;
                    if (a.time <= s->endMs / 1000.0 && (s->startMs / 1000.0 - a.time) / speed < kParryLength) return;
                }
            }
        }
        const double cover = ctx_.guard ? kParryCover : w.end; // 必定弹反时整个动作都有效
        const bool open = heroParry_ && heroTime_ < cover; // 弹反动作已经出来，还在等对方打到
        const bool rested = parryTick_ == 0 || (now - parryTick_) * dt_ > kParryRest;
        if (best >= 0 && rested && !(open && heroTime_ + best < cover)) {
            const int32_t wait = static_cast<int32_t>(std::lround((best - w.Aim()) / dt_ + 0.5)); // 命中要到下一帧才结算，平均晚半帧
            if (wait <= soonest + 1) {
                const int32_t at = now + std::max(soonest, wait);
                if (!m.Put(ctx_.mailbox + offsetof(BridgeCombat, parry), Parry{at, 0})) return;
                parryTick_ = at; foe_ = foe;
                if (event && event->kind == Event::None) *event = {Event::Parry, id, best, distance};
            }
        }
        // 弹反动作真的出来以后才转身面对那个敌人（弹反只管前方左右各 60 度）。
        Vec at;
        if (open && parryTick_ > 0 && now - parryTick_ <= static_cast<int32_t>(cover / dt_) + 2 && Position(m, foe_, at, nullptr)) {
            const double dx = at.x - hero.x, dz = at.z - hero.z;
            if (Flat(dx, dz) > 0.3) m.Put(ctx_.mailbox + offsetof(BridgeCombat, face), Face{EncodeYaw(dx, dz), now + 3});
        }
    }

    // 必定弹反接住了一下，但当时没有做弹反动作：补一个，并面向那个敌人。
    // 正在做弹反动作时不用管，游戏自己会切到“弹反成功”的动作。
    // 按键可能被游戏吞掉（上一个动作没收尾、同一帧刚被打中），所以盯到动作真的出来为止。
    bool Answer(const Memory& m, int32_t now, const Vec& hero, bool struck, Event* event) {
        if (heroParry_) { answerUntil_ = 0; return false; }
        double distance = 0;
        if (struck) {
            double best = -1;
            for (const auto& a : actors_) {
                const auto [lo, hi] = RowsOf(kStrikes, a.action);
                Vec at;
                if (std::none_of(lo, hi, [&](const Strike& s) { return a.time > s.startMs / 1000.0 - 0.05 && a.time < s.endMs / 1000.0 + 0.15; }) ||
                    !Position(m, a.id, at, nullptr)) continue;
                const double d = Flat(at.x - hero.x, at.z - hero.z);
                if (best < 0 || d < best) { best = d; answerFoe_ = a.id; answerAction_ = a.action; }
            }
            if (best < 0) return false; // 不是近战打的
            distance = best;
            answerUntil_ = now + static_cast<int32_t>(std::ceil(kAnswerFor / dt_));
        }
        if (now >= answerUntil_) return false;
        const int32_t settle = std::max(3, static_cast<int32_t>(std::ceil(0.06 / dt_)));
        if (parryTick_ > 0 && now - parryTick_ < settle) return true; // 刚按过，等动作出来
        if (!m.Put(ctx_.mailbox + offsetof(BridgeCombat, parry), Parry{now + 2, 0})) return false;
        parryTick_ = now + 2; foe_ = answerFoe_;
        if (event && struck && event->kind == Event::None) *event = {Event::Parry, answerAction_, 0, distance};
        return true;
    }

    // 攻击者现在的移动速度：和几帧以前的位置比。
    Vec Motion(EntityId e, int32_t now, const Vec& pos) {
        std::erase_if(motion_, [&](const Track& t) { return now - t.last > 30 || now < t.last; });
        for (auto& t : motion_) {
            if (!(t.id == e)) continue;
            t.last = now;
            if (now - t.tick >= 3) {
                const double dt = (now - t.tick) * dt_;
                t.vel = {(pos.x - t.pos.x) / dt, 0, (pos.z - t.pos.z) / dt};
                if (Flat(t.vel.x, t.vel.z) > 25) t.vel = {}; // 瞬移
                t.pos = pos; t.tick = now;
            }
            return t.vel;
        }
        motion_.push_back({e, now, now, pos, {}});
        return {};
    }

    Context ctx_;
    uintptr_t frame_ = 0, input_ = 0;
    uint64_t info_ = 0, masks_ = 0, sparse_ = 0;
    int32_t tick_ = 0, capacity_ = 0, sets_ = 0;
    uint32_t shift_ = 0;
    double dt_ = 1.0 / 60;
    std::array<Set, 6> cache_;
    std::vector<uint8_t> buffer_;
    std::vector<Actor> actors_;
    std::vector<EntityId> hunters_;
    int64_t heroAction_ = 0;
    double heroTime_ = 0;
    bool heroParry_ = false;
    double cooldown_ = 0;
    int32_t answerUntil_ = 0;
    EntityId answerFoe_;
    int64_t answerAction_ = 0;
    int64_t hp_ = 0, lastHp_ = 0;
    std::vector<Track> motion_;
    EntityId foe_;
    Trail trail_;
    Vec vel_, lastPos_;
    int32_t lastTick_ = 0, dodgeTick_ = 0, parryTick_ = 0;
    bool published_ = false;
};

} // namespace nrfw::combat_assist
