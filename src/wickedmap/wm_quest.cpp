// 非官方衍生版新增文件：小地图（WickedMap，作者 suins7）。所属修改器原作者 MoonKnight (Venompool888 / venompool)，
// 官方地址 https://github.com/Venompool888/nrfw-openbeta-trainer 。永久免费，禁止倒卖，许可见根目录 LICENSE 与 NOTICE。
#include "wm_core.hpp"
#include <algorithm>
#include <chrono>

namespace wm {
namespace {
/// 游戏地图上的任务标记：src 0 固定坐标，1 物件，2 NPC 刷新点。
struct Marker { int src; double x, y, z; int id; std::vector<Gates::Cond> conds; bool only; };
struct Step { int64_t id, state; std::vector<Marker> marks; };
struct Def { int64_t id; std::string title; int64_t state; std::vector<Marker> marks; std::vector<Step> steps; };
std::vector<Def> defs; std::unordered_set<int> markNpcs; std::unordered_map<int, V3> pos; std::unordered_map<int64_t, std::vector<int>> npcs;
double Dist(PathGraph::P3 a, PathGraph::P3 b) { return PathGraph::D3(a, b); }
double Flat(const QuestTarget& t, double x, double z) { return std::hypot(t.x - x, t.z - z); }
}
void QuestGuide::LoadTargets() {
    static bool done; if (done) return; done = true;
    for (auto& e : Json::Parse(Pak::Text("targets.json")).a) { int g = e[0].Int(); pos[g] = {e[1].Num(), e[2].Num(), e[3].Num()}; if (!e[4].s.empty()) npcs[e[4].Id()].push_back(g); }
    auto M = [](const Json& e) { std::vector<Marker> r; for (auto& m : e.a) r.push_back({m[0].Int(), m[1].Num(), m[2].Num(), m[3].Num(), m[4].Int(), Gates::ReadConds(m[5]), m[6].Int() != 0}); return r; };
    for (auto& e : Json::Parse(Pak::Text("quests.json")).a) { Def d{e[0].Id(), e[1].s, e[3].Id(), M(e[4]), {}}; for (auto& s : e[5].a) d.steps.push_back({s[0].Id(), s[1].Id(), M(s[2])}); auto N = [](auto& v) { for (auto& m : v) if (m.src == 2) markNpcs.insert(m.id); }; N(d.marks); for (auto& s : d.steps) N(s.marks); defs.push_back(std::move(d)); }
}
void QuestGuide::NpcIds(const std::vector<QuestRaw>& raw, std::unordered_set<int>& o) { o = markNpcs; for (auto& r : raw) if (r.list == 0) { if (auto i = npcs.find(r.target); i != npcs.end()) o.insert(i->second.begin(), i->second.end()); } else if (r.list == 1) o.insert((int)r.target); }
QuestGuide::QuestGuide() { th_ = std::thread([this] { Work(); }); }
QuestGuide::~QuestGuide() { { std::lock_guard l(m_); quit_ = true; } cv_.notify_all(); if (th_.joinable()) th_.join(); }
int QuestGuide::Runs() { std::lock_guard l(m_); return runs_; }
void QuestGuide::Clear() { targets.clear(); entries.clear(); offers.clear(); ready = false; route.reset(); shown_.reset(); sig_.clear(); last_.clear(); hasRules_ = false; std::lock_guard l(m_); gen_++; plan_.reset(); }

void QuestGuide::SetTargets(const std::optional<std::vector<QuestRaw>>& rawO, const Gates::State& gate, const std::unordered_map<int, V3>& live, double px, double pz, bool showNew) {
    if (!rawO || !gate.quests) return; auto& raw = *rawO; std::vector<QuestTarget> all; std::vector<QuestEntry> list; auto D = [&](const V3& p) { return (p.x - px) * (p.x - px) + (p.z - pz) * (p.z - pz); }; struct AtR { V3 p; bool live; };
    auto At = [&](const std::vector<int>& ids) -> std::optional<AtR> { for (auto m : {&live, (const std::unordered_map<int, V3>*)&pos}) { const V3* b = nullptr; for (int i : ids) if (auto f = m->find(i); f != m->end() && (!b || D(f->second) < D(*b))) b = &f->second; if (b) return AtR{*b, m == &live}; } return {}; };
    auto FromRaw = [&](const QuestRaw& t, QuestKind k, const std::string& quest, const std::string& title) -> std::optional<QuestTarget> { std::vector<int> ids; if (t.list == 0) { if (auto i = npcs.find(t.target); i != npcs.end()) ids = i->second; } else ids = {(int)t.target}; if (auto p = At(ids)) return QuestTarget{std::to_string(t.list) + ":" + std::to_string(t.target), k, p->p.x, p->p.y, p->p.z, p->live || t.list == 2, quest, title}; return {}; };
    // 和游戏地图一样：标了“只在对象出现时显示”的，附近看不到那个 NPC 就不显示；离得远、还没加载时只看任务条件
    auto There = [&](const Marker& m) { return !m.only || m.src != 2 || live.contains(m.id) || D({m.x, m.y, m.z}) > 60 * 60; }; auto Shown = [&](const Marker& m) { return Gates::Pass(m.conds, gate) == 1 && There(m); };
    auto Has = [](const std::vector<QuestTarget>& v, const std::string& k) { return std::ranges::any_of(v, [&](auto& t) { return t.key == k; }); };
    for (auto& d : defs) {
        auto id = std::to_string(d.id); int64_t s = gate.Quest(d.state);
        if (s == 1) {
            std::vector<QuestTarget> ts; std::string title = d.title.empty() ? "没有名称的任务" : d.title; auto Add = [&](std::optional<QuestTarget> t) { if (t && !std::ranges::any_of(ts, [&](auto& o) { return std::abs(o.x - t->x) + std::abs(o.z - t->z) < 3; })) ts.push_back(*t); };
            auto Mark = [&](const Marker& m) { if (m.src == 0) Add(QuestTarget{"p:" + R0(m.x) + "," + R0(m.z), QuestKind::Objective, m.x, m.y, m.z, true, id, title}); else if (auto p = At({m.id})) Add(QuestTarget{std::to_string(m.src) + ":" + std::to_string(m.id), QuestKind::Objective, p->p.x, p->p.y, p->p.z, p->live || m.src == 1, id, title}); };
            for (auto& st : d.steps) if (gate.Quest(st.state) == 1) { size_t n = ts.size(); for (auto& m : st.marks) if (Gates::Pass(m.conds, gate) != 0 && There(m)) Mark(m); if (ts.size() == n && st.marks.empty()) for (auto& t : raw) if (t.handle == st.id && t.type != 0) Add(FromRaw(t, QuestKind::Objective, id, title)); }
            for (auto& m : d.marks) if (!m.conds.empty() && Shown(m)) Mark(m);
            if (d.title.empty() && ts.empty()) continue; all.insert(all.end(), ts.begin(), ts.end()); list.push_back({id, title, false, std::move(ts)});
        } else if (s == 0 && showNew && !d.title.empty() && (d.marks.empty() || std::ranges::any_of(d.marks, Shown))) {
            std::vector<QuestTarget> ns; for (auto& t : raw) if (t.handle == d.id && t.type == 0) if (auto r = FromRaw(t, QuestKind::New, id, d.title); r && !Has(ns, r->key)) ns.push_back(*r); if (!ns.empty()) { all.insert(all.end(), ns.begin(), ns.end()); list.push_back({id, d.title, true, std::move(ns)}); }
        }
    }
    offers.clear(); for (auto& t : raw) if (t.list == 1 && t.type == 0 && MapData::BountyIds.contains((int)t.target)) offers.insert((int)t.target);
    if (showNew) for (auto& t : raw) if (t.type == 0 && !(t.list == 1 && offers.contains((int)t.target)) && std::ranges::none_of(defs, [&](auto& d) { return d.id == t.handle; }) && !Has(all, std::to_string(t.list) + ":" + std::to_string(t.target))) if (auto r = FromRaw(t, QuestKind::New, "", "")) all.push_back(*r);
    auto Near = [&](const QuestEntry& e) { double b = e.targets.empty() ? 0 : 1e300; for (auto& t : e.targets) b = std::min(b, D({t.x, t.y, t.z})); return b; };
    std::ranges::stable_sort(list, [&](auto& a, auto& b) { return std::tuple(a.isNew, a.targets.empty(), Near(a)) < std::tuple(b.isNew, b.targets.empty(), Near(b)); }); targets = std::move(all); entries = std::move(list); ready = true;
}
/// 把路线接到人现在的位置：去掉走过的部分，走偏时从人身上连回路线。at 是上次走到的那一段，off 是离路线多远。
QuestRoute QuestGuide::Follow(const QuestRoute& r, int& at, double x, double y, double z, double& off) {
    using G = PathGraph; off = 1e300; auto& l = r.legs; int n = (int)l.size(); if (!n) return r; at = std::clamp(at, 0, n - 1); G::P3 me{(float)x, (float)y, (float)z}; int i0 = at; auto Len = [&](int i) { return l[i].kind == G::Teleport ? 1e9 : Dist(l[i].a, l[i].b); }; for (double back = 0; i0 > 0 && back < 30;) back += Len(--i0);
    double best = 1e300, ahead = 0, bt = 0; int bi = at; auto bp = l[at].a;
    for (int i = i0; i < n && ahead < 40; i++) {
        auto [a, b, k] = l[i]; if (k == G::Teleport) { if (i < at) continue; break; } double dx = b.x - a.x, dz = b.z - a.z, dy = k > G::Step ? b.y - a.y : 0, m = dx * dx + dy * dy + dz * dz, t = m < 1e-9 ? 0 : std::clamp(((x - a.x) * dx + (y - a.y) * dy + (z - a.z) * dz) / m, 0., 1.);
        G::P3 p{float(a.x + dx * t), float(a.y + (b.y - a.y) * t), float(a.z + dz * t)}; double d = std::hypot(p.x - x, p.z - z) + std::max(0., std::abs(p.y - y) - 1.2), sc = d + std::max(0., ahead) * .02; if (i >= at) ahead += Len(i); if (sc < best) { best = sc; off = d; bi = i; bp = p; bt = t; }
    }
    at = bi; QuestRoute o{r.target, true, {}, 0, r.blocks}; auto& c = o.legs; auto [ca, cb, ck] = l[bi]; bool walk = ck <= G::Step;
    if (!walk) { if (bt < .15 && Dist(me, ca) > .5) { c.push_back({me, ca, G::Walk}); c.push_back(l[bi]); } else c.push_back({me, cb, ck}); } else if (off < 1.2) c.push_back({me, cb, G::Walk}); else { c.push_back({me, bp, G::Walk}); c.push_back({bp, cb, ck}); }
    c.insert(c.end(), l.begin() + bi + 1, l.end()); for (auto& g : c) if (g.kind != G::Teleport) o.length += Dist(g.a, g.b); return o;
}
void QuestGuide::Update(double x, double y, double z, const std::string& pick, const Gates::State& gate) {
    if (targets.empty() || pick == Off || (!pick.empty() && std::ranges::any_of(entries, [&](auto& e) { return e.id == pick && e.targets.empty(); }))) { route.reset(); shown_.reset(); sig_.clear(); last_.clear(); std::lock_guard l(m_); gen_++; plan_.reset(); return; } // 不指引，或选了没有标出地点的任务
    if (gate.quests || !gate.live.empty()) { rules_ = Gates::Rules(gate); hasRules_ = true; } // 每次完整扫描后更新，平时沿用
    auto sig = pick + "|"; if (hasRules_) for (size_t i = 0; i < rules_.size(); i++) if (!rules_[i].Free()) sig += std::to_string(i) + rules_[i].fwd + "/" + rules_[i].back + ","; sig += "|"; for (auto& t : targets) sig += t.key + "," + R0(t.x / 4) + "," + R0(t.z / 4) + ";";
    std::shared_ptr<const Plan> plan; { std::lock_guard l(m_); plan = plan_; if (plan && plan != shown_) last_ = planLast_; } if (plan != shown_) { shown_ = plan; at_ = 0; } double off = 0; const QuestTarget* tg = nullptr; if (plan) for (auto& t : targets) if (t.key == plan->route.target.key) { tg = &t; break; }
    if (tg) {
        auto Air = [&](QuestRoute r) { r.hasLegs = false; r.legs.clear(); r.length = Flat(*tg, x, z); return r; }; QuestRoute r;
        if (!plan->route.hasLegs) { r = Air(plan->route); off = std::abs(x - plan->x) + std::abs(z - plan->z) > 4 ? 9 : 0; } else { r = Follow(plan->route, at_, x, y, z, off); if (off > 25) r = Air(plan->route); } // 传送、复活后离得太远，等新路线算好
        r.target = *tg; route = std::make_shared<QuestRoute>(std::move(r));
    } else { plan.reset(); Straight(x, z, pick); }
    double now = NowUtc(); bool all = sig != sig_ || !plan || now > choose_; if ((!all && off < 2.5) || (now < next_ && sig == sig_)) return;
    { std::lock_guard l(m_); if (busy_) return; busy_ = true; job_ = std::make_unique<Job>(Job{gen_, x, y, z, targets, rules_, hasRules_, all, sig, pick, last_}); } sig_ = sig; next_ = now + .4; if (all) choose_ = now + 15; cv_.notify_one();
}
void QuestGuide::Work() {
    std::unique_ptr<PathGraph> g;
    while (true) {
        std::unique_ptr<Job> j; { std::unique_lock l(m_); cv_.wait(l, [&] { return quit_ || job_; }); if (quit_) return; j = std::move(job_); }
        try {
            if (!g) { auto n = std::make_unique<PathGraph>(); n->Load(); g = std::move(n); }
            auto D = [&](const QuestTarget& t) { return Flat(t, j->x, j->z); }; std::vector<QuestTarget> cand; if (!j->pick.empty()) for (auto& t : j->list) if (t.quest == j->pick || t.key == j->pick) cand.push_back(t); if (cand.empty() && !j->all) for (auto& t : j->list) if (t.key == j->cur) cand.push_back(t);
            if (cand.empty()) { for (auto& t : j->list) if (t.kind != QuestKind::New) cand.push_back(t); if (cand.empty()) cand = j->list; std::ranges::stable_sort(cand, [&](auto& a, auto& b) { return D(a) < D(b); }); if (cand.size() > 6) cand.resize(6); }
            std::optional<QuestRoute> best; auto Rank = [&](const QuestRoute& r) { return std::tuple(!r.hasLegs, !r.blocks.empty(), r.length - (r.target.key == j->cur ? 15 : 0)); }; // 差不多远时沿用现在的目标，免得来回换
            for (auto& t : cand) { { std::lock_guard l(m_); if (quit_) return; } QuestRoute r; r.target = t; r.hasLegs = g->Find({(float)j->x, (float)j->y, (float)j->z}, {(float)t.x, (float)t.y, (float)t.z}, j->hasRules ? &j->rules : nullptr, r.legs, r.length, r.blocks); if (!r.hasLegs) r.length = D(t); if (!best || Rank(r) < Rank(*best)) best = std::move(r); }
            std::lock_guard l(m_); if (j->gen == gen_ && best) { planLast_ = best->target.key; plan_ = std::make_shared<Plan>(Plan{j->sig, std::move(*best), j->x, j->z}); runs_++; }
        } catch (const std::exception&) { g.reset(); } // 路线数据读不出来时只显示方向和直线距离
        std::lock_guard l(m_); busy_ = false;
    }
}
/// 路线还没算好时先给方向和直线距离：玩家选了任务就用那个任务里最近的，否则用所有任务里最近的。
void QuestGuide::Straight(double x, double z, const std::string& pick) {
    std::vector<const QuestTarget*> c; if (!pick.empty()) for (auto& t : targets) if (t.quest == pick || t.key == pick) c.push_back(&t); if (c.empty()) for (auto& t : targets) if (t.kind != QuestKind::New) c.push_back(&t); if (c.empty()) for (auto& t : targets) c.push_back(&t);
    auto b = *std::ranges::min_element(c, {}, [&](auto t) { return Flat(*t, x, z); }); for (auto t : c) if (t->key == last_ && Flat(*t, x, z) < Flat(*b, x, z) + 8) { b = t; break; } // 两个目标差不多远时不来回换
    last_ = b->key; route = std::make_shared<QuestRoute>(QuestRoute{*b, false, {}, Flat(*b, x, z), {}});
}

// ---- 开发检查用 ----
std::string QuestGuide::RouteTest(PathGraph& g, PathGraph::P3 me) {
    std::string sb; std::unordered_set<std::string> seen; std::vector<PathGraph::Leg> l; std::vector<PathGraph::Block> b; double len; auto one = [&](const std::string& t, const Marker& m) { if (m.x == 0 && m.z == 0) return; char k[200]; std::snprintf(k, 200, "%d,%d,%d", (int)m.x, (int)m.y, (int)m.z); if (!seen.insert(k).second) return; bool ok = g.Find(me, {(float)m.x, (float)m.y, (float)m.z}, nullptr, l, len, b); std::snprintf(k, 200, "%s %s,%s,%s ", ok ? (R0(len) + " 米").c_str() : "没有路线", R0(m.x).c_str(), R0(m.y).c_str(), R0(m.z).c_str()); sb += k + t + "\n"; };
    for (auto& d : defs) { for (auto& m : d.marks) one(d.title, m); for (auto& s : d.steps) for (auto& m : s.marks) one(d.title, m); } return sb;
}
std::unordered_map<int64_t, int64_t> QuestGuide::Sample(int n) { std::unordered_map<int64_t, int64_t> q; for (auto& d : defs) { if (d.title.empty() || n <= 0) continue; for (auto& s : d.steps) if (std::ranges::any_of(s.marks, [](auto& m) { return m.src == 0 && m.x != 0 && m.conds.empty() && std::abs(m.x) < 600; })) { q[d.state] = 1; q[s.state] = 1; n--; break; } } return q; }
std::string QuestGuide::AcceptTest() {
    std::string sb; int bad = 0; auto T = [&](const std::string& n, bool ok) { if (!ok) bad++; sb += (ok ? "通过 " : "失败 ") + n + "\n"; }; QuestGuide g;
    for (auto& d : defs) {
        auto mi = std::ranges::find_if(d.marks, [](auto& m) { return m.src == 2; }); if (d.title.empty() || mi == d.marks.end()) continue; auto& m = *mi; std::vector<QuestRaw> raw{{1, m.id, 0, d.id}}; std::unordered_map<int, V3> live{{m.id, {m.x, m.y, m.z}}}; Gates::State st; st.quests.emplace(); auto& q = *st.quests; for (auto& c : m.conds) if (c.id > 0) q[c.id] = c.invert ? c.state + 1 : c.state; q[d.state] = 0;
        auto Run = [&](int64_t state, bool near = true) { q[d.state] = state; g.SetTargets(state == 0 ? raw : std::vector<QuestRaw>{}, st, near ? live : std::unordered_map<int, V3>{}, m.x, m.z, true); return std::pair(std::ranges::any_of(g.targets, [](auto& t) { return t.kind == QuestKind::New; }), std::ranges::any_of(g.entries, [&](auto& e) { return e.id == std::to_string(d.id) && !e.isNew; })); };
        bool can = Gates::Pass(m.conds, st) == 1; if (can) { T(d.title + " 可接时显示“接”", Run(0).first); T(d.title + " NPC 不在场时不显示", std::ranges::any_of(d.marks, [](auto& k) { return !k.only || k.src != 2; }) || !Run(0, false).first); } T(d.title + " 接了以后变成进行中，不再显示“接”", Run(1) == std::pair(false, true)); T(d.title + " 完成后都不显示", Run(2) == std::pair(false, false));
    }
    int b = *MapData::BountyIds.begin(); Gates::State st; st.quests.emplace(); g.SetTargets(std::vector<QuestRaw>{{1, b, 0, 5}}, st, {}, 0, 0, true); T("有悬赏可接时标在悬赏图标上，不另画“接”", g.offers.contains(b) && g.targets.empty()); g.SetTargets(std::vector<QuestRaw>{}, st, {}, 0, 0, true); T("悬赏接完后标记消失", g.offers.empty()); return "失败 " + std::to_string(bad) + "\n" + sb;
}
} // namespace wm
