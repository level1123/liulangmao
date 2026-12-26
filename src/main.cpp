// ============================================================
// 流浪猫投喂点位记录系统 —— 程序入口
// 考核点：异常处理（启动加载失败也能给出友好提示，不崩溃）
// ============================================================
#include "AppController.h"
#include "MainWindow.h"
#include <windows.h>
#include <iostream>

// 启用 ComCtl32 v6：输入框子类化（SetWindowSubclass）自绘占位提示需要它
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    // 高分屏（含 4K / 系统缩放 125%~200%）下声明 DPI 感知：
    // 不再让系统把整窗位图拉伸，文字、线条、图案都按真实像素渲染，边缘才清晰
    {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (user32) {
            typedef BOOL (WINAPI* SetCtxFn)(HANDLE);
            auto setCtx = (SetCtxFn)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
            if (setCtx) setCtx((HANDLE)-4);          // PER_MONITOR_AWARE_V2
            else SetProcessDPIAware();               // 老系统兜底
        }
    }
    // 自动切换工作目录到 exe 所在目录的上级（exe 在 bin\，数据在项目根的 data\）
    // 解决双击 bin\StrayCatFeeding.exe 时找不到 data/图片/ 的问题
    {
        wchar_t exePath[MAX_PATH] = {0};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        // 去掉文件名，得到 exe 所在目录（bin\）
        wchar_t* p = wcsrchr(exePath, L'\\');
        if (p) {
            *p = L'\0';   // 现在 exePath = "...\bin"
            // 再去掉最后一段（bin），得到项目根目录
            wchar_t* p2 = wcsrchr(exePath, L'\\');
            if (p2) {
                *p2 = L'\0';   // 现在 exePath = 项目根目录
                SetCurrentDirectoryW(exePath);
            }
        }
    }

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
