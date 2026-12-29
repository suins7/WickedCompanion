// 只读检查：连上正在运行的单人游戏，核对“采集钓鱼必完美”要用的动作数据读得对不对。不写入任何内容。
#define private public
#include "../src/wickedmap/wm_core.hpp"
#undef private
#include "../src/perfect_gather.hpp"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {
    namespace pg = nrfw::perfect_gather; wm::GameLink g; int64_t last = 0; int bad = 0;
    if (!g.Connect()) { printf("no link: %s\n", g.status.c_str()); return 2; }
    const ULONGLONG end = GetTickCount64() + (argc > 1 ? atoi(argv[1]) : 3) * 1000ULL; bool first = true;
    while (GetTickCount64() < end) {
        try {
            g.LoadTypes(); int act = g.Id("ActionComponent"), hero = g.Id("HeroComponent");
            auto q = g.Game(); if (!(g.Rd<int>(q + 0x2C0) & 2)) { printf("not solo\n"); return 2; }
            auto f = g.Open(g.P(g.P(q + 0x410) + 0x18) - 0 ? g.P(g.P(g.P(q + 0x410) + 0x18) + 0x18) : 0);
            int e = -1; for (int i = 1; i < f.cap && e < 0; i++) if (wm::GameLink::Has(f, i, hero) && wm::GameLink::Has(f, i, act)) e = i;
            if (e < 0) { printf("no hero\n"); return 2; }
            auto a = g.Comp(f, e, act, pg::kActionComponentSize); auto w = g.Rd<pg::ActionWindow>(a + pg::kWindowOffset);
            if (first) {
                first = false; auto heap = g.P(g.P(f.f + 0x58) + 0x10), list = g.P(heap + 0x10);
                printf("action id %d table-stored %d entity %d stride-ok 1\n", act, (g.flags_[act] & 2) != 0, e);
                printf("heap block %u shift %u count %d stride %d\n", g.Rd<unsigned>(heap + 0x38), g.Rd<unsigned>(heap + 0x44), g.Rd<int>(list + 8), g.Rd<int>(list + 12));
                printf("owner %d base action %lld inst base alloc %d ptr %x\n", g.Rd<int>(a + 0x2A8), (long long)g.Rd<int64_t>(a + 0x298), g.Rd<int>(a + 0x2D8), g.Rd<unsigned>(a + 0x2F8));
                if (g.Rd<int>(a + 0x2A8) != e) { printf("OWNER MISMATCH\n"); bad++; }
            }
            if (w.action != last) { last = w.action; printf("action %lld time %.3f state %d alloc %d ptr %x kind %d\n", (long long)w.action, w.time / 65536.0, w.stateIndex, w.instanceSize, w.instance, (int)pg::Classify(w)); fflush(stdout); }
        } catch (...) { bad++; }
        Sleep(15);
    }
    printf("read errors %d\n", bad); return bad > 5;
}
