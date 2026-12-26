@echo off
REM ============================================================
REM 流浪猫投喂点位记录系统 —— MinGW 编译脚本
REM 用法：双击本文件，或在命令行执行 build.bat
REM 编译完成后生成 bin\StrayCatFeeding.exe
REM ============================================================
setlocal

REM 尝试在常见路径定位 g++
where g++ >nul 2>nul
if %ERRORLEVEL%==0 (
    set GXX=g++
    goto :compile
)

if exist "C:\mingw64\bin\g++.exe" (
    set "PATH=C:\mingw64\bin;%PATH%"
    set GXX=g++
    goto :compile
)

if exist "D:\mingw64\bin\g++.exe" (
    set "PATH=D:\mingw64\bin;%PATH%"
    set GXX=g++
    goto :compile
)

echo [错误] 未找到 g++ 编译器，请安装 MinGW-w64 或在 Visual Studio 中打开本工程。
pause
exit /b 1

:compile
echo [信息] 使用编译器: %GXX%
if not exist bin mkdir bin

%GXX% -std=c++17 -O2 -mwindows -o bin\StrayCatFeeding.exe ^
    src\main.cpp ^
    src\Entity.cpp ^
    src\Cat.cpp ^
    src\FeedingPoint.cpp ^
    src\FeedingRecord.cpp ^
    src\AppController.cpp ^
    src\StatisticsService.cpp ^
    src\NotificationEngine.cpp ^
    src\MainWindow.cpp ^
    -Iinclude ^
    -luser32 -lgdi32 -lcomctl32 -lshell32

if %ERRORLEVEL%==0 (
    echo.
    echo [成功] 编译完成：bin\StrayCatFeeding.exe
    echo [提示] 首次运行会在 data\ 目录生成演示数据。
) else (
    echo.
    echo [失败] 编译出错，请检查上方错误信息。
)
pause
endlocal
