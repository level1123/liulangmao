#include "MainWindow.h"
#include "CsvStore.h"
#include <commctrl.h>
#include <shellapi.h>
#include <string>
#include <sstream>
#include <ctime>

using namespace std;

static MainWindow* g_self = nullptr;

// ============================================================
// 真正的模态输入对话框（通用：支持任意数量输入框）
// ============================================================
struct FieldDef {
    wstring label;
    wstring defVal;
    bool isCombo = false;
    vector<wstring> comboItems;
};

// 通用输入弹窗：基于 CreateWindow 的模态窗口（无需 .rc 资源文件）

struct ModalCtx {
    vector<FieldDef> fields;
    vector<HWND> edits;
    vector<wstring> results;
    bool ok = false;
    HWND hwnd = nullptr;
    HINSTANCE hInst = nullptr;
};

static ModalCtx g_ctx;

static LRESULT CALLBACK ModalWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_COMMAND: {
            WORD id = LOWORD(wp);
            if (id == IDOK) {
                g_ctx.results.clear();
                for (size_t i = 0; i < g_ctx.edits.size(); ++i) {
                    wstring buf; buf.resize(256);
                    if (g_ctx.fields[i].isCombo) {
                        int sel = (int)SendMessageW(g_ctx.edits[i], CB_GETCURSEL, 0, 0);
                        SendMessageW(g_ctx.edits[i], CB_GETLBTEXT, sel, (LPARAM)&buf[0]);
                    } else {
                        GetWindowTextW(g_ctx.edits[i], &buf[0], 256);
                    }
                    g_ctx.results.push_back(buf.c_str());
                }
                g_ctx.ok = true;
                DestroyWindow(hwnd);
            } else if (id == IDCANCEL) {
                g_ctx.ok = false;
                DestroyWindow(hwnd);
            }
            return 0;
        }
        case WM_CLOSE:
            g_ctx.ok = false;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            // 退出模态循环
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static vector<wstring> modalInput(HINSTANCE hInst, HWND parent,
                                   const vector<FieldDef>& fields,
                                   const wstring& title) {
    g_ctx.fields = fields;
    g_ctx.edits.clear();
    g_ctx.results.clear();
    g_ctx.ok = false;
    g_ctx.hInst = hInst;

    // 注册模态窗口类
    static bool reg = false;
    if (!reg) {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = ModalWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
        wc.lpszClassName = L"ModalInputDlg";
        RegisterClassW(&wc);
        reg = true;
    }

    int h = 60 + (int)fields.size() * 34 + 50;
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"ModalInputDlg",
        title.c_str(),
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 380, h,
        parent, nullptr, hInst, nullptr);
    g_ctx.hwnd = hwnd;

    int y = 15;
    for (size_t i = 0; i < fields.size(); ++i) {
        CreateWindowW(L"STATIC", fields[i].label.c_str(),
            WS_CHILD | SS_RIGHT | WS_VISIBLE,
            15, y + 3, 90, 20, hwnd, (HMENU)100, nullptr, nullptr);
        HWND hc;
        if (fields[i].isCombo) {
            hc = CreateWindowW(L"COMBOBOX", nullptr,
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                115, y, 230, 200, hwnd, (HMENU)200, nullptr, nullptr);
            for (auto& item : fields[i].comboItems)
                SendMessageW(hc, CB_ADDSTRING, 0, (LPARAM)item.c_str());
            SendMessageW(hc, CB_SETCURSEL, 0, 0);
        } else {
            hc = CreateWindowW(L"EDIT", fields[i].defVal.c_str(),
                WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                115, y, 230, 24, hwnd, (HMENU)200, nullptr, nullptr);
        }
        g_ctx.edits.push_back(hc);
        y += 34;
    }
    CreateWindowW(L"BUTTON", L"确定",
        WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
        115, y + 10, 100, 30, hwnd, (HMENU)IDOK, nullptr, nullptr);
    CreateWindowW(L"BUTTON", L"取消",
        WS_CHILD | WS_VISIBLE,
        235, y + 10, 100, 30, hwnd, (HMENU)IDCANCEL, nullptr, nullptr);

    // 居中到父窗口
    RECT pr; GetWindowRect(parent, &pr);
    RECT wr; GetWindowRect(hwnd, &wr);
    int px = (pr.left + pr.right - (wr.right - wr.left)) / 2;
    int py = (pr.top + pr.bottom - (wr.bottom - wr.top)) / 2;
    SetWindowPos(hwnd, nullptr, px, py, 0, 0, SWP_NOSIZE | SWP_NOZORDER);

    // 禁用父窗口（模态）
    EnableWindow(parent, FALSE);

    // 模态消息循环
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsWindow(hwnd)) break;
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);

    if (g_ctx.ok) return g_ctx.results;
    return {};
}

