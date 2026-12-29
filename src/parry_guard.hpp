// 不息伴侣新增（非官方，2026-12-30）：近战必定弹反。
// Added by the unofficial Wicked Companion edition. Same license as the trainer: 100% free, see LICENSE and NOTICE.
//
// 游戏自带一个“武器弹反”状态（SpecialState.WeaponParry）：有这个状态的角色在自己挥砍时被打中，会直接算弹反。
// 这里给主角加上这个状态，并让 ActionData.CanParryDuringAttack 跳过“必须正在挥砍”的两项检查，
// 于是主角站着、走路、出招时被近战打中都算弹反。没有这个状态的敌人不受影响。
// 投射物（箭、法术弹）排除在外，仍然交给远程自动闪避。
// 只在离线单人、开关打开时改，由游戏自己的线程改和还原，见 toggle_update.S。
#pragma once

#include "il2cpp_resolver.hpp"
#include <array>
#include <cstring>

namespace nrfw::parry_guard {

inline constexpr size_t kProxyMask = 3;     // lea edx, [r8 + 0x10] 里的 0x10：排除哪些来源
inline constexpr size_t kTarget = 45;       // jne 的目标
inline constexpr size_t kWriteSize = kTarget + 4 - kProxyMask;
using Window = std::array<uint8_t, 51>;
struct Site {
    uintptr_t address = 0;
    uintptr_t writeSelf = 0;
    uintptr_t flushSelf = 0;
    Window original{};
    Window enabled{};
};
static_assert(offsetof(Site, original) == 24 && offsetof(Site, enabled) == 24 + 51);

inline Site Match(const ProcessMemory& proc, const ModuleInfo& image, uintptr_t method, uintptr_t writeSelf, uintptr_t flushSelf) {
    const auto inside = [&](uintptr_t address, size_t length) {
        return address >= image.base && length <= image.size && address - image.base <= image.size - length;
    };
    // -1 是调用或跳转的相对地址，其余必须一字不差。
    static constexpr int16_t X = -1;
    static constexpr int16_t body[] = {
        0x48,0x89,0x5C,0x24,0x08, 0x48,0x89,0x74,0x24,0x10, 0x57, 0x48,0x83,0xEC,0x20,
        0x41,0x83,0x79,0x58,0x00, 0x49,0x8B,0xD8, 0x48,0x8B,0xFA, 0x48,0x8B,0xF1, 0x75,0x45,
        0x33,0xD2, 0x48,0x8B,0xCB, 0xE8,X,X,X,X, 0x84,0xC0, 0x74,0x37, 0x45,0x33,0xC0, 0x48,0x8B,0xCB,
        0x41,0x8D,0x50,0x10, 0xE8,X,X,X,X, 0x84,0xC0, 0x75,0x24,
        0x48,0x8B,0x93,0xE8,0,0,0, 0x45,0x33,0xC9, 0x49,0xB8,0,0,0,0,2,0,0,0, 0x48,0x8B,0xCF, 0xE8,X,X,X,X,
        0x84,0xC0, 0x0F,0x85,X,X,X,X, 0x32,0xC0,
        0x48,0x8B,0x5C,0x24,0x30, 0x48,0x8B,0x74,0x24,0x38, 0x48,0x83,0xC4,0x20, 0x5F, 0xC3};
    // 原来的后半段：是不是近战动作、是不是正在挥砍、是不是敌人。只保留最后一项。
    static constexpr int16_t cold[] = {
        0x33,0xD2, 0x48,0x8B,0xCE, 0xE8,X,X,X,X, 0x84,0xC0, 0x0F,0x84,X,X,X,X,
        0x4C,0x8B,0x8B,0xE8,0,0,0, 0x4C,0x8B,0xC7, 0x48,0x8B,0xD6, 0xE8,X,X,X,X, 0x3C,0x02, 0x0F,0x85,X,X,X,X,
        0x33,0xD2, 0x48,0x8B,0xCB, 0xE8,X,X,X,X, 0x4C,0x8B,0x83,0xE8,0,0,0, 0x45,0x33,0xC9, 0x48,0x8B,0xD0, 0x48,0x8B,0xCF, 0xE8,X,X,X,X,
        0x85,0xC0, 0x0F,0x94,0xC0, 0xE9,X,X,X,X};
    constexpr size_t kWindowAt = 51, kFail = 100, kReturn = 102, kTeams = 44;
    static_assert(std::size(body) == 118 && std::size(cold) == 85 && body[kWindowAt] == 0x41 && body[kFail] == 0x32 && cold[kTeams] == 0x33);
    std::array<uint8_t, std::size(body)> a{};
    std::array<uint8_t, std::size(cold)> b{};
    const auto same = [](const auto& bytes, const auto& pattern) {
        for (size_t i = 0; i < bytes.size(); ++i) if (pattern[i] >= 0 && bytes[i] != pattern[i]) return false;
        return true;
    };
    const auto rel32 = [](const uint8_t* p) { int32_t v = 0; std::memcpy(&v, p, 4); return v; };
    if (!writeSelf || !flushSelf || !inside(method, a.size()) || !proc.Read(method, a) || !same(a, body)) return {};
    const uintptr_t target = method + kFail + rel32(a.data() + kFail - 4);
    if (!inside(target, b.size()) || !proc.Read(target, b) || !same(b, cold) ||
        target + 18 + rel32(b.data() + 14) != method + kFail || target + 44 + rel32(b.data() + 40) != method + kFail ||
        target + 85 + rel32(b.data() + 81) != method + kReturn) return {};
    Site s{method + kWindowAt, writeSelf, flushSelf, {}, {}};
    std::memcpy(s.original.data(), a.data() + kWindowAt, s.original.size());
    s.enabled = s.original;
    s.enabled[kProxyMask] = 0x18; // Cascade | Projectile
    const int32_t to = rel32(a.data() + kFail - 4) + static_cast<int32_t>(kTeams);
    std::memcpy(s.enabled.data() + kTarget, &to, 4);
    return s;
}

inline Site Resolve(const ProcessMemory& proc, const Il2CppResolver& il, const ModuleInfo& image, uintptr_t writeSelf, uintptr_t flushSelf) {
    const auto quantum = [&](const char* name) { return il.FindClass(proc, "moon.quantum.forsaken.dll", "Quantum", name); };
    const auto field = [&](uintptr_t cls, const char* name, int32_t unboxed) {
        int32_t offset = 0;
        return cls && il.GetFieldOffset(proc, cls, name, offset, false) && offset == unboxed + 0x10;
    };
    Il2CppMethodDesc method{};
    if (!field(quantum("DamageResponse"), "Type", 0x58) || !field(quantum("Damage"), "HitEntity", 0xE8) ||
        !field(quantum("SpecialStateComponent"), "SpecialState", 0) ||
        !il.FindMethod(proc, quantum("ActionData"), "CanParryDuringAttack", 3, method)) return {};
    return Match(proc, image, method.methodPointer, writeSelf, flushSelf);
}

} // namespace nrfw::parry_guard
