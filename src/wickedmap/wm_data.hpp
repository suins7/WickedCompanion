// 非官方衍生版新增文件：小地图（WickedMap，作者 suins7）。所属修改器原作者 MoonKnight (Venompool888 / venompool)，
// 官方地址 https://github.com/Venompool888/nrfw-openbeta-trainer 。永久免费，禁止倒卖，许可见根目录 LICENSE 与 NOTICE。
// 恶意不息小地图（WickedMap，作者 suins7）的 C++ 移植，作为非官方衍生版的新增部分并入本修改器。
// 数据：点位、区域底图、门和钥匙、设置。
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace wm {

// ---- 小工具 ----
std::wstring W(const std::string& utf8);
std::string U8(const std::wstring& wide);
/// 和 C# 的 "0" 格式一致：四舍五入，远离零。
std::string R0(double v);
double NowUtc(); // 1970 年起的秒数

/// 最小的 JSON 读取，只服务于内嵌数据和设置。
struct Json {
    enum class T : uint8_t { Null, Bool, Num, Str, Arr, Obj } type = T::Null;
    bool b = false; double n = 0; std::string s; std::vector<Json> a; std::vector<std::pair<std::string, Json>> o;
    static Json Parse(std::string_view text); // 格式不对时抛 std::runtime_error
    const Json& operator[](size_t i) const;
    const Json* Find(std::string_view key) const;
    double Num(double d = 0) const { return type == T::Num ? n : type == T::Bool ? b : d; }
    int Int() const { return static_cast<int>(static_cast<int64_t>(Num())); }
    int64_t Id() const { return type == T::Str ? std::strtoll(s.c_str(), nullptr, 10) : static_cast<int64_t>(Num()); }
};

/// 内嵌数据包。Init 只需调用一次；数据在程序映像里，一直有效。
namespace Pak {
bool Init(const void* data, size_t size);
bool InitFromResource(void* module, int id);
std::vector<uint8_t> Read(const std::string& name); // 找不到时抛 std::runtime_error
std::string Text(const std::string& name);
}

// ---- 点位 ----
enum Cat : int8_t { Key, KeyItem, Chest, Glow, Door, BossDoor, Wood, Copper, Iron, Silver, Dig, Fish, Herb, Mushroom, Veg, Crab, Whisper, Merchant, Bounty, Fire, Exit, Ladder, Bed, Work, PublicBox, Other, CatCount };
struct Style { const char* name; const wchar_t* glyph; uint32_t rgb; int group; };
extern const Style kStyles[CatCount];
extern const wchar_t* const kGroups[4];
Cat CatOf(std::string_view name);

struct Pt {
    std::string id, kind, raw, area, shop; Cat cat = Other; double x = 0, y = 0, z = 0; int guid = 0, variant = 0, tier = 0; bool once = false, takeable = false;
    Pt* rep = nullptr; std::vector<Pt*> members;
    bool here = false, absent = false, opened = false, random = false; double lx = 0, ly = 0, lz = 0;
    bool Npc() const { return cat == Merchant || cat == Bounty; }
    void ResetLive() { here = absent = false; lx = x; ly = y; lz = z; }
};
struct Region {
    std::string file, name; double x0 = 0, z0 = 0, x1 = 0, z1 = 0, y0 = 0, y1 = 0, scale = 1;
    bool Contains(double x, double z) const { return x >= x0 && x <= x1 && z >= z0 && z <= z1; }
    double Area() const { return (x1 - x0) * (z1 - z0); }
};

// ---- 门和钥匙 ----
struct GateRule { std::string fwd, back; bool Free() const { return fwd.empty() && back.empty(); } };
namespace Gates {
enum class Type { Door, Bridge, Ladder, Teleport };
struct Cond { int64_t id; int state; bool invert, isOr; };
struct Variant { int guid; bool open; int mode, side; int64_t key; bool lever; std::vector<Cond> conds; };
struct Gate { Type type; double x, y, z, fx, fz; std::vector<Variant> variants; std::vector<Cond> conds; int64_t key = 0; };
struct KeyInfo { int64_t id; int box; std::vector<Cond> conds; std::vector<const Gate*> doors; };
enum class KeyState { Unknown, There, NotYet, Have, Used, Missing };
struct State {
    std::unordered_map<int, bool> live, saved, boxes;
    std::optional<std::unordered_map<int64_t, int64_t>> quests;
    std::optional<std::unordered_map<int64_t, int>> items;
    std::optional<bool> IsOpen(int g) const;
    int64_t Quest(int64_t id) const { if (!quests) return 0; auto i = quests->find(id); return i == quests->end() ? 0 : i->second; }
    int Item(int64_t id) const { if (!items) return 0; auto i = items->find(id); return i == items->end() ? 0 : i->second; }
};
extern std::vector<Gate> All;
extern std::unordered_map<int, KeyInfo> KeyBoxes;
extern std::unordered_map<int, const Gate*> DoorOf;
extern std::unordered_set<int> Doors, Ladders;
std::vector<Cond> ReadConds(const Json& e);
void Load();
/// 1 满足，0 不满足，-1 无法判断。
int Pass(const std::vector<Cond>& cs, const State& s);
/// 1 开着，0 关着，-1 没有读到。
int IsOpen(const Gate& g, const State& s);
KeyState StateOf(const KeyInfo& k, const State& s);
const char* Say(KeyState k);
std::vector<GateRule> Rules(const State& s);
}

// ---- 设置 ----
enum class Shape { Circle, Square };
enum class TipSide { Top, Bottom, Left, Right };
enum class Collected { Hide, Dim, Keep };
struct Settings {
    bool enabled = true; // 是否显示小地图（修改器里的总开关）
    Shape shape = Shape::Circle; double size = 300, opacity = .85, zoom = 3, icon = 15; bool placed = false; int px = 0, py = 0; // 位置为屏幕像素
    bool followGame = true, lootSpots = false, quests = true, questIcon = true, guardMouse = true, route = true, newQuests = false; std::string questPick;
    TipSide tip = TipSide::Bottom; bool rotate = false; double turn = 0; Collected collected = Collected::Hide; bool connect = true, autoCollect = true; double respawn = 60; bool timer = true, height = true;
    std::array<bool, CatCount> hidden{}; std::unordered_map<std::string, double> taken;
    Settings();
    void Clamp();
    std::string ToJson() const;
    bool FromJson(std::string_view text); // 也能读原版小地图的设置
    /// 存在注册表 HKCU\Software\WickedMapTrainer。第一次运行时读取原版小地图的设置作为初值，只读不改。
    void Load();
    void Save() const;
    bool own = false; // 只有 Load 过的才会写回
};

// ---- 全部地图数据 ----
namespace MapData {
extern std::vector<std::unique_ptr<Pt>> Points;
extern std::unordered_map<int, std::unique_ptr<Pt>> Loot;
extern std::map<int, Pt*> Spawned;
extern std::vector<Region> Regions;
extern std::unordered_set<int> MerchantIds, DoorIds, BountyIds;
void Load(); // 可重复调用，只有第一次生效
void ClearLive();
const Region* Find(double x, double y, double z);
std::string Zh(const std::string& regionName);
template <class F> void ForAll(F f) { for (auto& p : Points) f(*p); for (auto& [k, p] : Spawned) f(*p); }
}
} // namespace wm
