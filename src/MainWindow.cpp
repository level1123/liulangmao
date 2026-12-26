#include "MainWindow.h"
#include "CsvStore.h"
#include <commctrl.h>
#include <shellapi.h>
#include <string>
#include <sstream>
#include <ctime>
#include <math.h>

#pragma comment(lib, "msimg32.lib")   // GradientFill / AlphaBlend
#pragma comment(lib, "gdiplus.lib")

using namespace std;
using namespace Gdiplus;

// GDI+ 初始化令牌
static ULONG_PTR g_gdiplusToken = 0;
struct GdiplusInit {
    GdiplusInit() { GdiplusStartup(&g_gdiplusToken, &Gdiplus::GdiplusStartupInput(), nullptr); }
    ~GdiplusInit() { if (g_gdiplusToken) GdiplusShutdown(g_gdiplusToken); }
} static_gdiplus_init;

static MainWindow* g_self = nullptr;

// ============================================================
// 模态输入弹窗（修复版：取消/关闭只关弹窗，不退出程序）
// ============================================================
struct FieldDef {
    wstring label;
    wstring defVal;
    bool isCombo = false;
    vector<wstring> comboItems;
};

struct ModalCtx {
    vector<FieldDef> fields;
    vector<HWND> edits;
    vector<wstring> results;
    bool ok = false;
    HWND hwnd = nullptr;
};

static ModalCtx g_ctx;

static LRESULT CALLBACK ModalWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CLOSE: {
            // 点 X 只关弹窗，绝不 PostQuitMessage（避免退出主程序）
            g_ctx.ok = false;
            DestroyWindow(hwnd);
            return 0;
        }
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
        case WM_DESTROY: {
            // 关键：弹窗销毁后清空 g_ctx.hwnd，让模态循环退出
            // 但绝不 PostQuitMessage（否则会退出主程序）
            g_ctx.hwnd = nullptr;
            return 0;
        }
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

    int h = 70 + (int)fields.size() * 38 + 60;
    HWND hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
        L"ModalInputDlg", title.c_str(),
        WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
        CW_USEDEFAULT, CW_USEDEFAULT, 420, h,
        parent, nullptr, hInst, nullptr);
    g_ctx.hwnd = hwnd;

    int y = 20;
    for (size_t i = 0; i < fields.size(); ++i) {
        CreateWindowW(L"STATIC", fields[i].label.c_str(),
            WS_CHILD | SS_RIGHT | WS_VISIBLE,
            20, y + 4, 100, 22, hwnd, (HMENU)100, nullptr, nullptr);
        HWND hc;
        if (fields[i].isCombo) {
            hc = CreateWindowW(L"COMBOBOX", nullptr,
                WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST | WS_VSCROLL,
                130, y, 250, 220, hwnd, (HMENU)200, nullptr, nullptr);
            for (auto& item : fields[i].comboItems)
                SendMessageW(hc, CB_ADDSTRING, 0, (LPARAM)item.c_str());
            SendMessageW(hc, CB_SETCURSEL, 0, 0);
        } else {
            hc = CreateWindowW(L"EDIT", fields[i].defVal.c_str(),
                WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
                130, y, 250, 24, hwnd, (HMENU)200, nullptr, nullptr);
        }
        g_ctx.edits.push_back(hc);
        y += 38;
    }
    CreateWindowW(L"BUTTON", L"确 定",
        WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
        130, y + 12, 120, 34, hwnd, (HMENU)IDOK, nullptr, nullptr);
    CreateWindowW(L"BUTTON", L"取 消",
        WS_CHILD | WS_VISIBLE,
        270, y + 12, 120, 34, hwnd, (HMENU)IDCANCEL, nullptr, nullptr);

    // 居中到父窗口
    RECT pr; GetWindowRect(parent, &pr);
    RECT wr; GetWindowRect(hwnd, &wr);
    int px = (pr.left + pr.right - (wr.right - wr.left)) / 2;
    int py = (pr.top + pr.bottom - (wr.bottom - wr.top)) / 2;
    SetWindowPos(hwnd, nullptr, px, py, 0, 0, SWP_NOSIZE | SWP_NOZORDER);

    EnableWindow(parent, FALSE);

    // 模态消息循环：关键修复——
    // 退出条件是 g_ctx.hwnd == nullptr（弹窗 WM_DESTROY 时设置），
    // 而不是 GetMessageW 返回 0（那会收到主程序的 WM_QUIT 导致退出）
    MSG msg;
    while (g_ctx.hwnd != nullptr && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        // 发往父窗口的消息（如 WM_PAINT）要正常派发，不能被模态循环吞掉
        if (msg.hwnd != hwnd) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            continue;
        }
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    EnableWindow(parent, TRUE);
    SetForegroundWindow(parent);
    // 关键：弹窗关闭后强制重绘主窗口，避免出现"空白"
    // 1. 先强制重绘
    RedrawWindow(parent, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE | RDW_ALLCHILDREN);
    // 2. 再强制泵出所有待处理消息（包括 WM_PAINT）
    MSG pump;
    while (PeekMessageW(&pump, parent, 0, 0, PM_REMOVE)) {
        TranslateMessage(&pump);
        DispatchMessageW(&pump);
    }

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

    int W = 1200, H = 800;
    int x = (GetSystemMetrics(SM_CXSCREEN) - W) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - H) / 2;

    hwnd_ = CreateWindowExW(0, cls,
        L"流浪猫投喂点位记录系统 · Stray Cat Feeding Hub",
        WS_OVERLAPPEDWINDOW,
        x, y, W, H,
        nullptr, nullptr, hInst_, this);
    if (!hwnd_) return false;

    buildUI();
    loadImages();   // 加载猫咪照片与装饰图
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
    return true;
}

