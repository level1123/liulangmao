// ============================================================
// 流浪猫投喂点位记录系统 —— 程序入口
// 考核点：异常处理（启动加载失败也能给出友好提示，不崩溃）
// ============================================================
#include "AppController.h"
#include "MainWindow.h"
#include <windows.h>
#include <iostream>

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    // 启动时加载数据（文件不存在则自动创建演示数据）
    AppController app;
    try {
        app.load();
    } catch (const FileException& ex) {
        MessageBoxW(nullptr,
            (std::wstring(L"数据文件加载失败：\n") + MainWindow::widen(ex.what())).c_str(),
            L"启动错误", MB_OK | MB_ICONERROR);
        return 1;
    } catch (const std::exception& ex) {
        MessageBoxW(nullptr,
            (std::wstring(L"系统启动异常：\n") + MainWindow::widen(ex.what())).c_str(),
            L"启动错误", MB_OK | MB_ICONERROR);
        return 1;
    }

    // 创建主窗口并进入消息循环
    MainWindow window(hInstance, app);
    if (!window.create()) {
        MessageBoxW(nullptr, L"主窗口创建失败", L"错误", MB_OK | MB_ICONERROR);
        return 1;
    }
    return window.messageLoop();
}
