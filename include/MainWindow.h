#ifndef MAIN_WINDOW_H
#define MAIN_WINDOW_H

#include "AppController.h"
#include <windows.h>
#include <gdiplus.h>
#include <string>
#include <vector>

// ============================================================
// MainWindow：Win32 原生图形界面（无第三方库）
// 改版布局：
//   - 左侧深咖导航栏（180px）
//   - 顶部页面标题区（60px）
//   - 右侧内容区（自绘 + 列表框混合）
//   - 底部固定操作工具栏（56px，不再悬浮遮挡）
//   - 底部状态栏（28px）
// ============================================================

// 导航按钮 ID
enum NavId {
    ID_NAV_DASHBOARD = 1001,
    ID_NAV_POINTS,
    ID_NAV_CATS,
    ID_NAV_RECORDS,
    ID_NAV_ALERTS,
    ID_NAV_ABOUT
};

// 操作按钮 ID（底部工具栏）
enum ActId {
    ID_ACT_ADD = 2001,
    ID_ACT_EDIT,
    ID_ACT_DELETE,
    ID_ACT_FEED,
    ID_ACT_REFRESH,
    ID_ACT_ABOUT,
    ID_ACT_CLEAR,
    ID_ACT_RESTORE
};

// 按钮数量（与上面的 ID 分离，避免 ID 段相互重叠）
const int NAV_COUNT = 6;
const int ACT_COUNT = 8;

// 控件 ID
enum CtlId {
    ID_LIST_MAIN = 3001,
    ID_LIST_DETAIL,
    ID_REC_SEARCH = 3101,     // 投喂流水页：关键词搜索框
    ID_LABEL_STATUS = 5001
};

class MainWindow {
public:
    MainWindow(HINSTANCE hInst, AppController& app);
    ~MainWindow();

    bool create();
    int  messageLoop();

    static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);

    // ---- 字符串工具（public，供 main.cpp 使用）----
    static std::wstring widen(const std::string& s);
    static std::string  narrow(const std::wstring& s);

