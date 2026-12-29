// 不息伴侣新增（非官方，2026-12-29）：采矿、伐木、挖掘、钓鱼自动完美。
// Added by the unofficial Wicked Companion edition. Same license as the trainer: 100% free, see LICENSE and NOTICE.
//
// 只改主角“正在进行的动作”的临时数据，不改配置资产，也不改游戏代码：
// 动作结束后数据由游戏自己丢弃，所以关闭开关、退出或异常结束都没有需要还原的东西。
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace nrfw::perfect_gather {

// Quantum.ActionComponent（792 字节），层 1 是动作层。只读取 +0x250..+0x300 这一段。
inline constexpr int32_t kActionComponentSize = 792;
inline constexpr size_t kWindowOffset = 0x250;
#pragma pack(push, 1)
struct ActionWindow {
    int64_t time;            // +0x250 ActionRuntime.Time (FP)
    uint8_t pad258[0x28];
    int32_t stateIndex;      // +0x280 0 起手 1 循环 2 收尾
    uint8_t pad284[0x1C];
    int64_t action;          // +0x2A0 Data[1]，动作资产 GUID
    uint8_t pad2A8[0x34];
    int32_t instanceSize;    // +0x2DC ActionInstanceDataAllocation[1]
    uint8_t pad2E0[0x1C];
    uint32_t instance;       // +0x2FC ActionInstanceData[1]，帧堆指针
};
#pragma pack(pop)
static_assert(offsetof(ActionWindow, stateIndex) == 0x30 && offsetof(ActionWindow, action) == 0x50 &&
              offsetof(ActionWindow, instanceSize) == 0x8C && offsetof(ActionWindow, instance) == 0xAC &&
              sizeof(ActionWindow) == 0xB0);

// 镐、斧、铲的动作和它们的完美时刻（FP 秒）。锄头和镰刀没有这个小游戏。
struct GatherAction { int64_t guid; int64_t perfectTime; };
inline constexpr std::array<GatherAction, 8> kGatherActions{{
    { 426395963362653508LL, 40457}, {2733827541933114668LL, 64443}, {3968194177673414694LL, 64443}, // 镐
    { 732027226139236020LL, 61166}, {2437575754586532913LL, 62259}, {4404710600338967953LL, 62259}, // 斧
    { 961129547229460709LL, 68812}, {3139629253559411585LL, 67720},                                 // 铲
}};
inline constexpr int64_t kFishingAction = 2845722787071476918LL;

// OneShotToolActionInstanceData
inline constexpr int32_t kGatherInstanceSize = 88;
inline constexpr size_t kOffGatherState = 0x40;      // PerfectGatherResult，后面 +0x48 是指示条位置
inline constexpr int32_t kLandedPerfect = 11;
inline constexpr int64_t kGatherInputStart = 0x199A; // 游戏从 0.1 秒起才接受按键
inline constexpr int64_t kGatherLead = 0x5999;       // 完美时刻前 0.35 秒开始写，画面上更自然
inline constexpr int64_t kPerfectProgress = 0xF5C3;  // 指示条停在完美区（末尾 14%）里

// FishingToolActionInstanceData
inline constexpr int32_t kFishingInstanceSize = 360;
inline constexpr size_t kOffCatchProgress = 0xE8;
inline constexpr size_t kOffFishingElapsed = 0x108;
inline constexpr size_t kOffPeakTension = 0x128;     // 后面 +0x130 是 PerfectBank
inline constexpr size_t kOffTrackingFish = 0x164;
inline constexpr int64_t kFishingMinElapsed = 0x4000; // 咬钩 0.25 秒后再收，界面来得及出现
inline constexpr int64_t kFullProgress = 0x10000;
inline constexpr int64_t kFullPerfectBank = 1000 * 0x10000LL;

enum class Kind { None, Gather, Fishing };

constexpr Kind Classify(const ActionWindow& a) noexcept {
    if (a.instance == 0) return Kind::None;
    if (a.action == kFishingAction)
        return a.instanceSize >= kFishingInstanceSize && a.stateIndex != 2 ? Kind::Fishing : Kind::None;
    for (const auto& g : kGatherActions)
        if (a.action == g.guid) {
            const int64_t from = g.perfectTime - kGatherLead > kGatherInputStart ? g.perfectTime - kGatherLead : kGatherInputStart;
            return a.instanceSize >= kGatherInstanceSize && a.time > from && a.time <= g.perfectTime ? Kind::Gather : Kind::None;
        }
    return Kind::None;
}

} // namespace nrfw::perfect_gather
