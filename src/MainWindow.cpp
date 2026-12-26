#include "MainWindow.h"
#include "CsvStore.h"
#include <commctrl.h>
#include <shellapi.h>
#include <string>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <ctime>
#include <math.h>
#include <mmsystem.h>

#pragma comment(lib, "msimg32.lib")   // GradientFill / AlphaBlend
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "winmm.lib")     // MCI：背景音乐循环播放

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
    // 先关掉背景音乐，再销毁窗口
    mciSendStringW(L"stop bgm", nullptr, 0, nullptr);
    mciSendStringW(L"close bgm", nullptr, 0, nullptr);
    if (hwnd_) DestroyWindow(hwnd_);
}

// 背景音乐：用 MCI 打开 data/bgm.mp3，repeat 参数实现无限循环
void MainWindow::startBgm() {
    mciSendStringW(L"close bgm", nullptr, 0, nullptr);
    MCIERROR err = mciSendStringW(L"open \"data/bgm.mp3\" type mpegvideo alias bgm",
                                  nullptr, 0, nullptr);
    if (err != 0) {
        // 兜底：按 exe 所在目录找一遍（从 bin 目录直接双击运行时也能响）
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        wstring p = exePath;
        size_t pos = p.find_last_of(L"\\/");
        if (pos != wstring::npos) {
            wstring cmd = L"open \"" + p.substr(0, pos) + L"/../data/bgm.mp3\" type mpegvideo alias bgm";
            err = mciSendStringW(cmd.c_str(), nullptr, 0, nullptr);
        }
    }
    if (err == 0) mciSendStringW(L"play bgm repeat", nullptr, 0, nullptr);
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

    // 按系统 DPI 放大初始窗口：高分屏（4K / 缩放 125%~200%）下界面不会变小，
    // 而且是真实像素渲染（非系统位图拉伸），文字与线条才清晰
    int dpi = 96;
    HDC screenDc = GetDC(nullptr);
    if (screenDc) { dpi = GetDeviceCaps(screenDc, LOGPIXELSX); ReleaseDC(nullptr, screenDc); }
    if (dpi < 96) dpi = 96;
    int W = MulDiv(1200, dpi, 96), H = MulDiv(800, dpi, 96);
    int scrW = GetSystemMetrics(SM_CXSCREEN), scrH = GetSystemMetrics(SM_CYSCREEN);
    if (W > scrW - 40) W = scrW - 40;
    if (H > scrH - 60) H = scrH - 60;
    int x = (scrW - W) / 2;
    int y = (scrH - H) / 2;

    hwnd_ = CreateWindowExW(0, cls,
        L"流浪猫投喂点位记录系统 · Stray Cat Feeding Hub",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        x, y, W, H,
        nullptr, nullptr, hInst_, this);
    if (!hwnd_) return false;

    buildUI();
    loadImages();   // 加载猫咪照片与装饰图
    setUIEnabled(false);   // 封面期间先藏起操作按钮，进入系统后再显示
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
    return true;
}

// 关键词输入框的占位提示：控件自带的 cue banner 在获得焦点后会消失，
// 这里直接在输入框内部自绘，保证空内容时永远显示浅色提示，且与输入文字同基线
static const wchar_t* kKeywordPlaceholder = L"关键词：点位/志愿者/猫咪";

static LRESULT CALLBACK keywordEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                        UINT_PTR, DWORD_PTR) {
    LRESULT r = DefSubclassProc(hwnd, msg, wp, lp);
    if (msg == WM_PAINT) {
        if (GetWindowTextLengthW(hwnd) == 0) {
            HDC hdc = GetDC(hwnd);
            HFONT hf = (HFONT)SendMessageW(hwnd, WM_GETFONT, 0, 0);
            HGDIOBJ oldFont = hf ? SelectObject(hdc, hf) : nullptr;
            RECT rc{};
            GetClientRect(hwnd, &rc);
            rc.left += 2;   // 与原生文本起点一致，避免挡住光标
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(0x9C, 0x86, 0x77));
            DrawTextW(hdc, kKeywordPlaceholder, -1, &rc,
                      DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
            if (oldFont) SelectObject(hdc, oldFont);
            ReleaseDC(hwnd, hdc);
        }
    } else if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        InvalidateRect(hwnd, nullptr, TRUE);
    }
    return r;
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
        L"🍚 去投喂", L"🗺 切地图版", L"ℹ 关于", L"🧹 清空", L"↺ 恢复"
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

    // 投喂流水页的关键词搜索框（去掉边框，融进自绘胶囊底）
    recSearchEdit_ = CreateWindowExW(0, L"EDIT", L"",
        WS_CHILD | ES_AUTOHSCROLL | ES_LEFT,
        0, 0, 10, 10,
        hwnd_, (HMENU)(intptr_t)ID_REC_SEARCH, hInst_, nullptr);

    // 列表字体
    HFONT hf = CreateFontW(16, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    SendMessageW(listBox_, WM_SETFONT, (WPARAM)hf, TRUE);
    SendMessageW(detailBox_, WM_SETFONT, (WPARAM)hf, TRUE);

    HFONT hfEdit = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    SendMessageW(recSearchEdit_, WM_SETFONT, (WPARAM)hfEdit, TRUE);
    // 占位提示改为在输入框内部自绘：空内容时（无论是否聚焦）都显示浅色提示词
    SetWindowSubclass(recSearchEdit_, keywordEditProc, 1, 0);

    switchPage(PAGE_DASHBOARD);
    // 强制触发首次布局与绘制
    RECT rc; GetClientRect(hwnd_, &rc);
    recalcLayout();
    InvalidateRect(hwnd_, nullptr, TRUE);
    UpdateWindow(hwnd_);

    // 背景音乐：随窗口启动循环播放
    startBgm();
}