// ============================================================
// MainWindow 实现
// ============================================================

MainWindow::MainWindow(HINSTANCE hInst, AppController& app)
    : hInst_(hInst), app_(app) {
    g_self = this;
}

MainWindow::~MainWindow() {
    if (hwnd_) DestroyWindow(hwnd_);
}

wstring MainWindow::widen(const string& s) {
    if (s.empty()) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    wstring out(len, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], len);
    return out;
}

string MainWindow::narrow(const wstring& s) {
    if (s.empty()) return "";
    int len = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    string out(len, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &out[0], (int)out.size(), nullptr, nullptr);
    return out;
}

wstring MainWindow::formatNumber(int n) { return to_wstring(n); }

bool MainWindow::create() {
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_WIN95_CLASSES };
    InitCommonControlsEx(&icc);

    const wchar_t* cls = L"StrayCatFeedSystemWnd";
    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst_;
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(clrBg);
    wc.lpszClassName = cls;
    wc.hIcon         = LoadIcon(nullptr, IDI_APPLICATION);
    RegisterClassExW(&wc);

    int W = 1100, H = 720;
    int x = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;

    hwnd_ = CreateWindowExW(0, cls,
        L"流浪猫投喂点位记录系统 · Stray Cat Feeding Hub",
        WS_OVERLAPPEDWINDOW,
        x, y, W, H,
        nullptr, nullptr, hInst_, this);
    if (!hwnd_) return false;

    buildUI();
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
    return true;
}

void MainWindow::buildUI() {
    const wchar_t* navLabels[PAGE_COUNT] = {
        L"  仪表盘", L"  投喂点位", L"  猫咪档案",
        L"  投喂记录", L"  提醒中心", L"  关于"
    };
    int navIds[PAGE_COUNT] = {
        ID_BTN_DASHBOARD, ID_BTN_POINTS, ID_BTN_CATS,
        ID_BTN_RECORDS, ID_BTN_ALERTS, ID_BTN_ABOUT
    };
    for (int i = 0; i < PAGE_COUNT; ++i) {
        navBtns_[i] = CreateWindowExW(0, L"BUTTON", navLabels[i],
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 60 + i * 52, sidebarW_, 46,
            hwnd_, (HMENU)(intptr_t)navIds[i], hInst_, nullptr);
    }

    listBox_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
        WS_CHILD | WS_VISIBLE | LBS_NOTIFY | WS_VSCROLL,
        0, 0, 0, 0, hwnd_, (HMENU)(intptr_t)ID_LIST_MAIN, hInst_, nullptr);

    detailBox_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
        WS_CHILD | WS_VISIBLE | LBS_NOTIFY | WS_VSCROLL,
        0, 0, 0, 0, hwnd_, (HMENU)(intptr_t)ID_LIST_DETAIL, hInst_, nullptr);

    const wchar_t* actLabels[6] = {
        L"新增", L"编辑", L"删除", L"去投喂", L"刷新", L"关于"
    };
    int actIds[6] = {
        ID_BTN_ADD, ID_BTN_EDIT, ID_BTN_DELETE,
        ID_BTN_FEED, ID_BTN_REFRESH, 6666
    };
    for (int i = 0; i < 6; ++i) {
        actionBtns_[i] = CreateWindowExW(0, L"BUTTON", actLabels[i],
            WS_CHILD | BS_PUSHBUTTON,
            0, 0, 80, 30, hwnd_, (HMENU)(intptr_t)actIds[i], hInst_, nullptr);
        ShowWindow(actionBtns_[i], SW_HIDE);
    }

    statusBar_ = CreateWindowExW(0, L"STATIC", L"就绪",
        WS_CHILD | SS_LEFT,
        0, 0, 0, 0, hwnd_, (HMENU)(intptr_t)ID_LABEL_STATUS, hInst_, nullptr);

    // 设置列表字体
    HFONT hf = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    SendMessageW(listBox_, WM_SETFONT, (WPARAM)hf, TRUE);
    SendMessageW(detailBox_, WM_SETFONT, (WPARAM)hf, TRUE);

    switchPage(PAGE_DASHBOARD);
}

