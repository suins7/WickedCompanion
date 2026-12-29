# 非官方衍生版说明（不息伴侣 1.0）

本版本基于 MoonKnight（Venompool888 / venompool）的《恶意不息 Open Beta 修改器》v0.4.7（提交 99804bf）修改而来，**不是官方发布，也没有得到原作者背书**。
官方免费下载地址：<https://github.com/Venompool888/nrfw-openbeta-trainer>，<https://pan.quark.cn/s/f2975fac53da>

原作者的署名、LICENSE、NOTICE、免费与防倒卖提示都原样保留。本衍生版沿用同一许可：永久免费，禁止出售、收费打包或去掉署名。

## 改动

### 1.0（2026-12-30）

- 第一个公开发布的版本，功能和 0.7.0 相同。下面 0.1.0 到 0.7.0 是公开前的开发记录。
- 恢复修改器自身的更新，改为只从本版的仓库 <https://github.com/suins7/WickedCompanion> 检测和下载，不会被官方版覆盖。下载后核对 SHA-256。汉化包更新仍用原作者的地址。
- 软件名定为“不息伴侣”（Wicked Companion）。之前没有公开的测试版叫“小地图合并版”。
- “更新”页新增“原作者官方版”按钮，原有的官方 GitHub、夸克网盘、QQ 闪传地址都保留，并标明是原版。

### 0.7.0（2026-12-30）

- 必定弹反时补上弹反动作：被近战打中时如果主角没有在做弹反动作，立刻补一个并面向那个敌人，直到动作真的出来。
- 开关打开期间，主角被打中后不能按弹反的时间从 0.35 秒缩短到 0.05 秒，弹反后的冷却为 0；关闭开关或修改器退出时还原。

### 0.6.0（2026-12-30）

- “近战自动弹反”改为必定成功：给主角加上游戏自带的“武器弹反”状态，并临时放宽游戏的一处判断（`src/parry_guard.hpp`），主角站着、走路、出招时被近战打中都算弹反，包括原本不能弹反的近战。投射物不算，仍由“远程自动闪避”处理。
- 仍会尽量提前按弹反键做出动作；开关打开期间，主角弹反动作全程、任何方向都有效。
- 仅限离线单人。代码和数值在关闭开关或修改器退出时还原；发现游戏代码和预期不同就不改，只按弹反键。

### 0.5.0（2026-12-29）

- “近战自动格挡”改为“近战自动弹反”：敌人的近战武器快碰到主角时，替玩家按一次弹反并面向敌人。“远程自动闪避”不变，两个开关仍可单独或同时打开。仅限离线单人。
- 命中时间按每一招的武器轨迹计算（`src/parry_data.inc`，由游戏数据生成，游戏更新后需要重新生成）。游戏标为不能弹反的攻击不会触发。
- 只写主角当前几帧的按键和朝向，过期自动失效，不改配置。

### 0.4.0（2026-12-29）

- 新增两个独立开关（扩展页），可以单独开，也可以同时开。仅限离线单人。
  - “近战自动格挡”：敌人以主角为目标的近战攻击快打到时，替玩家按住格挡并面向敌人，打完松开。需要装备能格挡的武器或盾，体力照常消耗。
  - “远程自动闪避”：敌人的投射物快命中时，替玩家按一次闪避。近战攻击不触发闪避。
- 判断只读取游戏内存；输入只写主角当前几帧的按键和朝向，过期自动失效，不改配置（`src/combat_assist.hpp`、`src/combat_assist.S`）。攻击时间和范围表由 `src/combat_data.inc` 提供，游戏更新后需要重新生成。

### 0.3.0（2026-12-29）

- 删除“无损钓鱼”开关（电脑界面、网页和手机页面、接口）。“仅钓稀有鱼”和“采集钓鱼必完美”保留。
- 取消全部键盘快捷键，避免和游戏 MOD 冲突：F1–F7、小键盘、Ctrl+K、Ctrl+F、Ctrl+1–5，以及小地图的 Ctrl+Alt 组合键；网页里的 Ctrl 组合键也一并取消。所有功能改用鼠标点按钮。
- 小地图设置里新增“锁定小地图”勾选框，代替原来的 Ctrl+Alt+L。
- 官方说明里提到的快捷键在本版都不适用。

### 0.2.0（2026-12-29）

- 新增开关“采集钓鱼必完美”（扩展页）：采矿、伐木、挖掘和钓鱼跳过小游戏，直接按完美结算。仅限离线单人。只改主角当前动作的临时数据，不改配置和游戏代码（`src/perfect_gather.hpp`）。

### 0.1.0

- 新增内置小地图（`src/wickedmap/`，移植自 WickedMap，作者 suins7）：资源点、宝箱、钥匙和门、任务目标与路线、任务面板、设置窗口。小地图只读取游戏内存，不写入。
- 顶栏新增“小地图”按钮，搜索命令里新增两项。
- 关闭修改器自身的自动更新，避免被官方版覆盖而丢失小地图。汉化包更新不变。
- 窗口标题和文件属性标明“非官方”。
- 除以上所列，其他修改功能没有改动。

---

Wicked Companion (不息伴侣) is an unofficial derivative of NRFW Open Beta Trainer v0.4.7 by MoonKnight (Venompool888). Not an official release and not endorsed by the author. Adds a built-in read-only minimap, an automatic perfect gathering/fishing toggle, and separate automatic melee parry and ranged dodge toggles. Removes the lossless fishing toggle and every keyboard shortcut. Trainer updates come from this edition's own repository. Same non-commercial, attribution-preserving license; 100% free, not for sale.
