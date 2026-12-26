@echo off
REM ============================================================
REM 流浪猫投喂点位记录系统 —— MSVC (Visual Studio 2022) 编译脚本
REM 用法：双击本文件，或在命令行执行 build_msvc.bat
REM ============================================================
setlocal

call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul

if not exist bin mkdir bin

echo [信息] 正在编译...
cl /utf-8 /std:c++17 /O2 /EHsc /W3 /DUNICODE /D_UNICODE ^
   /I include ^
   src\main.cpp src\Entity.cpp src\Cat.cpp src\FeedingPoint.cpp src\FeedingRecord.cpp ^
   src\AppController.cpp src\StatisticsService.cpp src\NotificationEngine.cpp src\MainWindow.cpp ^
   /Fe:bin\StrayCatFeeding.exe ^
   /link user32.lib gdi32.lib comctl32.lib shell32.lib /SUBSYSTEM:WINDOWS

if %ERRORLEVEL%==0 (
    echo.
    echo [成功] 编译完成：bin\StrayCatFeeding.exe
) else (
    echo.
    echo [失败] 编译出错，请检查上方错误信息。
)
pause
endlocal