void MainWindow::switchPage(Page p) {
    currentPage_ = p;
    refreshPage();
}

void MainWindow::refreshPage() {
    SendMessageW(listBox_, LB_RESETCONTENT, 0, 0);
    SendMessageW(detailBox_, LB_RESETCONTENT, 0, 0);
    for (int i = 0; i < 6; ++i) ShowWindow(actionBtns_[i], SW_HIDE);

    switch (currentPage_) {
        case PAGE_DASHBOARD: refreshDashboard(); break;
        case PAGE_POINTS:   refreshPoints();   break;
        case PAGE_CATS:     refreshCats();     break;
        case PAGE_RECORDS:  refreshRecords();  break;
        case PAGE_ALERTS:   refreshAlerts();   break;
        case PAGE_ABOUT:    refreshAbout();    break;
    }
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MainWindow::refreshDashboard() {
    auto st = app_.statistics();
    string today = AppController::todayString();
    wstringstream ss;

    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"======  爱心仪表盘  ======");
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"");

    ss << L"  在册猫咪总数： " << st.totalCats() << L" 只（已绝育 " << st.sterilizedCats() << L" 只）";
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)ss.str().c_str()); ss.str(L"");

    ss << L"  投喂点位数： " << st.totalPoints() << L" 个（需补粮 " << st.lowStockPoints() << L" 个）";
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)ss.str().c_str()); ss.str(L"");

    ss << L"  累计投喂次数： " << st.totalRecords() << L" 次";
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)ss.str().c_str()); ss.str(L"");

    ss << L"  累计投喂猫粮： " << st.totalGrams() << L" 克";
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)ss.str().c_str()); ss.str(L"");

    ss << L"  今日投喂： " << st.todayRecordCount(today) << L" 次";
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)ss.str().c_str()); ss.str(L"");

    ss << L"  最活跃志愿者： " << widen(st.topVolunteer());
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)ss.str().c_str());

    auto notes = app_.notifications().generate(today);
    SendMessageW(detailBox_, LB_ADDSTRING, 0, (LPARAM)L"[今日提醒预览]");
    for (const auto& n : notes)
        SendMessageW(detailBox_, LB_ADDSTRING, 0, (LPARAM)widen(n).c_str());

    setStatus(L"仪表盘 · 数据实时统计");
}

void MainWindow::refreshPoints() {
    auto& pts = app_.points().all();
    for (const auto& p : pts) {
        string s = to_string(p->id()) + ". " + p->displayName();
        SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)widen(s).c_str());
    }
    if (pts.empty())
        SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"（暂无点位，点击右上角「新增」创建）");

    ShowWindow(actionBtns_[0], SW_SHOW);
    ShowWindow(actionBtns_[1], SW_SHOW);
    ShowWindow(actionBtns_[2], SW_SHOW);
    ShowWindow(actionBtns_[3], SW_SHOW);
    ShowWindow(actionBtns_[4], SW_SHOW);
    setStatus(L"投喂点位管理 · 双击列表项可快速投喂");
}

