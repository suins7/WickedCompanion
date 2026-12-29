// 非官方衍生版新增文件：小地图（WickedMap，作者 suins7）。所属修改器原作者 MoonKnight (Venompool888 / venompool)，
// 官方地址 https://github.com/Venompool888/nrfw-openbeta-trainer 。永久免费，禁止倒卖，许可见根目录 LICENSE 与 NOTICE。
// 恶意不息小地图（WickedMap，作者 suins7）的 C++ 移植：对修改器的全部接口。小地图在自己的线程里运行。
#pragma once
#include <string>
struct HINSTANCE__;

namespace wm {
/// resourceId 是数据包 wickedmap.pak 的资源编号。失败时返回 false，不影响修改器其他功能。
bool Start(HINSTANCE__* instance, int resourceId);
void Stop();
void Toggle();       // 显示或隐藏小地图
void OpenSettings(); // 打开小地图设置
bool Enabled();      // 小地图总开关
/// 开发检查用：不建窗口，把各种画面画成 PNG。
std::string DevShots(const std::wstring& dir);
} // namespace wm