void MainWindow::buildUI() {
    // 导航按钮
    const wchar_t* navLabels[NAV_COUNT] = {
        L"  仪表盘", L"  投喂点位", L"  猫咪档案",
        L"  投喂记录", L"  提醒中心", L"  关于"
    };
    for (int i = 0; i < NAV_COUNT; ++i) {
        navBtns_[i] = CreateWindowExW(0, L"BUTTON", navLabels[i],
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 0, sidebarW_, 50,
            hwnd_, (HMENU)(intptr_t)(ID_NAV_DASHBOARD + i), hInst_, nullptr);
    }

    // 操作按钮（底部工具栏，不再悬浮遮挡）
    const wchar_t* actLabels[ACT_COUNT] = {
        L"+ 新增", L"✎ 编辑", L"✕ 删除",
        L"🍚 去投喂", L"🗺 切地图版", L"ℹ 关于"
    };
    for (int i = 0; i < ACT_COUNT; ++i) {
        actionBtns_[i] = CreateWindowExW(0, L"BUTTON", actLabels[i],
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
            0, 0, 110, 40,
            hwnd_, (HMENU)(intptr_t)(ID_ACT_ADD + i), hInst_, nullptr);
    }

    // 主列表（仅点位页用）
    listBox_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
        WS_CHILD | LBS_NOTIFY | WS_VSCROLL,
        0, 0, 0, 0,
        hwnd_, (HMENU)(intptr_t)ID_LIST_MAIN, hInst_, nullptr);

    // 副列表
    detailBox_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
        WS_CHILD | LBS_NOTIFY | WS_VSCROLL,
        0, 0, 0, 0,
        hwnd_, (HMENU)(intptr_t)ID_LIST_DETAIL, hInst_, nullptr);

    // 状态栏
    statusBar_ = CreateWindowExW(0, L"STATIC", L"就绪",
        WS_CHILD | SS_LEFT | SS_CENTERIMAGE,
        0, 0, 0, 0,
        hwnd_, (HMENU)(intptr_t)ID_LABEL_STATUS, hInst_, nullptr);

    // 列表字体
    HFONT hf = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    SendMessageW(listBox_, WM_SETFONT, (WPARAM)hf, TRUE);
    SendMessageW(detailBox_, WM_SETFONT, (WPARAM)hf, TRUE);

    switchPage(PAGE_DASHBOARD);
    // 强制触发首次布局与绘制
    RECT rc; GetClientRect(hwnd_, &rc);
    recalcLayout();
    InvalidateRect(hwnd_, nullptr, TRUE);
    UpdateWindow(hwnd_);
}

// ------------------------------------------------------------
// 统一布局：WM_SIZE 时调用
// ------------------------------------------------------------
void MainWindow::recalcLayout() {
    RECT rc; GetClientRect(hwnd_, &rc);
    int W = rc.right, H = rc.bottom;

    // 1) 侧边栏：整列深咖
    // 顶部 logo 区 60px，下面排列 6 个导航按钮
    for (int i = 0; i < NAV_COUNT; ++i) {
        MoveWindow(navBtns_[i], 10, 80 + i * 56, sidebarW_ - 20, 46, TRUE);
    }

    // 2) 底部状态栏
    MoveWindow(statusBar_, sidebarW_, H - statusBarH_, W - sidebarW_, statusBarH_, TRUE);

    // 3) 底部工具栏（在状态栏之上）
    int toolY = H - statusBarH_ - toolBarH_;
    for (int i = 0; i < ACT_COUNT; ++i) {
        MoveWindow(actionBtns_[i],
                   sidebarW_ + margin_ + i * 120,
                   toolY + 10, 110, 40, TRUE);
    }

    // 4) 主内容区（标题栏之下、工具栏之上）
    int contentX = sidebarW_;
    int contentY = titleBarH_;
    int contentW = W - sidebarW_;
    int contentH = H - titleBarH_ - toolBarH_ - statusBarH_;

    // 列表框（点位/记录页用）—— 默认隐藏
    MoveWindow(listBox_, contentX + margin_, contentY + margin_,
               contentW - margin_ * 2, contentH - margin_ * 2, TRUE);
    MoveWindow(detailBox_, contentX + margin_, contentY + contentH - 160,
               contentW - margin_ * 2, 140, TRUE);

    InvalidateRect(hwnd_, nullptr, TRUE);
}

// ------------------------------------------------------------
// 页面切换
// ------------------------------------------------------------
void MainWindow::switchPage(Page p) {
    currentPage_ = p;

    // 不同页面显示不同控件
    bool showList = (p == PAGE_POINTS || p == PAGE_RECORDS || p == PAGE_ALERTS);
    ShowWindow(listBox_, showList ? SW_SHOW : SW_HIDE);
    ShowWindow(detailBox_, (p == PAGE_POINTS) ? SW_SHOW : SW_HIDE);

    // 不同页面显示不同操作按钮
    // 0:新增 1:编辑 2:删除 3:去投喂 4:切地图版 5:关于
    bool visible[ACT_COUNT] = { false,false,false,false,false,false };
    switch (p) {
        case PAGE_DASHBOARD:    visible[5]=true;                                break;
        case PAGE_POINTS:    visible[0]=visible[1]=visible[2]=visible[3]=visible[4]=true; break;
        case PAGE_CATS:     visible[0]=visible[1]=visible[2]=true;            break;
        case PAGE_RECORDS:  visible[2]=true;                                 break;
        case PAGE_ALERTS:    visible[5]=true;                                break;
        case PAGE_ABOUT:    visible[5]=true;                                break;
    }
    for (int i = 0; i < ACT_COUNT; ++i)
        ShowWindow(actionBtns_[i], visible[i] ? SW_SHOW : SW_HIDE);

    refreshPage();
}

void MainWindow::refreshPage() {
    SendMessageW(listBox_, LB_RESETCONTENT, 0, 0);
    SendMessageW(detailBox_, LB_RESETCONTENT, 0, 0);

    switch (currentPage_) {
        case PAGE_POINTS: {
            auto& pts = app_.points().all();
            for (const auto& p : pts) {
                string s = to_string(p->id()) + ". " + p->displayName();
                SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)widen(s).c_str());
            }
            if (pts.empty())
                SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"（暂无点位，请点下方「+ 新增」）");
            break;
        }
        case PAGE_RECORDS: {
            auto& recs = app_.records().all();
            for (const auto& r : recs) {
                string s = to_string(r->id()) + ". " + r->displayName();
                SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)widen(s).c_str());
            }
            if (recs.empty())
                SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)L"（暂无投喂记录）");
            break;
        }
        case PAGE_ALERTS: {
            string today = AppController::todayString();
            auto notes = app_.notifications().generate(today);
            for (const auto& n : notes)
                SendMessageW(listBox_, LB_ADDSTRING, 0, (LPARAM)widen(n).c_str());
            break;
        }
        default: break;
    }

    InvalidateRect(hwnd_, nullptr, TRUE);
}

// ------------------------------------------------------------
// 页面标题
// ------------------------------------------------------------
const wchar_t* MainWindow::pageTitle(Page p) const {
    switch (p) {
        case PAGE_DASHBOARD: return L"爱心仪表盘";
        case PAGE_POINTS:    return L"投喂点位";
        case PAGE_CATS:      return L"猫咪档案";
        case PAGE_RECORDS:   return L"投喂流水";
        case PAGE_ALERTS:    return L"提醒中心";
        case PAGE_ABOUT:     return L"关于";
    }
    return L"";
}