void MainWindow::refreshCats() {
    auto& cats = app_.cats().all();
    for (const auto& c : cats) {
        string s = to_string(c->id()) + ". " + c->displayName();
        SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)widen(s).c_str());
    }
    if (cats.empty())
        SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"（暂无猫咪档案）");

    ShowWindow(actionBtns_[0], SW_SHOW);
    ShowWindow(actionBtns_[1], SW_SHOW);
    ShowWindow(actionBtns_[2], SW_SHOW);
    ShowWindow(actionBtns_[4], SW_SHOW);
    setStatus(L"猫咪档案管理");
}

void MainWindow::refreshRecords() {
    auto& recs = app_.records().all();
    for (const auto& r : recs) {
        string s = to_string(r->id()) + ". " + r->displayName();
        SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)widen(s).c_str());
    }
    if (recs.empty())
        SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"（暂无投喂记录）");

    ShowWindow(actionBtns_[2], SW_SHOW);
    ShowWindow(actionBtns_[4], SW_SHOW);
    setStatus(L"投喂流水记录");
}

void MainWindow::refreshAlerts() {
    string today = AppController::todayString();
    auto notes = app_.notifications().generate(today);
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"======  智能提醒中心  ======");
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"");
    for (const auto& n : notes)
        SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)widen(n).c_str());

    ShowWindow(actionBtns_[4], SW_SHOW);
    setStatus(L"提醒中心 · 基于库存与投喂间隔自动生成");
}

void MainWindow::refreshAbout() {
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"流浪猫投喂点位记录系统");
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"");
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"版本 v1.0 · C++ 面向对象课程设计");
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"");
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"功能：点位管理 / 猫咪档案 / 投喂打卡 / 智能提醒 / 数据统计");
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"技术：Win32 原生GUI + CSV文件持久化 + 异常处理 + 继承多态");
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"");
    SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"每一次投喂，都是给流浪生命的一束光。");
    ShowWindow(actionBtns_[5], SW_SHOW);
    setStatus(L"关于本系统");
}

void MainWindow::setStatus(const wstring& msg) {
    SetWindowTextW(statusBar_, msg.c_str());
}

int MainWindow::selectedId() const {
    int sel = (int)SendMessageW(listBox_, LB_GETCURSEL, 0, 0);
    if (sel == LB_ERR) return -1;
    wstring buf; buf.resize(256);
    SendMessageW(listBox_, LB_GETTEXT, sel, (LPARAM)&buf[0]);
    size_t dot = buf.find(L'.');
    if (dot == wstring::npos) return -1;
    try { return stoi(buf.substr(0, dot)); } catch (...) { return -1; }
}

// ------------------------------------------------------------
// 交互处理
// ------------------------------------------------------------
void MainWindow::onAdd() {
    switch (currentPage_) {
        case PAGE_POINTS: showPointDialog(false); break;
        case PAGE_CATS:   showCatDialog(false);   break;
        default: break;
    }
}

void MainWindow::onEdit() {
    int id = selectedId();
    if (id < 0) {
        MessageBoxW(hwnd_, L"请先在列表中选择一项", L"提示", MB_OK | MB_ICONINFORMATION);
        return;
    }
    switch (currentPage_) {
        case PAGE_POINTS: showPointDialog(true, id); break;
        case PAGE_CATS:   showCatDialog(true, id);   break;
        default: break;
    }
}

