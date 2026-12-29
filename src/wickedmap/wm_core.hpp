// 非官方衍生版新增文件：小地图（WickedMap，作者 suins7）。所属修改器原作者 MoonKnight (Venompool888 / venompool)，
// 官方地址 https://github.com/Venompool888/nrfw-openbeta-trainer 。永久免费，禁止倒卖，许可见根目录 LICENSE 与 NOTICE。
// 恶意不息小地图：寻路、只读连接游戏、任务指引、采集识别。
#pragma once
#include "wm_data.hpp"
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>
#include <condition_variable>

namespace wm {
/// 由游戏自带的可行走多边形组成的路线图。
class PathGraph {
public:
    enum Kind : uint8_t { Walk, Step, Drop, Ladder, Climb, Teleport, Bridge, Pass };
    struct P3 { float x = 0, y = 0, z = 0; bool operator==(const P3&) const = default; };
    struct Edge { int to; Kind kind; P3 a, b; float cost; };
    struct Leg { P3 a, b; Kind kind; };
    struct Block { double x, y, z; std::string why; int64_t key; };
    static double D3(P3 a, P3 b) { double x = double(a.x) - b.x, y = double(a.y) - b.y, z = double(a.z) - b.z; return std::sqrt(x * x + y * y + z * z); }
    void Load();
    int Locate(double x, double y, double z, double max, P3& at, const std::function<bool(int)>& ok = {}) const;
    /// 返回 false 表示没有找到可行路线。只能在一个线程里用。
    bool Find(P3 from, P3 to, const std::vector<GateRule>* rules, std::vector<Leg>& legs, double& length, std::vector<Block>& blocks);
private:
    std::vector<int> pv0_; std::vector<P3> verts_; std::vector<uint8_t> area_, wide_; std::vector<int> edge0_, first_, polyOf_, edgeOf_, block_; std::vector<Edge> edges_; std::unordered_map<int64_t, std::vector<int>> grid_; std::unordered_map<int, std::vector<int>> gates_; std::vector<std::pair<P3, P3>> tele_;
    std::vector<float> cost_; std::vector<int> prev_, stamp_; int run_ = 0;
    int Hit(int poly, const std::vector<GateRule>* rules, P3 p, P3 a, P3 b, Kind k) const; double Rough(int e) const;
};

struct QuestRaw { int list; int64_t target; int type; int64_t handle; };
struct V3 { double x, y, z; };
struct Snapshot {
    double x = 0, y = 0, z = 0, yaw = 0; bool full = false;
    struct Live { int guid; bool gone; }; struct Npc { int guid; bool spawned; double x, y, z; }; struct Drop { bool opened; std::string kind; };
    std::vector<Live> entities; std::vector<Npc> npcs; std::unordered_map<int, Drop> loot; Gates::State gate; std::optional<std::vector<QuestRaw>> quest; std::unordered_map<int, V3> questNpcs;
};

/// 只读读取游戏的当前帧：只申请 VM_READ 与 QUERY 权限，没有任何写入。只在离线单人时工作；偏移来自 BuildID 37081。
class GameLink {
public:
    static constexpr int kBuild = 37081; std::string status = "未连接游戏";
    ~GameLink() { Close(); }
    std::unique_ptr<Snapshot> Read(bool full);
private:
    void* h_ = nullptr; uint32_t pid_ = 0; int64_t base_ = 0; std::unordered_map<std::string, int> ids_; std::vector<int> flags_; std::unordered_map<int, bool> boxes_, saved_; std::optional<std::unordered_map<int64_t, int64_t>> prime_; double savedAt_ = 0, savedOk_ = 0;
    struct Tbl { std::array<uint64_t, 8> mask{}; std::array<uint16_t, 8> pre{}; int cols = 0, blockCap = 0; int64_t blockCols = 0; };
    struct Frame { int64_t f, store, sparse, tables; int cap, words, perPage; std::vector<int> info; std::vector<uint64_t> mask; std::unordered_map<int, Tbl> t; };
    bool Connect(); void Close(); void LoadTypes(); void Raw(int64_t a, void* b, size_t n) const; int64_t P(int64_t a) const; std::string Str(int64_t s) const;
    template <class T> T Rd(int64_t a) const { T v; Raw(a, &v, sizeof v); return v; }
    template <class T> std::vector<T> Arr(int64_t a, int64_t n) const;
    int Id(const char* n) const { auto i = ids_.find(n); return i == ids_.end() ? -1 : i->second; }
    int64_t Game() const; Frame Open(int64_t f) const; static bool Has(const Frame& f, int e, int c); int64_t Comp(Frame& f, int e, int c, int size) const;
    int64_t Shared(int64_t g) const; std::optional<std::vector<QuestRaw>> Quests(int64_t g) const; std::optional<std::unordered_map<int64_t, int>> Items(Frame& f, int hero) const; void Bag(int64_t store, int64_t ref, std::unordered_map<int64_t, int>& r) const; void Saved(int64_t g);
};

/// 用实体编号对照游戏当前帧，得出已加载区域里每个点的真实状态。
class Collector {
    std::unordered_map<std::string, int> loaded_; std::unordered_set<std::string> seen_; std::vector<std::pair<std::string, std::vector<Pt*>>> areas_;
public:
    bool Update(Settings& s, const Snapshot& snap, std::unordered_map<std::string, bool>& live); // 需要保存的采集记录有变化时返回 true
    void Reset() { loaded_.clear(); seen_.clear(); }
};

enum class QuestKind { New, TurnIn, Objective };
struct QuestTarget { std::string key; QuestKind kind = QuestKind::Objective; double x = 0, y = 0, z = 0; bool exact = false; std::string quest, title; };
struct QuestEntry { std::string id, title; bool isNew; std::vector<QuestTarget> targets; };
struct QuestRoute { QuestTarget target; bool hasLegs = false; std::vector<PathGraph::Leg> legs; double length = 0; std::vector<PathGraph::Block> blocks; };

/// 把游戏维护的任务目标换算成坐标，并在后台计算去目标的路线。
class QuestGuide {
public:
    static constexpr const char* Off = "-"; // 选任务时用这个值表示不指引
    QuestGuide(); ~QuestGuide();
    static void LoadTargets(); static void NpcIds(const std::vector<QuestRaw>& raw, std::unordered_set<int>& out);
    std::vector<QuestTarget> targets; std::vector<QuestEntry> entries; std::unordered_set<int> offers; bool ready = false; std::shared_ptr<const QuestRoute> route;
    void Clear();
    void SetTargets(const std::optional<std::vector<QuestRaw>>& raw, const Gates::State& gate, const std::unordered_map<int, V3>& live, double px, double pz, bool showNew);
    /// 每次读到位置都调用：立刻把路线接到人身上；走偏、目标或门的状态变了才在后台重算。
    void Update(double x, double y, double z, const std::string& pick, const Gates::State& gate);
    static std::string RouteTest(PathGraph& g, PathGraph::P3 me); static std::string AcceptTest(); static std::unordered_map<int64_t, int64_t> Sample(int n);
    int Runs(); static QuestRoute Follow(const QuestRoute& r, int& at, double x, double y, double z, double& off);
private:
    struct Plan { std::string sig; QuestRoute route; double x, z; };
    struct Job { int gen; double x, y, z; std::vector<QuestTarget> list; std::vector<GateRule> rules; bool hasRules, all; std::string sig, pick, cur; };
    void Straight(double x, double z, const std::string& pick); void Work();
    std::vector<GateRule> rules_; bool hasRules_ = false; double next_ = 0, choose_ = 0; std::string sig_, last_; std::shared_ptr<const Plan> shown_; int at_ = 0;
    std::mutex m_; std::condition_variable cv_; std::unique_ptr<Job> job_; bool busy_ = false, quit_ = false; int gen_ = 0, runs_ = 0; std::shared_ptr<const Plan> plan_; std::string planLast_; std::thread th_;
};
} // namespace wm