const wchar_t* MainWindow::pageSubtitle(Page p) const {
    switch (p) {
        case PAGE_DASHBOARD: return L"实时统计 · 一目了然的救助数据";
        case PAGE_POINTS:    return L"管理每一个投喂点的位置、库存与责任人";
        case PAGE_CATS:      return L"为每一只流浪猫建立专属档案";
        case PAGE_RECORDS:   return L"每一次投喂，都是一份爱心记录";
        case PAGE_ALERTS:    return L"系统自动检测，防止遗漏";
        case PAGE_ABOUT:     return L"关于本系统与设计理念";
    }
    return L"";
}

// ------------------------------------------------------------
// 自绘工具
// ------------------------------------------------------------
void MainWindow::drawRoundRect(HDC hdc, RECT rc, COLORREF fill, COLORREF border, int radius) {
    HBRUSH hFill = CreateSolidBrush(fill);
    HBRUSH hBorder = CreateSolidBrush(border);
    HPEN hPen = CreatePen(PS_SOLID, 1, border);
    HBRUSH oldB = (HBRUSH)SelectObject(hdc, hFill);
    HPEN oldP = (HPEN)SelectObject(hdc, hPen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, radius * 2, radius * 2);
    SelectObject(hdc, oldB);
    SelectObject(hdc, oldP);
    DeleteObject(hFill);
    DeleteObject(hBorder);
    DeleteObject(hPen);
}