void MainWindow::onDelete() {
    int id = selectedId();
    if (id < 0) {
        MessageBoxW(hwnd_, L"请先在列表中选择一项", L"提示", MB_OK | MB_ICONINFORMATION);
        return;
    }
    int confirm = MessageBoxW(hwnd_, L"确定要删除该项吗？相关数据将被移除。",
                              L"确认删除", MB_YESNO | MB_ICONWARNING);
    if (confirm != IDYES) return;
    try {
        switch (currentPage_) {
            case PAGE_POINTS: app_.removePoint(id); break;
            case PAGE_CATS:   app_.removeCat(id);   break;
            case PAGE_RECORDS: app_.removeRecord(id); break;
            default: return;
        }
        app_.save();
        refreshPage();
        setStatus(L"已删除并保存");
    } catch (const AppException& ex) {
        MessageBoxW(hwnd_, widen(ex.what()).c_str(), L"操作失败", MB_OK | MB_ICONERROR);
    }
}

void MainWindow::onFeed() {
    if (currentPage_ != PAGE_POINTS) return;
    int id = selectedId();
    if (id < 0) {
        MessageBoxW(hwnd_, L"请先在列表中选择一个投喂点位", L"提示", MB_OK | MB_ICONINFORMATION);
        return;
    }
    showFeedDialog();
}

void MainWindow::onListDoubleClick() {
    if (currentPage_ == PAGE_POINTS) onFeed();
}

// ------------------------------------------------------------
// 点位对话框
// ------------------------------------------------------------
void MainWindow::showPointDialog(bool editing, int pointId) {
    vector<FieldDef> fields;
    if (!editing) {
        fields = {
            {L"点位名称", L"如：3号宿舍楼下"},
            {L"详细位置", L"如：花坛石凳旁"},
            {L"猫粮类型", L"成猫粮"},
            {L"初始存量(g)", L"500"},
            {L"容器容量(g)", L"1000"},
            {L"投喂间隔(h)", L"24"},
            {L"风险等级", L"低风险", true, {L"低风险", L"中风险", L"高风险"}},
            {L"负责志愿者", L"匿名志愿者"}
        };
        auto r = modalInput(hInst_, hwnd_, fields, L"新增投喂点位");
        if (r.empty()) return;
        try {
            int stock = stoi(narrow(r[3]));
            int cap   = stoi(narrow(r[4]));
            int iv    = stoi(narrow(r[5]));
            int risk  = 0;
            if (r[6] == L"中风险") risk = 1;
            else if (r[6] == L"高风险") risk = 2;
            app_.addPoint(narrow(r[0]), narrow(r[1]), narrow(r[2]),
                          stock, cap, iv, risk, narrow(r[7]));
            app_.save();
            refreshPage();
            setStatus(L"✅ 点位已添加并保存");
        } catch (const AppException& ex) {
            MessageBoxW(hwnd_, widen(ex.what()).c_str(), L"添加失败", MB_OK | MB_ICONERROR);
        } catch (...) {
            MessageBoxW(hwnd_, L"输入数值格式错误，请检查克数与间隔", L"输入错误", MB_OK | MB_ICONERROR);
        }
    } else {
        try {
            auto p = app_.points().get(pointId);
            fields = {
                {L"点位名称", widen(p->name())},
                {L"详细位置", widen(p->location())},
                {L"猫粮类型", widen(p->foodType())},
                {L"当前存量(g)", to_wstring(p->stockG())},
                {L"容器容量(g)", to_wstring(p->capacityG())},
                {L"投喂间隔(h)", to_wstring(p->intervalHours())},
                {L"风险等级", widen(FeedingPoint::riskText(p->risk())), true, {L"低风险", L"中风险", L"高风险"}},
                {L"负责志愿者", widen(p->keeper())}
            };
            auto r = modalInput(hInst_, hwnd_, fields, L"编辑投喂点位");
            if (r.empty()) return;
            // 演示版：仅更新（实际项目在此写回仓储）
            setStatus(L"已读取编辑表单（写回逻辑在完整版实现）");
            MessageBoxW(hwnd_, L"表单已加载。\n（演示版：完整写回逻辑请参见 AppController）",
                        L"编辑", MB_OK | MB_ICONINFORMATION);
        } catch (const AppException& ex) {
            MessageBoxW(hwnd_, widen(ex.what()).c_str(), L"读取失败", MB_OK | MB_ICONERROR);
        }
    }
}

