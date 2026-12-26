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
            // 编辑场景：把下拉框定位到当前值，未匹配则退回首项
            int sel = 0;
            for (size_t k = 0; k < fields[i].comboItems.size(); ++k)
                if (fields[i].comboItems[k] == fields[i].defVal) { sel = (int)k; break; }
            SendMessageW(hc, CB_SETCURSEL, sel, 0);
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

    // 关键：弹窗打开前先强制重绘父窗口（确保内容已在屏幕上）
    // 然后再禁用父窗口（禁用后不发 WM_PAINT，但内容已在屏幕上保持）
    RedrawWindow(parent, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE | RDW_ALLCHILDREN);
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
    // 弹窗关闭后强制重绘主窗口
    RedrawWindow(parent, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE | RDW_ALLCHILDREN);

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
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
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

    // 各页面均改为自绘卡片，不再使用列表控件
    ShowWindow(listBox_, SW_HIDE);
    ShowWindow(detailBox_, SW_HIDE);

    // 不同页面显示不同操作按钮
    // 0:新增 1:编辑 2:删除 3:去投喂 4:切地图版 5:关于
    bool visible[ACT_COUNT] = { false,false,false,false,false,false };
    switch (p) {
        case PAGE_DASHBOARD:                                                     break;
        case PAGE_POINTS:    visible[0]=visible[1]=visible[2]=visible[3]=visible[4]=true; break;
        case PAGE_CATS:     visible[0]=visible[1]=visible[2]=true;            break;
        case PAGE_RECORDS:  visible[2]=true;                                 break;
        case PAGE_ALERTS:                                                        break;
        case PAGE_ABOUT:                                                        break;
    }
    for (int i = 0; i < ACT_COUNT; ++i)
        ShowWindow(actionBtns_[i], visible[i] ? SW_SHOW : SW_HIDE);

    // 导航按钮是 owner-draw 自绘的，切换页面后必须主动重绘，
    // 否则旧页面的高亮会残留（父窗口重绘不会覆盖子控件）
    for (int i = 0; i < NAV_COUNT; ++i)
        if (navBtns_[i]) InvalidateRect(navBtns_[i], nullptr, TRUE);

    // 进入猫咪档案页时，若已选中的猫不在当前屏，自动滚到它所在的那一屏
    if (p == PAGE_CATS && selectedCatId_ > 0) {
        auto& cats = app_.cats().all();
        for (size_t i = 0; i < cats.size(); ++i) {
            if (cats[i]->id() != selectedCatId_) continue;
            RECT crc = contentRect();
            int rows = catRowsPerPage(crc);
            int visibleRow = (int)i / 2;
            if (rows > 0 && (visibleRow < catScroll_ || visibleRow >= catScroll_ + rows))
                catScroll_ = visibleRow - rows + 1;    // 让该行落在当前屏最后一行
            if (catScroll_ < 0) catScroll_ = 0;
            break;
        }
    }

    refreshPage();
}

void MainWindow::refreshPage() {
    SendMessageW(listBox_, LB_RESETCONTENT, 0, 0);
    SendMessageW(detailBox_, LB_RESETCONTENT, 0, 0);

    switch (currentPage_) {
        case PAGE_POINTS:
            // 投喂点位改为自绘清单（drawPointsPage），不再填充列表
            break;
        case PAGE_RECORDS:
            // 投喂流水改为自绘表格（drawRecordsPage），不再填充列表
            break;
        case PAGE_ALERTS:
            // 提醒列表由 drawAlertsPage 自绘卡片呈现，这里无需填充列表
            break;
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
        case PAGE_CATS:      return L"为每一只流浪猫建立专属档案 · 点击卡片选中后可编辑或删除";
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

// 竖向渐变圆角块：先在自己的内存位图上按行铺色，再按圆角区域贴回
void MainWindow::drawGradRound(HDC hdc, RECT rc, COLORREF c1, COLORREF c2, int radius) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;
    if (radius * 2 > h) radius = h / 2;
    if (radius * 2 > w) radius = w / 2;
    HDC mem = CreateCompatibleDC(hdc);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) { DeleteDC(mem); return; }
    HGDIOBJ ob = SelectObject(mem, bmp);
    int r1 = GetRValue(c1), g1 = GetGValue(c1), b1 = GetBValue(c1);
    int r2 = GetRValue(c2), g2 = GetGValue(c2), b2 = GetBValue(c2);
    DWORD* p = (DWORD*)bits;
    for (int y = 0; y < h; ++y) {
        double t = (h > 1) ? (double)y / (h - 1) : 0.0;
        int rr = r1 + (int)((r2 - r1) * t);
        int gg = g1 + (int)((g2 - g1) * t);
        int bb = b1 + (int)((b2 - b1) * t);
        DWORD px = 0xFF000000u | ((DWORD)rr << 16) | ((DWORD)gg << 8) | (DWORD)bb;
        for (int x = 0; x < w; ++x) {
            bool in = true;
            if (radius > 0) {
                int cx = -1, cy = -1;
                if (x < radius) cx = radius;
                else if (x >= w - radius) cx = w - radius - 1;
                if (y < radius) cy = radius;
                else if (y >= h - radius) cy = h - radius - 1;
                if (cx >= 0 && cy >= 0) {
                    double dx = (double)(x - cx), dy = (double)(y - cy);
                    if (dx * dx + dy * dy > (double)radius * radius) in = false;
                }
            }
            p[y * w + x] = in ? px : 0;
        }
    }
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
    AlphaBlend(hdc, rc.left, rc.top, w, h, mem, 0, 0, w, h, bf);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
}