// ------------------------------------------------------------
// 统一布局：WM_SIZE 时调用
// ------------------------------------------------------------
void MainWindow::recalcLayout() {
    RECT real; GetClientRect(hwnd_, &real);
    // 设计基准：窗口默认尺寸下的客户区（1200x800 外框）
    const float BASE_W = 1184.0f, BASE_H = 761.0f;
    float s = real.right / BASE_W;
    float sy = real.bottom / BASE_H;
    if (sy < s) s = sy;                       // 取较小值，保证等比且不出边界
    if (s < 0.55f) s = 0.55f;
    uiScaleX_ = uiScaleY_ = s;

    RECT rc = clientRect();
    int W = rc.right, H = rc.bottom;

    // 1) 侧边栏：整列深咖
    // 顶部 logo 区 60px，下面排列 6 个导航按钮
    for (int i = 0; i < NAV_COUNT; ++i) {
        MoveWindow(navBtns_[i], px(22), py(88 + i * 54), px(sidebarW_ - 40), py(42), TRUE);
    }

    // 2) 底部状态栏
    MoveWindow(statusBar_, px(sidebarW_), py(H - statusBarH_), px(W - sidebarW_), py(statusBarH_), TRUE);

    // 3) 底部工具栏（在状态栏之上）
    // 底部操作按钮：位置按当前页面统一排布（见 layoutActionButtons）
    int toolY = H - statusBarH_ - toolBarH_;
    for (int i = 0; i < ACT_COUNT; ++i) {
        MoveWindow(actionBtns_[i],
                   px(sidebarW_ + margin_ + i * 120),
                   py(toolY + 10), px(110), py(40), TRUE);
    }
    layoutActionButtons();

    // 4) 主内容区（标题栏之下、工具栏之上）
    int contentX = sidebarW_;
    int contentY = titleBarH_;
    int contentW = W - sidebarW_;
    int contentH = H - titleBarH_ - toolBarH_ - statusBarH_;

    // 列表框（点位/记录页用）—— 默认隐藏
    MoveWindow(listBox_, px(contentX + margin_), py(contentY + margin_),
               px(contentW - margin_ * 2), py(contentH - margin_ * 2), TRUE);
    MoveWindow(detailBox_, px(contentX + margin_), py(contentY + contentH - 160),
               px(contentW - margin_ * 2), py(140), TRUE);

    // 投喂流水页的关键词输入框：单行 EDIT 的文字贴着控件顶部绘制，
    // 所以把控件顶边下移，让提示词/输入文字正好落在胶囊垂直中央
    MoveWindow(recSearchEdit_,
               px(sidebarW_ + margin_ + 16 + 18), py(titleBarH_ + 8 + 12 + 9),
               px(202), py(23), TRUE);
    ShowWindow(recSearchEdit_, currentPage_ == PAGE_RECORDS ? SW_SHOW : SW_HIDE);

    // 子控件字体随缩放重建（否则全屏时输入框/状态栏文字会显小）
    int editFontH = (int)(15 * uiScaleY_ + 0.5f);
    if (editFontH < 11) editFontH = 11;
    HFONT hfNewEdit = CreateFontW(editFontH, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    SendMessageW(recSearchEdit_, WM_SETFONT, (WPARAM)hfNewEdit, TRUE);
    if (uiFontEdit_) DeleteObject(uiFontEdit_);
    uiFontEdit_ = hfNewEdit;

    int statusFontH = (int)(12 * uiScaleY_ + 0.5f);
    if (statusFontH < 9) statusFontH = 9;
    HFONT hfNewStatus = CreateFontW(statusFontH, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    SendMessageW(statusBar_, WM_SETFONT, (WPARAM)hfNewStatus, TRUE);
    if (uiFontStatus_) DeleteObject(uiFontStatus_);
    uiFontStatus_ = hfNewStatus;

    InvalidateRect(hwnd_, nullptr, TRUE);
}

// ------------------------------------------------------------
// 底部操作按钮排布
// 投喂流水页只保留「删除 / 清空」，从内容区左边缘开始并排；
// 其余页面按按钮序号从左边依次排开
// ------------------------------------------------------------
void MainWindow::layoutActionButtons() {
    if (!hwnd_) return;
    RECT cr = clientRect();
    int toolY = cr.bottom - statusBarH_ - toolBarH_;
    if (currentPage_ == PAGE_RECORDS) {
        MoveWindow(actionBtns_[ID_ACT_DELETE - ID_ACT_ADD],
                   px(sidebarW_ + margin_), py(toolY + 10), px(110), py(40), TRUE);
        MoveWindow(actionBtns_[ID_ACT_CLEAR - ID_ACT_ADD],
                   px(sidebarW_ + margin_ + 120), py(toolY + 10), px(110), py(40), TRUE);
        MoveWindow(actionBtns_[ID_ACT_RESTORE - ID_ACT_ADD],
                   px(sidebarW_ + margin_ + 240), py(toolY + 10), px(110), py(40), TRUE);
        return;
    }
    for (int i = 0; i < ACT_COUNT - 1; ++i) {
        MoveWindow(actionBtns_[i], px(sidebarW_ + margin_ + i * 120),
                   py(toolY + 10), px(110), py(40), TRUE);
    }
}

// ------------------------------------------------------------
// 页面切换
// ------------------------------------------------------------
void MainWindow::switchPage(Page p) {
    currentPage_ = p;

    // 各页面均改为自绘卡片，不再使用列表控件
    ShowWindow(listBox_, SW_HIDE);
    ShowWindow(detailBox_, SW_HIDE);
    if (recSearchEdit_) ShowWindow(recSearchEdit_, p == PAGE_RECORDS ? SW_SHOW : SW_HIDE);
    // 离开投喂流水页时收回焦点，下次进入仍是浅色占位提示
    if (recSearchEdit_ && GetFocus() == recSearchEdit_) SetFocus(hwnd_);
    recDropOpen_ = -1;
    recDropHover_ = -1;

    // 不同页面显示不同操作按钮
    // 0:新增 1:编辑 2:删除 3:去投喂 4:切地图版 5:关于
    bool visible[ACT_COUNT] = { false,false,false,false,false,false,false,false };
    switch (p) {
        case PAGE_DASHBOARD:                                                     break;
        case PAGE_POINTS:    visible[0]=visible[1]=visible[2]=visible[3]=visible[4]=true; break;
        case PAGE_CATS:     visible[0]=visible[1]=visible[2]=true;            break;
        case PAGE_RECORDS:  visible[2]=visible[6]=visible[7]=true;           break;
        case PAGE_ALERTS:                                                        break;
        case PAGE_ABOUT:                                                        break;
    }
    for (int i = 0; i < ACT_COUNT; ++i)
        ShowWindow(actionBtns_[i], visible[i] ? SW_SHOW : SW_HIDE);
    layoutActionButtons();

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
    // 用 SaveDC/RestoreDC 恢复裁剪区：调用方可能已经设置了裁剪区（例如地图轮播）
    int clipSave = SaveDC(hdc);
    ExtSelectClipRgn(hdc, rgn, RGN_AND);
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, alpha, 0 };
    AlphaBlend(hdc, rc.left, rc.top, w, h, mem, 0, 0, w, h, bf);
    RestoreDC(hdc, clipSave);
    DeleteObject(rgn);
    SelectObject(mem, ob);
    DeleteObject(bmp);
    DeleteDC(mem);
}

// 侧边栏渐变的两端色（面板与导航按钮共用，保证颜色一致）
static const COLORREF kSideGradTop = RGB(0x54, 0x3E, 0x35);
static const COLORREF kSideGradBot = RGB(0x41, 0x2E, 0x27);

// 按逻辑 y 取样侧边栏渐层颜色
COLORREF MainWindow::sidebarColorAt(int y) const {
    int top = 8;
    int bottom = clientRect().bottom - 8;
    double t = (bottom > top) ? (double)(y - top) / (double)(bottom - top) : 0.0;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    int r = GetRValue(kSideGradTop) + (int)((GetRValue(kSideGradBot) - GetRValue(kSideGradTop)) * t);
    int g = GetGValue(kSideGradTop) + (int)((GetGValue(kSideGradBot) - GetGValue(kSideGradTop)) * t);
    int b = GetBValue(kSideGradTop) + (int)((GetBValue(kSideGradBot) - GetBValue(kSideGradTop)) * t);
    return RGB(r, g, b);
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
    // GDI 只有在 DT_SINGLELINE 时才会真正做垂直居中，否则文字会贴到顶部
    if ((format & DT_VCENTER) && !(format & (DT_SINGLELINE | DT_WORDBREAK)))
        format |= DT_SINGLELINE;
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
    switch (currentPage_) {
        case PAGE_DASHBOARD: drawDashboard(hdc, rc);   break;
        case PAGE_POINTS:    drawPointsPage(hdc, rc);  break;
        case PAGE_CATS:      drawCatsPage(hdc, rc);    break;
        case PAGE_RECORDS:   drawRecordsPage(hdc, rc);  break;
        case PAGE_ALERTS:    drawAlertsPage(hdc, rc);  break;
        case PAGE_ABOUT:     drawAboutPage(hdc, rc);   break;
    }
    // 装饰图案压在内容之上（低透明度），统一在页面画完后叠加
    drawPageDecos(hdc, rc);
}

// 仪表盘：实时数据总览（参考「仪表盘」参考图的多卡片网格：
// 问候大卡 + 2x2 统计小卡 + 提醒速览 + 折柱图 + 环形占比 + 库存条 + 流水表 + 榜单，
// 卡片可点击跳转到对应模块，不重复其它页面的完整内容）
void MainWindow::drawDashboard(HDC hdc, RECT rc) {
    auto st = app_.statistics();
    string today = AppController::todayString();
    auto notes = app_.notifications().generate(today, app_.cats());
    auto& recs = app_.records().all();
    auto& pts = app_.points().all();

    RECT client = clientRect();
    RECT A; A.left = sidebarW_; A.top = titleBarH_;
    A.right = rc.right; A.bottom = client.bottom - statusBarH_;
    dashJumpRects_.clear();
    dashJumpPages_.clear();
    int W = A.right - A.left;
    const int pad = 14, gap = 12;

    // 背景：奶油 → 暖杏渐变 + 三块半透明光斑
    drawGradRound(hdc, A, RGB(0xFD, 0xF7, 0xEF), RGB(0xF4, 0xDD, 0xC8), 0);
    fillAlpha(hdc, RECT{ A.right - 320, A.top - 40, A.right + 80, A.top + 260 },
              RGB(0xE8, 0xA1, 0x9A), 28, 190);
    fillAlpha(hdc, RECT{ A.left + 4, A.bottom - 300, A.left + 320, A.bottom + 20 },
              RGB(0xD9, 0xB8, 0x8F), 30, 160);
    fillAlpha(hdc, RECT{ A.left + W / 2 - 200, A.bottom - 250, A.left + W / 2 + 220, A.bottom + 30 },
              RGB(0xFF, 0xFF, 0xFF), 46, 140);

    // ---------- 实时统计聚合 ----------
    // 流水按日期分组
    vector<wstring> days; vector<int> dayG, dayC;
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
    int weekG = 0, weekC = 0, maxDay = 1;
    for (int i = 0; i < kN; ++i) {
        weekG += dayG[startIdx + i];
        weekC += dayC[startIdx + i];
        if (dayG[startIdx + i] > maxDay) maxDay = dayG[startIdx + i];
    }
    // 志愿者投喂次数榜
    vector<wstring> vName; vector<int> vCnt;
    for (auto& r : recs) {
        wstring n = widen(r->volunteer());
        if (n.empty()) n = L"未登记";
        int idx = -1;
        for (size_t k = 0; k < vName.size(); ++k)
            if (vName[k] == n) { idx = (int)k; break; }
        if (idx < 0) { vName.push_back(n); vCnt.push_back(0); idx = (int)vName.size() - 1; }
        vCnt[idx] += 1;
    }
    for (size_t a = 0; a + 1 < vName.size(); ++a)
        for (size_t b = 0; b + 1 < vName.size() - a; ++b)
            if (vCnt[b] < vCnt[b + 1]) {
                wstring tn = vName[b]; vName[b] = vName[b + 1]; vName[b + 1] = tn;
                int tc2 = vCnt[b]; vCnt[b] = vCnt[b + 1]; vCnt[b + 1] = tc2;
            }
    // 猫咪健康分布
    int catHealthy = 0, catWatch = 0;
    int catTotal = (int)app_.cats().all().size();
    for (auto& c : app_.cats().all()) {
        if (c->health() == Cat::HEALTHY) ++catHealthy; else ++catWatch;
    }
    // 点位按库存百分比升序（最缺粮的排前面）
    vector<int> pOrder;
    for (int i = 0; i < (int)pts.size(); ++i) pOrder.push_back(i);
    for (size_t a = 0; a + 1 < pOrder.size(); ++a)
        for (size_t b = 0; b + 1 < pOrder.size() - a; ++b)
            if (pts[pOrder[b]]->stockPercent() > pts[pOrder[b + 1]]->stockPercent()) {
                int t = pOrder[b]; pOrder[b] = pOrder[b + 1]; pOrder[b + 1] = t;
            }
    // 流水按时间倒序
    vector<int> rOrder;
    for (int i = 0; i < (int)recs.size(); ++i) rOrder.push_back(i);
    for (size_t a = 0; a + 1 < rOrder.size(); ++a)
        for (size_t b = 0; b + 1 < rOrder.size() - a; ++b)
            if (recs[rOrder[b]]->dateTime() < recs[rOrder[b + 1]]->dateTime()) {
                int t = rOrder[b]; rOrder[b] = rOrder[b + 1]; rOrder[b + 1] = t;
            }

    // ---------- 网格骨架 ----------
    int x0 = A.left + pad, x1 = A.right - pad;
    int y0 = A.top + 10;
    int availW = x1 - x0;
    const int row1H = 156, row2H = 206;
    const int aW = 340, bW = 336, dW = 432, eW = 228;

    // ========== 卡 1：问候 + 核心指标 ==========
    RECT gA{ x0, y0, x0 + aW, y0 + row1H };
    drawGradRound(hdc, gA, RGB(0xFF, 0xFF, 0xFF), RGB(0xFA, 0xEC, 0xE0), 16);
    // 右上角：今日投喂胶囊
    RECT tp{ gA.right - 122, gA.top + 14, gA.right - 14, gA.top + 40 };
    fillAlpha(hdc, tp, RGB(0xFB, 0xE7, 0xDC), 225, 13);
    drawText(hdc, tp, L"今日 " + to_wstring(st.todayRecordCount(today)) + L" 次投喂",
             clrAccentDk, 11, true, DT_CENTER | DT_VCENTER);
    int avR = 14;
    int avCx = gA.left + 16 + avR, avCy = gA.top + 24;   // 圆点中心对齐「你好，志愿者」这一行
    drawBadgeIcon(hdc, avCx, avCy, avR, clrAccent, 3);
    RECT hi{ avCx + avR + 10, gA.top + 14, gA.right - 14, gA.top + 34 };
    drawText(hdc, hi, L"你好，志愿者 🐾", clrText, 14, true, DT_LEFT | DT_VCENTER);
    RECT hi2{ hi.left, hi.bottom, hi.right, hi.bottom + 18 };
    drawText(hdc, hi2, widen(today) + L" · 数据实时更新", clrTextLt, 11, false, DT_LEFT | DT_VCENTER);
    RECT big{ gA.left + 16, gA.top + 52, gA.right - 16, gA.top + 92 };
    drawText(hdc, big, to_wstring(st.totalGrams()), clrAccentDk, 33, true, DT_LEFT | DT_VCENTER);
    RECT bigS{ gA.left + 16, gA.top + 92, gA.right - 16, gA.top + 110 };
    drawText(hdc, bigS, L"克 · 累计投喂 " + to_wstring(st.totalRecords()) + L" 次", clrTextLt, 11,
             false, DT_LEFT | DT_VCENTER);
    RECT b1{ gA.left + 16, gA.bottom - 44, gA.left + 148, gA.bottom - 12 };
    // 浅珊瑚渐层打底 + 深色字：比原来的「珊瑚底 + 白字」看得更清楚（对应「白字改黑字」）
    drawGradRound(hdc, b1, RGB(0xFC, 0xE3, 0xD6), RGB(0xF6, 0xCB, 0xB9), 16);
    // 按钮里只放中文：带 emoji 的混排会让整行行高变大，文字看起来偏上
    drawText(hdc, b1, L"去投喂", clrText, 12, true, DT_CENTER | DT_VCENTER);
    dashJumpRects_.push_back(b1); dashJumpPages_.push_back(PAGE_POINTS);
    RECT b2{ b1.right + 10, b1.top, b1.right + 126, b1.bottom };
    // 「看流水」也做成同款按钮：白底 + 珊瑚细边，和左边实心渐层按钮成组
    drawRoundRect(hdc, b2, RGB(0xFF, 0xFF, 0xFF), RGB(0xE8, 0xBB, 0xA9), 16);
    drawText(hdc, b2, L"看流水", clrAccentDk, 12, true, DT_CENTER | DT_VCENTER);
    dashJumpRects_.push_back(b2); dashJumpPages_.push_back(PAGE_RECORDS);

    // ========== 卡 2：2x2 统计小卡 ==========
    RECT gB{ x0 + aW + gap, y0, x0 + aW + gap + bW, y0 + row1H };
    const int mGap = 10;
    int mw = (bW - 24 - mGap) / 2;
    int mh = (row1H - 24 - mGap) / 2;
    struct Mini { wstring label; wstring val; COLORREF clr; COLORREF tint; };
    Mini mini[4] = {
        { L"今日投喂", to_wstring(st.todayRecordCount(today)) + L" 次", clrAccentDk, RGB(0xFA, 0xE3, 0xD6) },
        { L"近 7 日投喂", to_wstring(weekC) + L" 次", RGB(0xB0, 0x8A, 0x5E), RGB(0xF7, 0xEE, 0xDE) },
        { L"需补粮点位", to_wstring(st.lowStockPoints()) + L" 个", clrWarn, RGB(0xFA, 0xE6, 0xDF) },
        { L"在册猫咪", to_wstring(st.totalCats()) + L" 只", clrGreen, RGB(0xEC, 0xEE, 0xE4) },
    };
    RECT needRect{}; bool hasNeedRect = false;
    for (int i = 0; i < 4; ++i) {
        int c = i % 2, row = i / 2;
        RECT mr{ gB.left + 12 + c * (mw + mGap), gB.top + 12 + row * (mh + mGap),
                 gB.left + 12 + c * (mw + mGap) + mw, gB.top + 12 + row * (mh + mGap) + mh };
        drawGradRound(hdc, mr, RGB(0xFF, 0xFF, 0xFF), mini[i].tint, 12);
        RECT lr{ mr.left + 12, mr.top + 7, mr.right - 10, mr.top + 25 };
        drawText(hdc, lr, mini[i].label, clrTextLt, 11, false, DT_LEFT | DT_VCENTER);
        RECT vr{ mr.left + 12, mr.top + 26, mr.right - 10, mr.top + 54 };
        drawText(hdc, vr, mini[i].val, mini[i].clr, 19, true, DT_LEFT | DT_VCENTER);
        if (i == 2) { needRect = mr; hasNeedRect = true; }
    }
    dashJumpRects_.push_back(gB); dashJumpPages_.push_back(PAGE_RECORDS);
    if (hasNeedRect) {
        dashJumpRects_.push_back(needRect); dashJumpPages_.push_back(PAGE_POINTS);
    }

    // ========== 卡 3：实时提醒速览 ==========
    RECT gC{ x0 + aW + bW + gap * 2, y0, x1, y0 + row1H };
    drawGradRound(hdc, gC, RGB(0xFF, 0xFF, 0xFF), RGB(0xFB, 0xEE, 0xE3), 16);
    RECT ct{ gC.left + 16, gC.top + 12, gC.right - 70, gC.top + 32 };
    drawText(hdc, ct, L"🔔 实时提醒", clrText, 13, true, DT_LEFT | DT_VCENTER);
    RECT cp{ gC.right - 66, gC.top + 12, gC.right - 16, gC.top + 32 };
    fillAlpha(hdc, cp, notes.empty() ? clrGreen : clrWarn, 225, 10);
    drawText(hdc, cp, to_wstring(notes.size()) + L" 条", RGB(0xFF, 0xFF, 0xFF), 10, false,
             DT_CENTER | DT_VCENTER);
    if (notes.empty()) {
        RECT er{ gC.left + 16, gC.top + 52, gC.right - 16, gC.top + 86 };
        drawText(hdc, er, L"✓ 一切正常，暂无待处理提醒", clrGreen, 11, false, DT_CENTER | DT_VCENTER);
    } else {
        for (int i = 0; i < 3 && i < (int)notes.size(); ++i) {
            int ry = gC.top + 40 + i * 30;
            wstring msg = widen(notes[i]);
            // 类型用左边的圆点表示，正文去掉开头的 emoji（含 BMP 符号），文字才能和圆点垂直对齐
            COLORREF dotClr = clrWarn;
            if (msg.find(L"💧") != wstring::npos) dotClr = clrGold;
            else if (msg.find(L"🩺") != wstring::npos) dotClr = clrAccentDk;
            size_t p0 = 0;
            while (p0 < msg.size() && !(msg[p0] >= 0x4E00 && msg[p0] <= 0x9FFF)) ++p0;
            if (p0 < msg.size()) msg = msg.substr(p0);

            RECT dr{ gC.left + 18, ry + 10, gC.left + 26, ry + 18 };
            drawRoundRect(hdc, dr, dotClr, dotClr, 4);
            RECT tr{ gC.left + 32, ry, gC.right - 14, ry + 28 };
            drawText(hdc, tr, msg, clrTextLt, 11, false,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }
    RECT cm{ gC.right - 78, gC.bottom - 30, gC.right - 16, gC.bottom - 10 };
    drawText(hdc, cm, L"查看全部 →", clrAccentDk, 11, false, DT_RIGHT | DT_VCENTER);
    dashJumpRects_.push_back(gC); dashJumpPages_.push_back(PAGE_ALERTS);

    // ========== 第二行 ==========
    int r2y = y0 + row1H + gap;
    RECT gD{ x0, r2y, x0 + dW, r2y + row2H };
    RECT gE{ x0 + dW + gap, r2y, x0 + dW + gap + eW, r2y + row2H };
    RECT gF{ x0 + dW + eW + gap * 2, r2y, x1, r2y + row2H };

    // ---- 卡 4：近 7 日投喂柱状图 ----
    drawGradRound(hdc, gD, RGB(0xFF, 0xFF, 0xFF), RGB(0xFA, 0xEE, 0xE2), 16);
    RECT dt{ gD.left + 16, gD.top + 12, gD.right - 210, gD.top + 34 };
    drawText(hdc, dt, L"📈 近 7 日投喂量", clrText, 13, true, DT_LEFT | DT_VCENTER);
    RECT dsum{ gD.right - 210, gD.top + 12, gD.right - 16, gD.top + 34 };
    drawText(hdc, dsum, L"共 " + to_wstring(weekC) + L" 次 · " + to_wstring(weekG) + L" g",
             clrTextLt, 11, false, DT_RIGHT | DT_VCENTER);
    RECT ch; ch.left = gD.left + 22; ch.right = gD.right - 18;
    ch.top = gD.top + 46; ch.bottom = gD.bottom - 30;
    HPEN gp = CreatePen(PS_DOT, 1, RGB(0xEA, 0xD8, 0xC6));
    HGDIOBJ ogp = SelectObject(hdc, gp);
    for (int i = 0; i < 3; ++i) {
        int gy = ch.top + (ch.bottom - ch.top) * i / 2;
        MoveToEx(hdc, ch.left, gy, nullptr);
        LineTo(hdc, ch.right, gy);
    }
    SelectObject(hdc, ogp); DeleteObject(gp);
    if (kN == 0) {
        drawText(hdc, ch, L"暂无投喂记录，去给猫咪们添点粮吧 🐾", clrTextLt, 12, false,
                 DT_CENTER | DT_VCENTER);
    } else {
        int slot = (ch.right - ch.left) / kN;
        int bw = slot * 3 / 5;
        if (bw > 34) bw = 34;
        if (bw < 10) bw = 10;
        for (int i = 0; i < kN; ++i) {
            int cx = ch.left + slot * i + slot / 2;
            int gh = (ch.bottom - ch.top - 20) * dayG[startIdx + i] / maxDay;
            if (gh < 5) gh = 5;
            RECT br{ cx - bw / 2, ch.bottom - gh, cx - bw / 2 + bw, ch.bottom };
            drawGradRound(hdc, br, RGB(0xE8, 0xA1, 0x9A), RGB(0xFA, 0xE2, 0xD4), 6);
            RECT vl{ cx - 30, br.top - 16, cx + 30, br.top - 2 };
            drawText(hdc, vl, to_wstring(dayG[startIdx + i]), clrAccentDk, 10, false,
                     DT_CENTER | DT_VCENTER);
            wstring ds = days[startIdx + i];
            if (ds.size() >= 10) ds = ds.substr(5, 5);
            RECT dl{ cx - 30, ch.bottom + 2, cx + 30, ch.bottom + 18 };
            drawText(hdc, dl, ds, clrTextLt, 10, false, DT_CENTER | DT_VCENTER);
        }
    }
    dashJumpRects_.push_back(gD); dashJumpPages_.push_back(PAGE_RECORDS);

    // ---- 卡 5：猫咪健康环形图 ----
    drawGradRound(hdc, gE, RGB(0xFF, 0xFF, 0xFF), RGB(0xFA, 0xEC, 0xE0), 16);
    RECT et{ gE.left + 14, gE.top + 12, gE.right - 14, gE.top + 32 };
    drawText(hdc, et, L"猫咪健康概览", clrText, 13, true, DT_LEFT | DT_VCENTER);
    int dcx = (gE.left + gE.right) / 2, dcy = gE.top + 90, dR = 50;
    if (catTotal == 0) {
        RECT er{ gE.left + 12, gE.top + 60, gE.right - 12, gE.top + 110 };
        drawText(hdc, er, L"暂无猫咪档案", clrTextLt, 11, false, DT_CENTER | DT_VCENTER);
    } else {
        int watchDeg = (int)(360.0 * catWatch / catTotal);
        HBRUSH bWatch = CreateSolidBrush(clrWarn), bOk = CreateSolidBrush(clrGreen);
        HPEN np = (HPEN)GetStockObject(NULL_PEN);
        HGDIOBJ oldBr = SelectObject(hdc, bWatch);
        HGDIOBJ oldPen = SelectObject(hdc, np);
        double a0 = -3.14159265 / 2;
        double a1 = a0 + watchDeg * 3.14159265 / 180.0;
        double a2 = 3.14159265 * 1.5;
        Pie(hdc, dcx - dR, dcy - dR, dcx + dR + 1, dcy + dR + 1,
            dcx + (int)(dR * cos(a0)), dcy + (int)(dR * sin(a0)),
            dcx + (int)(dR * cos(a1)), dcy + (int)(dR * sin(a1)));
        SelectObject(hdc, bOk);
        Pie(hdc, dcx - dR, dcy - dR, dcx + dR + 1, dcy + dR + 1,
            dcx + (int)(dR * cos(a1)), dcy + (int)(dR * sin(a1)),
            dcx + (int)(dR * cos(a2)), dcy + (int)(dR * sin(a2)));
        SelectObject(hdc, oldBr); SelectObject(hdc, oldPen);
        DeleteObject(bWatch); DeleteObject(bOk);
        // 内孔 + 中心文字
        int inR = dR - 16;
        RECT ir{ dcx - inR, dcy - inR, dcx + inR, dcy + inR };
        drawGradRound(hdc, ir, RGB(0xFF, 0xFD, 0xFA), RGB(0xFB, 0xF0, 0xE6), inR);
        RECT cr1{ ir.left, dcy - 18, ir.right, dcy + 4 };
        drawText(hdc, cr1, to_wstring(catHealthy * 100 / catTotal) + L"%", clrGreen, 18, true,
                 DT_CENTER | DT_VCENTER);
        RECT cr2{ ir.left, dcy + 4, ir.right, dcy + 22 };
        drawText(hdc, cr2, L"健康率", clrTextLt, 10, false, DT_CENTER | DT_VCENTER);
    }
    RECT lg1{ gE.left + 14, gE.bottom - 42, gE.right - 14, gE.bottom - 24 };
    drawRoundRect(hdc, RECT{ lg1.left, lg1.top + 5, lg1.left + 8, lg1.top + 13 }, clrGreen, clrGreen, 4);
    drawText(hdc, RECT{ lg1.left + 14, lg1.top, lg1.right, lg1.bottom },
             L"健康 " + to_wstring(catHealthy) + L" 只", clrTextLt, 11, false, DT_LEFT | DT_VCENTER);
    RECT lg2{ lg1.left, lg1.top + 20, lg1.right, lg1.bottom + 20 };
    drawRoundRect(hdc, RECT{ lg2.left, lg2.top + 5, lg2.left + 8, lg2.top + 13 }, clrWarn, clrWarn, 4);
    drawText(hdc, RECT{ lg2.left + 14, lg2.top, lg2.right, lg2.bottom },
             L"需关注 " + to_wstring(catWatch) + L" 只 · 绝育 " +
             to_wstring(st.sterilizedCats()) + L" 只", clrTextLt, 11, false, DT_LEFT | DT_VCENTER);
    dashJumpRects_.push_back(gE); dashJumpPages_.push_back(PAGE_CATS);

    // ---- 卡 6：点位库存（最缺粮优先） ----
    drawGradRound(hdc, gF, RGB(0xFF, 0xFF, 0xFF), RGB(0xFB, 0xEC, 0xE2), 16);
    RECT ft{ gF.left + 14, gF.top + 12, gF.right - 70, gF.top + 32 };
    drawText(hdc, ft, L"🍚 点位库存", clrText, 13, true, DT_LEFT | DT_VCENTER);
    RECT fp{ gF.right - 90, gF.top + 12, gF.right - 14, gF.top + 32 };
    drawText(hdc, fp, L"去补粮 →", clrAccentDk, 11, false, DT_RIGHT | DT_VCENTER);
    int showN = (int)pOrder.size();
    if (showN > 3) showN = 3;
    if (showN == 0) {
        RECT er{ gF.left + 14, gF.top + 60, gF.right - 14, gF.top + 100 };
        drawText(hdc, er, L"暂无投喂点位", clrTextLt, 11, false, DT_CENTER | DT_VCENTER);
    }
    for (int i = 0; i < showN; ++i) {
        auto& p = pts[pOrder[i]];
        int ry = gF.top + 44 + i * 52;
        bool need = p->needsRefill();
        RECT nr{ gF.left + 14, ry, gF.right - 58, ry + 20 };
        drawText(hdc, nr, widen(p->name()), clrText, 12, true,
                 DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        RECT pr2{ gF.right - 58, ry, gF.right - 14, ry + 20 };
        drawText(hdc, pr2, to_wstring(p->stockPercent()) + L"%", need ? clrWarn : clrGreen, 11, true,
                 DT_RIGHT | DT_VCENTER);
        RECT bar{ gF.left + 14, ry + 24, gF.right - 14, ry + 32 };
        drawRoundRect(hdc, bar, RGB(0xF3, 0xE6, 0xDA), RGB(0xF3, 0xE6, 0xDA), 4);
        int pw = (bar.right - bar.left) * p->stockPercent() / 100;
        if (pw < 8) pw = 8;
        RECT pb{ bar.left, bar.top, bar.left + pw, bar.bottom };
        drawGradRound(hdc, pb, need ? RGB(0xC9, 0x7B, 0x5E) : RGB(0xB6, 0xC4, 0xA8),
                      need ? RGB(0xE4, 0xAB, 0x8C) : RGB(0xD7, 0xDF, 0xC9), 4);
    }
    dashJumpRects_.push_back(gF); dashJumpPages_.push_back(PAGE_POINTS);

    // ========== 第三行 ==========
    int r3y = r2y + row2H + gap;
    int r3h = A.bottom - 10 - r3y;
    if (r3h < 120) r3h = 120;
    const int gW = 596;
    RECT gG{ x0, r3y, x0 + gW, r3y + r3h };
    RECT gH{ x0 + gW + gap, r3y, x1, r3y + r3h };

    // ---- 卡 7：最近投喂流水表 ----
    drawGradRound(hdc, gG, RGB(0xFF, 0xFF, 0xFF), RGB(0xFA, 0xEE, 0xE2), 16);
    RECT gt{ gG.left + 16, gG.top + 12, gG.right - 120, gG.top + 32 };
    drawText(hdc, gt, L"🧾 最近投喂流水", clrText, 13, true, DT_LEFT | DT_VCENTER);
    RECT gm{ gG.right - 120, gG.top + 12, gG.right - 16, gG.top + 32 };
    drawText(hdc, gm, L"查看全部 →", clrAccentDk, 11, false, DT_RIGHT | DT_VCENTER);
    int colP = gG.left + 150, colV = gG.left + 350, colG = gG.right - 90;
    RECT hdT{ gG.left + 16, gG.top + 42, colP, gG.top + 62 };
    RECT hdP{ colP, gG.top + 42, colV, gG.top + 62 };
    RECT hdV{ colV, gG.top + 42, colG, gG.top + 62 };
    RECT hdG{ colG, gG.top + 42, gG.right - 16, gG.top + 62 };
    drawText(hdc, hdT, L"时间", clrTextLt, 11, false, DT_LEFT | DT_VCENTER);
    drawText(hdc, hdP, L"点位", clrTextLt, 11, false, DT_LEFT | DT_VCENTER);
    drawText(hdc, hdV, L"投喂人", clrTextLt, 11, false, DT_LEFT | DT_VCENTER);
    drawText(hdc, hdG, L"克数", clrTextLt, 11, false, DT_RIGHT | DT_VCENTER);
    RECT hl{ gG.left + 16, gG.top + 64, gG.right - 16, gG.top + 65 };
    drawRoundRect(hdc, hl, RGB(0xF0, 0xE2, 0xD6), RGB(0xF0, 0xE2, 0xD6), 0);
    int rowsFit = (gG.bottom - 10 - (gG.top + 68)) / 32;
    if (rowsFit < 1) rowsFit = 1;
    int rowsShow = (int)rOrder.size();
    if (rowsShow > rowsFit) rowsShow = rowsFit;
    int rowH = rowsShow > 0 ? (gG.bottom - 10 - (gG.top + 68)) / rowsShow : 32;
    if (rowH > 34) rowH = 34;
    if (rOrder.empty()) {
        RECT er{ gG.left + 16, gG.top + 80, gG.right - 16, gG.top + 120 };
        drawText(hdc, er, L"暂无投喂流水", clrTextLt, 12, false, DT_CENTER | DT_VCENTER);
    }
    for (int i = 0; i < rowsShow; ++i) {
        auto& r = recs[rOrder[i]];
        int ry = gG.top + 68 + i * rowH;
        if (i) {
            RECT sep{ gG.left + 16, ry - 1, gG.right - 16, ry };
            drawRoundRect(hdc, sep, RGB(0xF7, 0xEE, 0xE6), RGB(0xF7, 0xEE, 0xE6), 0);
        }
        string dt2 = r->dateTime();
        wstring tS = widen(dt2.size() >= 16 ? dt2.substr(5, 11) : dt2);
        drawText(hdc, RECT{ gG.left + 16, ry, colP, ry + rowH - 2 }, tS, clrTextLt, 11, false,
                 DT_LEFT | DT_VCENTER);
        drawText(hdc, RECT{ colP, ry, colV, ry + rowH - 2 }, widen(r->pointName()), clrText, 11, true,
                 DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        wstring v = widen(r->volunteer());
        if (v.empty()) v = L"未登记";
        drawText(hdc, RECT{ colV, ry, colG, ry + rowH - 2 }, v, clrTextLt, 11, false,
                 DT_LEFT | DT_VCENTER | DT_END_ELLIPSIS);
        drawText(hdc, RECT{ colG, ry, gG.right - 16, ry + rowH - 2 },
                 to_wstring(r->grams()) + L" g", clrAccentDk, 11, true, DT_RIGHT | DT_VCENTER);
    }
    dashJumpRects_.push_back(gG); dashJumpPages_.push_back(PAGE_RECORDS);

    // ---- 卡 8：志愿者榜 + 快捷入口 ----
    drawGradRound(hdc, gH, RGB(0xFF, 0xFF, 0xFF), RGB(0xFB, 0xEE, 0xE3), 16);
    RECT ht{ gH.left + 16, gH.top + 12, gH.right - 16, gH.top + 32 };
    drawText(hdc, ht, L"🏅 志愿者投喂榜", clrText, 13, true, DT_LEFT | DT_VCENTER);
    int vN = (int)vName.size();
    if (vN > 3) vN = 3;
    if (vN == 0) {
        RECT er{ gH.left + 16, gH.top + 44, gH.right - 16, gH.top + 80 };
        drawText(hdc, er, L"还没有投喂记录", clrTextLt, 11, false, DT_CENTER | DT_VCENTER);
    }
    for (int i = 0; i < vN; ++i) {
        int ry = gH.top + 40 + i * 44;
        // 序号圆点和名字同一行、垂直居中；进度条整体下移，和圆点留出间距
        RECT rk{ gH.left + 16, ry + 2, gH.left + 36, ry + 22 };
        fillAlpha(hdc, rk, i == 0 ? clrGold : clrCardBg, i == 0 ? 240 : 200, 10);
        drawText(hdc, rk, to_wstring(i + 1), i == 0 ? RGB(0xFF, 0xFF, 0xFF) : clrText, 11, true,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        RECT nr{ gH.left + 44, ry + 2, gH.right - 72, ry + 22 };
        drawText(hdc, nr, vName[i], clrText, 12, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        RECT cr{ gH.right - 72, ry + 2, gH.right - 16, ry + 22 };
        drawText(hdc, cr, to_wstring(vCnt[i]) + L" 次", clrAccentDk, 11, true, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        int bwid = (gH.right - gH.left - 64) * vCnt[i] / (vCnt[0] > 0 ? vCnt[0] : 1);
        if (bwid < 8) bwid = 8;
        RECT bar{ gH.left + 16, ry + 28, gH.left + 16 + bwid, ry + 34 };
        drawGradRound(hdc, bar, RGB(0xD9, 0xB8, 0x8F), RGB(0xF2, 0xE1, 0xCC), 3);
    }
    dashJumpRects_.push_back(gH); dashJumpPages_.push_back(PAGE_RECORDS);

    // 快捷入口
    int qy = gH.bottom - 50;
    RECT ql{ gH.left + 16, qy - 24, gH.right - 16, qy - 6 };
    drawText(hdc, ql, L"快捷入口", clrTextLt, 11, false, DT_LEFT | DT_VCENTER);
    const wchar_t* qTxt[3] = { L"提醒中心", L"猫咪档案", L"投喂点位" };
    Page qPage[3] = { PAGE_ALERTS, PAGE_CATS, PAGE_POINTS };
    int qw = (gH.right - gH.left - 32 - 16) / 3;
    for (int i = 0; i < 3; ++i) {
        RECT qr{ gH.left + 16 + i * (qw + 8), qy, gH.left + 16 + i * (qw + 8) + qw, qy + 30 };
        fillAlpha(hdc, qr, RGB(0xFF, 0xFF, 0xFF), 220, 15);
        drawText(hdc, qr, qTxt[i], clrText, 11, false, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        dashJumpRects_.push_back(qr); dashJumpPages_.push_back(qPage[i]);
    }
}

// 仪表盘：点击卡片跳转到对应模块（后压入的热区优先，保证小按钮覆盖大卡片）
void MainWindow::onDashboardClick(int x, int y) {
    if (currentPage_ != PAGE_DASHBOARD) return;
    for (int i = (int)dashJumpRects_.size() - 1; i >= 0; --i) {
        RECT r = dashJumpRects_[i];
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
            switchPage(dashJumpPages_[i]);
            return;
        }
    }
}

// ------------------------------------------------------------
// 地图轮播：几何与交互（两张比例不同的地图左右滑动切换）
// ------------------------------------------------------------
namespace {
// 底部轮播控件的位置（绘制与命中共用，保证点得到）
void mapCtrlLayout(const RECT& a, RECT& bar, RECT& prev, RECT& next, RECT& d0, RECT& d1) {
    int cx = (a.left + a.right) / 2;
    int cy = a.bottom - 30;
    bar.left = cx - 78;  bar.top = cy - 17;  bar.right = cx + 78;  bar.bottom = cy + 17;
    prev.left = cx - 62; prev.top = cy - 13; prev.right = cx - 36; prev.bottom = cy + 13;
    next.left = cx + 36; next.top = cy - 13; next.right = cx + 62; next.bottom = cy + 13;
    d0.left = cx - 18;   d0.top = cy - 6;    d0.right = cx - 6;    d0.bottom = cy + 6;
    d1.left = cx + 6;    d1.top = cy - 6;    d1.right = cx + 18;   d1.bottom = cy + 6;
}
}

RECT MainWindow::mapDeckRect() const {
    RECT rc = contentRect();                  // 已扣掉标题栏/工具栏/状态栏
    RECT a;
    a.left   = sidebarW_ + margin_;
    a.top    = titleBarH_ + margin_;
    a.right  = rc.right - margin_;
    a.bottom = rc.bottom - 34;                // 底部留出提示行
    return a;
}

RECT MainWindow::mapSlidePanel(int i) const {
    RECT a = mapDeckRect();
    int W = a.right - a.left;
    const int gapPx = 24;                     // 两屏之间的间距
    int shift = (int)(mapPos_ * (W + gapPx) + 0.5f);
    RECT p;
    p.left   = a.left + i * (W + gapPx) - shift;
    p.top    = a.top;
    p.right  = p.left + W;
    p.bottom = a.bottom;
    return p;
}

RECT MainWindow::mapSlideImage(int i) const {
    RECT p = mapSlidePanel(i);
    RECT in{ p.left + 14, p.top + 14, p.right - 14, p.bottom - 14 };
    Gdiplus::Bitmap* bmp = (i == 0 ? campusMap_ : campusMap2_);
    if (!bmp) return in;
    int mw = bmp->GetWidth(), mh = bmp->GetHeight();
    if (mw <= 0 || mh <= 0) return in;
    double s = min((double)(in.right - in.left) / mw, (double)(in.bottom - in.top) / mh);
    int dw = (int)(mw * s), dh = (int)(mh * s);
    int spare = (in.right - in.left) - dw;
    int dx = in.left + spare / 2;              // 竖版地图也居中放，两侧留白画猫咪图案
    int dy = in.top + ((in.bottom - in.top) - dh) / 2;
    RECT r{ dx, dy, dx + dw, dy + dh };
    return r;
}

int MainWindow::mapCtrlHit(int x, int y) const {
    if (!pointsMapView_) return -1;
    RECT a = mapDeckRect(), bar, prev, next, d0, d1;
    mapCtrlLayout(a, bar, prev, next, d0, d1);
    auto in = [&](const RECT& r) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; };
    if (in(prev)) return 0;
    if (in(next)) return 1;
    if (in(d0))   return 2;
    if (in(d1))   return 3;
    return -1;
}

void MainWindow::mapGoToSlide(int i) {
    if (i < 0) i = 0;
    if (i > 1) i = 1;
    if (i != mapTarget_) mapSelPid_ = -1;     // 换图后收起上一次点选的信息卡
    mapSlide_  = i;
    mapTarget_ = i;
    if (!hwnd_) return;
    SetTimer(hwnd_, 1, 16, nullptr);          // 16ms 一帧做缓动，切换更顺滑
}

void MainWindow::mapAnimTick() {
    float d = (float)mapTarget_ - mapPos_;
    if (d > -0.004f && d < 0.004f) {
        mapPos_ = (float)mapTarget_;
        KillTimer(hwnd_, 1);
    } else {
        mapPos_ += d * 0.24f;
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

bool MainWindow::mapMarkerPos(int slide, int idx, POINT& out) const {
    if (slide < 0 || slide > 1 || idx < 0 || idx >= 11) return false;
    RECT img = mapSlideImage(slide);
    if (img.right - img.left <= 0) return false;
    // 两张地图比例不同，同一批点位在各自图上各存一套相对坐标
    static const double relX[2][11] = {
        // 横版校园地图
        { 0.30, 0.62, 0.40, 0.25, 0.55, 0.70, 0.80, 0.65, 0.15, 0.88, 0.47 },
        // 竖版猫咪生活地图
        { 0.34, 0.62, 0.28, 0.20, 0.52, 0.44, 0.70, 0.58, 0.36, 0.76, 0.50 },
    };
    static const double relY[2][11] = {
        { 0.55, 0.30, 0.75, 0.85, 0.50, 0.40, 0.25, 0.60, 0.34, 0.66, 0.12 },
        { 0.30, 0.16, 0.63, 0.80, 0.46, 0.36, 0.68, 0.87, 0.90, 0.42, 0.09 },
    };
    out.x = img.left + (int)((img.right - img.left) * relX[slide][idx]);
    out.y = img.top  + (int)((img.bottom - img.top) * relY[slide][idx]);
    return true;
}

// 当前轮播停在哪一张（拖动过程中取最近的那张）
int MainWindow::mapCurSlide() const {
    int c = (int)(mapPos_ + 0.5f);
    return c < 0 ? 0 : (c > 1 ? 1 : c);
}

// 点击命中：返回点位 id
int MainWindow::mapHitMarker(int x, int y) const {
    if (!pointsMapView_) return -1;
    auto& pts = app_.points().all();
    int slide = mapCurSlide();
    for (size_t i = 0; i < pts.size() && i < 11; ++i) {
        POINT p;
        if (!mapMarkerPos(slide, (int)i, p)) continue;
        int dx = x - p.x, dy = y - p.y;
        if (dx * dx + dy * dy <= 16 * 16) return pts[i]->id();
    }
    return -1;
}

// 地图版：鼠标移到某个点位圆点上就带出该点位的信息卡
void MainWindow::onPointsMapHover(int x, int y) {
    // 拖动中、或者轮播没停稳的时候不做悬停判断
    if (currentPage_ != PAGE_POINTS || !pointsMapView_ || mapDragging_ ||
        mapPos_ < mapCurSlide() - 0.05f || mapPos_ > mapCurSlide() + 0.05f) {
        if (hoverPid_ != -1) { hoverPid_ = -1; InvalidateRect(hwnd_, nullptr, TRUE); }
        return;
    }
    auto& pts = app_.points().all();
    int slide = mapCurSlide();
    int found = -1;
    for (size_t i = 0; i < pts.size() && i < 11; ++i) {
        POINT p;
        if (!mapMarkerPos(slide, (int)i, p)) continue;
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
        // ===== 地图版：两张地图左右滑动切换（轮播）+ 点位标记 =====
        RECT areaRc = mapDeckRect();
        int deckSave = SaveDC(hdc);
        IntersectClipRect(hdc, areaRc.left, areaRc.top, areaRc.right, areaRc.bottom);

        static const wchar_t* mapTitle[2]  = { L"杭州校区校园地图 · 2026", L"猫咪生活地图 · 出没区域" };
        for (int i = 0; i < 2; ++i) {
            RECT p = mapSlidePanel(i);
            if (p.right < areaRc.left - 30 || p.left > areaRc.right + 30) continue;   // 完全滑出就不画
            Gdiplus::Bitmap* bmp = (i == 0 ? campusMap_ : campusMap2_);
            RECT img = mapSlideImage(i);

            // 面板底：柔和渐变，竖版地图两边的留白也算版面的一部分
            drawGradRound(hdc, p, RGB(0xFF, 0xFF, 0xFF), RGB(0xFB, 0xEE, 0xE3), 18);

            // 图片：投影 + 圆角相框 + 圆角裁切
            RECT card{ img.left - 8, img.top - 8, img.right + 8, img.bottom + 8 };
            RECT sh = card; OffsetRect(&sh, 0, 4);
            fillAlpha(hdc, sh, RGB(0xD9, 0xB8, 0x8F), 55, 16);
            drawRoundRect(hdc, card, clrCard, clrGold, 12);
            if (bmp) {
                // 位图在 MM_TEXT 下按物理像素绘制，裁切区也必须换算成物理像素，否则会把图裁掉一截
                HRGN imgRgn = CreateRoundRectRgn(px(img.left), py(img.top),
                                                 px(img.right) + 1, py(img.bottom) + 1, 16, 16);
                int imgSave = SaveDC(hdc);
                ExtSelectClipRgn(hdc, imgRgn, RGN_AND);
                drawBitmapScaled(hdc, bmp, img);
                RestoreDC(hdc, imgSave);
                DeleteObject(imgRgn);
            }

            // 顶部：标题胶囊（第一张海报自带标题，就不重复写了）+ 右上角页码
            if (i == 1) {
                RECT tp{ img.left + 14, img.top + 14, img.left + 210, img.top + 42 };
                fillAlpha(hdc, tp, RGB(0xFF, 0xFF, 0xFF), 234, 14);
                drawText(hdc, tp, mapTitle[i], clrText, 12, true, DT_CENTER | DT_VCENTER);
            }
            RECT pg{ img.right - 76, img.top + 14, img.right - 14, img.top + 42 };
            fillAlpha(hdc, pg, RGB(0xFF, 0xFF, 0xFF), 234, 14);
            drawText(hdc, pg, to_wstring(i + 1) + L" / 2", clrTextLt, 11, false, DT_CENTER | DT_VCENTER);

            // 竖版地图居中后两侧留白：各排两列竖排的「保护流浪猫」字样当装饰
            if (i == 1) {
                // 竖排：一个字占一格，从上往下写
                auto verticalText = [&](int x, int yTop, const wstring& s, COLORREF clr, int fs) {
                    int lh = fs + 14;
                    for (size_t k = 0; k < s.size(); ++k) {
                        wchar_t one[2] = { s[k], 0 };
                        RECT r{ x, yTop + (int)k * lh, x + fs + 10, yTop + (int)k * lh + lh };
                        drawText(hdc, r, one, clr, fs, true, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                    }
                };
                const wstring slogan = L"保护流浪猫";
                int colGap = 30;
                int groupW = 30 + colGap + 30;
                int midY = (img.top + img.bottom) / 2;
                // 左侧两列
                int leftBlank = img.left - p.left;
                if (leftBlank > 120) {
                    int x0 = p.left + (leftBlank - groupW) / 2;
                    verticalText(x0, midY - (int)((20 + 14) * 5) / 2, slogan, RGB(0xD9, 0x94, 0x8C), 20);
                    verticalText(x0 + 30 + colGap, midY - (int)((16 + 14) * 5) / 2 + 8,
                                 slogan, RGB(0xDF, 0xAE, 0x9E), 16);
                }
                // 右侧两列
                int rightBlank = p.right - img.right;
                if (rightBlank > 120) {
                    int x0 = img.right + (rightBlank - groupW) / 2;
                    verticalText(x0, midY - (int)((16 + 14) * 5) / 2 + 8, slogan, RGB(0xDF, 0xAE, 0x9E), 16);
                    verticalText(x0 + 30 + colGap, midY - (int)((20 + 14) * 5) / 2, slogan, RGB(0xD9, 0x94, 0x8C), 20);
                }
            }

            // ---- 点位标记：跟着各自那张地图一起滑动，点一下固定显示信息卡 ----
            auto& pts = app_.points().all();
            for (size_t k = 0; k < pts.size() && k < 11; ++k) {
                POINT mp;
                if (!mapMarkerPos(i, (int)k, mp)) break;
                int px = mp.x, py = mp.y;
                bool hot = (hoverPid_ == pts[k]->id() || mapSelPid_ == pts[k]->id());
                if (hot) {
                    // 悬停/选中：外圈柔光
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
                wstring label = wstring(L"#") + to_wstring(pts[k]->id()) + L" " + widen(pts[k]->name());
                // 横版图空间大：标签常显；竖版图窄：圆点里写编号，名字交给弹出的信息卡
                if (i == 0) {
                    RECT lr;
                    if (px + 165 <= img.right) {
                        lr = { px + 15, py - 11, px + 165, py + 11 };
                    } else {
                        lr = { px - 165, py - 11, px - 15, py + 11 };
                    }
                    drawRoundRect(hdc, lr, clrCard, hot ? clrWarn : RGB(0xEF, 0xDF, 0xD0), 9);
                    drawText(hdc, lr, label, clrText, 11, true,
                             DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                } else {
                    RECT nr{ px - 11, py - 11, px + 11, py + 11 };
                    drawText(hdc, nr, to_wstring(pts[k]->id()), RGB(0xFF, 0xFF, 0xFF), 10, true,
                             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
            }
        }

        // ---- 信息卡：鼠标悬停或点选的点位，跟着当前这张地图定位 ----
        int selPid = (hoverPid_ > 0) ? hoverPid_ : mapSelPid_;
        if (selPid > 0) {
            RECT mapRc = mapSlideImage(mapCurSlide());
            auto& pts = app_.points().all();
            const FeedingPoint* hp = nullptr;
            int hi = -1;
            for (size_t i = 0; i < pts.size() && i < 11; ++i)
                if (pts[i]->id() == selPid) { hp = pts[i].get(); hi = (int)i; break; }
            POINT mp;
            if (hp && hi >= 0 && mapMarkerPos(mapCurSlide(), hi, mp)) {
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
        RestoreDC(hdc, deckSave);

        // ---- 底部轮播控件：左右箭头 + 圆点指示 ----
        RECT bar, prevRc, nextRc, d0, d1;
        mapCtrlLayout(areaRc, bar, prevRc, nextRc, d0, d1);
        RECT barSh = bar; OffsetRect(&barSh, 0, 2);
        fillAlpha(hdc, barSh, RGB(0xD9, 0xB8, 0x8F), 45, 20);
        drawRoundRect(hdc, bar, RGB(0xFF, 0xFF, 0xFF), RGB(0xEF, 0xDF, 0xD0), 20);
        int cur = (int)(mapPos_ + 0.5f);
        drawText(hdc, prevRc, L"‹", cur > 0 ? clrAccentDk : RGB(0xD8, 0xC8, 0xB8), 18, true,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        drawText(hdc, nextRc, L"›", cur < 1 ? clrAccentDk : RGB(0xD8, 0xC8, 0xB8), 18, true,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        // 圆点指示：当前页那颗拉长成小胶囊、颜色更深
        for (int k = 0; k < 2; ++k) {
            RECT dot = (k == 0) ? d0 : d1;
            if (k == cur) { dot.left -= 3; dot.right += 3; }
            COLORREF dc = (k == cur) ? clrAccent : RGB(0xE8, 0xD8, 0xCC);
            drawRoundRect(hdc, dot, dc, dc, 6);
        }

        // 提示条
        RECT tr; tr.left = areaRc.left; tr.top = areaRc.bottom + 8;
        tr.right = areaRc.right; tr.bottom = tr.top + 24;
        drawText(hdc, tr, L"🗺 按住地图左右拖动 / 滚轮 / 点箭头切换两张地图 · 红点为投喂点位，点一下看详情",
                 clrTextLt, 12, false, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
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
        drawGradRound(hdc, ov, RGB(0xFF, 0xFF, 0xFF), RGB(0xFA, 0xEC, 0xE0), 16);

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
        int gridBottom = rc.bottom - 32;                        // 与 pointCardHeight 保持一致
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

            // 卡片内改用「上密下稳」的固定节奏：头部贴顶、统计居中、标签贴底，消掉中间空档
            drawBadgeIcon(hdc, cr.left + 40, cr.top + 46, 21, tone, 601 + i * 7);

            RECT nr{ cr.left + 74, cr.top + 26, cr.right - 14, cr.top + 54 };
            drawText(hdc, nr, widen(p->name()), clrText, 16, true,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            RECT lr{ cr.left + 74, cr.top + 54, cr.right - 14, cr.top + 76 };
            drawText(hdc, lr, widen(p->location()), clrTextLt, 12, false,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            // 头部与统计之间的细分隔线
            RECT dv{ cr.left + 16, cr.top + 90, cr.right - 16, cr.top + 91 };
            HBRUSH db = CreateSolidBrush(RGB(0xF6, 0xEA, 0xDF));
            FillRect(hdc, &dv, db);
            DeleteObject(db);

            int pct = p->stockPercent();
            // 该点位的投喂统计
            int feeds = 0, grams = 0;
            for (auto& r : app_.records().all()) {
                if (r->pointId() == p->id()) { ++feeds; grams += r->grams(); }
            }
            RECT mcR{ cr.left + 18, cr.top + 100, cr.right - 18, cr.top + 122 };
            drawText(hdc, mcR, L"🍚 累计投喂 " + to_wstring(feeds) + L" 次 · " + to_wstring(grams) + L" g",
                     clrTextLt, 12, false, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            int stockTop = cr.top + 128;
            RECT sr{ cr.left + 18, stockTop, cr.right - 58, stockTop + 20 };
            drawText(hdc, sr, L"库存 " + to_wstring(p->stockG()) + L" / " +
                     to_wstring(p->capacityG()) + L" g", clrText, 12, true,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            RECT pr{ cr.right - 54, stockTop, cr.right - 18, stockTop + 20 };
            drawText(hdc, pr, to_wstring(pct) + L"%", p->needsRefill() ? clrWarn : clrTextLt, 12, true,
                     DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

            RECT bar{ cr.left + 18, stockTop + 26, cr.right - 18, stockTop + 36 };
            drawRoundRect(hdc, bar, RGB(0xF0, 0xE1, 0xD4), RGB(0xF0, 0xE1, 0xD4), 5);
            int fillW = (bar.right - bar.left) * pct / 100;
            if (fillW > 3) {
                COLORREF fc = p->needsRefill() ? clrWarn : clrGold;
                RECT fb{ bar.left, bar.top, bar.left + fillW, bar.bottom };
                drawRoundRect(hdc, fb, fc, fc, 5);
            }

            // 底部标签：贴底，与进度条之间只留 18px
            int chipTop = cr.bottom - 38;
            if (chipTop < bar.bottom + 18) chipTop = bar.bottom + 18;
            wstring rt = L"低风险";
            if (p->risk() == FeedingPoint::MEDIUM) rt = L"中风险";
            else if (p->risk() == FeedingPoint::HIGH) rt = L"高风险";
            RECT rp2{ cr.left + 18, chipTop, cr.left + 82, chipTop + 22 };
            drawRoundRect(hdc, rp2, clrCardBg, tone, 10);
            drawText(hdc, rp2, rt, tone == clrGold ? RGB(0xB2, 0x8B, 0x5C) : tone, 11, true,
                     DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            if (!p->keeper().empty()) {
                RECT kp{ cr.left + 88, chipTop, cr.left + 176, chipTop + 22 };
                drawRoundRect(hdc, kp, clrCardBg, clrGold, 10);
                drawText(hdc, kp, L"👤 " + widen(p->keeper()), clrTextLt, 11, false,
                         DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
            RECT dr{ cr.right - 108, chipTop, cr.right - 18, chipTop + 22 };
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
            RECT fr{ left, rc.bottom - 28, right, rc.bottom - 8 };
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
    int gridBottom = rc.bottom - 6 - 26;   // rc 已扣掉工具栏/状态栏，这里只预留翻页提示
    const int cardGap = 14, cardH = 152;
    int h = gridBottom - gridTop;
    if (h <= 0) return 0;
    return ((h + cardGap) / (cardH + cardGap)) * 3;
}

// 点位卡片高度按可视区拉伸，避免底部留白
int MainWindow::pointCardHeight(const RECT& rc) const {
    int gridTop = titleBarH_ + 8 + 84 + 14;
    int gridBottom = rc.bottom - 6 - 26;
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
    RECT rc = clientRect();
    rc.top = titleBarH_;
    rc.bottom -= toolBarH_ + statusBarH_;
    return rc;
}

// 逻辑客户区：物理客户区按缩放比例换算，所有绘制/命中共用
RECT MainWindow::clientRect() const {
    RECT rc; GetClientRect(hwnd_, &rc);
    RECT v{ 0, 0,
            (LONG)(rc.right / (uiScaleX_ > 0.01f ? uiScaleX_ : 1.0f)),
            (LONG)(rc.bottom / (uiScaleY_ > 0.01f ? uiScaleY_ : 1.0f)) };
    return v;
}

int MainWindow::catRowsPerPage(const RECT& rc) const {
    int top = titleBarH_ + margin_;
    int bottom = rc.bottom - 6 - 28;   // rc 已扣掉工具栏/状态栏，预留翻页提示
    int h = bottom - top;
    const int cardH = 130;
    if (h <= 0) return 0;
    return (h + gap_) / (cardH + gap_);
}

// 卡片高度按可视区拉伸，避免底部大片留白
int MainWindow::catCardHeight(const RECT& rc) const {
    int top = titleBarH_ + margin_;
    int bottom = rc.bottom - 6 - 28;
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

        drawGradRound(hdc, cr, RGB(0xFF, 0xFF, 0xFF), RGB(0xFB, 0xEE, 0xE3), 12);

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

        // 左侧照片：随卡片高度自适应（铺满纵向留白）
        int cardH2 = cr.bottom - cr.top;
        int ph = cardH2 - 24;
        if (ph > 132) ph = 132;
        if (ph < 64) ph = 64;
        RECT photoRc;
        photoRc.left   = cr.left + 14;
        photoRc.top    = cr.top + (cardH2 - ph) / 2;
        photoRc.right  = photoRc.left + ph;
        photoRc.bottom = photoRc.top + ph;
        // 画照片底框
        HBRUSH pb = CreateSolidBrush(clrCardBg);
        FillRect(hdc, &photoRc, pb);
        DeleteObject(pb);
        // 绘制猫咪照片（cur 对应照片缓存）
        drawImageByIdx(hdc, cur, photoRc);

        // 右侧信息区：昵称 + 属性行 + 发现地/志愿者 + 累计投喂
        int tx = photoRc.right + 14;
        int tright = cr.right - 16;
        // 右侧累计数据小面板（按名字匹配流水记录）
        int feeds = 0, grams = 0;
        for (auto& r : app_.records().all()) {
            if (widen(r->catRef()) == widen(c->name())) { ++feeds; grams += r->grams(); }
        }
        int panelW = 92;
        RECT pn{ tright - panelW, cr.top + (cardH2 - 46) / 2, tright, cr.top + (cardH2 - 46) / 2 + 46 };
        drawRoundRect(hdc, pn, clrCardBg, RGB(0xF2, 0xE4, 0xD8), 10);
        RECT pv{ pn.left, pn.top + 6, pn.right, pn.top + 30 };
        drawText(hdc, pv, to_wstring(grams) + L" g", clrAccentDk, 15, true,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        RECT pl{ pn.left, pn.top + 28, pn.right, pn.bottom - 4 };
        drawText(hdc, pl, L"累计投喂 · " + to_wstring(feeds) + L" 次", clrTextLt, 10, false,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        tright = pn.left - 14;

        // 昵称（粗体）
        RECT nr; nr.left = tx; nr.top = photoRc.top; nr.right = tright; nr.bottom = nr.top + 26;
        drawText(hdc, nr, widen(c->name()), clrText, 18, true, DT_LEFT | DT_TOP);

        // 属性行
        RECT dr; dr.left = tx; dr.top = nr.bottom + 2; dr.right = tright; dr.bottom = dr.top + 20;
        wstring info = widen(c->furColor()) + L" · " + widen(c->gender())
                     + L" · " + widen(Cat::healthText(c->health()))
                     + L" · " + (c->sterilized() ? L"已绝育" : L"未绝育");
        drawText(hdc, dr, info, clrTextLt, 12, false,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // 发现地 / 志愿者（补齐卡片下半部分）
        RECT fr2; fr2.left = tx; fr2.top = dr.bottom + 2; fr2.right = tright; fr2.bottom = fr2.top + 18;
        wstring extra = L"📍 " + (c->foundPlace().empty() ? wstring(L"发现地待补") : widen(c->foundPlace()));
        extra += L"   👤 " + (c->volunteer().empty() ? wstring(L"待认领") : widen(c->volunteer()));
        drawText(hdc, fr2, extra, clrTextLt, 11, false,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // 备注（有则显示）
        if (!c->note().empty()) {
            RECT mr; mr.left = tx; mr.top = fr2.bottom + 1; mr.right = tright;
            mr.bottom = photoRc.bottom;
            drawText(hdc, mr, widen(c->note()), clrTextLt, 11, false,
                     DT_LEFT | DT_TOP | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }
    if (cats.empty()) {
        RECT er; er.left = sidebarW_ + margin_; er.top = titleBarH_ + margin_;
        er.right = rc.right - margin_; er.bottom = titleBarH_ + 80;
        drawRoundRect(hdc, er, clrCardBg, clrGold, 12);
        drawText(hdc, er, L"暂无猫咪档案，点下方「+ 新增」为流浪猫建档",
                 clrTextLt, 14, false, DT_CENTER | DT_VCENTER);
    } else if (totalRows > rows) {
        RECT fr; fr.left = sidebarW_ + margin_; fr.right = rc.right - margin_;
        fr.top = rc.bottom - 30; fr.bottom = fr.top + 20;
        drawText(hdc, fr, L"第 " + to_wstring(firstIdx + 1) + L" - " +
                 to_wstring((lastIdx < (int)cats.size() ? lastIdx : (int)cats.size())) +
                 L" 只 / 共 " + to_wstring((int)cats.size()) + L" 只 · 鼠标滚轮翻页",
                 clrTextLt, 12, false, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
}

// 投喂流水页：顶部搜索筛选区 + 表头列表（行可点击选中，滚轮翻页）
void MainWindow::drawRecordsPage(HDC hdc, RECT rc) {
    auto& recs = app_.records().all();
    vector<int> fIdx = filteredRecordIdx();
    int fTotal = (int)fIdx.size();

    int left  = sidebarW_ + margin_;
    int right = rc.right - margin_;
    int top   = titleBarH_ + 8;

    // ---------- 顶部筛选区：关键词 + 4 个下拉框 + 重置 ----------
    const int fH = 92;                       // 与 recordRowRect 的硬编码保持一致
    RECT fRc{ left, top, right, top + fH };
    drawGradRound(hdc, fRc, RGB(0xFF, 0xFF, 0xFF), RGB(0xFB, 0xEF, 0xE4), 14);
    recHitRects_.clear();
    recHitTypes_.clear();

    const int fy1 = top + 12, fh = 32;        // 第一行：关键词 + 下拉
    const int fy2 = fy1 + fh + 8;             // 第二行：重置 + 结果统计

    // 关键词输入框底槽（真正的输入由 recSearchEdit_ 覆盖在上面，文字垂直居中）
    RECT kwRc{ left + 16, fy1, left + 16 + 236, fy1 + fh };
    drawRoundRect(hdc, kwRc, clrCardBg, RGB(0xE9, 0xD8, 0xC8), 16);
    recKwRect_ = kwRc;

    // 4 个下拉胶囊（点击展开选项浮层）
    struct ChipDef { wstring text; int type; bool active; int w; };
    vector<ChipDef> chips;
    chips.push_back({ recPointFilter_.empty() ? wstring(L"点位：全部")
                                              : L"点位：" + widen(recPointFilter_),
                      0, !recPointFilter_.empty(), 156 });
    chips.push_back({ recVolFilter_.empty() ? wstring(L"志愿者：全部")
                                            : L"志愿者：" + widen(recVolFilter_),
                      1, !recVolFilter_.empty(), 152 });
    chips.push_back({ recCatFilter_.empty() ? wstring(L"猫咪：全部")
                                            : L"猫咪：" + widen(recCatFilter_),
                      2, !recCatFilter_.empty(), 146 });
    const wchar_t* dTxt[3] = { L"日期：全部", L"日期：近 7 日", L"日期：今日" };
    chips.push_back({ dTxt[recDateFilter_], 3, recDateFilter_ != 0, 138 });

    int chipX = kwRc.right + 10;
    for (auto& c : chips) {
        bool open = (recDropOpen_ == c.type);
        RECT cr{ chipX, fy1, chipX + c.w, fy1 + fh };
        drawRoundRect(hdc, cr, (c.active || open) ? RGB(0xFB, 0xE7, 0xDD) : clrCardBg,
                      (c.active || open) ? clrAccentDk : RGB(0xE9, 0xD8, 0xC8), 16);
        drawText(hdc, RECT{ cr.left + 12, cr.top, cr.right - 26, cr.bottom }, c.text,
                 (c.active || open) ? clrAccentDk : clrTextLt, 12, c.active,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        // 右侧小箭头（展开时朝上）
        drawText(hdc, RECT{ cr.right - 26, cr.top, cr.right - 10, cr.bottom },
                 open ? L"▲" : L"▾", (c.active || open) ? clrAccentDk : clrTextLt, 9, false,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        recHitRects_.push_back(cr);
        recHitTypes_.push_back(c.type);
        chipX = cr.right + 10;
    }

    // 第二行：重置 + 操作提示 + 结果统计
    RECT rbRc{ left + 16, fy2, left + 16 + 104, fy2 + 28 };
    drawRoundRect(hdc, rbRc, clrCardBg, RGB(0xE9, 0xD8, 0xC8), 14);
    drawText(hdc, rbRc, L"↺ 重置筛选", clrTextLt, 12, false,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    recHitRects_.push_back(rbRc);
    recHitTypes_.push_back(5);

    RECT tipRc{ rbRc.right + 14, fy2, right - 240, fy2 + 28 };
    drawText(hdc, tipRc, L"点下拉框选条件，关键词实时筛选",
             RGB(0xB7, 0xA2, 0x94), 12, false,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    RECT rtRc{ right - 240, fy2, right - 16, fy2 + 28 };
    drawText(hdc, rtRc,
             L"共 " + to_wstring(recs.size()) + L" 条 · 命中 " + to_wstring(fTotal) + L" 条",
             clrTextLt, 12, false, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    // ---------- 主卡：表头 + 流水行 ----------
    int mainTop = top + fH + 16;
    RECT mainRc{ left, mainTop, right, rc.bottom - 10 };
    drawGradRound(hdc, mainRc, RGB(0xFF, 0xFF, 0xFF), RGB(0xFB, 0xEE, 0xE3), 14);

    RECT hd{ mainRc.left + 22, mainRc.top + 16, mainRc.right - 150, mainRc.top + 44 };
    drawText(hdc, hd, L"🍚 投喂流水", clrText, 17, true,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT badge{ mainRc.right - 142, mainRc.top + 17, mainRc.right - 16, mainRc.top + 43 };
    drawRoundRect(hdc, badge, clrCardBg, clrGold, 13);
    drawText(hdc, badge, L"筛选结果 " + to_wstring(fTotal) + L" 条", clrTextLt, 13, false,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // 列坐标（相对主卡）
    int c1 = mainRc.left + 24;    // 时间
    int c2 = mainRc.left + 214;   // 点位
    int c3 = mainRc.left + 414;   // 志愿者
    int c4 = mainRc.left + 564;   // 克数
    int c5 = mainRc.left + 754;   // 见到猫咪（与左侧各列保持相近的间距）

    // 表头条
    RECT th{ mainRc.left + 16, mainRc.top + 52, mainRc.right - 16, mainRc.top + 88 };
    drawRoundRect(hdc, th, clrCardBg, RGB(0xF2, 0xE2, 0xD4), 10);
    int thTop = th.top + 4, thBottom = th.bottom - 4;
    drawText(hdc, RECT{ c1, thTop, c2 - 10, thBottom }, L"投喂时间", clrTextLt, 13, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawText(hdc, RECT{ c2, thTop, c3 - 10, thBottom }, L"投喂点位", clrTextLt, 13, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawText(hdc, RECT{ c3, thTop, c4 - 10, thBottom }, L"志愿者", clrTextLt, 13, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawText(hdc, RECT{ c4, thTop, c5 - 10, thBottom }, L"克数", clrTextLt, 13, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    drawText(hdc, RECT{ c5, thTop, mainRc.right - 24, thBottom }, L"见到猫咪", clrTextLt, 13, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // 行（已按时间倒序，直接顺着取）
    int rows = recordsRowsPerPage(rc);
    int total = fTotal;
    if (recScroll_ > total - rows) recScroll_ = total - rows;
    if (recScroll_ < 0) recScroll_ = 0;

    int shown = 0;
    for (int k = recScroll_; k < total && shown < rows; ++k, ++shown) {
        int idx = fIdx[k];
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
        drawText(hdc, er, recs.empty()
                     ? wstring(L"还没有投喂记录，去「投喂点位」喂一喂毛孩子吧～")
                     : wstring(L"没有符合条件的记录，试试清空关键词或点「↺ 重置」～"),
                 clrTextLt, 14, false, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    } else if (total > rows) {
        RECT fr{ mainRc.left + 24, mainRc.bottom - 34, mainRc.right - 24, mainRc.bottom - 12 };
        drawText(hdc, fr,
                 L"第 " + to_wstring(recScroll_ + 1) + L" - " + to_wstring(recScroll_ + shown) +
                 L" 条 / 共 " + to_wstring(total) + L" 条 · 鼠标滚轮翻页 · 点击行选中后点「✕ 删除」",
                 clrTextLt, 12, false, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }

    // ---------- 展开的下拉浮层（最后绘制，浮在表格之上）----------
    recDropItemRects_.clear();
    if (recDropOpen_ >= 0) {
        vector<wstring> opts = recordDropOptions(recDropOpen_);
        int anchor = -1;
        for (size_t i = 0; i < recHitTypes_.size(); ++i)
            if (recHitTypes_[i] == recDropOpen_) { anchor = (int)i; break; }
        if (anchor >= 0 && !opts.empty()) {
            RECT an = recHitRects_[anchor];
            int itemH = 32;
            int w = an.right - an.left; if (w < 152) w = 152;
            int h = (int)opts.size() * itemH + 12;
            int dx = an.left, dy = an.bottom + 6;
            if (dy + h > rc.bottom - 8) dy = an.top - 6 - h;
            RECT dd{ dx, dy, dx + w, dy + h };
            // 阴影 + 白卡
            RECT sh{ dd.left + 3, dd.top + 4, dd.right + 3, dd.bottom + 4 };
            drawRoundRect(hdc, sh, RGB(0xEC, 0xDD, 0xD0), RGB(0xEC, 0xDD, 0xD0), 12);
            drawRoundRect(hdc, dd, clrCard, RGB(0xE2, 0xCD, 0xBB), 12);
            int iy = dd.top + 6;
            for (int i = 0; i < (int)opts.size(); ++i, iy += itemH) {
                RECT ir{ dd.left + 6, iy, dd.right - 6, iy + itemH };
                bool cur = recordDropIsCurrent(recDropOpen_, i);
                if (cur)        drawRoundRect(hdc, ir, RGB(0xFB, 0xE7, 0xDD), RGB(0xFB, 0xE7, 0xDD), 10);
                else if (i == recDropHover_)
                                drawRoundRect(hdc, ir, clrCardBg, clrCardBg, 10);
                drawText(hdc, RECT{ ir.left + 10, ir.top, ir.right - 10, ir.bottom }, opts[i],
                         cur ? clrAccentDk : clrText, 13, cur,
                         DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                recDropItemRects_.push_back(ir);
            }
        }
    }
}

// 流水行矩形（绘制与命中共用）
RECT MainWindow::recordRowRect(const RECT& rc, int shownIdx) const {
    int left  = sidebarW_ + margin_;
    int right = rc.right - margin_;
    int rowsTop = titleBarH_ + 8 + 92 + 16 + 88;   // 筛选区高 + 间距 + 表头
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

// 投喂流水页：点击下拉选项 / 筛选胶囊 / 行选中
void MainWindow::onRecordsPageClick(int x, int y) {
    if (currentPage_ != PAGE_RECORDS) return;

    // 0) 下拉浮层展开中：先处理选项，点空白处收起（吞掉这次点击）
    if (recDropOpen_ >= 0) {
        for (size_t i = 0; i < recDropItemRects_.size(); ++i) {
            RECT ir = recDropItemRects_[i];
            if (x >= ir.left && x < ir.right && y >= ir.top && y < ir.bottom) {
                int t = recDropOpen_;
                recDropOpen_ = -1;
                recDropHover_ = -1;
                recScroll_ = 0;
                chooseRecordDropOption(t, (int)i);
                return;
            }
        }
        recDropOpen_ = -1;
        recDropHover_ = -1;
        InvalidateRect(hwnd_, nullptr, TRUE);
        return;
    }

    // 1) 筛选区：下拉胶囊 / 重置
    for (size_t i = 0; i < recHitRects_.size() && i < recHitTypes_.size(); ++i) {
        RECT hr = recHitRects_[i];
        if (x < hr.left || x >= hr.right || y < hr.top || y >= hr.bottom) continue;
        int t = recHitTypes_[i];
        if (t >= 0 && t <= 3) { toggleRecordDrop(t); return; }
        if (t == 5) { resetRecordFilters(); return; }
    }

    // 2) 关键词胶囊：点空白处也聚焦输入框（聚焦后占位提示自动隐藏）
    if (x >= recKwRect_.left && x < recKwRect_.right &&
        y >= recKwRect_.top && y < recKwRect_.bottom) {
        if (recSearchEdit_) SetFocus(recSearchEdit_);
        return;
    }

    // 3) 流水行
    RECT rc = contentRect();
    auto& recs = app_.records().all();
    vector<int> fIdx = filteredRecordIdx();
    int total = (int)fIdx.size();
    int rows = recordsRowsPerPage(rc);
    for (int shown = 0; shown < rows; ++shown) {
        int k = recScroll_ + shown;
        if (k >= total) break;
        RECT row = recordRowRect(rc, shown);
        if (x >= row.left && x < row.right && y >= row.top && y < row.bottom) {
            auto& r = recs[fIdx[k]];
            selectedRecordId_ = r->id();
            setStatus(L"已选中流水：" + widen(r->pointName()) + L" · " + widen(r->dateTime())
                      + L" · 可点「✕ 删除」");
            InvalidateRect(hwnd_, nullptr, TRUE);
            return;
        }
    }
}

// 下拉项悬停高亮
void MainWindow::onRecordsHover(int x, int y) {
    if (currentPage_ != PAGE_RECORDS || recDropOpen_ < 0) return;
    int hover = -1;
    for (size_t i = 0; i < recDropItemRects_.size(); ++i) {
        RECT ir = recDropItemRects_[i];
        if (x >= ir.left && x < ir.right && y >= ir.top && y < ir.bottom) { hover = (int)i; break; }
    }
    if (hover != recDropHover_) {
        recDropHover_ = hover;
        InvalidateRect(hwnd_, nullptr, TRUE);
    }
}

// 下拉候选值（不含“全部”）
vector<string> MainWindow::recordDropValues(int type) const {
    vector<string> vals;
    if (type == 0) {
        for (auto& p : app_.points().all()) {
            bool dup = false;
            for (auto& v : vals) if (v == p->name()) { dup = true; break; }
            if (!dup) vals.push_back(p->name());
        }
    } else if (type == 1 || type == 2) {
        for (auto& r : app_.records().all()) {
            string v = (type == 1) ? r->volunteer() : r->catRef();
            if (v.empty()) continue;
            bool dup = false;
            for (auto& o : vals) if (o == v) { dup = true; break; }
            if (!dup) vals.push_back(v);
        }
    }
    return vals;
}

// 下拉显示项（首项固定为“全部”）
vector<wstring> MainWindow::recordDropOptions(int type) const {
    vector<wstring> opts;
    opts.push_back(L"全部");
    if (type == 3) {
        opts.push_back(L"近 7 日");
        opts.push_back(L"今日");
    } else {
        for (auto& v : recordDropValues(type)) opts.push_back(widen(v));
    }
    return opts;
}

bool MainWindow::recordDropIsCurrent(int type, int idx) const {
    if (type == 3) return recDateFilter_ == idx;
    const string& cur = (type == 0) ? recPointFilter_ : (type == 1 ? recVolFilter_ : recCatFilter_);
    if (idx == 0) return cur.empty();
    vector<string> vals = recordDropValues(type);
    return idx - 1 < (int)vals.size() && vals[idx - 1] == cur;
}

void MainWindow::chooseRecordDropOption(int type, int idx) {
    if (type == 3) {
        recDateFilter_ = (idx >= 0 && idx <= 2) ? idx : 0;
    } else {
        string val;
        if (idx > 0) {
            vector<string> vals = recordDropValues(type);
            if (idx - 1 < (int)vals.size()) val = vals[idx - 1];
        }
        if (type == 0)      recPointFilter_ = val;
        else if (type == 1) recVolFilter_   = val;
        else                recCatFilter_   = val;
    }
    recScroll_ = 0;
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MainWindow::toggleRecordDrop(int type) {
    recDropOpen_ = (recDropOpen_ == type) ? -1 : type;
    recDropHover_ = -1;
    InvalidateRect(hwnd_, nullptr, TRUE);
}

// 按当前筛选条件过滤记录，返回原数组中的下标（保持原顺序）
vector<int> MainWindow::filteredRecordIdx() const {
    vector<int> out;
    auto& recs = app_.records().all();
    const string today = AppController::todayString();
    string cutoff = today;                      // 近 7 日的起点日期
    if (today.size() >= 10) {
        struct tm t = {};
        t.tm_year = atoi(today.substr(0, 4).c_str()) - 1900;
        t.tm_mon  = atoi(today.substr(5, 2).c_str()) - 1;
        t.tm_mday = atoi(today.substr(8, 2).c_str());
        t.tm_hour = 12;
        time_t tt = mktime(&t);
        tt -= (time_t)6 * 86400;
        struct tm* rt = localtime(&tt);
        char buf[16] = {};
        if (rt && strftime(buf, sizeof(buf), "%Y-%m-%d", rt)) cutoff = buf;
    }

    wstring kw = recKeyword_;
    for (auto& ch : kw) ch = (wchar_t)towlower(ch);

    for (int i = 0; i < (int)recs.size(); ++i) {
        auto& r = recs[i];
        if (!recPointFilter_.empty() && r->pointName() != recPointFilter_) continue;
        if (!recVolFilter_.empty()   && r->volunteer() != recVolFilter_)   continue;
        if (!recCatFilter_.empty()   && r->catRef()    != recCatFilter_)   continue;

        string d = r->dateTime().size() >= 10 ? r->dateTime().substr(0, 10) : r->dateTime();
        if (recDateFilter_ == 2 && d != today) continue;
        if (recDateFilter_ == 1 && d < cutoff) continue;

        if (!kw.empty()) {
            wstring hay = widen(r->pointName() + " " + r->volunteer() + " " + r->catRef()
                                + " " + r->note() + " " + r->dateTime());
            for (auto& ch : hay) ch = (wchar_t)towlower(ch);
            if (hay.find(kw) == wstring::npos) continue;
        }
        out.push_back(i);
    }
    // 按投喂时间倒序（最新在最前）
    std::stable_sort(out.begin(), out.end(), [&recs](int a, int b) {
        return recs[a]->dateTime() > recs[b]->dateTime();
    });
    return out;
}

void MainWindow::resetRecordFilters() {
    recKeyword_.clear();
    recPointFilter_.clear();
    recVolFilter_.clear();
    recCatFilter_.clear();
    recDateFilter_ = 0;
    recScroll_ = 0;
    recDropOpen_ = -1;
    recDropHover_ = -1;
    if (recSearchEdit_) SetWindowTextW(recSearchEdit_, L"");
    setStatus(L"筛选条件已重置");
    InvalidateRect(hwnd_, nullptr, TRUE);
}

// ---- 提醒清单：生成/布局/命中/标记完成 ----
RECT MainWindow::alertPanelRect() const {
    RECT cr = clientRect();
    int left  = sidebarW_ + margin_;
    int right = cr.right - margin_;
    int top   = titleBarH_ + 8;
    int mainTop = top + 96 + 16;                     // 顶部 4 个 KPI 卡之后
    int mainBottom = cr.bottom - toolBarH_ - statusBarH_ - 10;
    int leftW = (right - left) * 62 / 100;
    return RECT{ left, mainTop, left + leftW, mainBottom };
}

RECT MainWindow::alertBtnRect(const RECT& panel, int slot) const {
    int rowTop = panel.top + 52 + slot * 58;
    return RECT{ panel.right - 108, rowTop + 17, panel.right - 20, rowTop + 41 };
}

// 右侧小贴士面板：与 drawAlertsPage 的 rp 完全一致
RECT MainWindow::alertSideRect() const {
    RECT cr = clientRect();
    int left  = sidebarW_ + margin_;
    int right = cr.right - margin_;
    int top   = titleBarH_ + 8;
    int mainTop = top + 96 + 16;
    int mainBottom = cr.bottom - toolBarH_ - statusBarH_ - 10;
    int leftW = (right - left) * 62 / 100;
    return RECT{ left + leftW + 16, mainTop, right, mainBottom };
}

// 第 i 条小贴士右侧那个胶囊按钮
RECT MainWindow::alertTipPillRect(const RECT& panel, int i) const {
    int rr = panel.right - 20;
    int ry = panel.top + 16 + 84 + i * 48;
    return RECT{ rr - 94, ry + 9, rr, ry + 33 };
}

int MainWindow::alertTipHit(int x, int y) const {
    RECT panel = alertSideRect();
    for (int i = 0; i < 3; ++i) {
        RECT r = alertTipPillRect(panel, i);
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return i;
    }
    return -1;
}

vector<MainWindow::AlertRow> MainWindow::buildAlertRows() const {
    const auto today = AppController::todayString();
    auto notes = app_.notifications().generate(today, app_.cats());

    vector<AlertRow> rows;
    for (const auto& n : notes) {
        wstring msg = widen(n);
        // 点过「完成」的提醒不再出现
        bool done = false;
        for (const auto& k : alertDone_) if (k == msg) { done = true; break; }
        if (done) continue;

        AlertRow row;
        row.key = msg;

        // 去掉开头的 emoji，只留正文
        wstring body = msg;
        if (body.size() > 1 && body[0] >= 0xD800 && body[0] <= 0xDBFF) body.erase(0, 2);
        while (!body.empty() && body[0] == L' ') body.erase(0, 1);

        // 拆点位名/猫咪名作标题
        row.title = L"系统提醒";
        size_t qa = body.find(L"「"), qb = body.find(L"」");
        if (qa != wstring::npos && qb != wstring::npos && qb > qa) {
            row.title = body.substr(qa + 1, qb - qa - 1);
            body = body.substr(qb + 1);
            while (!body.empty() && (body[0] == L'，' || body[0] == L' ')) body.erase(0, 1);
        }
        row.body = body;

        row.tone = clrGreen; row.tag = L"一切正常";
        if (msg.find(L"💧") != wstring::npos)      { row.tone = clrGold;     row.tag = L"需补粮"; }
        else if (msg.find(L"⏰") != wstring::npos) { row.tone = clrWarn;     row.tag = L"需巡点"; }
        else if (msg.find(L"🩺") != wstring::npos) { row.tone = clrAccentDk; row.tag = L"需关注"; }
        rows.push_back(row);
    }
    return rows;
}

int MainWindow::alertBtnHit(int x, int y) const {
    RECT panel = alertPanelRect();
    auto rows = buildAlertRows();
    for (int k = 0; k < ALERT_VISIBLE; ++k) {
        int i = alertScroll_ + k;
        if (i >= (int)rows.size()) break;
        RECT r = alertBtnRect(panel, k);
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return i;
    }
    return -1;
}

void MainWindow::completeAlert(int idx) {
    auto rows = buildAlertRows();
    if (idx < 0 || idx >= (int)rows.size()) return;
    alertDone_.push_back(rows[idx].key);
    alertHover_ = -1;
    // 划掉后整体上移，滚动位置不够就收回来
    int total = (int)rows.size() - 1;
    int maxScroll = total - ALERT_VISIBLE;
    if (maxScroll < 0) maxScroll = 0;
    if (alertScroll_ > maxScroll) alertScroll_ = maxScroll;
    setStatus(L"✅ 已完成一条提醒：" + rows[idx].title);
    InvalidateRect(hwnd_, nullptr, TRUE);
}

// 提醒中心：顶部 KPI 统计 + 左侧提醒清单 + 右侧救助小贴士
void MainWindow::drawAlertsPage(HDC hdc, RECT rc) {
    const auto today = AppController::todayString();
    auto notes = app_.notifications().generate(today, app_.cats());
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
        drawGradRound(hdc, cr, RGB(0xFF, 0xFF, 0xFF), RGB(0xFB, 0xEE, 0xE3), 14);   // 与仪表盘一致的渐层卡片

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
    // 提醒中心：改成和仪表盘同一套渐层卡片（白 -> 暖米），不再是纯线稿
    drawGradRound(hdc, lp, RGB(0xFF, 0xFF, 0xFF), RGB(0xFB, 0xEE, 0xE3), 14);
    drawGradRound(hdc, rp, RGB(0xFF, 0xFF, 0xFF), RGB(0xFA, 0xEE, 0xE2), 14);

    // ---- 左侧：提醒清单 ----
    RECT lh{ lp.left + 22, lp.top + 16, lp.right - 112, lp.top + 44 };
    drawText(hdc, lh, L"🔔 提醒清单", clrText, 17, true,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    // 清单按条渲染：一屏 5 条，滚轮下滑；点右侧「完成」划掉该条，下面的行自动上移
    auto rows = buildAlertRows();
    int total = (int)rows.size();
    int maxScroll = total - ALERT_VISIBLE;
    if (maxScroll < 0) maxScroll = 0;
    if (alertScroll_ > maxScroll) alertScroll_ = maxScroll;
    if (alertScroll_ < 0) alertScroll_ = 0;

    RECT badge{ lp.right - 104, lp.top + 17, lp.right - 16, lp.top + 43 };
    drawRoundRect(hdc, badge, clrBg, clrGold, 13);
    drawText(hdc, badge, L"共 " + to_wstring(total) + L" 条", clrTextLt, 13, false,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    int rowTop = lp.top + 52;
    const int rowH = 58;
    for (int k = 0; k < ALERT_VISIBLE; ++k) {
        int i = alertScroll_ + k;
        if (i >= total) break;
        const AlertRow& row = rows[i];

        // 分隔线
        RECT ln{ lp.left + 20, rowTop + rowH - 1, lp.right - 20, rowTop + rowH };
        HBRUSH lb = CreateSolidBrush(RGB(0xF3, 0xE5, 0xD9));
        FillRect(hdc, &ln, lb);
        DeleteObject(lb);

        // 图标圆底 + 随机小猫图案
        int cx = lp.left + 48, cy = rowTop + rowH / 2;
        drawBadgeIcon(hdc, cx, cy, 18, row.tone, 307 + i * 17);

        // 标题 + 描述
        RECT nr{ cx + 32, rowTop + 7, lp.right - 176, rowTop + 29 };
        drawText(hdc, nr, row.title, clrText, 15, true,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        RECT mr{ cx + 32, rowTop + 29, lp.right - 176, rowTop + 51 };
        drawText(hdc, mr, row.body, clrTextLt, 13, false,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // 类型胶囊
        COLORREF tagTxt = (row.tone == clrGold) ? RGB(0xB2, 0x8B, 0x5C) : row.tone;
        RECT tagRc{ lp.right - 170, rowTop + 18, lp.right - 114, rowTop + 40 };
        drawRoundRect(hdc, tagRc, clrBg, row.tone, 11);
        drawText(hdc, tagRc, row.tag, tagTxt, 12, true, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        // 「完成」按钮：点一下这条就算处理完，整行移除
        RECT pill = alertBtnRect(lp, k);
        bool hover = (alertHover_ == i);
        drawRoundRect(hdc, pill, hover ? RGB(0xFB, 0xE6, 0xDE) : clrBg, row.tone, 12);
        drawText(hdc, pill, L"✔ 完成", tagTxt, 12, true,
                 DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        rowTop += rowH;
    }

    // 可滚动时右侧给一条细滚动条，提示还能往下滑
    if (total > ALERT_VISIBLE) {
        int barTop = lp.top + 54, barBottom = lp.top + 54 + ALERT_VISIBLE * rowH - 4;
        RECT track{ lp.right - 14, barTop, lp.right - 10, barBottom };
        drawRoundRect(hdc, track, RGB(0xF7, 0xE9, 0xDD), RGB(0xF0, 0xDE, 0xCE), 2);
        int trackH = barBottom - barTop;
        int thumbH = trackH * ALERT_VISIBLE / total;
        if (thumbH < 24) thumbH = 24;
        int thumbTop = barTop + (trackH - thumbH) * alertScroll_ / max(1, maxScroll);
        RECT thumb{ track.left, thumbTop, track.right, thumbTop + thumbH };
        drawRoundRect(hdc, thumb, RGB(0xE0, 0xB9, 0x8E), RGB(0xE0, 0xB9, 0x8E), 2);
    }

    // 底部提示
    if (total > ALERT_VISIBLE) {
        RECT fr{ lp.left + 22, rowTop, lp.right - 20, rowTop + 22 };
        drawText(hdc, fr, L"🖱 滚轮上下滑动查看全部提醒 · 已完成 " +
                 to_wstring((int)alertDone_.size()) + L" 条",
                 clrTextLt, 12, false, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        rowTop += 22;
    } else if (!alertDone_.empty()) {
        RECT fr{ lp.left + 22, rowTop, lp.right - 20, rowTop + 22 };
        drawText(hdc, fr, L"✅ 已完成 " + to_wstring((int)alertDone_.size()) + L" 条提醒",
                 clrTextLt, 12, false, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        rowTop += 22;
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

        RECT pr = alertTipPillRect(rp, (int)i);
        bool sel = (tipFocus_ == (int)i);
        drawRoundRect(hdc, pr, sel ? RGB(0xFB, 0xE6, 0xDE) : clrBg, tips[i].tone, 12);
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

    // 底部提示框：点上面的小贴士按钮，这里显示对应明细
    int boxTop = rp.bottom - (tipFocus_ >= 0 ? 150 : 88);
    RECT tip{ rl, boxTop, rr, rp.bottom - 18 };
    COLORREF boxTone = clrGold;
    if (tipFocus_ == 1) boxTone = clrWarn;
    else if (tipFocus_ == 2) boxTone = clrAccentDk;
    drawRoundRect(hdc, tip, clrBg, boxTone, 12);

    RECT tt{ tip.left + 16, tip.top + 10, tip.right - 14, tip.bottom - 8 };
    if (tipFocus_ < 0) {
        drawText(hdc, tt, L"🐱 点上面的小贴士，这里会列出对应的点位与猫咪；\n投喂完记得去「投喂记录」打卡，让每一次投喂都有迹可循～",
                 clrTextLt, 13, false, DT_LEFT | DT_TOP | DT_WORDBREAK);
    } else {
        const wchar_t* tagName[3] = { L"需补粮", L"需巡点", L"需关注" };
        const wchar_t* headIcon[3] = { L"💧", L"🕐", L"🩺" };
        const wchar_t* emptyHint[3] = {
            L"所有点位库存都充足，暂时不用补粮～",
            L"所有点位都在建议间隔内投喂过，巡点节奏很好～",
            L"在册猫咪都很健康，继续保持～"
        };
        vector<wstring> lines;
        auto rows = buildAlertRows();
        for (const auto& r : rows)
            if (r.tag == tagName[tipFocus_]) lines.push_back(r.title + L" · " + r.body);

        RECT hr{ tt.left, tt.top, tt.right, tt.top + 24 };
        drawText(hdc, hr, wstring(headIcon[tipFocus_]) + L" " + tagName[tipFocus_] +
                 L" · " + to_wstring((int)lines.size()) + L" 条明细",
                 clrText, 14, true, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

        int y = tt.top + 26;
        int maxLines = (tt.bottom - y) / 22;
        if (maxLines > 4) maxLines = 4;
        int totalN = (int)lines.size();
        bool more = totalN > maxLines;
        int cap = more ? maxLines - 1 : maxLines;
        for (int i = 0; i < totalN && i < cap; ++i) {
            RECT lr2{ tt.left, y, tt.right, y + 20 };
            drawText(hdc, lr2, L"· " + lines[i], clrTextLt, 12, false,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            y += 22;
        }
        if (more) {
            RECT mr2{ tt.left, y, tt.right, y + 20 };
            drawText(hdc, mr2, L"… 还有 " + to_wstring(totalN - cap) +
                     L" 条，可在左侧清单逐条点「完成」处理", clrTextLt, 12, false,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        if (lines.empty()) {
            RECT er{ tt.left, y, tt.right, y + 20 };
            drawText(hdc, er, emptyHint[tipFocus_], clrTextLt, 12, false,
                     DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }
}
// 关于页：无边框大图排版（左侧文案 + 右侧抠图大猫 + 真实数据）
void MainWindow::drawAboutPage(HDC hdc, RECT rc) {
    const int L = rc.left, T = rc.top, R = rc.right, B = rc.bottom;
    const int W = R - L, H = B - T;

    // 1) 铺满内容区：奶油 -> 暖杏渐变 + 两团柔光（不用任何方框）
    drawGradRound(hdc, rc, RGB(0xFD, 0xF7, 0xEF), RGB(0xF6, 0xDF, 0xC9), 0);
    fillAlpha(hdc, RECT{ R - W / 2 - 140, T - 90, R + 60, T + 210 },
              RGB(0xE8, 0xA1, 0x9A), 30, 220);
    fillAlpha(hdc, RECT{ L + 12, B - 250, L + 312, B + 60 },
              RGB(0xF2, 0xC1, 0xB6), 60, 200);

    const int x   = L + margin_ + 18;
    const int txR = L + (int)(W * 0.53);   // 文案列右边界（加宽，靠近猫一侧不空）
    const int colW = txR - x;

    // ---- 关键数据（来自真实数据源）----
    struct StatItem { const wchar_t* label; wchar_t val[32]; };
    StatItem stats[3];
    stats[0].label = L"投喂点位";
    swprintf_s(stats[0].val, L"%d", (int)app_.points().all().size());
    stats[1].label = L"猫咪档案";
    swprintf_s(stats[1].val, L"%d", (int)app_.cats().size());
    stats[2].label = L"累计投喂";
    int totalG = 0;
    for (auto& r : app_.records().all()) totalG += r->grams();
    swprintf_s(stats[2].val, L"%d g", totalG);

    // ---- 纵向节奏：先算各块高度，再把余量均分成间距，避免某处留白过大 ----
    const int hTag = 22, hTitle = 82, hDesc = 46, hStat = 52;
    const int hList = 4 * 30, hTech = 22, hTip = 50, hFoot = 52;
    int topY = T + 14;
    int botY = B - 18;
    int fixedH = hTag + hTitle + hDesc + hStat + hList + hTech + hTip + hFoot;
    int gap = (botY - topY - fixedH) / 7;
    if (gap < 8) gap = 8;
    if (gap > 24) gap = 24;
    int y = topY;

    // 2) 顶部小标签
    RECT tag{ x, y, x + 200, y + hTag };
    drawText(hdc, tag, L"ABOUT · 关于这个小站", clrAccentDk, 12, true,
             DT_LEFT | DT_VCENTER);
    y += hTag + gap;

    // 3) 主标题（两行）
    RECT t1{ x, y, txR, y + 40 };
    drawText(hdc, t1, L"流浪猫投喂", clrText, 28, true, DT_LEFT | DT_TOP);
    RECT t2{ x, y + 38, txR, y + 78 };
    drawText(hdc, t2, L"点位记录系统", clrText, 28, true, DT_LEFT | DT_TOP);
    y += hTitle + gap;

    // 4) 简介
    RECT desc{ x, y, txR - 8, y + hDesc };
    drawText(hdc, desc,
             L"把校园里每个投喂点的位置、库存与责任人记清楚，给每只流浪猫建立专属档案；\n"
             L"投喂流水自动汇总，库存见底与投喂超期都会即时提醒。",
             clrTextLt, 13, false, DT_LEFT | DT_TOP | DT_WORDBREAK);
    y += hDesc + gap;

    // 5) 关键数据：不套框，用「大数字 + 小标签 + 细分隔线」直接排在文字流里
    const int segW = colW / 3;
    for (int i = 0; i < 3; ++i) {
        int sx = x + i * segW;
        RECT v{ sx, y, sx + segW - 16, y + 34 };
        drawText(hdc, v, stats[i].val, clrAccentDk, 24, true,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        RECT l{ sx, y + 32, sx + segW - 16, y + 50 };
        drawText(hdc, l, stats[i].label, clrTextLt, 11, false,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (i > 0) {   // 段与段之间一根很淡的竖线
            RECT vl{ sx - 10, y + 4, sx - 9, y + 36 };
            HBRUSH vb = CreateSolidBrush(RGB(0xEB, 0xD4, 0xC2));
            FillRect(hdc, &vl, vb);
            DeleteObject(vb);
        }
    }
    y += hStat + gap;

    // 6) 核心功能（纯文字列表，无卡片）
    const wchar_t* feats[4][2] = {
        { L"点位管理",  L"文字版 / 地图版双视图，库存与风险等级一眼可见" },
        { L"猫咪档案",  L"照片、性格、健康状况与救助记录集中管理" },
        { L"投喂流水",  L"关键词搜索 + 点位/志愿者/猫咪/日期多维筛选" },
        { L"智能提醒",  L"低库存、超期投喂自动巡检，按紧急度排序" },
    };
    for (int i = 0; i < 4; ++i) {
        fillAlpha(hdc, RECT{ x, y + 6, x + 8, y + 14 }, clrAccentDk, 235, 8);
        RECT ft{ x + 18, y, x + 96, y + 22 };
        drawText(hdc, ft, feats[i][0], clrText, 14, true, DT_LEFT | DT_VCENTER);
        RECT fd{ x + 100, y, txR, y + 22 };
        drawText(hdc, fd, feats[i][1], clrTextLt, 12, false, DT_LEFT | DT_VCENTER);
        y += 30;
    }
    y += gap;

    // 7) 技术要点 + 使用小贴士（一行列举，不加框）
    RECT tech{ x, y, txR - 8, y + hTech };
    drawText(hdc, tech, L"C++17 · 面向对象分层 · Win32 GDI 自绘 + 双缓冲 · CSV 本地持久化",
             clrTextLt, 12, false, DT_LEFT | DT_VCENTER);
    y += hTech + 6;
    RECT tip{ x, y, txR - 20, y + hTip };
    drawText(hdc, tip,
             L"小提示：左侧导航切换页面，工具栏的「新增 / 编辑 / 删除 / 去投喂」\n"
             L"对当前页面选中的记录或点位生效，所有改动都会写回本地文件。",
             clrTextLt, 12, false, DT_LEFT | DT_TOP | DT_WORDBREAK);

    // 8) 右侧抠图大猫：放大、贴底、轻微出血
    if (aboutCat_) {
        int catW = (int)(W * 0.46);
        RECT catRc{ R - catW - 6, T + 4, R - 4, B + 34 };
        drawBitmapScaled(hdc, aboutCat_, catRc);
    }

    // 9) 底部寄语 + 版本信息（贴底，不留空段）
    int footY = botY - hFoot;
    RECT foot{ x, footY, txR, footY + 30 };
    drawText(hdc, foot, L"每一次投喂，都是给流浪生命的一束光。",
             clrAccentDk, 16, true, DT_LEFT | DT_VCENTER);
    RECT ver{ x, footY + 32, txR + 60, footY + 52 };
    drawText(hdc, ver, L"v1.0 · 2026 · C++ 面向对象课程设计 · 数据保存在本地 data/records.csv",
             clrTextLt, 11, false, DT_LEFT | DT_VCENTER);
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
                // 每次进地图版都从第一张地图开始
                mapPos_ = 0.0f; mapTarget_ = 0; mapSlide_ = 0; mapDragging_ = false; mapSelPid_ = -1;
                if (hwnd_) KillTimer(hwnd_, 1);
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
        case ID_ACT_CLEAR:  onClearRecords(); break;
        case ID_ACT_RESTORE: onRestoreRecords(); break;
    }
}

// 恢复刚刚删除/清空的投喂流水（撤销快照）
void MainWindow::onRestoreRecords() {
    if (currentPage_ != PAGE_RECORDS) return;
    if (recUndo_.empty()) {
        MessageBoxW(hwnd_, L"没有可以恢复的流水（恢复只能找回本次运行中刚删除或刚清空的数据）。",
                    L"提示", MB_OK | MB_ICONINFORMATION);
        return;
    }
    try {
        app_.records().loadFrom(recUndo_);
        app_.save();
        recUndo_.clear();
        selectedRecordId_ = -1;
        recScroll_ = 0;
        refreshPage();
        setStatus(L"已恢复刚才删除的投喂流水");
    } catch (const AppException& ex) {
        MessageBoxW(hwnd_, widen(ex.what()).c_str(), L"操作失败", MB_OK | MB_ICONERROR);
    }
}

// 清空全部投喂流水（二次确认）
void MainWindow::onClearRecords() {
    if (currentPage_ != PAGE_RECORDS) return;
    if (app_.records().all().empty()) {
        MessageBoxW(hwnd_, L"现在还没有投喂流水可以清空～", L"提示", MB_OK | MB_ICONINFORMATION);
        return;
    }
    int confirm = MessageBoxW(hwnd_,
        L"确定要清空全部投喂流水吗？清空后无法恢复（点位与猫咪资料不受影响）。",
        L"确认清空", MB_YESNO | MB_ICONWARNING);
    if (confirm != IDYES) return;
    recUndo_ = app_.records().all();       // 清空前留一份，可点「↺ 恢复」找回
    try {
        app_.records().clear();
        app_.save();
        selectedRecordId_ = -1;
        recScroll_ = 0;
        refreshPage();
        setStatus(L"已清空全部投喂流水并保存");
    } catch (const AppException& ex) {
        MessageBoxW(hwnd_, widen(ex.what()).c_str(), L"操作失败", MB_OK | MB_ICONERROR);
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
    // 投喂流水先存一份撤销快照，删错了能点「↺ 恢复」找回
    if (currentPage_ == PAGE_RECORDS) recUndo_ = app_.records().all();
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
// ===================== 启动封面 =====================
static BOOL CALLBACK splashChildProc(HWND child, LPARAM show) {
    ShowWindow(child, show ? SW_SHOW : SW_HIDE);
    return TRUE;
}

void MainWindow::setUIEnabled(bool enabled) {
    EnumChildWindows(hwnd_, splashChildProc, enabled ? 1 : 0);
}

void MainWindow::drawSplash(HDC hdc) {
    RECT rc = clientRect();
    int cw = rc.right - rc.left, ch = rc.bottom - rc.top;

    // 底色用插画自身的奶油色（251,238,222），下方无缝衔接
    drawGradRound(hdc, rc, RGB(0xFD, 0xF6, 0xEC), RGB(0xFB, 0xEE, 0xDE), 0);

    // 插画按 2 倍左右放大居中摆放：原图只有 240x135，铺满整窗会糊
    if (coverBmp_) {
        int iw = coverBmp_->GetWidth(), ih = coverBmp_->GetHeight();
        if (iw > 0 && ih > 0) {
            int wLog = (int)(cw * 0.43);
            int hLog = wLog * ih / iw;
            int left = (cw - wLog) / 2, top = ch * 37 / 100;
            int saved = SaveDC(hdc);
            SetMapMode(hdc, MM_TEXT);
            {
                Gdiplus::Graphics g(hdc);
                g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
                g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
                g.DrawImage(coverBmp_, px(left), py(top), px(wLog), py(hLog));
            }
            RestoreDC(hdc, saved);
        }
    }

    // 标题：楷体加粗，暖褐色字 + 浅色错位阴影，读起来有手写海报的味道
    const wchar_t* title = L"流浪猫投喂点位记录系统";
    int ty = ch * 20 / 100;
    HFONT ft = CreateFontW(-46, 0, 0, 0, FW_BOLD, FALSE, FALSE,
                           FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH, L"KaiTi");
    HGDIOBJ oldFont = SelectObject(hdc, ft);
    SetBkMode(hdc, TRANSPARENT);
    RECT shRc{ 3, ty + 4, cw + 3, ty + 74 };
    SetTextColor(hdc, RGB(0xFF, 0xFB, 0xF4));
    DrawTextW(hdc, title, -1, &shRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    RECT tmRc{ 0, ty, cw, ty + 70 };
    SetTextColor(hdc, RGB(0x5C, 0x3E, 0x33));
    DrawTextW(hdc, title, -1, &tmRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);
    DeleteObject(ft);

    // 标题下的珊瑚小横条
    int lineW = 96;
    RECT line{ cw / 2 - lineW / 2, ty + 82, cw / 2 + lineW / 2, ty + 88 };
    drawRoundRect(hdc, line, clrAccentDk, clrAccentDk, 3);

    // 英文副标题（用手动空格做出字距感）
    RECT sub{ 0, ty + 96, cw, ty + 118 };
    drawText(hdc, sub, L"S T R A Y   C A T   F E E D I N G   R E C O R D S",
             RGB(0xB2, 0x88, 0x73), 11, false, DT_CENTER | DT_VCENTER);

    // 底部「点击进入」胶囊
    int bw = 280, bh = 46;
    RECT btn{ cw / 2 - bw / 2, ch - 132, cw / 2 + bw / 2, ch - 132 + bh };
    fillAlpha(hdc, btn, RGB(0xFF, 0xFF, 0xFF), 232, bh / 2);
    drawRoundRect(hdc, btn, RGB(0xF0, 0xD2, 0xC2), RGB(0xC8, 0x74, 0x60), bh / 2);
    drawText(hdc, btn, L"点击任意处进入系统", RGB(0xB0, 0x55, 0x42), 15, true, DT_CENTER | DT_VCENTER);

    RECT note{ 0, ch - 78, cw, ch - 56 };
    drawText(hdc, note, L"🐾 背景音乐已开启 · 愿每个投喂点都有人记得",
             RGB(0x9A, 0x74, 0x60), 12, false, DT_CENTER | DT_VCENTER);
}

void MainWindow::paintAll(HDC hdc) {
    RECT rc = clientRect();

    // 启动封面：插画 + 标题，点一下才进入系统
    if (splash_) { drawSplash(hdc); return; }

    // 内容底色：奶油 -> 蜜桃的柔和渐层（与仪表盘同一套底子）
    HBRUSH bg = CreateSolidBrush(clrBg);
    FillRect(hdc, &rc, bg);
    DeleteObject(bg);
    RECT bgArea = rc; bgArea.left = sidebarW_;
    drawGradRound(hdc, bgArea, clrBg, RGB(0xF7, 0xE2, 0xCE), 0);

    // 顶部标题栏：白 -> 奶油渐层，与下方内容自然过渡
    RECT titleRc;
    titleRc.left = sidebarW_;
    titleRc.top = 0;
    titleRc.right = rc.right;
    titleRc.bottom = titleBarH_;
    drawGradRound(hdc, titleRc, RGB(0xFF, 0xFD, 0xFB), RGB(0xFA, 0xEF, 0xE4), 0);

    // 右侧背景光斑（半透明叠加，制造通透感）
    fillAlpha(hdc, RECT{ rc.right - 430, titleBarH_ - 60, rc.right + 70, titleBarH_ + 300 },
              RGB(0xF6, 0xCB, 0xAB), 80, 240);
    fillAlpha(hdc, RECT{ rc.right - 300, rc.bottom - 270, rc.right + 60, rc.bottom },
              RGB(0xE8, 0xA1, 0x9A), 32, 200);

    // 侧边栏：四周留白 + 大圆角 + 深可可渐层，和右侧奶油底自然衔接
    RECT side{ 8, 8, sidebarW_ - 4, rc.bottom - 8 };
    fillAlpha(hdc, RECT{ side.left + 3, side.top + 8, side.right + 5, side.bottom + 8 },
              RGB(0x7A, 0x5A, 0x48), 34, 26);
    drawGradRound(hdc, side, kSideGradTop, kSideGradBot, 26);
    // Logo 胶囊（与选中态同一套珊瑚渐变）
    RECT logo{ side.left + 12, side.top + 12, side.right - 12, side.top + 64 };
    drawGradRound(hdc, logo, RGB(0xE8, 0xA1, 0x9A), RGB(0xC5, 0x76, 0x59), 18);
    drawText(hdc, logo, L"🐾 喵星救助站", RGB(0xFF, 0xFF, 0xFF), 17, true,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);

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
                // 物理像素 -> 逻辑坐标（缩放后命中判断仍用同一套坐标）
                mx = (int)(mx / self->uiScaleX_ + 0.5f);
                my = (int)(my / self->uiScaleY_ + 0.5f);
                TRACKMOUSEEVENT tme{ sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0 };
                TrackMouseEvent(&tme);
                // 地图轮播：按住左右拖动时，位置跟着鼠标走
                if (self->mapDragging_ && self->currentPage_ == PAGE_POINTS) {
                    RECT a = self->mapDeckRect();
                    float span = (float)(a.right - a.left) + 24.0f;
                    float p = self->mapDragStartPos_ - (float)(mx - self->mapDragStartX_) / span;
                    if (p < -0.18f) p = -0.18f;
                    if (p > 1.18f) p = 1.18f;
                    self->mapPos_ = p;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    break;
                }
                // 提醒中心：清单里「完成」按钮的悬停高亮
                if (self->currentPage_ == PAGE_ALERTS) {
                    int hb = self->alertBtnHit(mx, my);
                    if (hb != self->alertHover_) {
                        self->alertHover_ = hb;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                }
                self->onPointsMapHover(mx, my);
                self->onRecordsHover(mx, my);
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
            // 封面状态：点任意处进入系统
            if (self && self->splash_) {
                self->splash_ = false;
                self->setUIEnabled(true);
                self->switchPage(self->currentPage_);   // 按当前页恢复按钮显示范围
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            // 猫咪档案 / 投喂流水 / 投喂点位页都是自绘的，需要自己做点击命中
            if (self) {
                int mx = (int)(short)LOWORD(lp), my = (int)(short)HIWORD(lp);
                // 物理像素 -> 逻辑坐标
                mx = (int)(mx / self->uiScaleX_ + 0.5f);
                my = (int)(my / self->uiScaleY_ + 0.5f);
                // 提醒中心：点清单里的「完成」就把这条划掉，下面的行自动上移
                if (self->currentPage_ == PAGE_ALERTS) {
                    int idx = self->alertBtnHit(mx, my);
                    if (idx >= 0) {
                        self->completeAlert(idx);
                        return 0;
                    }
                    // 点小贴士按钮：下方提示框显示对应明细（再点一次收起）
                    int t = self->alertTipHit(mx, my);
                    if (t >= 0) {
                        self->tipFocus_ = (self->tipFocus_ == t) ? -1 : t;
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    }
                }
                // 点在关键词框外面：把焦点还给主窗口，占位提示恢复显示
                if (self->recSearchEdit_ && GetFocus() == self->recSearchEdit_) {
                    bool inKw = mx >= self->recKwRect_.left && mx < self->recKwRect_.right &&
                                my >= self->recKwRect_.top && my < self->recKwRect_.bottom;
                    if (!inKw) SetFocus(hwnd);
                }
                // 地图版：点箭头/圆点切图，按住地图开始拖动
                if (self->currentPage_ == PAGE_POINTS && self->pointsMapView_) {
                    int c = self->mapCtrlHit(mx, my);
                    int cur = (int)(self->mapPos_ + 0.5f);
                    if (c == 0) { self->mapGoToSlide(cur - 1); return 0; }
                    if (c == 1) { self->mapGoToSlide(cur + 1); return 0; }
                    if (c == 2) { self->mapGoToSlide(0); return 0; }
                    if (c == 3) { self->mapGoToSlide(1); return 0; }
                    // 点在点位圆点上：固定显示该点位的信息卡，不进入拖动
                    int hitPid = self->mapHitMarker(mx, my);
                    if (hitPid > 0) {
                        self->mapSelPid_ = hitPid;
                        self->hoverPid_ = hitPid;
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    }
                    RECT a = self->mapDeckRect();
                    if (mx >= a.left && mx < a.right && my >= a.top && my < a.bottom) {
                        self->mapDragging_ = true;
                        self->mapDragStartX_ = mx;
                        self->mapDragStartPos_ = self->mapPos_;
                        self->hoverPid_ = -1;
                        self->mapSelPid_ = -1;        // 点空白处收起信息卡
                        SetCapture(hwnd);
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                }
                self->onCatsPageClick(mx, my);
                self->onRecordsPageClick(mx, my);
                self->onPointsPageClick(mx, my);
                self->onDashboardClick(mx, my);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            // 松开鼠标：拖动超过一定距离就翻页，否则弹回原来那张
            if (self && self->mapDragging_) {
                self->mapDragging_ = false;
                ReleaseCapture();
                float rel = self->mapPos_ - self->mapDragStartPos_;
                int start = (int)(self->mapDragStartPos_ + 0.5f);
                int target = start;
                // 往左拖（rel>0，露出下一张）就前进一张；往右拖则后退一张
                if (rel > 0.10f) target = start + 1;
                else if (rel < -0.10f) target = start - 1;
                self->mapGoToSlide(target);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_TIMER: {
            if (self && wp == 1) self->mapAnimTick();       // 地图轮播缓动
            return 0;
        }
        case WM_RBUTTONDOWN: {
            break;
        }
        case WM_MOUSEWHEEL: {
            // 投喂点位地图版：滚轮左右切地图
            if (self && self->currentPage_ == PAGE_POINTS && self->pointsMapView_) {
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                self->mapGoToSlide((int)(self->mapPos_ + 0.5f) + (delta < 0 ? 1 : -1));
                return 0;
            }
            // 提醒中心：滚轮在清单上下滑动
            if (self && self->currentPage_ == PAGE_ALERTS) {
                int total = (int)self->buildAlertRows().size();
                int maxScroll = total - MainWindow::ALERT_VISIBLE;
                if (maxScroll < 0) maxScroll = 0;
                self->alertScroll_ += (GET_WHEEL_DELTA_WPARAM(wp) < 0 ? 1 : -1);
                if (self->alertScroll_ > maxScroll) self->alertScroll_ = maxScroll;
                if (self->alertScroll_ < 0) self->alertScroll_ = 0;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // 投喂流水页：滚轮翻页
            if (self && self->currentPage_ == PAGE_RECORDS) {
                RECT rc = self->contentRect();
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                int total = (int)self->filteredRecordIdx().size();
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

                // 逻辑坐标 -> 物理像素的等比映射：全屏放大时排版按原比例一起放大
                RECT v = self->clientRect();
                SetMapMode(memDC, MM_ANISOTROPIC);
                SetWindowExtEx(memDC, v.right, v.bottom, nullptr);
                SetViewportExtEx(memDC, rc.right, rc.bottom, nullptr);
                SetViewportOrgEx(memDC, 0, 0, nullptr);

                self->paintAll(memDC);

                // BitBlt 的坐标同样会经过映射模式，贴屏前恢复成 1:1 像素模式
                SetMapMode(memDC, MM_TEXT);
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
                int bh = dis->rcItem.bottom - dis->rcItem.top;
                // 先按侧边栏渐层铺底（整块铺满，隐藏按钮默认底色），圆角处也不露灰
                RECT wr; GetWindowRect(dis->hwndItem, &wr);
                POINT p0{ wr.left, wr.top };
                ScreenToClient(self->hwnd_, &p0);
                int y0 = (int)(p0.y / (self->uiScaleY_ > 0.01f ? self->uiScaleY_ : 1.0f));
                HBRUSH b = CreateSolidBrush(self->sidebarColorAt(y0 + bh / 2));
                FillRect(dis->hDC, &dis->rcItem, b);
                DeleteObject(b);
                int rad = self->py(12);
                if (selected) {
                    // 选中：珊瑚渐变胶囊 + 顶部一层白色高光，和右侧珊瑚元素呼应
                    self->drawGradRound(dis->hDC, dis->rcItem, self->clrAccent, RGB(0xD1, 0x84, 0x70), rad);
                    self->fillAlpha(dis->hDC,
                                    RECT{ dis->rcItem.left, dis->rcItem.top, dis->rcItem.right,
                                          dis->rcItem.top + bh / 2 },
                                    RGB(0xFF, 0xFF, 0xFF), 26, rad);
                } else {
                    // 未选中：一层很淡的白色半透明胶囊，让按钮“浮”在渐层上
                    self->fillAlpha(dis->hDC, dis->rcItem, RGB(0xFF, 0xFF, 0xFF), 12, rad);
                }
                SetTextColor(dis->hDC, selected ? RGB(0xFF, 0xFF, 0xFF) : RGB(0xE8, 0xD8, 0xCC));
                SetBkMode(dis->hDC, TRANSPARENT);
                HFONT hf = CreateFontW(self->py(15), 0, 0, 0, selected ? FW_BOLD : FW_NORMAL,
                    FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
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
                                     self->clrCard, self->clrAccent, self->py(8));
                SetTextColor(dis->hDC, self->clrText);
                SetBkMode(dis->hDC, TRANSPARENT);
                HFONT hf = CreateFontW(self->py(14), 0, 0, 0, FW_NORMAL,
                    FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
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
            if (id == ID_REC_SEARCH && code == EN_CHANGE) {
                wchar_t buf[256] = {};
                if (self->recSearchEdit_) GetWindowTextW(self->recSearchEdit_, buf, 256);
                self->recKeyword_ = buf;
                self->recScroll_ = 0;
                // 内容变化后重绘输入框，占位提示随之显示/隐藏
                InvalidateRect(self->recSearchEdit_, nullptr, TRUE);
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            return 0;
        }
        case WM_CTLCOLOREDIT: {
            // 关键词输入框融进自绘胶囊：米色底、暖棕字
            if (self && (HWND)lp == self->recSearchEdit_) {
                HDC hdc = (HDC)wp;
                SetTextColor(hdc, RGB(0x4A, 0x3B, 0x33));
                SetBkColor(hdc, RGB(0xFA, 0xEE, 0xE6));
                static HBRUSH br = CreateSolidBrush(RGB(0xFA, 0xEE, 0xE6));
                return (LRESULT)br;
            }
            break;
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

    // 1. 猫咪照片：前 8 张按档案顺序一一对应（照片花色 / 品种与文字一致）
    //    1 橘胖(橘白) 2 墨墨(深灰) 3 三花(三花) 4 大橘(橘色虎斑) 5 小白(纯白长毛)
    //    6 狸花(狸花纹) 7 咪咪(灰白双色) 8 小虎(虎斑加白)
    vector<wstring> catFiles = {
        L"huaban-6665716883.png",   // 橘胖：橘白长毛
        L"huaban-7036868982.jpg",   // 墨墨：深灰短毛
        L"huaban-7052091256.jpg",   // 三花：三花母猫
        L"huaban-2814133296.png",   // 大橘：橘色长毛、体型壮硕
        L"huaban-6902347354.png",   // 小白：纯白长毛
        L"huaban-3032465140.jpg",   // 狸花：棕黑虎斑加白
        L"huaban-6652855640.jpg",   // 咪咪：灰白双色英短
        L"huaban-7258079228.png",   // 小虎：虎斑加白小猫
        L"huaban-4369975109.jpg", L"huaban-5571918750.png", L"huaban-6273260097.png",
        L"huaban-6941861002.jpg", L"huaban-7032976142.jpg",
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

    // 7. 关于页大图（从参考图抠出的猫咪，PNG 透明底）
    aboutCat_   = loadBmp(L"data/图片/关于页/猫咪.png");

    // 7.5 启动封面插画
    coverBmp_   = loadBmp(L"data/图片/封面.jpg");

    // 8. 抠好的装饰图案（去白底 + 透明通道，运行时再调色/调透明度）
    for (int i = 1; i <= 8; ++i) {
        wchar_t buf[80];
        swprintf_s(buf, L"data/图片/图案元素/抠图/deco_%02d.png", i);
        Gdiplus::Bitmap* b = loadBmp(buf);
        if (b) decoCut_.push_back(b);
    }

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
    int bw = bmp->GetWidth(), bh = bmp->GetHeight();
    if (bw <= 0 || bh <= 0) return;
    // 先把逻辑矩形换算成物理像素，再在 MM_TEXT 下贴图：避免映射模式对位图二次缩放而发糊
    RECT ph{ px(rc.left), py(rc.top), px(rc.right), py(rc.bottom) };
    double scale = min((double)(ph.right - ph.left) / bw, (double)(ph.bottom - ph.top) / bh);
    int dw = (int)(bw * scale + 0.5), dh = (int)(bh * scale + 0.5);
    int saved = SaveDC(hdc);
    SetMapMode(hdc, MM_TEXT);
    {
        Gdiplus::Graphics g(hdc);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        g.DrawImage(bmp, ph.left + ((ph.right - ph.left) - dw) / 2,
                    ph.top + ((ph.bottom - ph.top) - dh) / 2, dw, dh);
    }
    RestoreDC(hdc, saved);
}

// ---- 装饰图案绘制：抠好的图案按需调色 + 调透明度，散布到页面留白处 ----
// flat=true 时把图案压成单色剪影（适合爪印/涂鸦这类线稿），否则保留原色只叠加透明度
void MainWindow::drawDeco(HDC hdc, int idx, int cx, int cy, int size, COLORREF tint,
                          float alpha, bool flat) {
    if (idx < 0 || idx >= (int)decoCut_.size()) return;
    Bitmap* b = decoCut_[idx];
    if (!b) return;
    float bw = (float)b->GetWidth(), bh = (float)b->GetHeight();
    if (bw <= 0 || bh <= 0) return;

    float s = (float)size / max(bw, bh);                 // 等比缩放到指定最长边
    int dw = (int)(bw * s + 0.5f), dh = (int)(bh * s + 0.5f);
    if (dw < 2 || dh < 2) return;

    // 逻辑坐标 -> 物理像素，再切到 MM_TEXT 绘制，保证图案在高分屏上不被二次缩放
    int pcx = px(cx), pcy = py(cy);
    dw = (int)(dw * uiScaleX_ + 0.5f);
    dh = (int)(dh * uiScaleY_ + 0.5f);

    float r = GetRValue(tint) / 255.0f;
    float g = GetGValue(tint) / 255.0f;
    float bl = GetBValue(tint) / 255.0f;

    Gdiplus::ColorMatrix cm = {};
    cm.m[3][3] = alpha;
    cm.m[4][4] = 1.0f;
    if (flat) {
        // 保留 alpha，把颜色整体替换成 tint（剪影效果）
        cm.m[4][0] = r; cm.m[4][1] = g; cm.m[4][2] = bl;
    } else {
        // 原色乘以 tint（tint 为白色即原色），仅调整透明度
        cm.m[0][0] = r; cm.m[1][1] = g; cm.m[2][2] = bl;
    }
    Gdiplus::ImageAttributes attr;
    attr.SetColorMatrix(&cm);

    int savedDc = SaveDC(hdc);
    SetMapMode(hdc, MM_TEXT);
    {
        Gdiplus::Graphics gfx(hdc);
        gfx.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        gfx.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        gfx.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
        gfx.DrawImage(b, Gdiplus::Rect(pcx - dw / 2, pcy - dh / 2, dw, dh),
                      0, 0, (int)bw, (int)bh, Gdiplus::UnitPixel, &attr);
    }
    RestoreDC(hdc, savedDc);
}

// ---- 装饰布局：位置按页面比例存 data/decor_layout.csv，可手动拖拽 ----
RECT MainWindow::decorRect(const DecorItem& d) const {
    RECT cr = clientRect();
    int w = (int)(d.fs * cr.bottom + 0.5f), h = w;
    if (d.asset >= 0 && d.asset < (int)decoCut_.size() && decoCut_[d.asset]) {
        Bitmap* b = decoCut_[d.asset];
        float bw = (float)b->GetWidth(), bh = (float)b->GetHeight();
        if (bw > 0 && bh > 0) {
            float s = (float)w / max(bw, bh);
            w = (int)(bw * s + 0.5f);
            h = (int)(bh * s + 0.5f);
        }
    }
    int cx = (int)(d.fx * cr.right + 0.5f);
    int cy = (int)(d.fy * cr.bottom + 0.5f);
    int l = cx - w / 2, t = cy - h / 2;
    return RECT{ l, t, l + w, t + h };
}

void MainWindow::loadDecors() {
    const char* path = "data/decor_layout.csv";
    std::ifstream fin(path, std::ios::binary);
    RECT cr = clientRect();
    int W = max(1, (int)cr.right), H = max(1, (int)cr.bottom);
    bool v2 = false;
    if (fin) {
        std::string line;
        while (std::getline(fin, line)) {
            // 手动用记事本编辑过可能带 BOM，先去掉
            if (line.size() >= 3 && (unsigned char)line[0] == 0xEF &&
                (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF)
                line.erase(0, 3);
            if (line.empty()) continue;
            if (line[0] == '#') {
                if (line.find("#v2") != std::string::npos) v2 = true;
                continue;
            }
            for (auto& c : line) if (c == ',') c = ' ';
            std::istringstream ss(line);
            int page = 0, asset = 0, a = 0, b = 0, s = 0;
            if (!(ss >> page >> asset >> a >> b >> s)) continue;
            if (page < 0 || page >= PAGE_COUNT) continue;
            DecorItem d;
            d.page = page;
            d.asset = asset;
            if (v2) {
                // 千分比：x/宽, y/高, 大小/高
                d.fx = a / 1000.0f;
                d.fy = b / 1000.0f;
                d.fs = max(20, s) / 1000.0f;
            } else {
                // 旧版存的是绝对逻辑坐标，按当前窗口换成比例（视觉位置不变）
                d.fx = (float)a / W;
                d.fy = (float)b / H;
                d.fs = (float)max(20, s) / H;
            }
            d.fx = min(1.0f, max(0.0f, d.fx));
            d.fy = min(1.0f, max(0.0f, d.fy));
            d.fs = min(1.0f, max(0.02f, d.fs));
            decors_.push_back(d);
        }
        if (!v2 && !decors_.empty()) saveDecors();   // 顺手升级成新格式
    } else {
        // 首次运行：默认每页一张，放在侧边栏导航下方的空白处
        const int assetOf[PAGE_COUNT] = { 2, 5, 6, 0, 1, 3 };
        const int sizeOf[PAGE_COUNT]  = { 156, 156, 146, 156, 132, 156 };
        const int navBottom = 406;
        int avail = H - navBottom - 16;
        for (int p = 0; p < PAGE_COUNT; ++p) {
            DecorItem d;
            d.page = p;
            d.asset = assetOf[p];
            int s = sizeOf[p];
            if (s > avail) s = avail;
            if (s > sidebarW_ - 20) s = sidebarW_ - 20;
            d.fs = (float)s / H;
            d.fx = (sidebarW_ / 2.0f) / W;
            d.fy = (float)(navBottom + avail / 2) / H;
            decors_.push_back(d);
        }
        saveDecors();
    }
    decorLoaded_ = true;
}

void MainWindow::saveDecors() {
    std::ofstream fout("data/decor_layout.csv", std::ios::binary);
    if (!fout) return;
    fout << "#v2 page,asset,fx,fy,fs(千分比，相对客户区宽/高)\n";
    for (const auto& d : decors_) {
        int a = (int)(d.fx * 1000.0f + 0.5f);
        int b = (int)(d.fy * 1000.0f + 0.5f);
        int s = (int)(d.fs * 1000.0f + 0.5f);
        fout << d.page << ',' << d.asset << ',' << a << ',' << b << ',' << s << "\n";
    }
}

// 画当前页的装饰：保留原色，位置/大小来自 decors_（比例值，随窗口等比缩放）
void MainWindow::drawPageDecos(HDC hdc, RECT rc) {
    if (!imagesLoaded_) loadImages();
    if (decoCut_.size() < 8) return;
    if (!decorLoaded_) loadDecors();

    for (const auto& d : decors_) {
        if (d.page != (int)currentPage_) continue;
        RECT r = decorRect(d);
        // 只有压到深色侧边栏时才垫米色小卡；放在浅色内容区就不加框，避免出现多余的方框
        if (r.left < sidebarW_) {
            int pad = 8;
            drawRoundRect(hdc, RECT{ r.left - pad, r.top - pad, r.right + pad, r.bottom + pad },
                          clrCardBg, RGB(0xE6, 0xD2, 0xC2), 16);
        }
        int dcx = (r.left + r.right) / 2, dcy = (r.top + r.bottom) / 2;
        int dsz = max(r.right - r.left, r.bottom - r.top);   // 比例换算后的实际大小
        drawDeco(hdc, d.asset, dcx, dcy, dsz, RGB(255, 255, 255), 1.0f);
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