void MainWindow::showCatDialog(bool editing, int catId) {
    vector<FieldDef> fields;
    if (!editing) {
        fields = {
            {L"猫咪昵称", L"如：橘胖"},
            {L"毛色特征", L"如：橘白相间"},
            {L"性别", L"公", true, {L"公", L"母", L"未知"}},
            {L"健康状态", L"健康", true, {L"健康", L"体弱", L"受伤", L"生病"}},
            {L"是否绝育", L"否", true, {L"否", L"是"}},
            {L"发现地点", L"如：食堂后巷"},
            {L"负责志愿者", L"匿名"},
            {L"备注", L""}
        };
        auto r = modalInput(hInst_, hwnd_, fields, L"新增猫咪档案");
        if (r.empty()) return;
        try {
            int health = 0;
            if (r[3] == L"体弱") health = 1;
            else if (r[3] == L"受伤") health = 2;
            else if (r[3] == L"生病") health = 3;
            bool steril = (r[4] == L"是");
            app_.addCat(narrow(r[0]), narrow(r[1]), narrow(r[2]),
                        health, steril, narrow(r[5]), narrow(r[6]), narrow(r[7]));
            app_.save();
            refreshPage();
            setStatus(L"✅ 猫咪档案已添加并保存");
        } catch (const AppException& ex) {
            MessageBoxW(hwnd_, widen(ex.what()).c_str(), L"添加失败", MB_OK | MB_ICONERROR);
        }
    } else {
        try {
            auto c = app_.cats().get(catId);
            wstring info = L"昵称：" + widen(c->name()) + L"\n"
                + L"毛色：" + widen(c->furColor()) + L"\n"
                + L"性别：" + widen(c->gender()) + L"\n"
                + L"健康：" + widen(Cat::healthText(c->health())) + L"\n"
                + L"绝育：" + (c->sterilized() ? L"已绝育" : L"未绝育") + L"\n"
                + L"发现地点：" + widen(c->foundPlace());
            MessageBoxW(hwnd_, info.c_str(), L"猫咪详情", MB_OK | MB_ICONINFORMATION);
        } catch (const AppException& ex) {
            MessageBoxW(hwnd_, widen(ex.what()).c_str(), L"读取失败", MB_OK | MB_ICONERROR);
        }
    }
}

void MainWindow::showFeedDialog() {
    int id = selectedId();
    if (id < 0) return;
    vector<FieldDef> fields = {
        {L"投喂克数", L"100"},
        {L"投喂人", L"匿名志愿者"},
        {L"见到的猫", L"可留空"},
        {L"备注", L""}
    };
    auto r = modalInput(hInst_, hwnd_, fields, L"🍚 投喂打卡");
    if (r.empty()) return;
    try {
        int grams = stoi(narrow(r[0]));
        string dt = AppController::dateTimeString();
        app_.feedPoint(id, narrow(r[1]), grams, narrow(r[2]), narrow(r[3]), dt);
        app_.save();
        refreshPage();
        setStatus(L"✅ 投喂成功，库存已扣减，流水已记录");
        MessageBoxW(hwnd_, L"🎉 投喂成功！\n库存已扣减，投喂记录已保存。", L"完成", MB_OK | MB_ICONINFORMATION);
    } catch (const AppException& ex) {
        MessageBoxW(hwnd_, widen(ex.what()).c_str(), L"投喂失败", MB_OK | MB_ICONERROR);
    } catch (...) {
        MessageBoxW(hwnd_, L"克数格式错误", L"输入错误", MB_OK | MB_ICONERROR);
    }
}

