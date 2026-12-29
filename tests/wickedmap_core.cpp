// 小地图移植部分的检查：和原版 C# 程序比对数据和路线。用法: wickedmap_core <pak> routes x y z 输出 | accept 输出 | points 输出 | settings
#include "../src/wickedmap/wm_core.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
using namespace wm;
static void Put(const char* f, const std::string& s) { std::ofstream(f, std::ios::binary) << s; }
int main(int c, char** v) {
    std::ifstream f(v[1], std::ios::binary); static std::vector<char> pak((std::istreambuf_iterator<char>(f)), {}); if (c < 3 || !Pak::Init(pak.data(), pak.size())) { puts("pak"); return 1; }
    auto T = [t = std::chrono::steady_clock::now()]() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); };
    MapData::Load(); QuestGuide::LoadTargets(); printf("data %.0f ms, points %zu loot %zu regions %zu gates %zu keys %zu\n", T(), MapData::Points.size(), MapData::Loot.size(), MapData::Regions.size(), Gates::All.size(), Gates::KeyBoxes.size()); std::string m = v[2];
    if (m == "routes") { PathGraph g; g.Load(); printf("graph %.0f ms\n", T()); Put(v[6], QuestGuide::RouteTest(g, {(float)atof(v[3]), (float)atof(v[4]), (float)atof(v[5])})); printf("routes %.0f ms\n", T()); }
    if (m == "accept") Put(v[3], QuestGuide::AcceptTest());
    if (m == "points") { std::string s; for (auto& p : MapData::Points) s += p->id + "|" + kStyles[p->cat].name + "|" + std::to_string(p->variant) + "|" + (p->takeable ? "1" : "0") + (p->once ? "1" : "0") + "|" + p->rep->id + "\n"; Put(v[3], s); }
    if (m == "settings") { Settings a; a.taken["1@-0,3"] = 1767000000; a.questPick = "a\"\\中"; a.hidden[Chest] = true; a.zoom = 2.5; a.placed = true; a.px = -50; Settings b; bool ok = b.FromJson(a.ToJson()) && b.ToJson() == a.ToJson() && b.taken.at("1@-0,3") == 1767000000 && b.questPick == a.questPick && b.px == -50 && b.hidden[Chest] && !b.FromJson("{bad"); puts(ok ? "PASS settings" : "FAIL settings"); Settings s; std::ifstream i(v[3]); std::string t((std::istreambuf_iterator<char>(i)), {}); printf("import %d taken %zu size %.0f hidden %d\n", s.FromJson(t), s.taken.size(), s.size, (int)std::count(s.hidden.begin(), s.hidden.end(), true)); return ok ? 0 : 1; }
    if (m == "follow") { // 模拟走路：每次读取都要立刻有路线，线头在人身上
        PathGraph g; g.Load(); std::vector<PathGraph::Leg> l; std::vector<PathGraph::Block> b; double len; PathGraph::P3 from{202.72f, 41.43f, 158.82f}, to{182.88f, 65.25f, 440.31f}; if (!g.Find(from, to, nullptr, l, len, b)) { puts("FAIL no route"); return 1; } QuestGuide q; QuestTarget t; t.key = "t"; t.x = to.x; t.y = to.y; t.z = to.z; q.targets = {t}; size_t i = 0; double seg = 0, worst = 0, first = -1, slow = 0; int n = 0, miss = 0; double t0 = T();
        while (T() - t0 < 12000) { seg += .2; while (i + 1 < l.size() && seg > PathGraph::D3(l[i].a, l[i].b)) seg -= PathGraph::D3(l[i].a, l[i].b), i++; double L = std::max(.01, PathGraph::D3(l[i].a, l[i].b)), k = std::min(1., seg / L); double x = l[i].a.x + (l[i].b.x - l[i].a.x) * k, y = l[i].a.y + (l[i].b.y - l[i].a.y) * k, z = l[i].a.z + (l[i].b.z - l[i].a.z) * k; double u = T(); q.Update(x, y, z, "", {}); slow = std::max(slow, T() - u); if (q.route && q.route->hasLegs) { if (first < 0) first = (T() - t0) / 1000; n++; worst = std::max(worst, PathGraph::D3(q.route->legs[0].a, {(float)x, (float)y, (float)z})); } else if (first >= 0) miss++; std::this_thread::sleep_for(std::chrono::milliseconds(33)); }
        printf("%s first %.1f s, drawn %d, missing %d, head off %.2f m, slowest %.1f ms, runs %d\n", miss == 0 && n > 0 && worst < .5 ? "PASS follow" : "FAIL follow", first, n, miss, worst, slow, q.Runs()); }
    if (m == "link") { GameLink g; auto s = g.Read(true); printf("%s\n", g.status.c_str()); if (s) printf("%.1f %.1f %.1f entities %zu\n", s->x, s->y, s->z, s->entities.size()); }
}
