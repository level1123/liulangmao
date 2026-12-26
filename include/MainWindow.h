#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include "AppController.h"
#include <windows.h>
#include <string>
#include <vector>

// ============================================================
// MainWindow：Win32 原生图形界面（无第三方库）
// 布局：左侧爱心主题导航栏 + 右侧功能区
// 页面：仪表盘 / 点位管理 / 猫咪档案 / 投喂记录 / 提醒中心 / 关于
// ============================================================

// 控件 ID
enum {
    ID_BTN_DASHBOARD = 1001,
    ID_BTN_POINTS,
    ID_BTN_CATS,
    ID_BTN_RECORDS,
    ID_BTN_ALERTS,
    ID_BTN_ABOUT,

    ID_BTN_ADD = 2001,
    ID_BTN_EDIT,
    ID_BTN_DELETE,
    ID_BTN_FEED,
    ID_BTN_REFRESH,

    ID_LIST_MAIN = 3001,
    ID_LIST_DETAIL,

    ID_INPUT_NAME = 4001,
    ID_INPUT_LOCATION,
    ID_INPUT_FOOD,
    ID_INPUT_STOCK,
    ID_INPUT_CAPACITY,
    ID_INPUT_INTERVAL,
    ID_INPUT_RISK,
    ID_INPUT_KEEPER,
    ID_INPUT_GRAMS,
    ID_INPUT_VOLUNTEER,
    ID_INPUT_CATREF,
    ID_INPUT_NOTE,
    ID_INPUT_HEALTH,
    ID_INPUT_GENDER,
    ID_INPUT_STERILIZED,

    ID_LABEL_STATUS = 5001
};

class MainWindow {
public:
    MainWindow(HINSTANCE hInst, AppController& app);
    ~MainWindow();

    bool create();          // 创建主窗口
    int  messageLoop();     // 进入消息循环

    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);

    // ---- 工具（public，供外部使用）----
    static std::wstring widen(const std::string& s);
    static std::string  narrow(const std::wstring& s);
    static std::wstring formatNumber(int n);

private:
    // 页面
    enum Page { PAGE_DASHBOARD = 0, PAGE_POINTS, PAGE_CATS,
                PAGE_RECORDS, PAGE_ALERTS, PAGE_ABOUT, PAGE_COUNT };

    HWND hwnd_   = nullptr;
    HINSTANCE hInst_;
    AppController& app_;
    Page currentPage_ = PAGE_DASHBOARD;

    // 控件
    HWND navBtns_[PAGE_COUNT] = {};
    HWND listBox_    = nullptr;   // 主列表
    HWND detailBox_  = nullptr;   // 详情/描述列表
    HWND actionBtns_[6] = {};      // 页面右上角操作按钮
    HWND statusBar_ = nullptr;

    // 配色（高级暖色 · 爱心主题）
    COLORREF clrBg      = RGB(0xFD, 0xF6, 0xEE);  // 奶油米白
    COLORREF clrSidebar = RGB(0x3E, 0x2F, 0x2A);   // 深咖（侧边栏）
    COLORREF clrAccent  = RGB(0xE8, 0xA1, 0x9A);   // 珊瑚粉
    COLORREF clrGold    = RGB(0xD9, 0xB8, 0x8F);   // 柔金
    COLORREF clrText    = RGB(0x4A, 0x3B, 0x33);   // 深褐文字
    COLORREF clrCard    = RGB(0xFF, 0xFF, 0xFF);
    COLORREF clrGreen   = RGB(0x6B, 0x7F, 0x6B);   // 墨绿

    // 布局常量
    const int sidebarW_ = 170;
    const int margin_   = 24;

    // ---- 界面构建与刷新 ----
    void buildUI();
    void switchPage(Page p);
    void refreshPage();
    void refreshDashboard();
    void refreshPoints();
    void refreshCats();
    void refreshRecords();
    void refreshAlerts();
    void refreshAbout();
    void setStatus(const std::wstring& msg);

    // ---- 交互处理 ----
    void onAdd();
    void onEdit();
    void onDelete();
    void onFeed();
    void onListDoubleClick();
    int  selectedId() const;          // 当前列表选中项的实体 id

    // ---- 弹窗表单（模态对话框）----
    void showPointDialog(bool editing, int pointId = -1);
    void showCatDialog(bool editing, int catId = -1);
    void showFeedDialog();
    void showAboutDialog();

private:
    void  drawOwnerText(HDC hdc, RECT rc, const std::wstring& text,
                        COLORREF color, int fontSize, bool bold);
};

#endif // MAIN_WINDOW_H
