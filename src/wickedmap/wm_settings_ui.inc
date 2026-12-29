// 非官方衍生版新增文件：小地图（WickedMap，作者 suins7）。所属修改器原作者 MoonKnight (Venompool888 / venompool)，
// 官方地址 https://github.com/Venompool888/nrfw-openbeta-trainer 。永久免费，禁止倒卖，许可见根目录 LICENSE 与 NOTICE。
// 小地图设置窗口。每次按顺序排版一遍：同一段代码既负责画，也负责处理点击和拖动。
struct SetUi { Graphics* g; float x, w, y, scroll; PointF m; bool click, drag; int id = 0; bool changed = false; };
float setScroll = 0, setContent = 0; int setDrag = 0; bool setDown = false; PointF setMouse{-1, -1};
static constexpr float SetW = 500, SetH = 720;
bool Hot(SetUi& u, RectF r) const { return r.Contains(u.m); }
void UText(SetUi& u, const std::wstring& s, double size, bool bold, Color c, float x, float y, float w) { if (u.g) T.Draw(*u.g, s, size, bold, c, RectF(x, y, w + 3, 2000)); }
void UHead(SetUi& u, const wchar_t* t) { u.y += u.y > 20 ? 16 : 0; UText(u, t, 16, true, C(0xE6CB93), u.x, u.y, u.w); u.y += 28; }
void UNote(SetUi& u, const std::wstring& t, Color c = Soft) { UText(u, t, 12, false, c, u.x, u.y, u.w); u.y += T.Measure(t, 12, false, u.w).Height + 6; }
bool UCheck(SetUi& u, const std::wstring& t, bool& v, float x, float w, float h = 27, const Color* dot = nullptr) {
    RectF r(x, u.y, w, h); bool hot = Hot(u, r), hit = hot && u.click; if (hit) { v = !v; u.changed = true; }
    if (u.g) { float by = u.y + (h - 17) / 2; Round(*u.g, RectF(x + .5f, by, 17, 17), 4, v ? C(0x3C7FA3) : C(0x23272D), hot ? Edge : C(0x6A7280)); if (v) { Pen p(White, 2); PointF q[] = {{x + 4.5f, by + 8.5f}, {x + 7.8f, by + 12}, {x + 13.5f, by + 5.2f}}; u.g->DrawLines(&p, q, 3); } float tx0 = x + 25; if (dot) { Dot(*u.g, tx0 + 5, u.y + h / 2, 5, dot, nullptr); tx0 += 15; } auto z = T.Measure(t, 13, false); T.Draw(*u.g, t, 13, false, White, RectF(tx0, u.y + (h - z.Height) / 2, w, h), 0, false); } return hit;
}
bool UCheck(SetUi& u, const wchar_t* t, bool& v) { bool r = UCheck(u, t, v, u.x, u.w); u.y += 27; return r; }
bool UButton(SetUi& u, const std::wstring& t, float x) { auto z = T.Measure(t, 13, false); RectF r(x, u.y + 2, z.Width + 24, 28); bool hot = Hot(u, r); if (u.g) { Round(*u.g, r, 5, hot ? C(0x4A515D) : C(0x363C46), C(0x6A7280)); T.Draw(*u.g, t, 13, false, White, RectF(r.X + 12, r.Y + (28 - z.Height) / 2, z.Width + 4, 24), 0, false); } u.y += 34; return hot && u.click; }
template <class F> void USlide(SetUi& u, const wchar_t* t, double a, double b, double& v, F text) {
    int id = ++u.id; float x0 = u.x + 130, x1 = u.x + u.w - 62; RectF r(x0 - 8, u.y, x1 - x0 + 16, 28); if (u.click && Hot(u, r)) setDrag = id; if (setDrag == id && u.drag) { double n = a + (b - a) * std::clamp<double>((u.m.X - x0) / (x1 - x0), 0, 1); if (n != v) { v = n; u.changed = true; } }
    if (u.g) { float p = REAL(x0 + (x1 - x0) * std::clamp((v - a) / (b - a), 0., 1.)); UText(u, t, 13, false, White, u.x, u.y + 5, 128); Round(*u.g, RectF(x0, u.y + 12, x1 - x0, 4), 2, C(0x454C58)); Round(*u.g, RectF(x0, u.y + 12, std::max(4.f, p - x0), 4), 2, C(0x5AA9CC)); Dot(*u.g, p, u.y + 14, 7, &White, nullptr); T.Draw(*u.g, text(v), 13, false, White, RectF(u.x + u.w - 56, u.y + 5, 56, 22), 2, false); } u.y += 30;
}
int UPick(SetUi& u, const wchar_t* t, std::initializer_list<const wchar_t*> o, int v) {
    UText(u, t, 13, false, White, u.x, u.y + 6, 128); float x = u.x + 130; int i = 0; for (auto s : o) { auto z = T.Measure(s, 13, false); RectF r(x, u.y + 2, z.Width + 20, 26); bool hot = Hot(u, r); if (hot && u.click && v != i) { v = i; u.changed = true; } if (u.g) { Round(*u.g, r, 5, v == i ? C(0x3C7FA3) : hot ? C(0x3A414C) : C(0x2A2F37), v == i ? C(0x7FC4E4) : C(0x59616E)); T.Draw(*u.g, s, 13, false, White, RectF(r.X + 10, r.Y + (26 - z.Height) / 2, z.Width + 4, 24), 0, false); } x += r.Width + 6; i++; } u.y += 32; return v;
}
/// action 返回要在排版结束后再做的事，避免弹窗时排到一半。
int Layout(SetUi& u) {
    int action = 0; auto Pct = [](double v) { return Num(v * 100) + L"%"; }; auto Int = [](double v) { return Num(v); };
    UHead(u, L"小地图"); UCheck(u, L"显示小地图", S.enabled); bool locked = !unlocked; if (UCheck(u, L"锁定小地图（鼠标可穿透；想移动或点地图时取消勾选）", locked)) SetUnlocked(!locked); UCheck(u, L"读取我的位置（只读，仅离线单人）", S.connect); UNote(u, L"小地图自己只读取游戏内存，不写入。当前状态：" + (S.connect ? status.empty() ? L"未连接游戏" : status : L"已关闭"));
    UHead(u, L"跟随游戏"); UCheck(u, L"切出或最小化游戏时隐藏小地图", S.followGame); UCheck(u, L"鼠标在小地图上时不操作游戏", S.guardMouse);
    UHead(u, L"任务指引"); UCheck(u, L"显示当前任务的目标点（需连接游戏）", S.quests); UCheck(u, L"画出去目标的路线", S.route); UCheck(u, L"也显示可以接的新任务", S.newQuests); UCheck(u, L"在小地图边上显示任务图标", S.questIcon);
    UNote(u, L"点小地图边上的“任务”图标可以选择要指引的任务，默认指向最近的，也可以选“不指引任务”。路线优先走宽的路，会绕开梯子、攀爬、跳下和窄路；没有别的路时才走，路线上的小箭头朝下是要跳下去，朝上是要攀爬或爬梯子。没打开的门也会绕开，绕不开时用红色标记标出。");
    UHead(u, L"外观"); S.shape = Shape(UPick(u, L"形状", {L"圆形", L"方形"}, (int)S.shape)); USlide(u, L"大小", 140, 900, S.size, Int); USlide(u, L"透明度", .15, 1, S.opacity, Pct); USlide(u, L"缩放", .4, 16, S.zoom, [](double v) { wchar_t b[16]; swprintf(b, 16, L"%.1f", v); return std::wstring(b); }); USlide(u, L"图标大小", 8, 32, S.icon, Int);
    S.rotate = UPick(u, L"方向", {L"固定朝北", L"跟随角色"}, S.rotate) == 1; double turn = S.turn; USlide(u, L"地图旋转角度", -180, 180, turn, [](double v) { return Num(v) + L"°"; }); S.turn = std::round(turn / 5) * 5; UCheck(u, L"标出目标比你高还是低", S.height); S.tip = TipSide(UPick(u, L"图标说明的位置", {L"上方", L"下方", L"左侧", L"右侧"}, (int)S.tip)); UNote(u, L"鼠标停在图标上时，说明显示在小地图外的这一侧；那一侧屏幕放不下时，自动换到放得下的一侧。");
    UHead(u, L"采集或打开后的点"); S.collected = Collected(UPick(u, L"显示方式", {L"消失", L"变灰", L"保持不变"}, (int)S.collected)); UCheck(u, L"自动识别已采集（需连接游戏）", S.autoCollect); USlide(u, L"预计恢复（分钟）", 1, 240, S.respawn, Int); UCheck(u, L"变灰时显示剩余分钟", S.timer); if (UButton(u, L"清空采集记录（" + std::to_wstring(S.taken.size()) + L"）", u.x)) action = 1;
    UHead(u, L"显示哪些点"); UCheck(u, L"用小圆点标出宝箱和发光物品可能刷新的位置", S.lootSpots); static std::array<int, CatCount> cnt = [] { std::array<int, CatCount> a{}; for (auto& p : MapData::Points) if (p->rep == p.get()) a[p->cat]++; return a; }();
    for (int gr = 0; gr < 4; gr++) { u.y += 4; UText(u, kGroups[gr], 12, false, Soft, u.x, u.y, u.w); u.y += 20; int n = 0; for (int c = 0; c < CatCount; c++) if (kStyles[c].group == gr) { bool on = !S.hidden[c]; Color dot = C(kStyles[c].rgb); if (UCheck(u, W(kStyles[c].name) + (c == Chest || c == Glow ? L"" : L"（" + std::to_wstring(cnt[c]) + L"）"), on, u.x + n % 3 * (u.w / 3), u.w / 3 - 4, 26, &dot)) S.hidden[c] = !on; if (++n % 3 == 0) u.y += 26; } if (n % 3) u.y += 26; }
    UHead(u, L"查看其他区域"); if (UButton(u, map.region ? L"正在看：" + W(MapData::Zh(map.region->name)) + L"  ▾" : L"选择区域  ▾", u.x)) action = 2;
    u.y += 8; UNote(u, L"虚线圈的点会随区域变化或任务出现，不一定每次都有。设置和采集记录存在注册表里，不生成文件，和单独的小地图软件互不影响。"); return action;
}
void PaintSettings() {
    RECT c; GetClientRect(hSet, &c); float q = GetDpiForWindow(hSet) / 96.f; if (!cSet.Size(c.right, c.bottom)) return; DrawSettings(c.right / q, c.bottom / q, q);
}
void DrawSettings(float w, float h, float q) { Bitmap bm(cSet.w, cSet.h, cSet.w * 4, PixelFormat32bppPARGB, (BYTE*)cSet.px); Graphics g(&bm); Quality(g, q); g.Clear(C(0x1C1F24)); auto st = g.Save(); g.TranslateTransform(0, -setScroll); SetUi u{&g, 20, w - 46, 16, setScroll, {setMouse.X, setMouse.Y + setScroll}, false, false}; Layout(u); setContent = u.y + 16; g.Restore(st); if (setContent > h) Round(g, RectF(w - 11, 3 + setScroll / setContent * (h - 6), 6, h / setContent * (h - 6)), 3, C(0x6A7280)); g.Flush(FlushIntentionSync); }
void SettingsInput(bool click, bool drag) {
    RECT c; GetClientRect(hSet, &c); float q = GetDpiForWindow(hSet) / 96.f; SetUi u{nullptr, 20, c.right / q - 46, 16, setScroll, {setMouse.X, setMouse.Y + setScroll}, click, drag}; bool en = S.enabled; int act = Layout(u); if (u.changed) { S.Clamp(); if (en != S.enabled) UpdateVisible(); wantRead = S.enabled && S.connect; rcv.notify_all(); if (!S.connect && map.player) { OnSnapshot(nullptr, ""); map.note = L"已关闭读取游戏"; } if (!S.connect) map.note = L"已关闭读取游戏"; SyncPanel(); Apply(); Dirty(); } InvalidateRect(hSet, nullptr, FALSE);
    if (act == 1 && MessageBoxW(hSet, L"清空后所有点会重新显示，无法撤销。确定清空？", L"清空采集记录", MB_OKCANCEL | MB_ICONWARNING) == IDOK) { S.taken.clear(); Dirty(); Invalidate(); }
    if (act == 2) { HMENU m = CreatePopupMenu(); std::vector<const Region*> v; for (auto& r : MapData::Regions) if (!r.name.empty()) { v.push_back(&r); AppendMenuW(m, MF_STRING | (&r == map.region ? MF_CHECKED : 0) | (v.size() % 24 == 1 && v.size() > 1 ? MF_MENUBARBREAK : 0), v.size(), W(MapData::Zh(r.name)).c_str()); } POINT p; GetCursorPos(&p); int i = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, hSet, nullptr); DestroyMenu(m); if (i > 0) ShowRegion(*v[i - 1]); }
}
void SetScroll(float v) { RECT c; GetClientRect(hSet, &c); setScroll = std::clamp(v, 0.f, std::max(0.f, setContent - c.bottom / (GetDpiForWindow(hSet) / 96.f))); InvalidateRect(hSet, nullptr, FALSE); }
void OpenSettings() {
    if (!hSet) { auto a = Screen(); float q = k; RECT r{0, 0, LONG(SetW * q), std::min(LONG(SetH * q), a.bottom - a.top - LONG(120 * q))}; DWORD st = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME; AdjustWindowRectExForDpi(&r, st, FALSE, WS_EX_TOPMOST, UINT(q * 96)); int w = r.right - r.left, h = r.bottom - r.top; hSet = CreateWindowExW(WS_EX_TOPMOST, L"WickedMapSettings", L"恶意不息小地图 设置", st, (a.left + a.right - w) / 2, (a.top + a.bottom - h) / 2, w, h, nullptr, nullptr, inst, nullptr); if (!hSet) return; BOOL d = TRUE; DwmSetWindowAttribute(hSet, 20, &d, sizeof d); setScroll = 0; ShowWindow(hSet, SW_SHOW); SetTimer(hSet, 1, 1000, nullptr); }
    SetForegroundWindow(hSet);
}
LRESULT OnSettings(HWND h, UINT m, WPARAM w, LPARAM l) {
    float q = GetDpiForWindow(h) / 96.f; if (m == WM_LBUTTONDOWN || m == WM_MOUSEMOVE || m == WM_LBUTTONUP) setMouse = {GET_X_LPARAM(l) / q, GET_Y_LPARAM(l) / q};
    switch (m) {
    case WM_PAINT: { PaintSettings(); PAINTSTRUCT p; HDC dc = BeginPaint(h, &p); if (cSet.dc) BitBlt(dc, 0, 0, cSet.w, cSet.h, cSet.dc, 0, 0, SRCCOPY); EndPaint(h, &p); return 0; } case WM_ERASEBKGND: return 1; case WM_TIMER: InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_LBUTTONDOWN: { RECT c; GetClientRect(h, &c); setDown = true; setDrag = 0; SetCapture(h); if (setMouse.X > c.right / q - 14 && setContent > c.bottom / q) { setDrag = -1; SetScroll((setMouse.Y / (c.bottom / q)) * setContent - c.bottom / q / 2); } else SettingsInput(true, true); return 0; }
    case WM_MOUSEMOVE: if (setDown && setDrag == -1) { RECT c; GetClientRect(h, &c); SetScroll((setMouse.Y / (c.bottom / q)) * setContent - c.bottom / q / 2); } else if (setDown && setDrag > 0) SettingsInput(false, true); else InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_LBUTTONUP: setDown = false; setDrag = 0; ReleaseCapture(); return 0; case WM_CAPTURECHANGED: setDown = false; setDrag = 0; return 0; case WM_MOUSEWHEEL: SetScroll(setScroll - GET_WHEEL_DELTA_WPARAM(w) * .6f); return 0; case WM_SIZE: SetScroll(setScroll); return 0;
    case WM_DPICHANGED: { auto r = (RECT*)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; } case WM_GETMINMAXINFO: ((MINMAXINFO*)l)->ptMinTrackSize = {LONG(480 * q), LONG(320 * q)}; return 0;
    case WM_KEYDOWN: if (w == VK_ESCAPE) DestroyWindow(h); return 0; case WM_DESTROY: hSet = nullptr; cSet.Free(); return 0;
    } return DefWindowProcW(h, m, w, l);
}
template <class P> void DevSettings(const std::wstring& dir, P png) { cSet.Size(int(SetW * 1.5f), int(SetH * 1.5f)); setScroll = 0; DrawSettings(SetW, SetH, 1.5f); float total = setContent; int i = 0; for (float s = 0; s < total; s += SetH - 40, i++) { setScroll = std::min(s, total - SetH); DrawSettings(SetW, SetH, 1.5f); png(cSet, dir + L"\\9_set" + std::to_wstring(i) + L".png", 0xFF000000); } }
