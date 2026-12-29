# 不息伴侣（Wicked Companion）

[English](#english) · [下载最新版](https://github.com/suins7/WickedCompanion/releases/latest) · [完整改动记录](UNOFFICIAL-CHANGES.md)

《恶意不息》（No Rest for the Wicked）测试版的**非官方**修改器，内置实时小地图。只有一个 exe，不往游戏目录放文件。

> ### 原作者和版权
>
> 本项目修改自 **MoonKnight（Venompool888 / venompool）** 的 [NRFW Open Beta External Trainer](https://github.com/Venompool888/nrfw-openbeta-trainer) **v0.4.7**。修改器本体的著作权归原作者所有。
>
> 这是**非官方衍生版**，不是原作者发布的，也没有得到原作者背书。本版的问题请在本仓库反馈，不要去打扰原作者。
>
> 原版官方下载：[GitHub](https://github.com/Venompool888/nrfw-openbeta-trainer/releases/latest) · [夸克网盘](https://pan.quark.cn/s/f2975fac53da)

> ### 永久免费，禁止倒卖
>
> 源码公开，任何人都可以免费下载、使用、分享，以及做非商业的二次开发。
>
> **严禁出售、倒卖、收费打包、付费进群、广告解锁或强制打赏，也不得删改原作者署名。** 如果您是花钱得到这个软件的，请立即退款并举报卖家。
>
> 二次开发必须同样免费，保留原作者署名和本提示，并写明改了什么。完整条款见 [LICENSE](LICENSE) 和 [NOTICE](NOTICE)。

![界面（演示模式）](docs/images/trainer.png)

## 在原版基础上改了什么

**新增**

| 功能 | 说明 |
| --- | --- |
| 内置小地图 | 移植自 [WickedMap](https://github.com/suins7/WickedMap)。显示资源点、宝箱、商人、钥匙和门、任务目标与路线。只读取游戏内存 |
| 采集钓鱼必完美 | 采矿、伐木、挖掘和钓鱼跳过小游戏，按完美结算 |
| 近战自动弹反 | 被近战打中时算弹反成功，并做出弹反动作，包括原本不能弹反的近战 |
| 远程自动闪避 | 投射物快命中时自动闪避，近战不触发。可以和自动弹反同时开 |

三个自动功能的开关在“核心与职业”页的“扩展”里，默认关闭，仅在离线单人时生效。

**删除**

- “无损钓鱼”开关。
- 全部键盘快捷键（F1–F7、小键盘和各种 Ctrl 组合键），避免和游戏 MOD 冲突。所有功能改用鼠标点击。

**调整**

- 修改器自身的更新改为只从本仓库检测和下载。汉化包仍从原作者的地址更新。
- 软件改名为“不息伴侣”，窗口标题和文件属性标明“非官方”，原作者的标题和署名完整保留。

除此以外，原版功能没有改动。原版说明见 [README.upstream.md](README.upstream.md)，其中的快捷键和“无损钓鱼”在本版不适用。

## 使用方法

1. 到 [Releases](https://github.com/suins7/WickedCompanion/releases/latest) 下载 `WickedCompanion_v版本号_unofficial.exe`。
2. 先关闭正在运行的原版或旧版修改器，再运行。
3. 启动游戏，进入离线单人存档。
4. 用鼠标打开需要的开关。小地图从顶栏的“小地图”按钮打开。

使用前请备份存档。

## 注意

- 适配游戏 BuildID 37081（PTR 测试版），Windows 10 / 11 64 位。游戏更新后可能失效。
- 请只在离线单人游戏中使用。
- 自动弹反的已知情况：正在挥武器或体力用光时，弹反动作可能较晚或不出现；做弹反动作时被原本不能弹反的招式打中，仍可能受伤。
- 原作者另有一个安卓伴侣 App（NRFW Open Beta Companion），和本软件不是同一个。它没有改动，本版也没有测试过它。
- 杀毒软件可能误报，因为修改器需要读写游戏内存。源码全部公开，可以自己编译。

## 从源码编译

需要 Windows x64、[Zig 0.17.1](https://ziglang.org/) 和 Node.js：

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

生成的文件在 `dist`，文件名沿用原版的命名。

## 许可

沿用原作者的[非商业署名许可](LICENSE)。游戏的图标和美术资源归游戏版权方所有。本项目与游戏开发商无关。

---

## English

**Wicked Companion** is an **unofficial derivative** of [NRFW Open Beta External Trainer](https://github.com/Venompool888/nrfw-openbeta-trainer) **v0.4.7** by **MoonKnight (Venompool888 / venompool)**, who holds the copyright to the trainer. It is not released or endorsed by the original author. Please report problems with this edition here, not to them.

**100% free, not for sale.** The source is public. Free sharing and non-commercial derivatives are allowed. Selling, paid bundling, paywalls, forced donations and removing the author's attribution are prohibited. If you paid for this, ask for a refund. See [LICENSE](LICENSE) and [NOTICE](NOTICE).

**Added**

- Built-in minimap ported from [WickedMap](https://github.com/suins7/WickedMap): resources, chests, merchants, keys and doors, quest targets and routes. It only reads game memory.
- Automatic perfect gathering and fishing.
- Automatic melee parry: melee hits count as parried and the parry animation plays, including attacks that normally cannot be parried.
- Automatic ranged dodge, for projectiles only.

The three automatic toggles are off by default and work only in offline single-player.

**Removed**: the lossless fishing toggle and every keyboard shortcut, to avoid conflicts with game mods.

**Changed**: the trainer updates only from this repository. The Chinese patch still updates from the original author's address.

It is not related to the original author's own Android app, NRFW Open Beta Companion.

Everything else is unchanged from the original; see [README.upstream.md](README.upstream.md). Full history: [UNOFFICIAL-CHANGES.md](UNOFFICIAL-CHANGES.md).

For game BuildID 37081 (PTR) on 64-bit Windows 10 or 11. Use it offline only and back up your save first. Close any other running trainer before starting this one.