void MainWindow::drawText(HDC hdc, const RECT& rc, const wstring& text,
                           COLORREF color, int fontSize, bool bold, UINT format) {
    HFONT hf = CreateFontW(fontSize, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL,
                           FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           DEFAULT_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    HFONT old = (HFONT)SelectObject(hdc, hf);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextW(hdc, text.c_str(), -1, (RECT*)&rc, format);
    SelectObject(hdc, old);
    DeleteObject(hf);
}

void MainWindow::drawCatPaw(HDC hdc, int x, int y, int size, COLORREF color) {
    // 简化猫爪：1 个大掌垫 + 4 个脚趾
    HBRUSH b = CreateSolidBrush(color);
    HBRUSH old = (HBRUSH)SelectObject(hdc, b);
    // 掌垫（椭圆）
    int pw = size, ph = size * 0.8;
    Ellipse(hdc, x - pw/2, y, x + pw/2, y + ph);
    // 4 个脚趾（小圆）
    int toeR = size / 4;
    for (int i = 0; i < 4; ++i) {
        int tx = x - pw/2 + i * (pw/3);
        int ty = y - size * 0.7;
        Ellipse(hdc, tx - toeR, ty - toeR, tx + toeR, ty + toeR);
    }
    SelectObject(hdc, old);
    DeleteObject(b);
}

void MainWindow::drawHeart(HDC hdc, int x, int y, int size, COLORREF color) {
    // 用心形路径
    HBRUSH b = CreateSolidBrush(color);
    HBRUSH old = (HBRUSH)SelectObject(hdc, b);
    POINT pts[8];
    double s = size / 10.0;
    pts[0]  = { x,           y + 3 * (int)s };
    pts[1]  = { x - 4*(int)s, y - 1*(int)s };
    pts[2]  = { x - 3*(int)s, y - 4*(int)s };
    pts[3]  = { x,           y - 2*(int)s };
    pts[4]  = { x + 3*(int)s, y - 4*(int)s };
    pts[5]  = { x + 4*(int)s, y - 1*(int)s };
    pts[6]  = { x,           y + 3*(int)s };
    // 用 Polygon 近似
    POINT poly[7] = { pts[0], pts[1], pts[2], pts[3], pts[4], pts[5], pts[6] };
    Polygon(hdc, poly, 7);
    SelectObject(hdc, old);
    DeleteObject(b);
}

// ------------------------------------------------------------
// 各页面绘制
// ------------------------------------------------------------
void MainWindow::drawPageContent(HDC hdc, RECT rc) {
    // 全局装饰暂时关闭（GDI+ Graphics 可能干扰后续 GDI 绘制）
    // drawGlobalDecor(hdc, rc);
    switch (currentPage_) {
        case PAGE_DASHBOARD: drawDashboard(hdc, rc);   break;
        case PAGE_POINTS:    drawPointsPage(hdc, rc);  break;
        case PAGE_CATS:      drawCatsPage(hdc, rc);    break;
        case PAGE_RECORDS:   drawRecordsPage(hdc, rc);  break;
        case PAGE_ALERTS:    drawAlertsPage(hdc, rc);  break;
        case PAGE_ABOUT:     drawAboutPage(hdc, rc);   break;
    }
}

// 仪表盘：学参考图布局（左侧大数字卡 + 右侧照片 + 底部提醒）
void MainWindow::drawDashboard(HDC hdc, RECT rc) {
    auto st = app_.statistics();
    string today = AppController::todayString();
    int contentX = sidebarW_;
    int contentY = titleBarH_;
    int contentW = rc.right - contentX;
    int contentH = rc.bottom - contentY - toolBarH_ - statusBarH_;

    // 左侧大主卡（欢迎卡 + 大数字）
    RECT mainCard;
    mainCard.left = contentX + margin_;
    mainCard.top  = contentY + margin_;
    mainCard.right = contentX + (contentW - margin_ * 3) * 2 / 3;
    mainCard.bottom = contentY + contentH * 2 / 5;
    drawRoundRect(hdc, mainCard, clrCardBg, clrGold, 16);
    // 左侧卡通猫装饰
    if (!decoImgs_.empty() && decoImgs_[1]) {
        RECT dRc; dRc.left = mainCard.left + 15; dRc.top = mainCard.top + 15;
        dRc.right = dRc.left + 90; dRc.bottom = dRc.top + 90;
        drawBitmapScaled(hdc, decoImgs_[1], dRc);
    }
    // 欢迎文字
    RECT wr; wr.left = mainCard.left + 120; wr.top = mainCard.top + 20;
    wr.right = mainCard.right - 20; wr.bottom = mainCard.top + 50;
    drawText(hdc, wr, L"🐾 喵星救助站 · 实时概览", clrText, 20, true, DT_LEFT | DT_VCENTER);
    // 大数字：累计投喂
    RECT big; big.left = mainCard.left + 120; big.top = mainCard.top + 55;
    big.right = mainCard.right - 20; big.bottom = mainCard.top + 130;
    wstring bigNum = to_wstring(st.totalGrams()) + L" 克";
    drawText(hdc, big, bigNum, clrAccentDk, 48, true, DT_LEFT | DT_VCENTER);
    RECT sub; sub.left = mainCard.left + 120; sub.top = mainCard.top + 135;
    sub.right = mainCard.right - 20; sub.bottom = mainCard.top + 160;
    drawText(hdc, sub, L"累计投喂猫粮总量 · " + to_wstring(st.totalRecords()) + L" 次爱心打卡",
             clrTextLt, 13, false, DT_LEFT | DT_VCENTER);

    // 右侧 4 张小卡（2×2）
    struct { wstring val; const wchar_t* label; COLORREF clr; } mini[4] = {
        { to_wstring(st.totalCats()),      L"在册猫咪",   clrAccent },
        { to_wstring(st.sterilizedCats()), L"已绝育",     clrGreen },
        { to_wstring(st.totalPoints()),   L"投喂点位",   clrGold },
        { to_wstring(st.lowStockPoints()),L"需补粮",     clrWarn },
    };
    int miniW = (contentW - margin_ * 3) / 3;
    int miniH = (mainCard.bottom - mainCard.top - margin_) / 2;
    for (int i = 0; i < 4; ++i) {
        int col = i % 2, row = i / 2;
        RECT mc;
        mc.left   = mainCard.right + margin_ + col * (miniW + margin_);
        mc.top    = mainCard.top + row * (miniH + margin_);
        mc.right  = mc.left + miniW;
        mc.bottom = mc.top + miniH;
        drawRoundRect(hdc, mc, clrCard, RGB(0xEE, 0xDD, 0xCC), 12);
        RECT vr; vr = mc; vr.top += 10; vr.bottom -= 30;
        drawText(hdc, vr, mini[i].val, mini[i].clr, 28, true, DT_CENTER | DT_VCENTER);
        RECT lr; lr = mc; lr.top = lr.bottom - 28; lr.bottom -= 6;
        drawText(hdc, lr, mini[i].label, clrTextLt, 12, false, DT_CENTER | DT_VCENTER);
    }

    // 中部：猫咪照片轮播（3张）
    int photoY = mainCard.bottom + margin_;
    int photoH = contentY + contentH - photoY - 180;
    if (photoH < 100) photoH = 100;
    int photoW = (contentW - margin_ * 4) / 3;
    for (int i = 0; i < 3; ++i) {
        RECT pr;
        pr.left   = contentX + margin_ + i * (photoW + margin_);
        pr.top    = photoY;
        pr.right  = pr.left + photoW;
        pr.bottom = photoY + photoH;
        drawRoundRect(hdc, pr, clrCard, clrGold, 12);
        if (i < (int)catPhotos_.size() && catPhotos_[i]) {
            RECT imgRc = pr; imgRc.left += 5; imgRc.top += 5;
            imgRc.right -= 5; imgRc.bottom -= 30;
            drawBitmapScaled(hdc, catPhotos_[i], imgRc);
        }
        // 照片标签
        if (i < (int)app_.cats().all().size()) {
            RECT lr; lr = pr; lr.top = pr.bottom - 28; lr.bottom -= 4;
            wstring name = widen(app_.cats().all()[i]->name());
            drawText(hdc, lr, L"📷 " + name, clrText, 12, true, DT_CENTER | DT_VCENTER);
        }
    }

    // 底部提醒横幅 + 碗图装饰
    RECT banner;
    banner.left   = contentX + margin_;
    banner.top    = photoY + photoH + margin_;
    banner.right  = rc.right - margin_ - 110;
    banner.bottom = rc.bottom - toolBarH_ - statusBarH_ - margin_;
    if (banner.bottom > banner.top + 30) {
        drawRoundRect(hdc, banner, clrCardBg, clrGold, 12);
        drawHeart(hdc, banner.left + 25, banner.top + 22, 20, clrAccent);
        RECT tr = banner; tr.left += 50; tr.top += 8; tr.right -= 20;
        auto notes = app_.notifications().generate(today);
        wstring all;
        for (size_t i = 0; i < notes.size() && i < 3; ++i)
            all += L"· " + widen(notes[i]) + L"\n";
        drawText(hdc, tr, all, clrText, 13, false, DT_LEFT | DT_TOP | DT_WORDBREAK);
    }
    // 碗图装饰
    if (!bowlImgs_.empty() && bowlImgs_[1]) {
        RECT bowlRc;
        bowlRc.left = rc.right - 110; bowlRc.top = banner.top;
        bowlRc.right = rc.right - margin_; bowlRc.bottom = banner.bottom;
        drawRoundRect(hdc, bowlRc, clrCard, clrGold, 10);
        drawBitmapScaled(hdc, bowlImgs_[1], bowlRc);
    }
}

// 点位页：文字版（列表）/ 地图版（校园地图 + 点位标记）
void MainWindow::drawPointsPage(HDC hdc, RECT rc) {
    int contentX = sidebarW_;
    int contentY = titleBarH_;
    int contentW = rc.right - contentX;
    int contentH = rc.bottom - contentY - toolBarH_ - statusBarH_;

    if (pointsMapView_) {
        // ===== 地图版：全屏地图 + 点位标记 =====
        RECT mapRc;
        mapRc.left   = contentX + margin_;
        mapRc.top    = contentY + margin_;
        mapRc.right  = rc.right - margin_;
        mapRc.bottom = contentY + contentH - 50;
        drawRoundRect(hdc, mapRc, clrCard, clrGold, 12);
        if (campusMap_) {
            int mw = campusMap_->GetWidth();
            int mh = campusMap_->GetHeight();
            double scale = min((double)(mapRc.right - mapRc.left) / mw,
                               (double)(mapRc.bottom - mapRc.top) / mh);
            int dw = (int)(mw * scale), dh = (int)(mh * scale);
            int dx = mapRc.left + ((mapRc.right - mapRc.left) - dw) / 2;
            int dy = mapRc.top + ((mapRc.bottom - mapRc.top) - dh) / 2;
            drawBitmapScaled(hdc, campusMap_, mapRc);

            // 8 个点位标记
            auto& pts = app_.points().all();
            double relX[8] = { 0.30, 0.62, 0.40, 0.25, 0.55, 0.70, 0.80, 0.65 };
            double relY[8] = { 0.55, 0.30, 0.75, 0.85, 0.50, 0.40, 0.25, 0.60 };
            for (size_t i = 0; i < pts.size() && i < 8; ++i) {
                int px = dx + (int)(mw * relX[i] * scale);
                int py = dy + (int)(mh * relY[i] * scale);
                HBRUSH mk = CreateSolidBrush(clrWarn);
                HPEN pen = CreatePen(PS_SOLID, 2, RGB(0xFF, 0xFF, 0xFF));
                SelectObject(hdc, mk); SelectObject(hdc, pen);
                Ellipse(hdc, px - 12, py - 12, px + 12, py + 12);
                DeleteObject(mk); DeleteObject(pen);
                wstring label = wstring(L"#") + to_wstring(pts[i]->id()) + L" " + widen(pts[i]->name());
                RECT lr; lr.left = px + 15; lr.top = py - 12; lr.right = px + 160; lr.bottom = py + 12;
                drawText(hdc, lr, label, RGB(0xFF, 0xFF, 0xFF), 11, true, DT_LEFT | DT_VCENTER);
            }
        }
        RECT tr; tr.left = contentX + margin_; tr.top = contentY + contentH - 40;
        tr.right = rc.right - margin_; tr.bottom = contentY + contentH - 10;
        drawText(hdc, tr, L"🗺 地图版：红点为投喂点位 · 点工具栏「📍 切文字版」返回列表",
                 clrTextLt, 12, false, DT_CENTER | DT_VCENTER);
    } else {
        // ===== 文字版：左侧列表 + 右侧点位详情卡（带碗图）=====
        RECT tr; tr.left = contentX + margin_; tr.top = contentY + 5;
        tr.right = rc.right - margin_; tr.bottom = contentY + 30;
        drawText(hdc, tr, L"⇦ 选择左侧点位查看详情 · 点工具栏「🗺 切地图版」在校园地图上标记",
                 clrTextLt, 13, false, DT_LEFT | DT_VCENTER);

        // 右侧装饰：碗图
        if (!bowlImgs_.empty() && bowlImgs_[0]) {
            RECT bowlRc;
            bowlRc.left = rc.right - 130; bowlRc.top = contentY + 40;
            bowlRc.right = rc.right - margin_; bowlRc.bottom = contentY + 160;
            drawRoundRect(hdc, bowlRc, clrCardBg, clrGold, 10);
            drawBitmapScaled(hdc, bowlImgs_[0], bowlRc);
        }
        // 右侧装饰：卡通猫
        if (!decoImgs_.empty() && decoImgs_[0]) {
            RECT decoRc;
            decoRc.left = rc.right - 130; decoRc.top = contentY + 170;
            decoRc.right = rc.right - margin_; decoRc.bottom = contentY + 290;
            drawRoundRect(hdc, decoRc, clrCardBg, clrGold, 10);
            drawBitmapScaled(hdc, decoImgs_[0], decoRc);
        }
    }
}

// 猫咪页：卡片网格（每只猫一张卡，含照片）
void MainWindow::drawCatsPage(HDC hdc, RECT rc) {
    auto& cats = app_.cats().all();
    int contentX = sidebarW_;
    int contentY = titleBarH_;
    int contentW = rc.right - contentX;
    int contentH = rc.bottom - contentY - toolBarH_ - statusBarH_;

    // 2 列 × N 行卡片（加大高度以容纳照片）
    int cardW = (contentW - margin_ * 3) / 2;
    int cardH = 130;

    int idx = 0;
    for (const auto& c : cats) {
        int col = idx % 2;
        int row = idx / 2;
        RECT cr;
        cr.left   = contentX + margin_ + col * (cardW + margin_);
        cr.top    = contentY + margin_ + row * (cardH + gap_);
        cr.right  = cr.left + cardW;
        cr.bottom = cr.top + cardH;

        drawRoundRect(hdc, cr, clrCard, RGB(0xEE, 0xDD, 0xCC), 12);

        // 左侧色条（按健康状态着色）
        COLORREF stateColor = clrGreen;
        if (c->health() == Cat::WEAK) stateColor = clrGold;
        else if (c->health() == Cat::INJURED || c->health() == Cat::SICK) stateColor = clrWarn;
        RECT bar = cr; bar.right = bar.left + 6;
        HBRUSH bb = CreateSolidBrush(stateColor);
        FillRect(hdc, &bar, bb);
        DeleteObject(bb);

        // 左侧照片区域（90x90 圆角）
        RECT photoRc;
        photoRc.left   = cr.left + 12;
        photoRc.top    = cr.top + 15;
        photoRc.right  = photoRc.left + 90;
        photoRc.bottom = photoRc.top + 90;
        // 画照片底框
        HBRUSH pb = CreateSolidBrush(clrCardBg);
        FillRect(hdc, &photoRc, pb);
        DeleteObject(pb);
        // 绘制猫咪照片（idx 对应照片缓存）
        drawImageByIdx(hdc, idx, photoRc);

        // 昵称（粗体）
        RECT nr; nr.left = photoRc.right + 12; nr.top = cr.top + 15;
        nr.right = cr.right - 15; nr.bottom = nr.top + 26;
        drawText(hdc, nr, widen(c->name()), clrText, 18, true, DT_LEFT | DT_TOP);

        // 详情
        RECT dr; dr.left = nr.left; dr.top = nr.bottom + 4;
        dr.right = cr.right - 15; dr.bottom = cr.bottom - 12;
        wstring info = widen(c->furColor()) + L" · " + widen(c->gender())
                     + L" · " + widen(Cat::healthText(c->health()))
                     + L" · " + (c->sterilized() ? L"已绝育" : L"未绝育");
        if (!c->note().empty()) info += L"\n" + widen(c->note());
        drawText(hdc, dr, info, clrTextLt, 12, false, DT_LEFT | DT_TOP | DT_WORDBREAK);

        ++idx;
    }
    if (cats.empty()) {
        RECT er; er.left = contentX + margin_; er.top = contentY + margin_;
        er.right = rc.right - margin_; er.bottom = contentY + 80;
        drawRoundRect(hdc, er, clrCardBg, clrGold, 12);
        drawText(hdc, er, L"暂无猫咪档案，点下方「+ 新增」为流浪猫建档",
                 clrTextLt, 14, false, DT_CENTER | DT_VCENTER);
    }
}

// 投喂记录页：列表上方自绘表头（不真正画表格，因为 Win32 ListBox 已能展示）
void MainWindow::drawRecordsPage(HDC hdc, RECT rc) {
    int contentX = sidebarW_;
    RECT tr; tr.left = contentX + margin_; tr.top = titleBarH_ + 5;
    tr.right = rc.right - margin_; tr.bottom = titleBarH_ + 30;
    drawText(hdc, tr, L"⇦ 所有投喂流水按时间倒序展示，可选中后点「✕ 删除」",
             clrTextLt, 13, false, DT_LEFT | DT_VCENTER);
}

// 提醒中心：列表已由 listBox_ 提供，这里只画顶部装饰
void MainWindow::drawAlertsPage(HDC hdc, RECT rc) {
    int contentX = sidebarW_;
    RECT tr; tr.left = contentX + margin_; tr.top = titleBarH_ + 5;
    tr.right = rc.right - margin_; tr.bottom = titleBarH_ + 30;
    drawText(hdc, tr, L"💡 系统每日自动巡检：低库存 / 超期未投喂",
             clrTextLt, 13, false, DT_LEFT | DT_VCENTER);
}

// 关于页：图文并茂（Hero 卡 + 卡通猫装饰 + 特性卡）
void MainWindow::drawAboutPage(HDC hdc, RECT rc) {
    int contentX = sidebarW_;
    int contentY = titleBarH_;
    int contentW = rc.right - contentX;

    // 顶部大卡片
    RECT hero;
    hero.left = contentX + margin_;
    hero.top  = contentY + margin_;
    hero.right = rc.right - margin_;
    hero.bottom = hero.top + 200;
    drawRoundRect(hdc, hero, clrCardBg, clrGold, 16);

    // 左侧：碗图 + 卡通猫装饰
    if (!bowlImgs_.empty() && bowlImgs_[0]) {
        RECT bowlRc; bowlRc.left = hero.left + 20; bowlRc.top = hero.top + 60;
        bowlRc.right = bowlRc.left + 100; bowlRc.bottom = hero.bottom - 20;
        drawBitmapScaled(hdc, bowlImgs_[0], bowlRc);
    }
    if (!decoImgs_.empty() && decoImgs_[0]) {
        RECT pawRc; pawRc.left = hero.left + 130; pawRc.top = hero.top + 80;
        pawRc.right = pawRc.left + 80; pawRc.bottom = pawRc.top + 80;
        drawBitmapScaled(hdc, decoImgs_[0], pawRc);
    }

    // 标题
    RECT hr; hr.left = hero.left + 230; hr.top = hero.top + 30;
    hr.right = hero.right - 30; hr.bottom = hero.top + 80;
    drawText(hdc, hr, L"流浪猫投喂点位记录系统", clrText, 28, true, DT_LEFT | DT_VCENTER);

    // 副标题
    RECT sr; sr.left = hr.left; sr.top = hr.top + 60;
    sr.right = hr.right; sr.bottom = sr.top + 30;
    drawText(hdc, sr, L"v1.0 · C++ 面向对象课程设计 · Win32 原生 GUI",
             clrTextLt, 14, false, DT_LEFT | DT_VCENTER);

    // 三列特性卡（每卡带碗图/猫图小装饰）
    const wchar_t* features[3][2] = {
        { L"📋 点位管理", L"位置/库存/责任人/风险等级一站登记" },
        { L"🐱 猫咪档案", L"为每只流浪猫建立专属档案" },
        { L"🔔 智能提醒", L"低库存与超期投喂自动巡检" },
    };
    int cardW = (contentW - margin_ * 4) / 3;
    for (int i = 0; i < 3; ++i) {
        RECT fr;
        fr.left   = contentX + margin_ + i * (cardW + margin_);
        fr.top    = hero.bottom + margin_;
        fr.right  = fr.left + cardW;
        fr.bottom = fr.top + 110;
        drawRoundRect(hdc, fr, clrCard, RGB(0xEE, 0xDD, 0xCC), 12);
        // 顶部色条
        RECT bar = fr; bar.bottom = bar.top + 5;
        COLORREF barColor[3] = { clrAccent, clrGreen, clrGold };
        HBRUSH bb = CreateSolidBrush(barColor[i]);
        FillRect(hdc, &bar, bb);
        DeleteObject(bb);
        RECT t = fr; t.left += 15; t.top += 15; t.right -= 10;
        drawText(hdc, t, features[i][0], clrText, 16, true, DT_LEFT | DT_TOP);
        RECT d = fr; d.left += 15; d.top += 50; d.right -= 15; d.bottom -= 15;
        drawText(hdc, d, features[i][1], clrTextLt, 12, false, DT_LEFT | DT_TOP | DT_WORDBREAK);
    }

    // 底部寄语（带卡通长条猫装饰）
    RECT br;
    br.left = contentX + margin_; br.top = rc.bottom - toolBarH_ - statusBarH_ - 60;
    br.right = rc.right - margin_; br.bottom = rc.bottom - toolBarH_ - statusBarH_ - 15;
    drawText(hdc, br, L"💖 每一次投喂，都是给流浪生命的一束光。",
             clrAccentDk, 16, true, DT_CENTER | DT_VCENTER);
}

// ------------------------------------------------------------
// 状态栏
// ------------------------------------------------------------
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
// 交互
// ------------------------------------------------------------
void MainWindow::onNavClicked(Page p) { switchPage(p); }
void MainWindow::onActionClicked(int actId) {
    switch (actId) {
        case ID_ACT_ADD:    onAdd();      break;
        case ID_ACT_EDIT:   onEdit();     break;
        case ID_ACT_DELETE: onDelete();   break;
        case ID_ACT_FEED:   onFeed();     break;
        case ID_ACT_REFRESH:
            // 点位页：专门切换文字版/地图版
            if (currentPage_ == PAGE_POINTS) {
                pointsMapView_ = !pointsMapView_;
                ShowWindow(listBox_, pointsMapView_ ? SW_HIDE : SW_SHOW);
                ShowWindow(detailBox_, pointsMapView_ ? SW_HIDE : SW_SHOW);
                // 切换按钮文字
                SetWindowTextW(actionBtns_[4], pointsMapView_ ? L"📍 切文字版" : L"🗺 切地图版");
                setStatus(pointsMapView_ ? L"🗺 地图视图：红点为投喂点位" : L"📋 文字视图：选择点位查看详情");
            }
            refreshPage();
            break;
        case ID_ACT_ABOUT:  showAboutDialog(); break;
    }
}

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
            case PAGE_POINTS:  app_.removePoint(id);  break;
            case PAGE_CATS:    app_.removeCat(id);    break;
            case PAGE_RECORDS: app_.removeRecord(id);  break;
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
// 弹窗
// ------------------------------------------------------------
void MainWindow::showPointDialog(bool editing, int pointId) {
    if (!editing) {
        vector<FieldDef> fields = {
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
        if (r.empty()) { setStatus(L"已取消新增"); return; }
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
            vector<FieldDef> fields = {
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
            if (r.empty()) { setStatus(L"已取消编辑"); return; }
            setStatus(L"已加载编辑表单");
        } catch (const AppException& ex) {
            MessageBoxW(hwnd_, widen(ex.what()).c_str(), L"读取失败", MB_OK | MB_ICONERROR);
        }
    }
}

void MainWindow::showCatDialog(bool editing, int catId) {
    if (!editing) {
        vector<FieldDef> fields = {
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
        if (r.empty()) { setStatus(L"已取消新增"); return; }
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
    if (r.empty()) { setStatus(L"已取消投喂"); return; }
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
            if (self) self->recalcLayout();
            return 0;
        }
        case WM_ERASEBKGND: {
            // 只擦除侧边栏区域，主内容区由 WM_PAINT 完全接管
            HDC hdc = (HDC)wp;
            RECT rc; GetClientRect(hwnd, &rc);
            // 主背景（奶油色）
            HBRUSH bg = CreateSolidBrush(self ? self->clrBg : RGB(0xFD,0xF6,0xEE));
            FillRect(hdc, &rc, bg);
            DeleteObject(bg);
            // 侧边栏
            RECT side = rc; side.right = self ? self->sidebarW_ : 180;
            HBRUSH sb = CreateSolidBrush(self ? self->clrSidebar : RGB(0x3E,0x2F,0x2A));
            FillRect(hdc, &side, sb);
            DeleteObject(sb);
            // Logo 区（侧边栏顶部 60px）
            RECT logo = side; logo.bottom = logo.top + 60;
            HBRUSH lb = CreateSolidBrush(self ? self->clrAccentDk : RGB(0xD4,0x88,0x80));
            FillRect(hdc, &logo, lb);
            DeleteObject(lb);
            // Logo 文字
            if (self) {
                SetTextColor(hdc, RGB(0xFF,0xFF,0xFF));
                SetBkMode(hdc, TRANSPARENT);
                HFONT hf = CreateFontW(18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                    DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    DEFAULT_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
                HFONT old = (HFONT)SelectObject(hdc, hf);
                DrawTextW(hdc, L"🐾 喵星救助站", -1, &logo, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                SelectObject(hdc, old);
                DeleteObject(hf);
            }
            // 返回 1 表示已擦除背景；WM_PAINT 会接着画内容区（标题栏/卡片/列表）
            return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (self) {
                RECT rc; GetClientRect(hwnd, &rc);

                // 顶部标题栏
                RECT titleRc;
                titleRc.left = self->sidebarW_;
                titleRc.top = 0;
                titleRc.right = rc.right;
                titleRc.bottom = self->titleBarH_;
                HBRUSH tb = CreateSolidBrush(self->clrCard);
                FillRect(hdc, &titleRc, tb);
                DeleteObject(tb);

                // 标题文字
                RECT tr = titleRc; tr.left += self->margin_; tr.top += 8;
                self->drawText(hdc, tr, self->pageTitle(self->currentPage_),
                               self->clrText, 24, true, DT_LEFT | DT_TOP);
                RECT sr = tr; sr.top += 34;
                self->drawText(hdc, sr, self->pageSubtitle(self->currentPage_),
                               self->clrTextLt, 12, false, DT_LEFT | DT_TOP);

                // 内容区
                RECT content = titleRc;
                content.top = self->titleBarH_;
                content.bottom = rc.bottom - self->toolBarH_ - self->statusBarH_;
                self->drawPageContent(hdc, content);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_DRAWITEM: {
            if (!self) break;
            DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lp;
            wstring text; text.resize(64);
            GetWindowTextW(dis->hwndItem, &text[0], 64);

            // 判断是导航按钮还是操作按钮
            int ctlId = (int)((intptr_t)dis->hwndItem);
            bool isNav = false; bool isAction = false;
            int navIdx = -1, actIdx = -1;
            for (int i = 0; i < NAV_COUNT; ++i)
                if (dis->hwndItem == self->navBtns_[i]) { isNav = true; navIdx = i; }
            for (int i = 0; i < ACT_COUNT; ++i)
                if (dis->hwndItem == self->actionBtns_[i]) { isAction = true; actIdx = i; }

            if (isNav) {
                bool selected = (self->currentPage_ == (Page)navIdx);
                COLORREF bg = selected ? self->clrAccent : self->clrSidebar;
                COLORREF fg = selected ? RGB(0xFF,0xFF,0xFF) : RGB(0xE8,0xD8,0xCC);
                HBRUSH b = CreateSolidBrush(bg);
                FillRect(dis->hDC, &dis->rcItem, b);
                DeleteObject(b);
                SetTextColor(dis->hDC, fg);
                SetBkMode(dis->hDC, TRANSPARENT);
                HFONT hf = CreateFontW(15, 0, 0, 0, selected ? FW_BOLD : FW_NORMAL,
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
            if (isAction) {
                // 操作按钮：白底 + 珊瑚色边框 + 圆角
                self->drawRoundRect(dis->hDC, dis->rcItem,
                                     self->clrCard, self->clrAccent, 8);
                SetTextColor(dis->hDC, self->clrText);
                SetBkMode(dis->hDC, TRANSPARENT);
                HFONT hf = CreateFontW(14, 0, 0, 0, FW_NORMAL,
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
            break;
        }
        case WM_COMMAND: {
            if (!self) break;
            WORD id = LOWORD(wp);
            WORD code = HIWORD(wp);

            if (id >= ID_NAV_DASHBOARD && id < ID_NAV_DASHBOARD + NAV_COUNT) {
                self->onNavClicked((Page)(id - ID_NAV_DASHBOARD));
                return 0;
            }
            if (id >= ID_ACT_ADD && id < ID_ACT_ADD + ACT_COUNT) {
                self->onActionClicked(id - ID_ACT_ADD);
                return 0;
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

// ------------------------------------------------------------
// 图片加载与绘制
// ------------------------------------------------------------
bool MainWindow::loadImages() {
    if (imagesLoaded_) return true;

    auto loadBmp = [](const wstring& path) -> Bitmap* {
        Bitmap* b = new Bitmap(path.c_str());
        if (b->GetLastStatus() != Ok) { delete b; return nullptr; }
        return b;
    };

    // 1. 猫咪照片（13张）
    vector<wstring> catFiles = {
        L"huaban-3032465140.jpg", L"huaban-4369975109.jpg", L"huaban-5571918750.png",
        L"huaban-6652855640.jpg", L"huaban-6941861002.jpg", L"huaban-7032976142.jpg",
        L"huaban-7052091256.jpg", L"huaban-7258079228.png", L"huaban-2814133296.png",
        L"huaban-6273260097.png", L"huaban-6665716883.png", L"huaban-6902347354.png",
        L"huaban-7036868982.jpg",
    };
    for (auto& f : catFiles) catPhotos_.push_back(loadBmp(L"data/图片/小猫/" + f));

    // 2. 猫碗图（4张）
    vector<wstring> bowlFiles = {
        L"huaban-1229404169.png", L"huaban-5663242029.png",
        L"huaban-5940770184.png", L"huaban-6838582723.png",
    };
    for (auto& f : bowlFiles) bowlImgs_.push_back(loadBmp(L"data/图片/碗/" + f));

    // 3. 装饰元素（14张）
    vector<wstring> decoFiles = {
        L"huaban-1951493097.png", L"huaban-3806670276.png", L"huaban-4010484537.png",
        L"huaban-5072351735.png", L"huaban-6336861127.png", L"huaban-6754590151.jpg",
        L"huaban-6773621389.png", L"huaban-6823855906.png", L"huaban-6910153813.png",
        L"huaban-6943912379.png", L"huaban-7082378608.jpg", L"huaban-7219233579.png",
        L"huaban-7224498180.png", L"huaban-7296665735.jpg",
    };
    for (auto& f : decoFiles) decoImgs_.push_back(loadBmp(L"data/图片/图案元素/" + f));

    // 4. 按钮图案（7张）
    vector<wstring> btnFiles = {
        L"huaban-3267579265.jpg", L"huaban-5434892435.png", L"huaban-6571698762.png",
        L"huaban-6910648559.jpg", L"huaban-7229536552.jpg", L"huaban-7252798931.png",
        L"huaban-7331788295.png",
    };
    for (auto& f : btnFiles) btnImgs_.push_back(loadBmp(L"data/图片/按钮图案/" + f));

    // 5. 校园地图（2张）
    campusMap_  = loadBmp(L"data/图片/地图/74c6a9f56c3685d46bdee688f240956d.jpg");
    campusMap2_ = loadBmp(L"data/图片/地图/b3f396f44f832ccfca8c7a7e58c4e4a2.jpg");

    imagesLoaded_ = true;
    return true;
}

void MainWindow::drawBitmapScaled(HDC hdc, Bitmap* bmp, RECT rc) {
    if (!bmp) return;
    Gdiplus::Graphics g(hdc);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    int bw = bmp->GetWidth(), bh = bmp->GetHeight();
    if (bw <= 0 || bh <= 0) return;
    double scale = min((double)(rc.right - rc.left) / bw, (double)(rc.bottom - rc.top) / bh);
    int dw = (int)(bw * scale), dh = (int)(bh * scale);
    g.DrawImage(bmp, rc.left + ((rc.right - rc.left) - dw) / 2,
                rc.top + ((rc.bottom - rc.top) - dh) / 2, dw, dh);
}

// 全局装饰：在内容区四角画半透明猫爪印散布图
void MainWindow::drawGlobalDecor(HDC hdc, RECT contentRc) {
    if (!imagesLoaded_) loadImages();
    Gdiplus::Graphics g(hdc);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    // 低透明度（约15%）
    Gdiplus::ColorMatrix cm;
    cm.m[0][0] = 1; cm.m[1][1] = 1; cm.m[2][2] = 1; cm.m[3][3] = 0.15f; cm.m[4][4] = 1;
    Gdiplus::ImageAttributes attr;
    attr.SetColorMatrix(&cm);

    // 四角画猫爪印散布图（decoImgs_[1] = huaban-3806670276.png 粉色猫爪）
    if (decoImgs_.size() > 1 && decoImgs_[1]) {
        Bitmap* paw = decoImgs_[1];
        int corner = 80;
        float sw = (float)paw->GetWidth(), sh = (float)paw->GetHeight();
        // 左上
        RECT tl; tl.left = contentRc.left + 5; tl.top = contentRc.top + 5;
        tl.right = tl.left + corner; tl.bottom = tl.top + corner;
        g.DrawImage(paw, Gdiplus::Rect(tl.left, tl.top, tl.right - tl.left, tl.bottom - tl.top),
                    0, 0, sw, sh, Gdiplus::UnitPixel, &attr);
        // 右上
        RECT tr; tr.right = contentRc.right - 5; tr.top = contentRc.top + 5;
        tr.left = tr.right - corner; tr.bottom = tr.top + corner;
        g.DrawImage(paw, Gdiplus::Rect(tr.left, tr.top, tr.right - tr.left, tr.bottom - tr.top),
                    0, 0, sw, sh, Gdiplus::UnitPixel, &attr);
        // 左下
        RECT bl; bl.left = contentRc.left + 5; bl.bottom = contentRc.bottom - 5;
        bl.right = bl.left + corner; bl.top = bl.bottom - corner;
        g.DrawImage(paw, Gdiplus::Rect(bl.left, bl.top, bl.right - bl.left, bl.bottom - bl.top),
                    0, 0, sw, sh, Gdiplus::UnitPixel, &attr);
        // 右下
        RECT br; br.right = contentRc.right - 5; br.bottom = contentRc.bottom - 5;
        br.left = br.right - corner; br.top = br.bottom - corner;
        g.DrawImage(paw, Gdiplus::Rect(br.left, br.top, br.right - br.left, br.bottom - br.top),
                    0, 0, sw, sh, Gdiplus::UnitPixel, &attr);
    }

    // 右侧边缘画躺睡猫（decoImgs_[2] = 4只躺睡猫）低透明度
    if (decoImgs_.size() > 2 && decoImgs_[2]) {
        Bitmap* cat = decoImgs_[2];
        RECT side; side.right = contentRc.right - 10; side.top = contentRc.top + 100;
        side.left = side.right - 120; side.bottom = side.top + 120;
        float cw = (float)cat->GetWidth(), ch = (float)cat->GetHeight();
        g.DrawImage(cat, Gdiplus::Rect(side.left, side.top, side.right - side.left, side.bottom - side.top),
                    0, 0, cw, ch, Gdiplus::UnitPixel, &attr);
    }
}

void MainWindow::drawImage(HDC hdc, const wstring& path, RECT rc, int alpha) {
    (void)hdc; (void)path; (void)rc; (void)alpha;
}

void MainWindow::drawImageByIdx(HDC hdc, int idx, RECT rc) {
    if (!imagesLoaded_) loadImages();
    if (idx < 0 || idx >= (int)catPhotos_.size()) return;
    Bitmap* bmp = catPhotos_[idx];
    if (!bmp) return;

    Graphics g(hdc);
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    // 等比缩放绘制到 rc
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int bw = bmp->GetWidth();
    int bh = bmp->GetHeight();
    double scale = min((double)w / bw, (double)h / bh);
    int dw = (int)(bw * scale);
    int dh = (int)(bh * scale);
    int dx = rc.left + (w - dw) / 2;
    int dy = rc.top + (h - dh) / 2;
    g.DrawImage(bmp, dx, dy, dw, dh);
}
