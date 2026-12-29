// 非官方衍生版新增文件：小地图（WickedMap，作者 suins7）。所属修改器原作者 MoonKnight (Venompool888 / venompool)，
// 官方地址 https://github.com/Venompool888/nrfw-openbeta-trainer 。永久免费，禁止倒卖，许可见根目录 LICENSE 与 NOTICE。
#include "wm_core.hpp"
#include <algorithm>
#include <queue>
#include <numeric>

namespace wm {
using P3 = PathGraph::P3;
namespace {
constexpr double Cell = 8, Maybe = 300 /* 随剧情或建设进度才能通过的连接 */, Blocked = 5000 /* 有别的路就绕开；没有别的路时仍给出路线并标明障碍 */;
int64_t GKey(int x, int z) { return (int64_t(x) << 32) ^ uint32_t(z); }
int Fl(double v) { return (int)std::floor(v / Cell); }
double D2(double x, double z, double u, double v) { return std::sqrt((x - u) * (x - u) + (z - v) * (z - v)); }
double D3(P3 a, P3 b) { return PathGraph::D3(a, b); }
P3 Mix(P3 a, P3 b, double t) { return {float(a.x + double(b.x - a.x) * t), float(a.y + double(b.y - a.y) * t), float(a.z + double(b.z - a.z) * t)}; }
double Along(P3 a, P3 b, double x, double z) { double dx = b.x - a.x, dz = b.z - a.z, l = dx * dx + dz * dz; return l < 1e-9 ? 0 : std::clamp(((x - a.x) * dx + (z - a.z) * dz) / l, 0., 1.); }
/// 从 a 走到 b 是否穿过关着的门；门边的缺口多半是墙，判定放宽；返回原因，能过则为空指针。
const std::string* Cross(const Gates::Gate& g, const GateRule& r, P3 a, P3 b, PathGraph::Kind k = PathGraph::Walk) {
    if (r.Free() || g.type > Gates::Type::Bridge) return nullptr; double ax = a.x - g.x, az = a.z - g.z, bx = b.x - g.x, bz = b.z - g.z, u = ax * g.fx + az * g.fz, v = bx * g.fx + bz * g.fz; if ((u > 0) == (v > 0)) return nullptr;
    double t = u / (u - v), side = (ax + (bx - ax) * t) * g.fz - (az + (bz - az) * t) * g.fx, y = a.y + (b.y - a.y) * t; if (std::abs(side) > (k == PathGraph::Step || k == PathGraph::Pass ? 3 : g.type == Gates::Type::Bridge ? 2.5 : 1.8) || std::abs(y - g.y) > 2.5) return nullptr; auto& w = v > 0 ? r.fwd : r.back; return w.empty() ? nullptr : &w;
}
const std::string* Link(const Gates::Gate& g, const GateRule& r, P3 a, P3 b, PathGraph::Kind k) {
    const std::string* w = nullptr; if (k == PathGraph::Ladder && g.type == Gates::Type::Ladder) { if (std::min(D2(a.x, a.z, g.x, g.z), D2(b.x, b.z, g.x, g.z)) < 4 && g.y > std::min(a.y, b.y) - 4 && g.y < std::max(a.y, b.y) + 4) w = b.y > a.y ? &r.fwd : &r.back; }
    else if (k == PathGraph::Teleport && g.type == Gates::Type::Teleport && D2(a.x, a.z, g.x, g.z) < 4.5 && std::abs(a.y - g.y) < 5) w = &r.fwd; return w && !w->empty() ? w : nullptr;
}
P3 Sample(const PathGraph::Edge& e, int t, int n) { if (n == 1) return Mix(e.a, e.b, .5); double l = D3(e.a, e.b), m = std::min(.3, l / 4) / l; return Mix(e.a, e.b, m + (1 - 2 * m) * t / (n - 1)); }
/// 不是平地步行的连接相当于多走多少米：能不爬、不跳就不爬、不跳。
double Extra(const PathGraph::Edge& e) {
    double m = e.cost >= Maybe ? Maybe : 0, c = e.cost - m, dy = double(e.b.y) - e.a.y;
    switch (e.kind) { case PathGraph::Ladder: return m + 160 + std::abs(dy) * 2; case PathGraph::Climb: return m + 240 + std::abs(dy) * 4; case PathGraph::Drop: return m + (-dy < -.5 ? 200 : std::abs(dy) <= .5 ? 60 : -dy <= 1.2 ? 40 : 160 - dy * 15); case PathGraph::Pass: return m + c + (std::abs(dy) > .4 ? 6 : 0); default: return m + c; }
}
/// 把穿过一串公共边的路线拉直（漏斗算法）。
std::vector<P3> Pull(P3 a, P3 b, const std::vector<const PathGraph::Edge*>& ps) {
    std::vector<P3> o, L, R; for (auto e : ps) { double wide = D3(e->a, e->b), keep = wide < .01 ? .3 : std::clamp(wide * .3, .3 * std::min(1., wide), 1.2) / wide; L.push_back(Mix(e->a, e->b, keep)); R.push_back(Mix(e->b, e->a, keep)); }
    L.push_back(b); R.push_back(b); auto A = [](P3 p, P3 q, P3 r) { return double(q.x - p.x) * double(r.z - p.z) - double(q.z - p.z) * double(r.x - p.x); };
    P3 ap = a, lf = a, rt = a; int li = -1, ri = -1, guard = 0;
    for (int i = 0; i < (int)L.size() && guard++ < 200000; i++) {
        auto l = L[i], r = R[i];
        if (A(ap, rt, r) >= 0) { if (rt == ap || A(ap, lf, r) < 0) { rt = r; ri = i; } else { o.push_back(lf); ap = lf; i = li; lf = rt = ap; ri = li; continue; } }
        if (A(ap, lf, l) <= 0) { if (lf == ap || A(ap, rt, l) > 0) { lf = l; li = i; } else { o.push_back(rt); ap = rt; i = ri; lf = rt = ap; li = ri; continue; } }
    }
    o.push_back(b); return o;
}
}

void PathGraph::Load() {
    // 文件由几列组成，坐标以 1/32 米为单位存差值；普通步行连接只存一个方向
    auto buf = Pak::Read("path.bin"); size_t pos[9], o = 36; for (int i = 0; i < 9; i++) { int32_t l; memcpy(&l, &buf[i * 4], 4); pos[i] = o; o += l; } if (o > buf.size()) throw std::runtime_error("path");
    auto U = [&](int c) { int v = 0, sh = 0, b; do { b = buf.at(pos[c]++); v |= (b & 127) << sh; sh += 7; } while (b > 127); return v; }; auto D = [&](int c) { int v = U(c); return v >> 1 ^ -(v & 1); };
    int n = U(0), px = 0, py = 0, pz = 0; pv0_.assign(n + 1, 0); area_.resize(n); std::vector<std::array<int, 3>> org(n); std::vector<std::vector<Edge>> adj(n);
    for (int i = 0; i < n; i++) { area_[i] = (uint8_t)U(0); int c = U(0), x = px, y = py, z = pz; for (int k = 0; k < c; k++) { x += D(1); y += D(2); z += D(3); verts_.push_back({x / 32.f, y / 32.f, z / 32.f}); if (k == 0) { org[i] = {x, y, z}; px = x; py = y; pz = z; } } pv0_[i + 1] = (int)verts_.size(); }
    for (int i = 0; i < n; i++) for (int m = U(4); m > 0; m--) {
        int to = i + D(5), kd = U(4); bool two = kd & 16; auto kind = Kind(kd & 15); float cost = kind == Walk ? 0 : U(8) / 16.f; auto [x, y, z] = org[i]; x += D(6); y += D(7); z += D(6); P3 A{x / 32.f, y / 32.f, z / 32.f}; int bx = x + D(6), by = y + D(7), bz = z + D(6); P3 B{bx / 32.f, by / 32.f, bz / 32.f};
        adj.at(i).push_back({to, kind, A, B, cost}); if (two) adj.at(to).push_back({i, kind, B, A, cost});
    }
    edge0_.assign(n + 1, 0); std::vector<int> root(n); std::iota(root.begin(), root.end(), 0); auto F = [&](int i) { while (root[i] != i) i = root[i] = root[root[i]]; return i; };
    first_.push_back(0); for (int i = 0; i < n; i++) { for (auto& e : adj[i]) { edges_.push_back(e); polyOf_.push_back(i); root[F(i)] = F(e.to); double l = wm::D3(e.a, e.b); first_.push_back(first_.back() + (e.kind > Step || l < .8 ? 1 : l < 3 ? 2 : std::min(12, 1 + (int)std::ceil(l / 3)))); if (e.kind == Teleport && std::ranges::find(tele_, std::pair{e.a, e.b}) == tele_.end()) tele_.push_back({e.a, e.b}); } edge0_[i + 1] = (int)edges_.size(); std::vector<Edge>().swap(adj[i]); }
    block_.resize(n); for (int i = 0; i < n; i++) block_[i] = F(i); edgeOf_.resize(first_.back()); for (int e = 0; e < (int)edges_.size(); e++) for (int t = first_[e]; t < first_[e + 1]; t++) edgeOf_[t] = e;
    for (int i = 0; i < n; i++) { if (pv0_[i] == pv0_[i + 1]) continue; float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f; for (int k = pv0_[i]; k < pv0_[i + 1]; k++) { x0 = std::min(x0, verts_[k].x); x1 = std::max(x1, verts_[k].x); z0 = std::min(z0, verts_[k].z); z1 = std::max(z1, verts_[k].z); } for (int x = Fl(x0); x <= Fl(x1); x++) for (int z = Fl(z0); z <= Fl(z1); z++) grid_[GKey(x, z)].push_back(i); }
    for (int g = 0; g < (int)Gates::All.size(); g++) { auto& a = Gates::All[g]; int cx = Fl(a.x), cz = Fl(a.z); for (int x = cx - 1; x <= cx + 1; x++) for (int z = cz - 1; z <= cz + 1; z++) if (auto l = grid_.find(GKey(x, z)); l != grid_.end()) for (int i : l->second) { auto& v = gates_[i]; if (std::ranges::find(v, g) == v.end()) v.push_back(g); } }
    wide_ = Pak::Read("path.wid"); if (wide_.size() != edges_.size()) throw std::runtime_error("path.wid"); // 每条通道的路面宽度，单位 0.25 米，0 表示没有数据
    cost_.resize(first_.back()); prev_.resize(first_.back()); stamp_.resize(first_.back());
}
/// 离该位置最近的多边形；高度差加倍计算，避免选到上下层。
int PathGraph::Locate(double x, double y, double z, double max, P3& at, const std::function<bool(int)>& ok) const {
    int best = -1, r = (int)std::ceil(max / Cell), cx = Fl(x), cz = Fl(z); double bd = 1e300; std::unordered_set<int> seen; at = {};
    for (int gx = cx - r; gx <= cx + r; gx++) for (int gz = cz - r; gz <= cz + r; gz++) if (auto l = grid_.find(GKey(gx, gz)); l != grid_.end()) for (int i : l->second) {
        if (!seen.insert(i).second || (ok && !ok(i))) continue; const P3* p = &verts_[pv0_[i]]; int n = pv0_[i + 1] - pv0_[i], s = 0; bool inside = true; double hd = 1e300, wy = 0, ws = 0; P3 hp;
        for (int k = 0; k < n; k++) {
            auto a = p[k], b = p[(k + 1) % n]; double c = (b.x - a.x) * (z - a.z) - (b.z - a.z) * (x - a.x); if (std::abs(c) > 1e-7) { int q = c > 0 ? 1 : -1; if (!s) s = q; else if (s != q) inside = false; }
            auto m = Mix(a, b, Along(a, b, x, z)); double d = D2(x, z, m.x, m.z); if (d < hd) { hd = d; hp = m; } double w = 1 / (D2(x, z, a.x, a.z) + .05); wy += a.y * w; ws += w;
        }
        if (inside) { hd = 0; hp = {(float)x, float(wy / ws), (float)z}; } if (hd > max) continue; double t = hd + std::abs(hp.y - y) * 2; if (t < bd) { bd = t; best = i; at = hp; }
    }
    return best;
}
/// 走在这么宽的路上，一米当几米算。
double PathGraph::Rough(int e) const { if (!wide_[e]) return 1.6; double w = wide_[e] / 4.; return w >= 5 ? 1 : w >= 3.5 ? 1.15 : w >= 2.5 ? 1.4 : w >= 1.75 ? 2 : w >= 1.2 ? 3.5 : w >= .8 ? 7 : 40; }
int PathGraph::Hit(int poly, const std::vector<GateRule>* rules, P3 p, P3 a, P3 b, Kind k) const {
    if (!rules) return -1; auto gs = gates_.find(poly); if (gs == gates_.end()) return -1; for (int g : gs->second) { auto& G = Gates::All[g]; auto& R = (*rules)[g]; if (Cross(G, R, p, a)) return g; if (k > Walk && (k == Ladder || k == Teleport ? Link(G, R, a, b, k) : Cross(G, R, a, b, k))) return g; } return -1;
}
bool PathGraph::Find(P3 from, P3 to, const std::vector<GateRule>* rules, std::vector<Leg>& legs, double& length, std::vector<Block>& blocks) {
    length = 0; legs.clear(); blocks.clear(); if (rules && rules->size() != Gates::All.size()) rules = nullptr; P3 sp, gp; int s = Locate(from.x, from.y, from.z, 6, sp), g = Locate(to.x, to.y, to.z, 8, gp); if (s < 0 || g < 0) return false;
    if (block_[s] != block_[g]) { // 最近的地面可能是孤立的小块：在附近找与另一端相通的地面
        P3 gq, sq; int g2 = Locate(to.x, to.y, to.z, 8, gq, [&](int i) { return block_[i] == block_[s]; }), s2 = Locate(from.x, from.y, from.z, 6, sq, [&](int i) { return block_[i] == block_[g]; }); double dg = g2 < 0 ? 1e9 : wm::D3(gq, to), ds = s2 < 0 ? 1e9 : wm::D3(sq, from);
        if (std::min(dg, ds) > 8) return false; if (ds <= dg) { s = s2; sp = sq; } else { g = g2; gp = gq; }
    }
    // 每条公共边上取几个点，在同一块凸地面内两点之间走直线；这样算出的路程很接近真正的最短路程
    if (++run_ > 0x7ffffff0) { run_ = 1; std::ranges::fill(stamp_, 0); } int run0 = run_; using QI = std::pair<float, int>; std::priority_queue<QI, std::vector<QI>, std::greater<>> q;
    // 到目标至少还要走多远：直线距离，或经过某个传送口再走的距离；用来优先往目标方向找
    size_t T = tele_.size(); std::vector<double> rest(T); for (size_t i = 0; i < T; i++) rest[i] = D2(tele_[i].second.x, tele_[i].second.z, gp.x, gp.z);
    for (bool more = true; more;) { more = false; for (size_t i = 0; i < T; i++) for (size_t k = 0; k < T; k++) { double d = D2(tele_[i].second.x, tele_[i].second.z, tele_[k].first.x, tele_[k].first.z) + 12 + rest[k]; if (d < rest[i] - .01) { rest[i] = d; more = true; } } }
    std::vector<int> use; for (size_t i = 0; i < T; i++) if (rest[i] < D2(tele_[i].first.x, tele_[i].first.z, gp.x, gp.z)) use.push_back((int)i);
    auto Left = [&](P3 p) { double d = D2(p.x, p.z, gp.x, gp.z); for (int i : use) { double x = p.x - tele_[i].first.x, z = p.z - tele_[i].first.z, m = d - 12 - rest[i]; if (m > 0 && x * x + z * z < m * m) d = 12 + rest[i] + std::sqrt(x * x + z * z); } return d; };
    double bestEnd = 1e300; int endAt = -2;
    auto From = [&](int poly, P3 p, double c0, int id) {
        if (poly == g) { double c = c0 + wm::D3(p, gp) + (Hit(g, rules, p, gp, gp, Walk) >= 0 ? Blocked : 0); if (c < bestEnd) { bestEnd = c; endAt = id; } }
        double w = area_[poly] == 15 ? 5 : 1;
        for (int ei = edge0_[poly]; ei < edge0_[poly + 1]; ei++) {
            auto& e = edges_[ei]; int b = first_[ei], m = first_[ei + 1] - b; bool walk = e.kind <= Step; double rough = walk || e.kind == Pass ? Rough(ei) : 1.6, extra = Extra(e) + (e.kind == Pass ? wm::D3(e.a, e.b) * (rough - 1) : 0);
            for (int t = 0; t < m; t++) {
                int to2 = b + t; if (stamp_[to2] == -run0) continue; bool old = stamp_[to2] == run0; P3 at = walk ? Sample(e, t, m) : e.b, a = walk ? at : e.a; double far = wm::D3(p, a), c = c0 + far * w * rough * (std::abs(p.y - a.y) > far * .65 ? 1.6 : 1) + extra + (walk && m >= 4 && (t == 0 || t == m - 1) ? 1 : 0); if ((old && cost_[to2] <= c) || c >= bestEnd) continue;
                if (Hit(poly, rules, p, a, at, e.kind) >= 0) { c += Blocked; if ((old && cost_[to2] <= c) || c >= bestEnd) continue; } stamp_[to2] = run0; cost_[to2] = (float)c; prev_[to2] = id; q.push({float(c + Left(at)), to2});
            }
        }
    };
    auto At = [&](int id) { int e = edgeOf_[id]; auto& x = edges_[e]; return x.kind <= Step ? Sample(x, id - first_[e], first_[e + 1] - first_[e]) : x.b; };
    From(s, sp, 0, -1); double nd = 1e300; int ni = -2; P3 np;
    while (!q.empty()) { auto [c, id] = q.top(); q.pop(); if (c >= bestEnd) break; if (stamp_[id] == -run0) continue; stamp_[id] = -run0; auto at = At(id); if (endAt == -2) { double d = wm::D3(at, to); if (d < nd) { nd = d; ni = id; np = at; } } From(edges_[edgeOf_[id]].to, at, cost_[id], id); }
    if (endAt == -2) { if (nd > 8) return false; endAt = ni; gp = np; } // 目标那一小块上不去：带到旁边最近的地方
    std::vector<const Edge*> es, run; for (int id = endAt; id != -1; id = prev_[id]) es.push_back(&edges_[edgeOf_[id]]); std::ranges::reverse(es); auto cur = sp;
    auto Flush = [&](P3 end) { for (auto x : Pull(cur, end, run)) { legs.push_back({cur, x, Walk}); cur = x; } run.clear(); };
    for (auto e : es) if (e->cost >= Maybe) { blocks.push_back({e->a.x, e->a.y, e->a.z, "这里可能要等剧情或建设完成后才通", 0}); break; }
    for (auto e : es) if (e->kind <= Step) run.push_back(e); else { Flush(e->a); legs.push_back({e->a, e->b, e->kind == Pass ? Walk : e->kind}); cur = e->b; }
    Flush(gp); for (auto& l : legs) if (l.kind != Teleport) length += wm::D3(l.a, l.b);
    if (rules) { std::unordered_set<int> used; for (auto& l : legs) for (int j = 0; j < (int)rules->size(); j++) if (!used.contains(j)) if (auto why = l.kind == Ladder || l.kind == Teleport ? Link(Gates::All[j], (*rules)[j], l.a, l.b, l.kind) : Cross(Gates::All[j], (*rules)[j], l.a, l.b, l.kind)) { used.insert(j); auto& G = Gates::All[j]; blocks.push_back({G.x, G.y, G.z, *why, why->find("钥匙") != std::string::npos ? G.key : 0}); } } // 最终路线上还关着的门
    return true;
}
} // namespace wm