// 半透明叠加：用常量 alpha 的 AlphaBlend 叠一层纯色（圆角/圆形光斑）
void MainWindow::fillAlpha(HDC hdc, RECT rc, COLORREF color, BYTE alpha, int radius) {
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0 || alpha == 0) return;
    HDC mem = CreateCompatibleDC(hdc);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp || !bits) { DeleteDC(mem); return; }
    HGDIOBJ ob = SelectObject(mem, bmp);
    DWORD px = ((DWORD)GetRValue(color) << 16) | ((DWORD)GetGValue(color) << 8) | GetBValue(color);
    DWORD* p = (DWORD*)bits;
    for (int i = 0; i < w * h; ++i) p[i] = px;
    HRGN rgn = CreateRoundRectRgn(rc.left, rc.top, rc.right + 1, rc.bottom + 1, radius * 2, radius * 2);
    SelectClipRgn(hdc, rgn);
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, alpha, 0 };
    AlphaBlend(hdc, rc.left, rc.top, w, h, mem, 0, 0, w, h, bf);
    SelectClipRgn(hdc, nullptr);
    DeleteObject(rgn);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void MainWindow::drawText(HDC hdc, const RECT& rc, const wstring& text,
                          COLORREF color, int fontSize, bool bold, UINT format) {
    HFONT hf = CreateFontW(fontSize, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL,
                           FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                           L"Microsoft YaHei");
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

// 仪表盘：满屏布局 —— 背景渐变 + 半透明光斑 + 6 个统计卡 + 猫咪栏 / 圆环 / 趋势面板
void MainWindow::drawDashboard(HDC hdc, RECT rc) {
    auto st = app_.statistics();
    string today = AppController::todayString();
    auto notes = app_.notifications().generate(today);

    RECT client; GetClientRect(hwnd_, &client);
    RECT A; A.left = sidebarW_; A.top = titleBarH_;
    A.right = rc.right;
    A.bottom = client.bottom - statusBarH_;        // 一直铺到状态栏上沿，页面上不留空白
    int W = A.right - A.left;
    const int pad = 14;

    // 背景：奶油 → 暖杏渐变，叠加三块半透明光斑制造层次
    drawGradRound(hdc, A, RGB(0xFD, 0xF7, 0xEF), RGB(0xF4, 0xDD, 0xC8), 0);
    fillAlpha(hdc, RECT{ A.right - 300, A.top + 150, A.right + 90, A.top + 470 },
              RGB(0xE8, 0xA1, 0x9A), 30, 190);
    fillAlpha(hdc, RECT{ A.left + 4, A.bottom - 300, A.left + 320, A.bottom + 20 },
              RGB(0xD9, 0xB8, 0x8F), 34, 160);
    fillAlpha(hdc, RECT{ A.left + W / 2 - 210, A.top + 24, A.left + W / 2 + 230, A.top + 244 },
              RGB(0xFF, 0xFF, 0xFF), 58, 130);

    // ---- 标题行 ----
    RECT tRc; tRc.left = A.left + pad; tRc.top = A.top + 10;
    tRc.right = tRc.left + 460; tRc.bottom = tRc.top + 30;
    drawText(hdc, tRc, L"🐾 爱心仪表盘", clrText, 21, true, DT_LEFT | DT_VCENTER);
    RECT sRc; sRc.left = tRc.left + 2; sRc.top = tRc.bottom - 2;
    sRc.right = tRc.right; sRc.bottom = sRc.top + 20;
    drawText(hdc, sRc, L"实时统计 · " + widen(today) + L" · 今日已投喂 " +
             to_wstring(st.todayRecordCount(today)) + L" 次",
             clrTextLt, 12, false, DT_LEFT | DT_VCENTER);

    const int pillH = 26;
    RECT pd; pd.right = A.right - pad; pd.left = pd.right - 120;
    pd.top = A.top + 12; pd.bottom = pd.top + pillH;
    fillAlpha(hdc, pd, RGB(0xFF, 0xFF, 0xFF), 160, pillH / 2);
    drawText(hdc, pd, widen(today), clrTextLt, 12, false, DT_CENTER | DT_VCENTER);
    RECT pn; pn.right = pd.left - 8; pn.left = pn.right - 116;
    pn.top = pd.top; pn.bottom = pd.bottom;
    fillAlpha(hdc, pn, RGB(0xFF, 0xFF, 0xFF), 160, pillH / 2);
    drawText(hdc, pn, L"🔔 " + to_wstring(notes.size()) + L" 条提醒", clrWarn, 12, false,
             DT_CENTER | DT_VCENTER);

    // ---- 第一行：6 个统计卡 ----
    int kTop = sRc.bottom + 12;
    const int kH = 78, kgap = 10;
    int kW = (W - pad * 2 - kgap * 5) / 6;
    struct Kpi { wstring label; wstring val; COLORREF clr; COLORREF tint; };
    Kpi kpi[6] = {
        { L"今日投喂", to_wstring(st.todayRecordCount(today)) + L" 次", clrAccentDk, RGB(0xFB, 0xE7, 0xDC) },
        { L"累计克数", to_wstring(st.totalGrams()) + L" g",             clrAccentDk, RGB(0xFA, 0xE4, 0xD6) },
        { L"总打卡",   to_wstring(st.totalRecords()) + L" 次",           clrText,     RGB(0xF8, 0xEA, 0xDD) },
        { L"在册猫咪 · 绝育 " + to_wstring(st.sterilizedCats()),
                       to_wstring(st.totalCats()) + L" 只",              clrText,     RGB(0xF9, 0xEC, 0xE2) },
        { L"投喂点位", to_wstring(st.totalPoints()) + L" 个",            clrGreen,    RGB(0xF1, 0xEE, 0xE2) },
        { L"需补粮",   to_wstring(st.lowStockPoints()) + L" 个",         clrWarn,     RGB(0xFA, 0xE6, 0xDF) },
    };
    for (int i = 0; i < 6; ++i) {
        RECT cr;
        cr.left = A.left + pad + i * (kW + kgap);
        cr.right = cr.left + kW;
        cr.top = kTop; cr.bottom = kTop + kH;
        drawGradRound(hdc, cr, RGB(0xFF, 0xFF, 0xFF), kpi[i].tint, 14);
        fillAlpha(hdc, RECT{ cr.left + 8, cr.top + 6, cr.right - 8, cr.top + kH / 2 },
                  RGB(0xFF, 0xFF, 0xFF), 46, 10);
        drawBadgeIcon(hdc, cr.right - 30, cr.top + 28, 15, clrGold, i * 7 + 4);
        RECT lr; lr.left = cr.left + 16; lr.right = cr.right - 52;
        lr.top = cr.top + 14; lr.bottom = lr.top + 20;
        drawText(hdc, lr, kpi[i].label, clrTextLt, 12, false, DT_LEFT | DT_VCENTER);
        RECT vr; vr.left = cr.left + 16; vr.right = cr.right - 16;
        vr.top = cr.top + 38; vr.bottom = cr.bottom - 10;
        drawText(hdc, vr, kpi[i].val, kpi[i].clr, 21, true, DT_LEFT | DT_VCENTER);
    }

    // ---- 主区三栏 ----
    int mTop = kTop + kH + 12;
    int mBot = A.bottom - 10;
    const int railW = 142, panelW = 332, g3 = 12;
    RECT rail;  rail.left = A.left + pad; rail.right = rail.left + railW;
                rail.top = mTop; rail.bottom = mBot;
    RECT panel; panel.right = A.right - pad; panel.left = panel.right - panelW;
                panel.top = mTop; panel.bottom = mBot;
    RECT mid;   mid.left = rail.right + g3; mid.right = panel.left - g3;
                mid.top = mTop; mid.bottom = mBot;

    // 左栏：猫咪小卡（渐变卡 + 首张高亮）
    auto& cats = app_.cats().all();
    int nCat = (int)cats.size(); if (nCat > 3) nCat = 3;
    const int cg = 10;
    int cardCH = nCat > 0 ? ((mBot - mTop) - cg * (nCat - 1)) / nCat : 0;
    for (int i = 0; i < nCat; ++i) {
        RECT cr;
        cr.left = rail.left; cr.right = rail.right;
        cr.top = rail.top + i * (cardCH + cg); cr.bottom = cr.top + cardCH;
        bool sel = (i == 0);
        if (sel) fillAlpha(hdc, cr, RGB(0xE8, 0xA1, 0x9A), 40, 14);
        drawGradRound(hdc, cr, RGB(0xFF, 0xFF, 0xFF),
                      sel ? RGB(0xF6, 0xDF, 0xCE) : RGB(0xFB, 0xF0, 0xE6), 14);
        if (sel) {
            HBRUSH hb = (HBRUSH)GetStockObject(NULL_BRUSH);
            HPEN hp = CreatePen(PS_SOLID, 2, clrAccent);
            HGDIOBJ ob = SelectObject(hdc, hb), op = SelectObject(hdc, hp);
            RoundRect(hdc, cr.left, cr.top, cr.right, cr.bottom, 28, 28);
            SelectObject(hdc, ob); SelectObject(hdc, op);
            DeleteObject(hp);
        }
        int d = cardCH - 46; if (d > 104) d = 104; if (d < 24) d = 24;
        int pcx = (cr.left + cr.right) / 2;
        RECT pr; pr.left = pcx - d / 2; pr.top = cr.top + 12;
        pr.right = pr.left + d; pr.bottom = pr.top + d;
        if (i < (int)catPhotos_.size() && catPhotos_[i]) drawBitmapScaled(hdc, catPhotos_[i], pr);
        RECT nr; nr.left = cr.left + 4; nr.right = cr.right - 4;
        nr.top = pr.bottom + 4; nr.bottom = cr.bottom - 6;
        drawText(hdc, nr, widen(cats[i]->name()), clrText, 13, true,
                 DT_CENTER | DT_TOP | DT_END_ELLIPSIS);
    }

    // 中栏：白卡 + 顶部胶囊 + 圆环 + 底部小圆钮
    drawGradRound(hdc, mid, RGB(0xFF, 0xFD, 0xFA), RGB(0xF9, 0xE7, 0xD8), 18);
    fillAlpha(hdc, RECT{ mid.left + 10, mid.top + 8, mid.right - 10, mid.top + 70 },
              RGB(0xFF, 0xFF, 0xFF), 50, 14);

    int mcx = (mid.left + mid.right) / 2;
    const int chipW = 136, chipH = 30;
    RECT chip; chip.left = mcx - chipW / 2; chip.right = chip.left + chipW;
    chip.top = mid.top + 14; chip.bottom = chip.top + chipH;
    fillAlpha(hdc, chip, clrSidebar, 225, chipH / 2);
    drawText(hdc, chip, L"🍚 今日 " + to_wstring(st.todayRecordCount(today)) + L" 次投喂",
             RGB(0xFF, 0xF4, 0xE9), 12, false, DT_CENTER | DT_VCENTER);

    int areaTop = chip.bottom + 12;
    int areaBot = mid.bottom - 62;
    int cy = (areaTop + areaBot) / 2;
    int r = (areaBot - areaTop) / 2 - 4;
    int maxR = (mid.right - mid.left) / 2 - 22;
    if (r > maxR) r = maxR;
    if (r > 168) r = 168;
    if (r < 40) r = 40;
    // 外圈虚线点
    for (int deg = 0; deg < 360; deg += 8) {
        double a = deg * 3.14159265 / 180.0;
        int px = mcx + (int)(r * cos(a));
        int py = cy + (int)(r * sin(a));
        RECT dot; dot.left = px - 2; dot.right = px + 2;
        dot.top = py - 2; dot.bottom = py + 2;
        drawRoundRect(hdc, dot, clrGold, clrGold, 2);
    }
    // 圆环内部：渐变圆 + 半透明高光
    RECT ring; ring.left = mcx - r + 10; ring.right = mcx + r - 10;
    ring.top = cy - r + 10; ring.bottom = cy + r - 10;
    int rr = (ring.bottom - ring.top) / 2;
    drawGradRound(hdc, ring, RGB(0xFD, 0xF3, 0xEA), RGB(0xF6, 0xDF, 0xCB), rr);
    fillAlpha(hdc, RECT{ ring.left + rr / 3, ring.top + rr / 5,
                         ring.right - rr / 3, ring.top + rr }, RGB(0xFF, 0xFF, 0xFF), 70, rr);
    RECT c1; c1.left = ring.left + 8; c1.right = ring.right - 8;
    c1.top = cy - rr * 2 / 3; c1.bottom = c1.top + 20;
    drawText(hdc, c1, L"累计投喂", clrTextLt, 13, false, DT_CENTER | DT_VCENTER);
    RECT c2; c2.left = c1.left; c2.right = c1.right; c2.top = c1.bottom; c2.bottom = c2.top + 54;
    drawText(hdc, c2, to_wstring(st.totalGrams()), clrAccentDk, 42, true, DT_CENTER | DT_VCENTER);
    RECT c3; c3.left = c1.left; c3.right = c1.right; c3.top = c2.bottom; c3.bottom = c3.top + 22;
    drawText(hdc, c3, L"克 · " + to_wstring(st.totalRecords()) + L" 次打卡",
             clrTextLt, 12, false, DT_CENTER | DT_VCENTER);

    // 底部 4 个猫碗小圆钮
    const int bd = 36, bg2 = 18;
    int totalBW = 4 * bd + 3 * bg2;
    int bx = mcx - totalBW / 2;
    int by = mid.bottom - bd - 14;
    for (int i = 0; i < 4; ++i) {
        RECT br; br.left = bx + i * (bd + bg2); br.right = br.left + bd;
        br.top = by; br.bottom = by + bd;
        fillAlpha(hdc, br, RGB(0xFF, 0xFF, 0xFF), 170, bd / 2);
        if (i < (int)bowlImgs_.size() && bowlImgs_[i]) {
            RECT ir2; ir2.left = br.left + 6; ir2.right = br.right - 6;
            ir2.top = br.top + 6; ir2.bottom = br.bottom - 6;
            drawBitmapScaled(hdc, bowlImgs_[i], ir2);
        }
    }

    // 右栏：暖棕渐变趋势面板
    drawGradRound(hdc, panel, RGB(0xD3, 0xB2, 0x8C), RGB(0xB5, 0x8F, 0x6A), 18);
    fillAlpha(hdc, RECT{ panel.right - 130, panel.top - 60, panel.right + 60, panel.top + 130 },
              RGB(0xFF, 0xFF, 0xFF), 40, 100);
    COLORREF tp = RGB(0xFF, 0xFA, 0xF3);
    RECT pt; pt.left = panel.left + 16; pt.right = panel.right - 16;
    pt.top = panel.top + 14; pt.bottom = pt.top + 22;
    drawText(hdc, pt, L"🍚 近 7 日投喂", tp, 14, true, DT_LEFT | DT_VCENTER);

    // 按记录日期分组（取最近的 7 个日期）
    auto& recs = app_.records().all();
    vector<wstring> days; vector<int> dayG; vector<int> dayC;
    for (auto& r : recs) {
        string d = r->dateTime();
        if (d.size() < 10) continue;
        d = d.substr(0, 10);
        int idx = -1;
        for (size_t k = 0; k < days.size(); ++k)
            if (days[k] == widen(d)) { idx = (int)k; break; }
        if (idx < 0) {
            days.push_back(widen(d));
            dayG.push_back(0); dayC.push_back(0);
            idx = (int)days.size() - 1;
        }
        dayG[idx] += r->grams();
        dayC[idx] += 1;
    }
    for (size_t a = 0; a + 1 < days.size(); ++a)
        for (size_t b = 0; b + 1 < days.size() - a; ++b)
            if (days[b] > days[b + 1]) {
                wstring td = days[b]; days[b] = days[b + 1]; days[b + 1] = td;
                int tg = dayG[b]; dayG[b] = dayG[b + 1]; dayG[b + 1] = tg;
                int tc = dayC[b]; dayC[b] = dayC[b + 1]; dayC[b + 1] = tc;
            }
    int startIdx = (int)days.size() > 7 ? (int)days.size() - 7 : 0;
    int kN = (int)days.size() - startIdx;

    RECT sel; sel.left = pt.left; sel.right = pt.right;
    sel.top = pt.bottom + 8; sel.bottom = sel.top + 28;
    fillAlpha(hdc, sel, RGB(0xFF, 0xFF, 0xFF), 235, 14);
    int sumG = 0, sumC = 0;
    for (int i = 0; i < kN; ++i) { sumG += dayG[startIdx + i]; sumC += dayC[startIdx + i]; }
    drawText(hdc, sel, L"共 " + to_wstring(sumC) + L" 次 · " + to_wstring(sumG) + L" g",
             clrText, 12, false, DT_CENTER | DT_VCENTER);

    // 折线图
    RECT ch; ch.left = pt.left + 26; ch.right = pt.right - 26;
    ch.top = sel.bottom + 16; ch.bottom = panel.bottom - 126;
    if (kN > 0 && ch.bottom > ch.top + 40) {
        HPEN bp = CreatePen(PS_DOT, 1, RGB(0xF0, 0xDF, 0xCC));
        HGDIOBJ obp = SelectObject(hdc, bp);
        MoveToEx(hdc, ch.left, ch.bottom, nullptr);
        LineTo(hdc, ch.right, ch.bottom);
        SelectObject(hdc, obp); DeleteObject(bp);

        int maxG = 1;
        for (int i = 0; i < kN; ++i) if (dayG[startIdx + i] > maxG) maxG = dayG[startIdx + i];
        vector<POINT> ptsA;
        for (int i = 0; i < kN; ++i) {
            int x = (kN == 1) ? (ch.left + ch.right) / 2
                              : ch.left + i * (ch.right - ch.left) / (kN - 1);
            int y = ch.bottom - 6 - (ch.bottom - ch.top - 14) * dayG[startIdx + i] / maxG;
            POINT q{ x, y };
            ptsA.push_back(q);
        }
        // 折线下方渐变填充（贴合折线的面积色块）
        if (ptsA.size() > 1) {
            POINT poly[10];
            int n = 0;
            for (size_t i = 0; i < ptsA.size() && n < 8; ++i) poly[n++] = ptsA[i];
            poly[n++] = POINT{ ptsA.back().x, ch.bottom };
            poly[n++] = POINT{ ptsA.front().x, ch.bottom };
            HRGN rgn = CreatePolygonRgn(poly, n, WINDING);
            SelectClipRgn(hdc, rgn);
            COLORREF areaTopC = RGB(0xF2, 0xDC, 0xC4), areaBotC = RGB(0xC4, 0xA1, 0x7B);
            int span = ch.bottom - ch.top;
            for (int y = ch.top; y < ch.bottom; y += 2) {
                double t = span > 0 ? (double)(y - ch.top) / span : 0.0;
                COLORREF c = RGB(GetRValue(areaTopC) + (int)((GetRValue(areaBotC) - GetRValue(areaTopC)) * t),
                                 GetGValue(areaTopC) + (int)((GetGValue(areaBotC) - GetGValue(areaTopC)) * t),
                                 GetBValue(areaTopC) + (int)((GetBValue(areaBotC) - GetBValue(areaTopC)) * t));
                RECT band{ ch.left, y, ch.right, y + 2 };
                HBRUSH hb2 = CreateSolidBrush(c);
                FillRect(hdc, &band, hb2);
                DeleteObject(hb2);
            }
            SelectClipRgn(hdc, nullptr);
            DeleteObject(rgn);
        }
        HPEN lp = CreatePen(PS_SOLID, 2, tp);
        HGDIOBJ olp = SelectObject(hdc, lp);
        for (size_t i = 1; i < ptsA.size(); ++i) {
            MoveToEx(hdc, ptsA[i - 1].x, ptsA[i - 1].y, nullptr);
            LineTo(hdc, ptsA[i].x, ptsA[i].y);
        }
        SelectObject(hdc, olp); DeleteObject(lp);
        for (size_t i = 0; i < ptsA.size(); ++i) {
            RECT dot; dot.left = ptsA[i].x - 3; dot.right = ptsA[i].x + 3;
            dot.top = ptsA[i].y - 3; dot.bottom = ptsA[i].y + 3;
            drawRoundRect(hdc, dot, RGB(0xFF, 0xFD, 0xFA), RGB(0xFF, 0xFD, 0xFA), 3);
            RECT lr; lr.left = ptsA[i].x - 24; lr.right = ptsA[i].x + 24;
            lr.top = ch.bottom + 2; lr.bottom = lr.top + 16;
            wstring ds = days[startIdx + i];
            if (ds.size() >= 10) ds = ds.substr(5, 5);
            drawText(hdc, lr, ds, RGB(0xF7, 0xEC, 0xE0), 10, false, DT_CENTER | DT_VCENTER);
        }
    }

    // 面板底部三项统计 + 最活跃条
    vector<int> pids;
    for (auto& r : recs) {
        bool f = false;
        for (size_t k = 0; k < pids.size(); ++k)
            if (pids[k] == r->pointId()) { f = true; break; }
        if (!f) pids.push_back(r->pointId());
    }
    int bsTop = panel.bottom - 92;
    int bw = (pt.right - pt.left) / 3;
    struct Bot { const wchar_t* label; wstring val; };
    Bot bot[3] = {
        { L"近 7 日克数", to_wstring(sumG) + L" g" },
        { L"平均每次",   to_wstring(sumC > 0 ? sumG / sumC : 0) + L" g" },
        { L"覆盖点位",   to_wstring(pids.size()) + L" 个" },
    };
    for (int i = 0; i < 3; ++i) {
        RECT lr; lr.left = pt.left + i * bw; lr.right = lr.left + bw;
        lr.top = bsTop; lr.bottom = lr.top + 18;
        drawText(hdc, lr, bot[i].label, RGB(0xF7, 0xEC, 0xE0), 10, false, DT_LEFT | DT_VCENTER);
        RECT vr = lr; vr.top = lr.bottom; vr.bottom = vr.top + 22;
        drawText(hdc, vr, bot[i].val, tp, 15, true, DT_LEFT | DT_VCENTER);
    }

    RECT bb; bb.left = pt.left; bb.right = pt.right;
    bb.top = bsTop + 46; bb.bottom = bb.top + 30;
    fillAlpha(hdc, bb, clrSidebar, 232, 15);
    string tvRaw = st.topVolunteer();
    wstring tv = tvRaw.empty() ? wstring(L"暂无记录") : widen(tvRaw);
    drawText(hdc, bb, L"🐾 最活跃志愿者：" + tv, RGB(0xFF, 0xF4, 0xE9), 12, false,
             DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS);
}

bool MainWindow::mapMarkerPos(const RECT& rc, int idx, POINT& out) const {
    if (!campusMap_ || idx < 0 || idx >= 8) return false;
    int contentX = sidebarW_, contentY = titleBarH_;
    int contentH = rc.bottom - contentY - toolBarH_ - statusBarH_;
    RECT mapRc;
    mapRc.left   = contentX + margin_;
    mapRc.top    = contentY + margin_;
    mapRc.right  = rc.right - margin_;
    mapRc.bottom = contentY + contentH - 50;
    int mw = campusMap_->GetWidth();
    int mh = campusMap_->GetHeight();
    if (mw <= 0 || mh <= 0) return false;
    double scale = min((double)(mapRc.right - mapRc.left) / mw,
                       (double)(mapRc.bottom - mapRc.top) / mh);
    int dx = mapRc.left + ((mapRc.right - mapRc.left) - (int)(mw * scale)) / 2;
    int dy = mapRc.top + ((mapRc.bottom - mapRc.top) - (int)(mh * scale)) / 2;
    static const double relX[8] = { 0.30, 0.62, 0.40, 0.25, 0.55, 0.70, 0.80, 0.65 };
    static const double relY[8] = { 0.55, 0.30, 0.75, 0.85, 0.50, 0.40, 0.25, 0.60 };
    out.x = dx + (int)(mw * relX[idx] * scale);
    out.y = dy + (int)(mh * relY[idx] * scale);
    return true;
}

// 地图版：鼠标移到某个点位圆点上就带出该点位的信息卡
void MainWindow::onPointsMapHover(int x, int y) {
    if (currentPage_ != PAGE_POINTS || !pointsMapView_) {
        if (hoverPid_ != -1) { hoverPid_ = -1; InvalidateRect(hwnd_, nullptr, TRUE); }
        return;
    }
    RECT rc = contentRect();
    auto& pts = app_.points().all();
    int found = -1;
    for (size_t i = 0; i < pts.size() && i < 8; ++i) {
        POINT p;
        if (!mapMarkerPos(rc, (int)i, p)) continue;
        int dx = x - p.x, dy = y - p.y;
        if (dx * dx + dy * dy <= 22 * 22) { found = pts[i]->id(); break; }
    }
    if (found != hoverPid_) {
        hoverPid_ = found;
        InvalidateRect(hwnd_, nullptr, TRUE);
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
        RECT areaRc;
        areaRc.left   = contentX + margin_;
        areaRc.top    = contentY + margin_;
        areaRc.right  = rc.right - margin_;
        areaRc.bottom = contentY + contentH - 50;
        // 卡片只包住地图图片本身（按原图比例居中），避免左右留出白边
        RECT mapRc = areaRc;
        if (campusMap_) {
            int mw = campusMap_->GetWidth();
            int mh = campusMap_->GetHeight();
            if (mw > 0 && mh > 0) {
                double scale = min((double)(areaRc.right - areaRc.left) / mw,
                                   (double)(areaRc.bottom - areaRc.top) / mh);
                int dw = (int)(mw * scale), dh = (int)(mh * scale);
                int dx = areaRc.left + ((areaRc.right - areaRc.left) - dw) / 2;
                int dy = areaRc.top + ((areaRc.bottom - areaRc.top) - dh) / 2;
                mapRc = { dx, dy, dx + dw, dy + dh };
            }
        }
        drawRoundRect(hdc, mapRc, clrCard, clrGold, 12);
        if (campusMap_) {
            drawBitmapScaled(hdc, campusMap_, mapRc);

            // 8 个点位标记
            auto& pts = app_.points().all();
            for (size_t i = 0; i < pts.size() && i < 8; ++i) {
                POINT mp;
                if (!mapMarkerPos(rc, (int)i, mp)) break;
                int px = mp.x, py = mp.y;
                bool hot = (hoverPid_ == pts[i]->id());
                if (hot) {
                    // 悬停：外圈柔光
                    HBRUSH glow = CreateSolidBrush(RGB(0xFB, 0xE7, 0xD8));
                    HPEN gpen = CreatePen(PS_SOLID, 1, RGB(0xFB, 0xE7, 0xD8));
                    SelectObject(hdc, glow); SelectObject(hdc, gpen);
                    Ellipse(hdc, px - 20, py - 20, px + 20, py + 20);
                    DeleteObject(glow); DeleteObject(gpen);
                }
                HBRUSH mk = CreateSolidBrush(clrWarn);
                HPEN pen = CreatePen(PS_SOLID, 2, RGB(0xFF, 0xFF, 0xFF));
                SelectObject(hdc, mk); SelectObject(hdc, pen);
                int rr = hot ? 14 : 12;
                Ellipse(hdc, px - rr, py - rr, px + rr, py + rr);
                DeleteObject(mk); DeleteObject(pen);
                wstring label = wstring(L"#") + to_wstring(pts[i]->id()) + L" " + widen(pts[i]->name());
                // 白色小胶囊标签，避免白字压在浅色地图上看不清
                RECT lr; lr.left = px + 15; lr.top = py - 11; lr.right = px + 150; lr.bottom = py + 11;
                drawRoundRect(hdc, lr, clrCard, hot ? clrWarn : RGB(0xEF, 0xDF, 0xD0), 9);
                drawText(hdc, lr, label, clrText, 11, true,
                         DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }

            // 悬停信息卡（跟随悬停的点位）
            if (hoverPid_ > 0) {
                const FeedingPoint* hp = nullptr;
                int hi = -1;
                for (size_t i = 0; i < pts.size() && i < 8; ++i)
                    if (pts[i]->id() == hoverPid_) { hp = pts[i].get(); hi = (int)i; break; }
                POINT mp;
                if (hp && hi >= 0 && mapMarkerPos(rc, hi, mp)) {
                    int bw = 232, bh = 108;
                    int bx = mp.x + 26, by = mp.y - bh / 2;
                    if (bx + bw > mapRc.right - 12) bx = mp.x - 26 - bw;   // 右边放不下就放左边
                    if (by < mapRc.top + 12) by = mapRc.top + 12;
                    if (by + bh > mapRc.bottom - 12) by = mapRc.bottom - 12 - bh;
                    RECT cr{ bx, by, bx + bw, by + bh };
                    // 阴影感的双层圆角卡
                    RECT sh = cr; OffsetRect(&sh, 2, 3);
                    drawRoundRect(hdc, sh, RGB(0xEE, 0xDD, 0xCC), RGB(0xEE, 0xDD, 0xCC), 14);
                    drawRoundRect(hdc, cr, clrCard, clrGold, 14);

                    RECT nr{ cr.left + 16, cr.top + 12, cr.right - 16, cr.top + 34 };
                    drawText(hdc, nr, widen(hp->name()), clrText, 15, true,
                             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                    RECT lr{ cr.left + 16, cr.top + 34, cr.right - 16, cr.top + 54 };
                    drawText(hdc, lr, widen(hp->location()), clrTextLt, 12, false,
                             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

                    int pct = hp->stockPercent();
                    RECT sr{ cr.left + 16, cr.top + 58, cr.right - 16, cr.top + 74 };
                    drawText(hdc, sr, L"🍚 库存 " + to_wstring(hp->stockG()) + L" / " +
                             to_wstring(hp->capacityG()) + L" g（" + to_wstring(pct) + L"%）",
                             hp->needsRefill() ? clrWarn : clrText, 12, false,
                             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                    RECT bar{ cr.left + 16, cr.top + 76, cr.right - 16, cr.top + 84 };
                    drawRoundRect(hdc, bar, RGB(0xF0, 0xE1, 0xD4), RGB(0xF0, 0xE1, 0xD4), 4);
                    int fw = (bar.right - bar.left) * pct / 100;
                    if (fw > 3) {
                        COLORREF fc = hp->needsRefill() ? clrWarn : clrGold;
                        RECT fb{ bar.left, bar.top, bar.left + fw, bar.bottom };
                        drawRoundRect(hdc, fb, fc, fc, 4);
                    }

                    wstring rt = hp->risk() == FeedingPoint::LOW ? L"低风险"
                               : (hp->risk() == FeedingPoint::MEDIUM ? L"中风险" : L"高风险");
                    RECT rp{ cr.left + 16, cr.top + 88, cr.left + 74, cr.top + 104 };
                    COLORREF tone = hp->risk() == FeedingPoint::LOW ? clrGreen
                                  : (hp->risk() == FeedingPoint::MEDIUM ? clrGold : clrWarn);
                    drawRoundRect(hdc, rp, clrCardBg, tone, 8);
                    drawText(hdc, rp, rt, tone == clrGold ? RGB(0xB2, 0x8B, 0x5C) : tone, 11, true,
                             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    RECT kr{ cr.left + 82, cr.top + 88, cr.right - 16, cr.top + 104 };
                    wstring who = hp->keeper().empty() ? wstring(L"👤 待认领")
                                                       : (L"👤 " + widen(hp->keeper()));
                    if (!hp->lastFeedDate().empty()) who += L" · 最近 " + widen(hp->lastFeedDate());
                    drawText(hdc, kr, who, clrTextLt, 11, false,
                             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                }
            }
        }
        // 提示条紧跟地图卡片，避免下方留出空白
        RECT tr; tr.left = contentX + margin_; tr.top = mapRc.bottom + 6;
        tr.right = rc.right - margin_; tr.bottom = tr.top + 22;
        drawText(hdc, tr, L"🗺 地图版：红点为投喂点位 · 鼠标移到圆点看详情 · 点工具栏「📍 切文字版」返回列表",
                 clrTextLt, 12, false, DT_CENTER | DT_VCENTER);
    } else {
        // ===== 文字版：整条总览带 + 点位卡片网格（与其他页面布局区分）=====
        auto& pts = app_.points().all();
        int left  = contentX + margin_;
        int right = rc.right - margin_;
        int top   = contentY + 8;

        int totalPts = (int)pts.size();
        int sumStock = 0, needCnt = 0, riskCnt = 0;
        for (const auto& p : pts) {
            sumStock += p->stockG();
            if (p->needsRefill()) ++needCnt;
            if (p->risk() != FeedingPoint::LOW) ++riskCnt;
        }

        // ---------- 顶部：一整条总览卡（不再用 4 张小 KPI 卡）----------
        RECT ov{ left, top, right, top + 84 };
        drawRoundRect(hdc, ov, clrCard, RGB(0xEF, 0xDF, 0xD0), 16);

        RECT ot{ ov.left + 24, ov.top + 14, ov.left + 430, ov.top + 42 };
        drawText(hdc, ot, L"🏠 校园投喂点位", clrText, 18, true,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT os{ ov.left + 24, ov.top + 42, ov.left + 430, ov.top + 66 };
        drawText(hdc, os, L"点卡片选中后可用「✎ 编辑」「✕ 删除」「🍚 去投喂」", clrTextLt, 12, false,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        struct Stat { wstring val; const wchar_t* label; COLORREF clr; };
        Stat stats[4] = {
            { to_wstring(totalPts) + L" 个", L"投喂点位",   RGB(0xB2, 0x8B, 0x5C) },
            { to_wstring(sumStock) + L" 克", L"当前总库存", clrText },
            { to_wstring(needCnt) + L" 个",  L"需补粮",     clrWarn },
            { to_wstring(riskCnt) + L" 个",  L"中高风险",   clrGreen },
        };
        int blockW = 150;
        int sx = ov.right - 24 - blockW * 4;
        for (int i = 0; i < 4; ++i) {
            if (i > 0) {
                RECT dl{ sx, ov.top + 20, sx + 1, ov.bottom - 20 };
                HBRUSH db = CreateSolidBrush(RGB(0xEE, 0xDD, 0xCC));
                FillRect(hdc, &dl, db);
                DeleteObject(db);
            }
            RECT vr{ sx + 18, ov.top + 16, sx + blockW - 8, ov.top + 50 };
            drawText(hdc, vr, stats[i].val, stats[i].clr, 20, true,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            RECT lr{ sx + 18, ov.top + 50, sx + blockW - 8, ov.top + 72 };
            drawText(hdc, lr, stats[i].label, clrTextLt, 12, false,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            sx += blockW;
        }

        // ---------- 点位卡片网格（3 列，每卡含库存进度条）----------
        int gridBottom = contentY + contentH - 6;
        int perPage = pointsCardsPerPage(rc);
        int cardRows = perPage / 3;
        int totalRows = (totalPts + 2) / 3;
        if (ptScroll_ > totalRows - cardRows) ptScroll_ = totalRows - cardRows;
        if (ptScroll_ < 0) ptScroll_ = 0;

        int shown = 0;
        for (int i = ptScroll_ * 3; i < totalPts && shown < perPage; ++i, ++shown) {
            auto& p = pts[i];
            RECT cr = pointCardRect(rc, shown);
            bool sel = (p->id() == selectedPointId_);

            COLORREF tone = clrGreen;
            if (p->risk() == FeedingPoint::MEDIUM) tone = clrGold;
            else if (p->risk() == FeedingPoint::HIGH) tone = clrWarn;

            drawRoundRect(hdc, cr, sel ? RGB(0xFB, 0xE7, 0xD8) : clrCard,
                          sel ? clrAccent : RGB(0xEF, 0xDF, 0xD0), 16);

            // 上半部分内容随卡片高度下移：图标/名称垂直居中在上半区
            int topH = (cr.bottom - cr.top) * 55 / 100;   // 上半区高度
            int icoCy = cr.top + topH / 2;
            drawBadgeIcon(hdc, cr.left + 40, icoCy, 21, tone, 601 + i * 7);

            RECT nr{ cr.left + 74, icoCy - 24, cr.right - 14, icoCy + 2 };
            drawText(hdc, nr, widen(p->name()), clrText, 16, true,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            RECT lr{ cr.left + 74, icoCy + 2, cr.right - 14, icoCy + 24 };
            drawText(hdc, lr, widen(p->location()), clrTextLt, 12, false,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            // 下半部分内容锚定卡片底部
            int by = cr.bottom;
            RECT dv{ cr.left + 16, cr.top + topH + 6, cr.right - 16, cr.top + topH + 7 };
            HBRUSH db = CreateSolidBrush(RGB(0xF6, 0xEA, 0xDF));
            FillRect(hdc, &dv, db);
            DeleteObject(db);

            int pct = p->stockPercent();
            int stockTop = by - 66;
            RECT sr{ cr.left + 18, stockTop, cr.right - 58, stockTop + 20 };
            drawText(hdc, sr, L"库存 " + to_wstring(p->stockG()) + L" / " +
                     to_wstring(p->capacityG()) + L" g", clrText, 12, true,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            RECT pr{ cr.right - 54, stockTop, cr.right - 18, stockTop + 20 };
            drawText(hdc, pr, to_wstring(pct) + L"%", p->needsRefill() ? clrWarn : clrTextLt, 12, true,
                     DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

            RECT bar{ cr.left + 18, by - 42, cr.right - 18, by - 32 };
            drawRoundRect(hdc, bar, RGB(0xF0, 0xE1, 0xD4), RGB(0xF0, 0xE1, 0xD4), 5);
            int fillW = (bar.right - bar.left) * pct / 100;
            if (fillW > 3) {
                COLORREF fc = p->needsRefill() ? clrWarn : clrGold;
                RECT fb{ bar.left, bar.top, bar.left + fillW, bar.bottom };
                drawRoundRect(hdc, fb, fc, fc, 5);
            }

            wstring rt = L"低风险";
            if (p->risk() == FeedingPoint::MEDIUM) rt = L"中风险";
            else if (p->risk() == FeedingPoint::HIGH) rt = L"高风险";
            RECT rp2{ cr.left + 18, by - 26, cr.left + 82, by - 6 };
            drawRoundRect(hdc, rp2, clrCardBg, tone, 10);
            drawText(hdc, rp2, rt, tone == clrGold ? RGB(0xB2, 0x8B, 0x5C) : tone, 11, true,
                     DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            if (!p->keeper().empty()) {
                RECT kp{ cr.left + 88, by - 26, cr.left + 176, by - 6 };
                drawRoundRect(hdc, kp, clrCardBg, clrGold, 10);
                drawText(hdc, kp, L"👤 " + widen(p->keeper()), clrTextLt, 11, false,
                         DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
            RECT dr{ cr.right - 108, by - 26, cr.right - 18, by - 6 };
            drawText(hdc, dr, p->lastFeedDate().empty() ? wstring(L"未投喂") : widen(p->lastFeedDate()),
                     clrTextLt, 11, false, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }

        if (totalPts == 0) {
            RECT er{ left, top + 98, right, top + 158 };
            drawRoundRect(hdc, er, clrCard, RGB(0xEF, 0xDF, 0xD0), 16);
            drawText(hdc, er, L"还没有投喂点位，点下方「+ 新增」把爱心坐标加进来吧～",
                     clrTextLt, 14, false, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        if (totalPts > perPage) {
            RECT fr{ left, gridBottom - 20, right, gridBottom };
            drawText(hdc, fr, L"第 " + to_wstring(ptScroll_ * 3 + 1) + L" - " +
                     to_wstring(ptScroll_ * 3 + shown) + L" 个 / 共 " +
                     to_wstring(totalPts) + L" 个 · 鼠标滚轮翻页",
                     clrTextLt, 12, false, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
    }
}

// 点位卡片矩形（3 列网格；绘制与命中共用）
RECT MainWindow::pointCardRect(const RECT& rc, int shownIdx) const {
    int left  = sidebarW_ + margin_;
    int right = rc.right - margin_;
    const int cardGap = 14;
    int cardW = (right - left - cardGap * 2) / 3;
    int cardH = pointCardHeight(rc);
    int gridTop = titleBarH_ + 8 + 84 + 14;          // 总览条高 + 间距
    int col = shownIdx % 3, row = shownIdx / 3;
    RECT r;
    r.left   = left + col * (cardW + cardGap);
    r.right  = r.left + cardW;
    r.top    = gridTop + row * (cardH + cardGap);
    r.bottom = r.top + cardH;
    return r;
}

int MainWindow::pointsCardsPerPage(const RECT& rc) const {
    int gridTop = titleBarH_ + 8 + 84 + 14;
    int gridBottom = rc.bottom - toolBarH_ - statusBarH_ - 6 - 26;   // 预留翻页提示
    const int cardGap = 14, cardH = 152;
    int h = gridBottom - gridTop;
    if (h <= 0) return 0;
    return ((h + cardGap) / (cardH + cardGap)) * 3;
}

// 点位卡片高度按可视区拉伸，避免底部留白
int MainWindow::pointCardHeight(const RECT& rc) const {
    int gridTop = titleBarH_ + 8 + 84 + 14;
    int gridBottom = rc.bottom - toolBarH_ - statusBarH_ - 6 - 26;
    const int cardGap = 14;
    int rows = pointsCardsPerPage(rc) / 3;
    if (rows <= 0) return 152;
    int h = (gridBottom - gridTop - (rows - 1) * cardGap) / rows;
    return h > 152 ? h : 152;
}

// 点位页：点击卡片选中
void MainWindow::onPointsPageClick(int x, int y) {
    if (currentPage_ != PAGE_POINTS || pointsMapView_) return;
    RECT rc = contentRect();
    auto& pts = app_.points().all();
    int per = pointsCardsPerPage(rc);
    for (int shown = 0; shown < per; ++shown) {
        int i = ptScroll_ * 3 + shown;
        if (i < 0 || i >= (int)pts.size()) break;
        RECT r = pointCardRect(rc, shown);
        if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) {
            selectedPointId_ = pts[i]->id();
            setStatus(L"已选中点位：" + widen(pts[i]->name()) + L" · 可点「✎ 编辑 / ✕ 删除 / 🍚 去投喂」");
            InvalidateRect(hwnd_, nullptr, TRUE);
            return;
        }
    }
}

// 猫咪页：卡片网格（每只猫一张卡，含照片）
// 卡片矩形：2 列 × N 行（绘制与点击命中共用，保证两者一致）
RECT MainWindow::catCardRect(const RECT& rc, int idx) const {
    int contentX = sidebarW_;
    int contentY = titleBarH_;
    int cardW = (rc.right - contentX - margin_ * 3) / 2;

    int col = idx % 2;
    int row = idx / 2 - catScroll_;          // 减去滚轮翻页的行偏移
    int cardH = catCardHeight(rc);
    RECT cr;
    cr.left   = contentX + margin_ + col * (cardW + margin_);
    cr.top    = contentY + margin_ + row * (cardH + gap_);
    cr.right  = cr.left + cardW;
    cr.bottom = cr.top + cardH;
    return cr;
}

// 内容区矩形：绘制时传进来的 rc 已扣掉标题栏/工具栏/状态栏，
// 滚轮与点击命中必须用同一套坐标，否则行数/卡片高度算出来不一致
RECT MainWindow::contentRect() const {
    RECT rc; GetClientRect(hwnd_, &rc);
    rc.top = titleBarH_;
    rc.bottom -= toolBarH_ + statusBarH_;
    return rc;
}

int MainWindow::catRowsPerPage(const RECT& rc) const {
    int top = titleBarH_ + margin_;
    int bottom = rc.bottom - toolBarH_ - statusBarH_ - 6 - 22;   // 预留翻页提示
    int h = bottom - top;
    const int cardH = 130;
    if (h <= 0) return 0;
    return (h + gap_) / (cardH + gap_);
}

// 卡片高度按可视区拉伸，避免底部大片留白
int MainWindow::catCardHeight(const RECT& rc) const {
    int top = titleBarH_ + margin_;
    int bottom = rc.bottom - toolBarH_ - statusBarH_ - 6 - 22;
    int rows = catRowsPerPage(rc);
    if (rows <= 0) return 130;
    int h = (bottom - top - (rows - 1) * gap_) / rows;
    return h > 130 ? h : 130;
}

void MainWindow::drawCatsPage(HDC hdc, RECT rc) {
    auto& cats = app_.cats().all();

    int rows = catRowsPerPage(rc);
    int totalRows = ((int)cats.size() + 1) / 2;
    if (catScroll_ > totalRows - rows) catScroll_ = totalRows - rows;
    if (catScroll_ < 0) catScroll_ = 0;
    int firstIdx = catScroll_ * 2;                       // 当前屏第一张卡的序号
    int lastIdx = firstIdx + rows * 2;                   // 当前屏最后一张卡之后

    int idx = 0;
    for (const auto& c : cats) {
        int cur = idx++;                                 // 卡片序号（0 起）
        if (cur < firstIdx || cur >= lastIdx) continue;  // 不在当前屏的卡片不画
        RECT cr = catCardRect(rc, cur);

        drawRoundRect(hdc, cr, clrCard, RGB(0xEE, 0xDD, 0xCC), 12);

        // 选中态：珊瑚色粗描边
        if (c->id() == selectedCatId_) {
            HPEN pen = CreatePen(PS_SOLID, 3, clrAccent);
            HPEN oldPen = (HPEN)SelectObject(hdc, pen);
            HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
            RoundRect(hdc, cr.left - 2, cr.top - 2, cr.right + 2, cr.bottom + 2, 28, 28);
            SelectObject(hdc, oldBrush);
            SelectObject(hdc, oldPen);
            DeleteObject(pen);
        }

        // 左侧色条（按健康状态着色）
        COLORREF stateColor = clrGreen;
        if (c->health() == Cat::WEAK) stateColor = clrGold;
        else if (c->health() == Cat::INJURED || c->health() == Cat::SICK) stateColor = clrWarn;
        RECT bar = cr; bar.right = bar.left + 6;
        HBRUSH bb = CreateSolidBrush(stateColor);
        FillRect(hdc, &bar, bb);
        DeleteObject(bb);

        // 左侧照片区域（90x90 圆角，垂直居中）
        RECT photoRc;
        photoRc.left   = cr.left + 12;
        photoRc.top    = cr.top + (cr.bottom - cr.top - 90) / 2;
        photoRc.right  = photoRc.left + 90;
        photoRc.bottom = photoRc.top + 90;
        // 画照片底框
        HBRUSH pb = CreateSolidBrush(clrCardBg);
        FillRect(hdc, &photoRc, pb);
        DeleteObject(pb);
        // 绘制猫咪照片（cur 对应照片缓存）
        drawImageByIdx(hdc, cur, photoRc);

        // 昵称（粗体）
        RECT nr; nr.left = photoRc.right + 12; nr.top = photoRc.top;
        nr.right = cr.right - 15; nr.bottom = nr.top + 26;
        drawText(hdc, nr, widen(c->name()), clrText, 18, true, DT_LEFT | DT_TOP);

        // 详情
        RECT dr; dr.left = nr.left; dr.top = nr.bottom + 4;
        dr.right = cr.right - 15; dr.bottom = photoRc.bottom;
        wstring info = widen(c->furColor()) + L" · " + widen(c->gender())
                     + L" · " + widen(Cat::healthText(c->health()))
                     + L" · " + (c->sterilized() ? L"已绝育" : L"未绝育");
        if (!c->note().empty()) info += L"\n" + widen(c->note());
        drawText(hdc, dr, info, clrTextLt, 12, false, DT_LEFT | DT_TOP | DT_WORDBREAK);
    }
    if (cats.empty()) {
        RECT er; er.left = sidebarW_ + margin_; er.top = titleBarH_ + margin_;
        er.right = rc.right - margin_; er.bottom = titleBarH_ + 80;
        drawRoundRect(hdc, er, clrCardBg, clrGold, 12);
        drawText(hdc, er, L"暂无猫咪档案，点下方「+ 新增」为流浪猫建档",
                 clrTextLt, 14, false, DT_CENTER | DT_VCENTER);
    } else if (totalRows > rows) {
        RECT fr; fr.left = sidebarW_ + margin_; fr.right = rc.right - margin_;
        fr.top = rc.bottom - toolBarH_ - statusBarH_ - 24; fr.bottom = fr.top + 20;
        drawText(hdc, fr, L"第 " + to_wstring(firstIdx + 1) + L" - " +
                 to_wstring((lastIdx < (int)cats.size() ? lastIdx : (int)cats.size())) +
                 L" 只 / 共 " + to_wstring((int)cats.size()) + L" 只 · 鼠标滚轮翻页",
                 clrTextLt, 12, false, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
}

// 投喂流水页：顶部 KPI + 表头列表（行可点击选中，滚轮翻页）
void MainWindow::drawRecordsPage(HDC hdc, RECT rc) {
    const auto today = AppController::todayString();
    auto stats = app_.statistics();
    auto& recs = app_.records().all();

    int left  = sidebarW_ + margin_;
    int right = rc.right - margin_;
    int top   = titleBarH_ + 8;

    // ---------- 顶部 4 个 KPI 卡 ----------
    int todayFeeds = stats.todayRecordCount(today);
    string topVol = stats.topVolunteer();
    struct Kpi { const wchar_t* icon; COLORREF tone; wstring label; wstring value; wstring sub; };
    vector<Kpi> kpis;
    kpis.push_back({ L"🍚", clrGold, L"投喂流水", to_wstring(stats.totalRecords()) + L" 条", L"按时间倒序展示" });
    kpis.push_back({ L"🕐", clrWarn, L"今日投喂", to_wstring(todayFeeds) + L" 次", L"今天是 " + widen(today) });
    kpis.push_back({ L"🥣", clrAccentDk, L"累计克数", to_wstring(stats.totalGrams()) + L" 克", L"所有志愿者的爱心" });
    kpis.push_back({ L"💗", clrGreen, L"最活跃志愿者",
                     topVol.empty() ? L"暂无" : widen(topVol), L"投喂次数最多" });

    const int kpiH = 92, kpiGap = 14;
    int kpiW = (right - left - kpiGap * 3) / 4;
    for (int i = 0; i < (int)kpis.size(); ++i) {
        RECT cr;
        cr.left  = left + i * (kpiW + kpiGap);
        cr.right = cr.left + kpiW;
        cr.top   = top;
        cr.bottom = top + kpiH;
        drawRoundRect(hdc, cr, clrCard, RGB(0xEF, 0xDF, 0xD0), 14);

        // 图标圆底 + 随机小猫图案（垂直居中，文字整体右移避免压到图案）
        drawBadgeIcon(hdc, cr.left + 36, cr.top + kpiH / 2, 17, kpis[i].tone, 101 + i * 7);

        RECT lr{ cr.left + 62, cr.top + 12, cr.right - 12, cr.top + 36 };
        drawText(hdc, lr, kpis[i].label, clrTextLt, 14, true,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        RECT vr{ cr.left + 62, cr.top + 34, cr.right - 12, cr.top + 66 };
        drawText(hdc, vr, kpis[i].value, clrText, 22, true,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        RECT sr{ cr.left + 62, cr.top + 66, cr.right - 14, cr.top + kpiH - 6 };
        drawText(hdc, sr, kpis[i].sub, clrTextLt, 12, false,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    // ---------- 主卡：表头 + 流水行 ----------
    int mainTop = top + kpiH + 16;
    RECT mainRc{ left, mainTop, right, rc.bottom - 10 };
    drawRoundRect(hdc, mainRc, clrCard, RGB(0xEF, 0xDF, 0xD0), 14);

    RECT hd{ mainRc.left + 22, mainRc.top + 16, mainRc.right - 110, mainRc.top + 44 };
    drawText(hdc, hd, L"🍚 投喂流水", clrText, 17, true,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT badge{ mainRc.right - 102, mainRc.top + 17, mainRc.right - 16, mainRc.top + 43 };
    drawRoundRect(hdc, badge, clrCardBg, clrGold, 13);
    drawText(hdc, badge, L"共 " + to_wstring(recs.size()) + L" 条", clrTextLt, 13, false,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // 列坐标（相对主卡）
    int c1 = mainRc.left + 24;    // 时间
    int c2 = mainRc.left + 214;   // 点位
    int c3 = mainRc.left + 414;   // 志愿者
    int c4 = mainRc.left + 564;   // 克数
    int c5 = mainRc.left + 664;   // 见到猫咪

    // 表头条
    RECT th{ mainRc.left + 16, mainRc.top + 52, mainRc.right - 16, mainRc.top + 88 };
    drawRoundRect(hdc, th, clrCardBg, RGB(0xF2, 0xE2, 0xD4), 10);
    int thTop = th.top + 4, thBottom = th.bottom - 4;
    drawText(hdc, RECT{ c1, thTop, c2 - 10, thBottom }, L"投喂时间", clrTextLt, 13, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawText(hdc, RECT{ c2, thTop, c3 - 10, thBottom }, L"投喂点位", clrTextLt, 13, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawText(hdc, RECT{ c3, thTop, c4 - 10, thBottom }, L"志愿者", clrTextLt, 13, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawText(hdc, RECT{ c4, thTop, c5 - 10, thBottom }, L"克数", clrTextLt, 13, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawText(hdc, RECT{ c5, thTop, mainRc.right - 24, thBottom }, L"见到猫咪", clrTextLt, 13, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // 行（按时间倒序 → 数据倒序显示）
    int rows = recordsRowsPerPage(rc);
    int total = (int)recs.size();
    if (recScroll_ > total - rows) recScroll_ = total - rows;
    if (recScroll_ < 0) recScroll_ = 0;

    int shown = 0;
    for (int k = recScroll_; k < total && shown < rows; ++k, ++shown) {
        int idx = total - 1 - k;                // 倒序取
        auto& r = recs[idx];
        RECT row = recordRowRect(rc, shown);
        bool sel = (r->id() == selectedRecordId_);

        if (sel) {
            RECT sr2{ row.left, row.top + 2, row.right, row.bottom - 2 };
            drawRoundRect(hdc, sr2, RGB(0xFB, 0xE7, 0xD8), clrGold, 10);
            RECT acc{ sr2.left + 3, sr2.top + 10, sr2.left + 7, sr2.bottom - 10 };
            HBRUSH ab = CreateSolidBrush(clrWarn);
            FillRect(hdc, &acc, ab);
            DeleteObject(ab);
        }
        // 行分隔线
        if (!sel) {
            RECT ln{ row.left + 8, row.bottom - 1, row.right - 8, row.bottom };
            HBRUSH lb = CreateSolidBrush(RGB(0xF6, 0xEA, 0xDF));
            FillRect(hdc, &ln, lb);
            DeleteObject(lb);
        }

        int mid = (row.top + row.bottom) / 2;
        drawText(hdc, RECT{ c1, row.top, c2 - 10, row.bottom }, widen(r->dateTime()),
                 clrTextLt, 13, false, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        drawText(hdc, RECT{ c2, row.top, c3 - 10, row.bottom }, widen(r->pointName()),
                 clrText, 14, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        drawText(hdc, RECT{ c3, row.top, c4 - 10, row.bottom }, widen(r->volunteer()),
                 clrText, 13, false, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // 克数胶囊
        RECT gp{ c4, mid - 12, c4 + 92, mid + 12 };
        drawRoundRect(hdc, gp, clrCardBg, clrGold, 11);
        drawText(hdc, gp, to_wstring(r->grams()) + L" g", RGB(0xB2, 0x8B, 0x5C), 12, true,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        wstring catTxt = r->catRef().empty() ? wstring(L"—") : (L"🐱 " + widen(r->catRef()));
        drawText(hdc, RECT{ c5, row.top, mainRc.right - 24, row.bottom }, catTxt,
                 clrTextLt, 13, false, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    // 空状态 / 底部提示
    if (total == 0) {
        RECT er{ mainRc.left + 24, mainRc.top + 110, mainRc.right - 24, mainRc.top + 150 };
        drawText(hdc, er, L"还没有投喂记录，去「投喂点位」喂一喂毛孩子吧～", clrTextLt, 14, false,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    } else if (total > rows) {
        RECT fr{ mainRc.left + 24, mainRc.bottom - 34, mainRc.right - 24, mainRc.bottom - 12 };
        drawText(hdc, fr,
                 L"第 " + to_wstring(recScroll_ + 1) + L" - " + to_wstring(recScroll_ + shown) +
                 L" 条 / 共 " + to_wstring(total) + L" 条 · 鼠标滚轮翻页 · 点击行选中后点「✕ 删除」",
                 clrTextLt, 12, false, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

// 流水行矩形（绘制与命中共用）
RECT MainWindow::recordRowRect(const RECT& rc, int shownIdx) const {
    int left  = sidebarW_ + margin_;
    int right = rc.right - margin_;
    int rowsTop = titleBarH_ + 8 + 92 + 16 + 88;   // KPI 高 + 间距 + 表头
    RECT r;
    r.left  = left + 16;
    r.right = right - 16;
    r.top   = rowsTop + shownIdx * 56;
    r.bottom = r.top + 56;
    return r;
}

int MainWindow::recordsRowsPerPage(const RECT& rc) const {
    int rowsTop = titleBarH_ + 8 + 92 + 16 + 88;
    int rowsBottom = rc.bottom - 10 - 40;          // 预留底部提示条
    int h = rowsBottom - rowsTop;
    return h > 0 ? h / 56 : 0;
}

// 投喂流水页：点击行选中
void MainWindow::onRecordsPageClick(int x, int y) {
    if (currentPage_ != PAGE_RECORDS) return;
    RECT rc = contentRect();
    auto& recs = app_.records().all();
    int total = (int)recs.size();
    int rows = recordsRowsPerPage(rc);
    for (int shown = 0; shown < rows; ++shown) {
        int k = recScroll_ + shown;
        if (k >= total) break;
        RECT row = recordRowRect(rc, shown);
        if (x >= row.left && x < row.right && y >= row.top && y < row.bottom) {
            auto& r = recs[total - 1 - k];
            selectedRecordId_ = r->id();
            setStatus(L"已选中流水：" + widen(r->pointName()) + L" · " + widen(r->dateTime())
                      + L" · 可点「✕ 删除」");
            InvalidateRect(hwnd_, nullptr, TRUE);
            return;
        }
    }
}

// 提醒中心：顶部 KPI 统计 + 左侧提醒清单 + 右侧救助小贴士
void MainWindow::drawAlertsPage(HDC hdc, RECT rc) {
    const auto today = AppController::todayString();
    auto notes = app_.notifications().generate(today);
    auto stats = app_.statistics();

    int left  = sidebarW_ + margin_;
    int right = rc.right - margin_;
    int top   = titleBarH_ + 8;

    // 分类统计
    int refill = 0, patrol = 0;
    for (const auto& n : notes) {
        if (n.find("💧") != string::npos)      ++refill;
        else if (n.find("⏰") != string::npos) ++patrol;
    }
    int needCare = 0;
    for (const auto& c : app_.cats().all())
        if (c->health() != Cat::HEALTHY) ++needCare;
    int todayFeeds = stats.todayRecordCount(today);

    // ---------- 顶部 4 个 KPI 卡 ----------
    struct Kpi { const wchar_t* icon; COLORREF tone; wstring label; wstring value; wstring sub; };
    vector<Kpi> kpis;
    kpis.push_back({ L"💧", clrGold, L"需补粮", to_wstring(refill) + L" 个", L"库存低于 20% 的点位" });
    kpis.push_back({ L"⏰", clrWarn, L"需巡点", to_wstring(patrol) + L" 个", L"超期未投喂的点位" });
    kpis.push_back({ L"🍚", clrAccentDk, L"今日投喂", to_wstring(todayFeeds) + L" 次",
                     L"累计 " + to_wstring(stats.totalGrams()) + L" 克" });
    kpis.push_back({ L"🐾", clrGreen, L"在册猫咪", to_wstring(stats.totalCats()) + L" 只",
                     L"已绝育 " + to_wstring(stats.sterilizedCats()) + L" 只" });

    const int kpiH = 96, kpiGap = 14;
    int kpiW = (right - left - kpiGap * 3) / 4;
    for (int i = 0; i < (int)kpis.size(); ++i) {
        RECT cr;
        cr.left  = left + i * (kpiW + kpiGap);
        cr.right = cr.left + kpiW;
        cr.top   = top;
        cr.bottom = top + kpiH;
        drawRoundRect(hdc, cr, clrCard, RGB(0xEF, 0xDF, 0xD0), 14);

        // 图标圆底 + 随机小猫图案（垂直居中，文字整体右移避免压到图案）
        drawBadgeIcon(hdc, cr.left + 38, cr.top + kpiH / 2, 18, kpis[i].tone, 211 + i * 13);

        RECT lr{ cr.left + 68, cr.top + 14, cr.right - 12, cr.top + 40 };
        drawText(hdc, lr, kpis[i].label, clrTextLt, 15, true,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        RECT vr{ cr.left + 68, cr.top + 38, cr.right - 12, cr.top + 72 };
        drawText(hdc, vr, kpis[i].value, clrText, 24, true,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        RECT sr{ cr.left + 68, cr.top + 70, cr.right - 14, cr.top + kpiH - 6 };
        drawText(hdc, sr, kpis[i].sub, clrTextLt, 12, false,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    // ---------- 下方两栏 ----------
    int mainTop = top + kpiH + 16;
    int mainBottom = rc.bottom - 10;
    int leftW = (right - left) * 62 / 100;

    RECT lp{ left, mainTop, left + leftW, mainBottom };
    RECT rp{ left + leftW + 16, mainTop, right, mainBottom };
    drawRoundRect(hdc, lp, clrCard, RGB(0xEF, 0xDF, 0xD0), 14);
    drawRoundRect(hdc, rp, clrCardBg, clrGold, 14);

    // ---- 左侧：提醒清单 ----
    RECT lh{ lp.left + 22, lp.top + 16, lp.right - 112, lp.top + 44 };
    drawText(hdc, lh, L"🔔 提醒清单", clrText, 17, true,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT badge{ lp.right - 104, lp.top + 17, lp.right - 16, lp.top + 43 };
    drawRoundRect(hdc, badge, clrCardBg, clrGold, 13);
    drawText(hdc, badge, L"共 " + to_wstring(notes.size()) + L" 条", clrTextLt, 13, false,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    int rowTop = lp.top + 52;
    const int rowH = 64;
    int shown = 0;
    for (size_t i = 0; i < notes.size(); ++i) {
        if (rowTop + rowH > lp.bottom - 10) break;

        wstring msg = widen(notes[i]);

        // 去掉开头的 emoji，只留正文
        wstring body = msg;
        if (body.size() > 1 && body[0] >= 0xD800 && body[0] <= 0xDBFF) body.erase(0, 2);
        while (!body.empty() && body[0] == L' ') body.erase(0, 1);

        // 拆点位名作标题
        wstring title = L"系统提醒";
        size_t qa = body.find(L"「"), qb = body.find(L"」");
        if (qa != wstring::npos && qb != wstring::npos && qb > qa) {
            title = body.substr(qa + 1, qb - qa - 1);
            body = body.substr(qb + 1);
            while (!body.empty() && (body[0] == L'，' || body[0] == L' ')) body.erase(0, 1);
        }

        COLORREF tagClr = clrGreen; wstring tag = L"一切正常";
        if (msg.find(L"💧") != wstring::npos)      { tagClr = clrGold; tag = L"需补粮"; }
        else if (msg.find(L"⏰") != wstring::npos) { tagClr = clrWarn; tag = L"需巡点"; }

        // 分隔线
        RECT ln{ lp.left + 20, rowTop + rowH - 1, lp.right - 20, rowTop + rowH };
        HBRUSH lb = CreateSolidBrush(RGB(0xF3, 0xE5, 0xD9));
        FillRect(hdc, &ln, lb);
        DeleteObject(lb);

        // 图标圆底 + 随机小猫图案
        int cx = lp.left + 48, cy = rowTop + rowH / 2;
        drawBadgeIcon(hdc, cx, cy, 18, tagClr, 307 + (int)i * 17);

        // 点位名 + 描述
        RECT nr{ cx + 32, rowTop + 11, lp.right - 118, rowTop + 33 };
        drawText(hdc, nr, title, clrText, 15, true,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        RECT mr{ cx + 32, rowTop + 33, lp.right - 118, rowTop + 56 };
        drawText(hdc, mr, body, clrTextLt, 13, false,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // 分类胶囊
        COLORREF tagTxt = (tagClr == clrGold) ? RGB(0xB2, 0x8B, 0x5C) : tagClr;
        RECT pill{ lp.right - 108, rowTop + 19, lp.right - 20, rowTop + 43 };
        drawRoundRect(hdc, pill, clrCardBg, tagClr, 12);
        drawText(hdc, pill, tag, tagTxt, 12, true, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        rowTop += rowH;
        ++shown;
    }
    if (shown < (int)notes.size()) {
        RECT fr{ lp.left + 22, rowTop, lp.right - 20, rowTop + 22 };
        drawText(hdc, fr, L"… 还有 " + to_wstring(notes.size() - shown) + L" 条提醒未显示",
                 clrTextLt, 12, false, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        rowTop += 24;
    }

    // ---- 左侧下：最近投喂动态 ----
    if (rowTop + 104 < lp.bottom) {
        rowTop += 8;
        RECT sh{ lp.left + 22, rowTop, lp.right - 20, rowTop + 26 };
        drawText(hdc, sh, L"🍚 最近投喂动态", clrText, 15, true,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        rowTop += 30;

        const auto& recs = app_.records().all();
        int cnt = 0;
        for (int i = (int)recs.size() - 1; i >= 0 && cnt < 3; --i) {
            if (rowTop + 40 > lp.bottom - 12) break;
            RECT dr{ lp.left + 30, rowTop, lp.right - 190, rowTop + 24 };
            drawText(hdc, dr, L"✅ " + widen(recs[i]->pointName()) + L" · " + widen(recs[i]->volunteer()),
                     clrText, 13, false, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            RECT tr2{ lp.right - 200, rowTop, lp.right - 24, rowTop + 24 };
            drawText(hdc, tr2, widen(recs[i]->dateTime()) + L" · " + to_wstring(recs[i]->grams()) + L"g",
                     clrTextLt, 12, false, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            rowTop += 28;
            ++cnt;
        }
        if (cnt == 0) {
            RECT er{ lp.left + 30, rowTop, lp.right - 24, rowTop + 24 };
            drawText(hdc, er, L"还没有投喂记录，快去喂一喂毛孩子吧～", clrTextLt, 13, false,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
    }

    // ---- 右侧：救助小贴士 ----
    int rl = rp.left + 22, rr = rp.right - 20;
    int ry = rp.top + 16;

    // 猫咪装饰图
    if (!decoImgs_.empty() && decoImgs_[0]) {
        RECT dr{ rp.right - 100, rp.top + 10, rp.right - 20, rp.top + 92 };
        drawBitmapScaled(hdc, decoImgs_[0], dr);
    }
    RECT rht{ rl, ry, rr - 100, ry + 28 };
    drawText(hdc, rht, L"🐱 救助小贴士", clrText, 17, true,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT rst{ rl, ry + 28, rr - 96, ry + 50 };
    drawText(hdc, rst, L"照顾好毛孩子的每一天", clrTextLt, 12, false,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    ry += 84;

    struct Tip { const wchar_t* icon; wstring name; wstring state; COLORREF tone; };
    vector<Tip> tips;
    tips.push_back({ L"💧", L"定点补粮",
                     refill > 0 ? to_wstring(refill) + L" 个待补" : L"全部充足",
                     refill > 0 ? clrGold : clrGreen });
    tips.push_back({ L"🕐", L"日常巡点",
                     patrol > 0 ? to_wstring(patrol) + L" 个超期" : L"按时巡检",
                     patrol > 0 ? clrWarn : clrGreen });
    tips.push_back({ L"🐾", L"猫咪健康",
                     needCare > 0 ? to_wstring(needCare) + L" 只需关注" : L"状态良好",
                     needCare > 0 ? clrWarn : clrGreen });

    for (size_t i = 0; i < tips.size(); ++i) {
        if (ry + 50 > rp.bottom - 150) break;
        int cx = rl + 16, cy = ry + 21;
        drawBadgeIcon(hdc, cx, cy, 15, tips[i].tone, 409 + (int)i * 19);

        RECT nr{ rl + 42, ry + 8, rr - 98, ry + 34 };
        drawText(hdc, nr, tips[i].name, clrText, 14, true,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        RECT pr{ rr - 94, ry + 9, rr, ry + 33 };
        drawRoundRect(hdc, pr, clrCard, tips[i].tone, 12);
        drawText(hdc, pr, tips[i].state, tips[i].tone, 12, true,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        ry += 48;
    }

    // 今日投喂覆盖进度
    if (ry + 90 < rp.bottom) {
        ry += 4;
        RECT dl{ rl, ry, rr, ry + 1 };
        HBRUSH db = CreateSolidBrush(RGB(0xEC, 0xD9, 0xC8));
        FillRect(hdc, &dl, db);
        DeleteObject(db);
        ry += 14;

        RECT ph{ rl, ry, rr, ry + 24 };
        drawText(hdc, ph, L"今日投喂覆盖", clrText, 14, true,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        drawText(hdc, ph, to_wstring(todayFeeds) + L" / " + to_wstring(stats.totalPoints()) + L" 个点位",
                 clrTextLt, 12, false, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        ry += 28;

        int totalP = stats.totalPoints() > 0 ? stats.totalPoints() : 1;
        int ratio = todayFeeds >= totalP ? 100 : todayFeeds * 100 / totalP;
        RECT pbg{ rl, ry, rr, ry + 12 };
        drawRoundRect(hdc, pbg, RGB(0xF7, 0xE9, 0xDD), RGB(0xF0, 0xDE, 0xCE), 6);
        if (ratio > 0) {
            RECT pfg{ rl, ry, rl + (rr - rl) * ratio / 100, ry + 12 };
            drawRoundRect(hdc, pfg, clrGold, clrGold, 6);
        }
        ry += 26;
    }

    // 底部温馨提示
    RECT tip{ rl, rp.bottom - 88, rr, rp.bottom - 18 };
    drawRoundRect(hdc, tip, clrCard, clrGold, 12);
    RECT tt{ tip.left + 16, tip.top + 12, tip.right - 14, tip.bottom - 10 };
    drawText(hdc, tt, L"🐱 投喂完记得去「投喂记录」打卡，\n让每一次投喂都有迹可循～",
             clrTextLt, 13, false, DT_LEFT | DT_TOP | DT_WORDBREAK);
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
    // 猫咪档案页 / 投喂流水页 / 投喂点位页都是自绘，选中状态单独记录
    if (currentPage_ == PAGE_CATS) return selectedCatId_;
    if (currentPage_ == PAGE_RECORDS) return selectedRecordId_;
    if (currentPage_ == PAGE_POINTS) return selectedPointId_;

    int sel = (int)SendMessageW(listBox_, LB_GETCURSEL, 0, 0);
    if (sel == LB_ERR) return -1;
    wstring buf; buf.resize(256);
    SendMessageW(listBox_, LB_GETTEXT, sel, (LPARAM)&buf[0]);
    size_t dot = buf.find(L'.');
    if (dot == wstring::npos) return -1;
    try { return stoi(buf.substr(0, dot)); } catch (...) { return -1; }
}

// 猫咪档案页：点击卡片命中选中
void MainWindow::onCatsPageClick(int x, int y) {
    if (currentPage_ != PAGE_CATS) return;
    RECT rc = contentRect();
    auto& cats = app_.cats().all();
    int rows = catRowsPerPage(rc);
    for (int i = catScroll_ * 2; i < (int)cats.size() && i < (catScroll_ + rows) * 2; ++i) {
        RECT cr = catCardRect(rc, i);
        if (x >= cr.left && x < cr.right && y >= cr.top && y < cr.bottom) {
            selectedCatId_ = cats[i]->id();
            setStatus(L"已选中猫咪：" + widen(cats[i]->name()) + L" · 可点「✎ 编辑」或「✕ 删除」");
            InvalidateRect(hwnd_, nullptr, TRUE);
            return;
        }
    }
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
                hoverPid_ = -1;
                // 两个页面都是自绘，列表控件始终隐藏，避免盖住绘制内容
                ShowWindow(listBox_, SW_HIDE);
                ShowWindow(detailBox_, SW_HIDE);
                // 切换按钮文字
                SetWindowTextW(actionBtns_[4], pointsMapView_ ? L"📍 切文字版" : L"🗺 切地图版");
                setStatus(pointsMapView_ ? L"🗺 地图视图：红点为投喂点位" : L"📋 文字视图：点卡片选中点位");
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
        const wchar_t* tip = (currentPage_ == PAGE_CATS)
            ? L"请先点击一张猫咪卡片选中猫咪" : L"请先在列表中选择一项";
        MessageBoxW(hwnd_, tip, L"提示", MB_OK | MB_ICONINFORMATION);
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
        const wchar_t* tip = (currentPage_ == PAGE_CATS)
            ? L"请先点击一张猫咪卡片选中猫咪" : L"请先在列表中选择一项";
        MessageBoxW(hwnd_, tip, L"提示", MB_OK | MB_ICONINFORMATION);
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
        if (currentPage_ == PAGE_CATS) selectedCatId_ = -1;   // 选中项已被删除
        if (currentPage_ == PAGE_RECORDS) selectedRecordId_ = -1;
        if (currentPage_ == PAGE_POINTS) selectedPointId_ = -1;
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
            // 新增后自动选中新猫咪，并把列表滚到最后一屏，否则新档案可能在下面看不到
            if (!app_.cats().all().empty()) selectedCatId_ = app_.cats().all().back()->id();
            RECT crc = contentRect();
            int rows = catRowsPerPage(crc);
            int totalRows = ((int)app_.cats().size() + 1) / 2;
            catScroll_ = totalRows - rows;
            if (catScroll_ < 0) catScroll_ = 0;
            refreshPage();
            setStatus(L"✅ 猫咪档案已添加并保存（已翻到新档案所在页）");
        } catch (const AppException& ex) {
            MessageBoxW(hwnd_, widen(ex.what()).c_str(), L"添加失败", MB_OK | MB_ICONERROR);
        }
    } else {
        try {
            auto c = app_.cats().get(catId);
            // 编辑：所有字段带出当前值，直接改后保存
            vector<FieldDef> fields = {
                {L"猫咪昵称", widen(c->name())},
                {L"毛色特征", widen(c->furColor())},
                {L"性别", widen(c->gender()), true, {L"公", L"母", L"未知"}},
                {L"健康状态", widen(Cat::healthText(c->health())), true, {L"健康", L"体弱", L"受伤", L"生病"}},
                {L"是否绝育", c->sterilized() ? L"是" : L"否", true, {L"否", L"是"}},
                {L"发现地点", widen(c->foundPlace())},
                {L"负责志愿者", widen(c->volunteer())},
                {L"备注", widen(c->note())}
            };
            auto r = modalInput(hInst_, hwnd_, fields, L"编辑猫咪档案");
            if (r.empty()) { setStatus(L"已取消编辑"); return; }
            if (r[0].empty()) {
                MessageBoxW(hwnd_, L"猫咪昵称不能为空", L"输入错误", MB_OK | MB_ICONWARNING);
                return;
            }
            int health = 0;
            if (r[3] == L"体弱") health = 1;
            else if (r[3] == L"受伤") health = 2;
            else if (r[3] == L"生病") health = 3;
            c->setName(narrow(r[0]));
            c->setFurColor(narrow(r[1]));
            c->setGender(narrow(r[2]));
            c->setHealth((Cat::HealthStatus)health);
            c->setSterilized(r[4] == L"是");
            c->setFoundPlace(narrow(r[5]));
            c->setVolunteer(narrow(r[6]));
            c->setNote(narrow(r[7]));
            app_.save();
            refreshPage();
            setStatus(L"✅ 猫咪档案已更新并保存");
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
// 整窗绘制：背景 + 侧边栏 + 标题栏 + 内容区
// 统一画到内存 DC（双缓冲），一次贴屏，避免选中卡片时闪烁
// ------------------------------------------------------------
void MainWindow::paintAll(HDC hdc) {
    RECT rc; GetClientRect(hwnd_, &rc);

    // 主背景（奶油色）
    HBRUSH bg = CreateSolidBrush(clrBg);
    FillRect(hdc, &rc, bg);
    DeleteObject(bg);
    // 侧边栏
    RECT side = rc; side.right = sidebarW_;
    HBRUSH sb = CreateSolidBrush(clrSidebar);
    FillRect(hdc, &side, sb);
    DeleteObject(sb);
    // Logo 区（侧边栏顶部 60px）
    RECT logo = side; logo.bottom = logo.top + 60;
    HBRUSH lb = CreateSolidBrush(clrAccentDk);
    FillRect(hdc, &logo, lb);
    DeleteObject(lb);
    // Logo 文字
    SetTextColor(hdc, RGB(0xFF,0xFF,0xFF));
    SetBkMode(hdc, TRANSPARENT);
    HFONT hLogo = CreateFontW(18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    HFONT oldLogo = (HFONT)SelectObject(hdc, hLogo);
    DrawTextW(hdc, L"🐾 喵星救助站", -1, &logo, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldLogo);
    DeleteObject(hLogo);

    // 顶部标题栏
    RECT titleRc;
    titleRc.left = sidebarW_;
    titleRc.top = 0;
    titleRc.right = rc.right;
    titleRc.bottom = titleBarH_;
    HBRUSH tb = CreateSolidBrush(clrCard);
    FillRect(hdc, &titleRc, tb);
    DeleteObject(tb);

    // 标题文字
    RECT tr = titleRc; tr.left += margin_; tr.top += 8;
    drawText(hdc, tr, pageTitle(currentPage_), clrText, 24, true, DT_LEFT | DT_TOP);
    RECT sr = tr; sr.top += 34;
    drawText(hdc, sr, pageSubtitle(currentPage_), clrTextLt, 12, false, DT_LEFT | DT_TOP);

    // 内容区
    RECT content = titleRc;
    content.top = titleBarH_;
    content.bottom = rc.bottom - toolBarH_ - statusBarH_;
    drawPageContent(hdc, content);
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
        case WM_MOUSEMOVE: {
            // 地图版：鼠标移到点位圆点上就显示该点位的信息
            if (self) {
                int mx = (int)(short)LOWORD(lp), my = (int)(short)HIWORD(lp);
                TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
                TrackMouseEvent(&tme);
                self->onPointsMapHover(mx, my);
            }
            break;
        }
        case WM_MOUSELEAVE: {
            if (self && self->hoverPid_ != -1) {
                self->hoverPid_ = -1;
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            // 猫咪档案 / 投喂流水 / 投喂点位页都是自绘的，需要自己做点击命中
            if (self) {
                int mx = (int)(short)LOWORD(lp), my = (int)(short)HIWORD(lp);
                self->onCatsPageClick(mx, my);
                self->onRecordsPageClick(mx, my);
                self->onPointsPageClick(mx, my);
            }
            return 0;
        }
        case WM_MOUSEWHEEL: {
            // 投喂流水页：滚轮翻页
            if (self && self->currentPage_ == PAGE_RECORDS) {
                RECT rc = self->contentRect();
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                int total = (int)self->app_.records().size();
                int rows = self->recordsRowsPerPage(rc);
                int maxScroll = total - rows; if (maxScroll < 0) maxScroll = 0;
                self->recScroll_ += (delta < 0 ? 1 : -1);
                if (self->recScroll_ > maxScroll) self->recScroll_ = maxScroll;
                if (self->recScroll_ < 0) self->recScroll_ = 0;
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            // 猫咪档案页：滚轮按行翻页（2 列卡片）
            if (self && self->currentPage_ == PAGE_CATS) {
                RECT rc = self->contentRect();
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                int totalRows = ((int)self->app_.cats().size() + 1) / 2;
                int rows = self->catRowsPerPage(rc);
                int maxScroll = totalRows - rows; if (maxScroll < 0) maxScroll = 0;
                self->catScroll_ += (delta < 0 ? 1 : -1);
                if (self->catScroll_ > maxScroll) self->catScroll_ = maxScroll;
                if (self->catScroll_ < 0) self->catScroll_ = 0;
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            // 投喂点位页（文字版）：滚轮翻页
            if (self && self->currentPage_ == PAGE_POINTS && !self->pointsMapView_) {
                RECT rc = self->contentRect();
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                int totalRows = ((int)self->app_.points().size() + 2) / 3;
                int rows = self->pointsCardsPerPage(rc) / 3;
                int maxScroll = totalRows - rows; if (maxScroll < 0) maxScroll = 0;
                self->ptScroll_ += (delta < 0 ? 1 : -1);
                if (self->ptScroll_ > maxScroll) self->ptScroll_ = maxScroll;
                if (self->ptScroll_ < 0) self->ptScroll_ = 0;
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;
        }
        case WM_ERASEBKGND: {
            // 背景全部由 WM_PAINT 的双缓冲一次画完，这里不擦除，避免闪烁
            return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            if (self) {
                RECT rc; GetClientRect(hwnd, &rc);

                // 双缓冲：先画到内存位图，再整幅贴到屏幕
                HDC memDC = CreateCompatibleDC(hdc);
                HBITMAP memBmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
                HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

                self->paintAll(memDC);

                BitBlt(hdc, 0, 0, rc.right, rc.bottom, memDC, 0, 0, SRCCOPY);

                SelectObject(memDC, oldBmp);
                DeleteObject(memBmp);
                DeleteDC(memDC);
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
                self->onActionClicked(id);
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

    // 5. 小图标（从「图标1」裁剪抠图后的小猫图案，共 39 个可用）
    for (int i = 1; i <= 39; ++i) {
        wchar_t buf[64];
        swprintf_s(buf, L"data/图片/图标/切图/icon_%02d.png", i);
        Gdiplus::Bitmap* b = loadBmp(buf);
        if (b) iconImgs_.push_back(b);
    }

    // 6. 校园地图（2张）
    campusMap_  = loadBmp(L"data/图片/地图/74c6a9f56c3685d46bdee688f240956d.jpg");
    campusMap2_ = loadBmp(L"data/图片/地图/b3f396f44f832ccfca8c7a7e58c4e4a2.jpg");

    imagesLoaded_ = true;
    return true;
}

void MainWindow::drawBadgeIcon(HDC hdc, int cx, int cy, int r, COLORREF tone, int seed) {
    HBRUSH ib = CreateSolidBrush(clrCardBg);
    HPEN ip = CreatePen(PS_SOLID, 1, tone);
    HGDIOBJ ob = SelectObject(hdc, ib), op = SelectObject(hdc, ip);
    Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(hdc, ob); SelectObject(hdc, op);
    DeleteObject(ib); DeleteObject(ip);

    if (iconImgs_.empty()) return;
    unsigned h = (unsigned)seed * 2654435761u;          // 伪随机：同一位置图案固定，不随重绘变化
    int fileNo = (int)(h % iconImgs_.size()) + 1;       // 对应 icon_XX.png 序号
    // 个别组合图案（气泡/心+爪/小灰脸）视觉重心偏，替换成等效未使用的单个猫脸图案
    static const int kSwap[][2] = { {5, 31}, {10, 34}, {35, 23} };
    for (auto& sw : kSwap) {
        if (fileNo == sw[0]) { fileNo = sw[1]; break; }
    }
    Gdiplus::Bitmap* b = iconImgs_[fileNo - 1];
    int s = r * 3 / 2;                                  // 图案直径约为圆的 75%，完整落在圆内
    RECT ir{ cx - s / 2, cy - s / 2, cx - s / 2 + s, cy - s / 2 + s };
    drawBitmapScaled(hdc, b, ir);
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