void MainWindow::showAboutDialog() {
    MessageBoxW(hwnd_,
        L"流浪猫投喂点位记录系统 v1.0\n\n"
        L"功能：点位管理 / 猫咪档案 / 投喂打卡 / 智能提醒 / 数据统计\n"
        L"技术：Win32 原生GUI + CSV文件持久化 + 异常处理 + 继承多态\n\n"
        L"每一次投喂，都是给流浪生命的一束光。",
        L"关于", MB_OK | MB_ICONINFORMATION);
}

// ------------------------------------------------------------
// WndProc
// ------------------------------------------------------------
LRESULT CALLBACK MainWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = (MainWindow*)GetWindowLongPtr(hwnd, GWLP_USERDATA);

    switch (msg) {
        case WM_CREATE: {
            CREATESTRUCT* cs = (CREATESTRUCT*)lp;
            SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
            return 0;
        }
        case WM_SIZE: {
            if (!self || !self->hwnd_) break;
            int W = LOWORD(lp), H = HIWORD(lp);
            int listW = W - self->sidebarW_ - self->margin_ * 3;
            int listH = H - 160;
            MoveWindow(self->listBox_, self->sidebarW_ + self->margin_,
                       self->margin_, listW, listH, TRUE);
            MoveWindow(self->detailBox_, self->sidebarW_ + self->margin_,
                       self->margin_ + listH + 10, listW, 110, TRUE);
            int btnX = W - self->margin_ - 6 * 90;
            for (int i = 0; i < 6; ++i)
                MoveWindow(self->actionBtns_[i], btnX + i * 90, 12, 80, 30, TRUE);
            MoveWindow(self->statusBar_, 0, H - 24, W, 24, TRUE);
            return 0;
        }
        case WM_DRAWITEM: {
            if (!self) break;
            DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lp;
            wstring text; text.resize(64);
            GetWindowTextW(dis->hwndItem, &text[0], 64);
            int idx = (int)((intptr_t)dis->hwndItem - (intptr_t)self->navBtns_[0]);
            bool selected = (self->currentPage_ == (Page)idx);
            COLORREF bg = selected ? self->clrAccent : self->clrSidebar;
            COLORREF fg = selected ? RGB(0xFF, 0xFF, 0xFF) : RGB(0xE8, 0xD8, 0xCC);
            HBRUSH bgBrush = CreateSolidBrush(bg);
            FillRect(dis->hDC, &dis->rcItem, bgBrush);
            DeleteObject(bgBrush);
            SetTextColor(dis->hDC, fg);
            SetBkMode(dis->hDC, TRANSPARENT);
            HFONT hf = CreateFontW(16, 0, 0, 0, selected ? FW_BOLD : FW_NORMAL,
                                   FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   DEFAULT_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
            HFONT old = (HFONT)SelectObject(dis->hDC, hf);
            DrawTextW(dis->hDC, text.c_str(), -1, &dis->rcItem,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dis->hDC, old);
            DeleteObject(hf);
            return TRUE;
        }
        case WM_COMMAND: {
            if (!self) break;
            WORD id = LOWORD(wp);
            WORD code = HIWORD(wp);
            if (id >= ID_BTN_DASHBOARD && id < ID_BTN_DASHBOARD + PAGE_COUNT) {
                self->switchPage((Page)(id - ID_BTN_DASHBOARD));
                return 0;
            }
            if (code == BN_CLICKED) {
                switch (id) {
                    case ID_BTN_ADD:    self->onAdd();    break;
                    case ID_BTN_EDIT:   self->onEdit();   break;
                    case ID_BTN_DELETE: self->onDelete(); break;
                    case ID_BTN_FEED:   self->onFeed();   break;
                    case ID_BTN_REFRESH: self->refreshPage(); break;
                    case 6666:           self->showAboutDialog(); break;
                }
            }
            if (id == ID_LIST_MAIN && code == LBN_DBLCLK)
                self->onListDoubleClick();
            return 0;
        }
        case WM_CLOSE: {
            if (self) { try { self->app_.save(); } catch (...) {} }
            DestroyWindow(hwnd);
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int MainWindow::messageLoop() {
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