private:
    // 页面枚举
    enum Page {
        PAGE_DASHBOARD = 0,
        PAGE_POINTS,
        PAGE_CATS,
        PAGE_RECORDS,
        PAGE_ALERTS,
        PAGE_ABOUT,
        PAGE_COUNT
    };

    HWND hwnd_   = nullptr;
    HINSTANCE hInst_;
    AppController& app_;
    Page currentPage_ = PAGE_DASHBOARD;
    int  selectedCatId_ = -1;      // 猫咪档案页当前选中的猫咪 id（-1 表示未选中）
    int  selectedRecordId_ = -1;   // 投喂流水页当前选中的记录 id（-1 表示未选中）
    int  selectedPointId_ = -1;    // 投喂点位页当前选中的点位 id（-1 表示未选中）
    int  recScroll_ = 0;           // 投喂流水页滚动的行偏移
    int  ptScroll_ = 0;            // 投喂点位页滚动的行偏移
    int  catScroll_ = 0;           // 猫咪档案页滚动的行偏移
    int  hoverPid_ = -1;           // 地图版鼠标悬停的点位 id（-1 表示没悬停）

    // ---- 投喂流水页：搜索与筛选条件（空串 / 0 表示不限）----
    std::wstring recKeyword_;          // 关键词（点位/志愿者/猫咪/备注）
    std::string  recPointFilter_;      // 点位名
    std::string  recVolFilter_;        // 志愿者
    std::string  recCatFilter_;        // 见到猫咪
    int          recDateFilter_ = 0;   // 0=全部 1=近 7 日 2=今日
    HWND         recSearchEdit_ = nullptr;          // 关键词输入框（仅流水页显示）
    RECT         recKwRect_{};                      // 关键词胶囊矩形（点击即聚焦输入框）
    std::vector<RECT> recHitRects_;                 // 筛选区热区
    std::vector<int>  recHitTypes_;                 // 0点位 1志愿者 2猫咪 3日期 5重置
    int               recDropOpen_ = -1;            // 展开中的下拉：0点位 1志愿者 2猫咪 3日期，-1 无
    int               recDropHover_ = -1;           // 下拉项的悬停下标
    std::vector<RECT> recDropItemRects_;            // 下拉项矩形（绘制与命中共用）

    // ---- 控件 ----
    HWND navBtns_[NAV_COUNT]    = {};
    HWND actionBtns_[ACT_COUNT]  = {};
    HWND listBox_   = nullptr;   // 主列表（部分页面用）
    HWND detailBox_ = nullptr;   // 详情/副列表
    HWND statusBar_ = nullptr;

    // ---- 布局常量（统一驱动，避免散点坐标）----
    const int sidebarW_  = 180;
    const int titleBarH_  = 64;
    const int toolBarH_   = 60;
    const int statusBarH_ = 28;
    const int margin_     = 20;
    const int gap_        = 12;

    // ---- 整窗等比缩放（窗口放大/全屏时，排版按原比例一起放大）----
    float uiScaleX_ = 1.0f;
    float uiScaleY_ = 1.0f;
    RECT  clientRect() const;                                       // 逻辑（虚拟）客户区，绘制与命中共用
    int   px(int v) const { return (int)(v * uiScaleX_ + 0.5f); }   // 横向：逻辑 -> 物理
    int   py(int v) const { return (int)(v * uiScaleY_ + 0.5f); }   // 纵向：逻辑 -> 物理
    HFONT uiFontEdit_ = nullptr;
    HFONT uiFontStatus_ = nullptr;

    // ---- 配色（高级暖色 · 爱心主题）----
    COLORREF clrBg       = RGB(0xFD, 0xF6, 0xEE);  // 奶油米白（主背景）
    COLORREF clrSidebar  = RGB(0x3E, 0x2F, 0x2A);   // 深咖（侧边栏）
    COLORREF clrAccent   = RGB(0xE8, 0xA1, 0x9A);   // 珊瑚粉（强调）
    COLORREF clrAccentDk = RGB(0xD4, 0x88, 0x80);   // 深珊瑚（按下）
    COLORREF clrGold     = RGB(0xD9, 0xB8, 0x8F);   // 柔金
    COLORREF clrText     = RGB(0x4A, 0x3B, 0x33);   // 深褐文字
    COLORREF clrTextLt   = RGB(0x8A, 0x76, 0x6B);   // 浅褐（次要文字）
    COLORREF clrCard     = RGB(0xFF, 0xFF, 0xFF);   // 卡片白
    COLORREF clrCardBg   = RGB(0xFA, 0xEE, 0xE6);   // 卡片米
    COLORREF clrGreen    = RGB(0x6B, 0x7F, 0x6B);   // 墨绿（健康）
    COLORREF clrWarn     = RGB(0xC9, 0x7B, 0x5E);   // 暖赭（警告）

    // ---- 构建/刷新 ----
    void buildUI();
    void recalcLayout();                              // WM_SIZE 时统一排布
    void switchPage(Page p);
    void refreshPage();
    void drawPageContent(HDC hdc, RECT rc);           // WM_PAINT 时自绘内容
    void paintAll(HDC hdc);                           // 整窗绘制（双缓冲用）

    // 各页面绘制
    void drawDashboard(HDC hdc, RECT rc);
    void drawPointsPage(HDC hdc, RECT rc);
    void drawCatsPage(HDC hdc, RECT rc);
    void drawRecordsPage(HDC hdc, RECT rc);
    void drawAlertsPage(HDC hdc, RECT rc);
    void drawAboutPage(HDC hdc, RECT rc);

    // 装饰图案：抠好的图案元素，位置与大小都按「相对页面的比例」存
    // 窗口放大/全屏时等比跟着一起缩放，位置相对页面不变
    struct DecorItem {
        int   page  = 0;      // 所属页面（Page 枚举）
        int   asset = 0;      // 图案下标（decoCut_ 序号，从 0 开始）
        float fx    = 0.5f;   // 中心点 x / 客户区宽度
        float fy    = 0.5f;   // 中心点 y / 客户区高度
        float fs    = 0.18f;  // 最长边 / 客户区高度
    };
    void drawDeco(HDC hdc, int idx, int cx, int cy, int size, COLORREF tint, float alpha,
                  bool flat = false);
    void drawPageDecos(HDC hdc, RECT rc);            // 画当前页所有装饰
    RECT decorRect(const DecorItem& d) const;        // 装饰包围盒（逻辑坐标）
    void loadDecors();                               // 从 data/decor_layout.csv 读取
    void saveDecors();                               // 写回 data/decor_layout.csv
    std::vector<DecorItem> decors_;
    bool decorLoaded_   = false;
    std::vector<Gdiplus::Bitmap*> decoCut_;          // deco_01..deco_08（透明底）

    // ---- 提醒中心：提醒清单（共 10 条，一屏 5 条，滚轮下滑，点「完成」划掉该行）----
    struct AlertRow {
        std::wstring key;      // 原始文案，用于标记「已完成」
        std::wstring title;    // 点位名 / 猫咪名
        std::wstring body;     // 描述
        std::wstring tag;      // 类型标签
        COLORREF     tone = 0; // 标签配色
    };
    static const int ALERT_VISIBLE = 5;                    // 一屏显示 5 条
    std::vector<AlertRow> buildAlertRows() const;          // 生成提醒（已过滤已完成的）
    RECT alertPanelRect() const;                           // 左侧清单面板（绘制/命中共用）
    RECT alertBtnRect(const RECT& panel, int slot) const;  // 第 slot 个可见行的「完成」按钮
    int  alertBtnHit(int x, int y) const;                  // 命中的「完成」按钮所在行，-1 无
    void completeAlert(int idx);                           // 标记完成并移除，下面的行自动上移
    std::vector<std::wstring> alertDone_;                  // 已完成的提醒
    int  alertScroll_ = 0;                                 // 清单滚轮偏移（行）
    int  alertHover_  = -1;                                // 悬停的「完成」按钮所在行

    // ---- 提醒中心：右侧救助小贴士（点按钮，下方提示框显示对应明细）----
    int  tipFocus_ = -1;                                   // 选中的小贴士：0补粮 1巡点 2健康，-1 未选
    RECT alertSideRect() const;                            // 右侧小贴士面板（绘制/命中共用）
    RECT alertTipPillRect(const RECT& panel, int i) const; // 第 i 条小贴士的按钮
    int  alertTipHit(int x, int y) const;                  // 命中的小贴士下标，-1 无

    // 页面标题栏文字
    const wchar_t* pageTitle(Page p) const;
    const wchar_t* pageSubtitle(Page p) const;

    // ---- 交互 ----
    void onNavClicked(Page p);
    void onActionClicked(int actId);
    void onCatsPageClick(int x, int y);                   // 猫咪档案页：点击卡片选中
    void onDashboardClick(int x, int y);                  // 仪表盘：点击卡片跳转到对应模块
    std::vector<RECT> dashJumpRects_;                     // 仪表盘可点击热区（与 dashJumpPages_ 对应）
    std::vector<Page> dashJumpPages_;                     // 热区对应的目标页面
    RECT catCardRect(const RECT& rc, int idx) const;      // 猫咪卡片矩形（绘制/命中复用）
    void onRecordsPageClick(int x, int y);                // 投喂流水页：点击行选中
    std::vector<int> filteredRecordIdx() const;           // 按当前筛选条件过滤后的记录下标（按时间倒序）
    void onRecordsHover(int x, int y);                     // 流水页：下拉项悬停高亮
    void toggleRecordDrop(int type);                      // 打开/收起某个下拉框
    std::vector<std::string>  recordDropValues(int type) const;    // 下拉候选值（不含“全部”）
    std::vector<std::wstring> recordDropOptions(int type) const;   // 下拉显示项（首项为“全部”）
    bool recordDropIsCurrent(int type, int idx) const;             // 该下拉项是否为当前选中值
    void chooseRecordDropOption(int type, int idx);                // 选中某个下拉项
    void resetRecordFilters();                            // 重置全部筛选条件
    RECT recordRowRect(const RECT& rc, int shownIdx) const; // 流水行矩形（绘制/命中复用）
    int  recordsRowsPerPage(const RECT& rc) const;        // 一屏可显示的行数
    void onPointsPageClick(int x, int y);                 // 投喂点位页：点击卡片选中
    RECT pointCardRect(const RECT& rc, int shownIdx) const; // 点位卡片矩形（绘制/命中复用）
    int  pointsCardsPerPage(const RECT& rc) const;          // 一屏可显示的卡片数（3 列网格）
    int  catRowsPerPage(const RECT& rc) const;              // 猫咪档案页一屏可显示的行数（2 列）
    int  catCardHeight(const RECT& rc) const;               // 猫咪卡片高度（按可视高度拉伸填满）
    int  pointCardHeight(const RECT& rc) const;             // 点位卡片高度（按可视高度拉伸填满）
    RECT contentRect() const;                              // 内容区矩形（扣掉标题栏/工具栏/状态栏），绘制与命中共用
    bool mapMarkerPos(int slide, int idx, POINT& out) const;        // 第 slide 张地图上第 idx 个点位标记的中心坐标
    int  mapCurSlide() const;                                       // 轮播当前停在的页（0/1）
    int  mapHitMarker(int x, int y) const;                          // 命中的点位标记（返回点位 id，没有则 -1）
    void onPointsMapHover(int x, int y);                    // 地图版鼠标悬停：更新 hoverPid_

    // ---- 地图轮播（两张地图左右滑动切换）----
    RECT mapDeckRect() const;                 // 轮播可视区（一屏的范围）
    RECT mapSlidePanel(int i) const;          // 第 i 屏的整块面板（已含滑动/动画位移）
    RECT mapSlideImage(int i) const;          // 第 i 屏里地图图片的矩形（等比放大后居中）
    int  mapCtrlHit(int x, int y) const;      // 轮播控件命中：0 上一张 1 下一张 2/3 圆点，-1 无
    void mapGoToSlide(int i);                 // 滑到第 i 张（带缓动动画）
    void mapAnimTick();                       // 动画帧：缓动逼近目标
    float mapPos_ = 0.0f;                     // 当前轮播位置：0=第一张 1=第二张（可为小数，拖动中）
    int   mapTarget_ = 0;                     // 缓动目标
    bool  mapDragging_ = false;               // 是否正在按住拖动
    int   mapDragStartX_ = 0;                 // 按下时的 x
    float mapDragStartPos_ = 0.0f;            // 按下时的轮播位置
    int   mapSlide_ = 0;                      // 当前停在第几张（0/1）
    int   mapSelPid_ = -1;                    // 地图上点选的点位 id（点一下固定显示信息卡）
    void onAdd();
    void onEdit();
    void onDelete();
    void onClearRecords();                    // 清空全部投喂流水
    void onRestoreRecords();                  // 恢复刚刚删除/清空的投喂流水
    // 投喂流水撤销快照：删除或清空之前先存一份，点「↺ 恢复」原样放回
    std::vector<std::shared_ptr<FeedingRecord>> recUndo_;
    void layoutActionButtons();               // 底部操作按钮排布（按页面调整）
    void onFeed();
    void onListDoubleClick();
    int  selectedId() const;
    void setStatus(const std::wstring& msg);

    // ---- 弹窗 ----
    void showPointDialog(bool editing, int pointId = -1);
    void showCatDialog(bool editing, int catId = -1);
    void showFeedDialog();
    void showAboutDialog();

    // 背景音乐（data/bgm.mp3，循环播放）
    void startBgm();

    // ---- 自绘工具 ----
    void drawRoundRect(HDC hdc, RECT rc, COLORREF fill, COLORREF border, int radius);
    // 竖向渐变填充的圆角块（用于卡片背景，做出柔和过渡）
    void drawGradRound(HDC hdc, RECT rc, COLORREF c1, COLORREF c2, int radius);
    // 半透明色块叠加（radius>0 时为圆角/圆形），用于制造光斑与层次
    void fillAlpha(HDC hdc, RECT rc, COLORREF color, BYTE alpha, int radius = 0);
    // 侧边栏渐层取样：导航按钮铺底时与侧边栏面板无缝衔接
    COLORREF sidebarColorAt(int y) const;
    void drawCatPaw(HDC hdc, int x, int y, int size, COLORREF color);
    void drawHeart(HDC hdc, int x, int y, int size, COLORREF color);
    void drawText(HDC hdc, const RECT& rc, const std::wstring& text,
                  COLORREF color, int fontSize, bool bold, UINT format);

    // 全局装饰：在内容区角落画半透明猫爪印/卡通猫
    void drawGlobalDecor(HDC hdc, RECT contentRc);

    // ---- 图片加载与绘制 ----
    bool loadImages();                              // 启动时加载所有图片
    void drawImage(HDC hdc, const std::wstring& path, RECT rc, int alpha = 255);
    void drawImageByIdx(HDC hdc, int idx, RECT rc);  // 按缓存索引绘制

    std::vector<Gdiplus::Bitmap*> catPhotos_;   // 猫咪照片缓存（13张）
    std::vector<Gdiplus::Bitmap*> bowlImgs_;     // 猫碗图（4张）
    std::vector<Gdiplus::Bitmap*> decoImgs_;     // 装饰元素（14张卡通/图案）
    std::vector<Gdiplus::Bitmap*> btnImgs_;     // 按钮图案（7张）
    std::vector<Gdiplus::Bitmap*> iconImgs_;    // 从小图标表切出的小猫图案（39张）
    Gdiplus::Bitmap* campusMap_ = nullptr;      // 校园地图（主）
    Gdiplus::Bitmap* campusMap2_ = nullptr;     // 第二张地图
    Gdiplus::Bitmap* aboutCat_ = nullptr;       // 关于页大图（抠好的猫咪，带透明通道）
    Gdiplus::Bitmap* coverBmp_ = nullptr;       // 启动封面插画
    bool imagesLoaded_ = false;

    // ---- 启动封面：显示插画 + 标题，点一下才进入系统 ----
    bool splash_ = true;
    void drawSplash(HDC hdc);
    void setUIEnabled(bool enabled);            // 封面期间隐藏/显示子控件

    // 点位页视图切换：true=地图版，false=文字版（默认）
    bool pointsMapView_ = false;

    // 绘制图片辅助：等比缩放到 RECT
    void drawBitmapScaled(HDC hdc, Gdiplus::Bitmap* bmp, RECT rc);

    // 圆形图标底 + 随机小猫图案（图案居中）
    void drawBadgeIcon(HDC hdc, int cx, int cy, int r, COLORREF tone, int seed);
};

#endif // MAIN_WINDOW_H
