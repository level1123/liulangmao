@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /utf-8 /std:c++17 /O2 /EHsc /W3 /DUNICODE /D_UNICODE /I include src\*.cpp /Fo:obj_tmp\ /Fe:obj_tmp\StrayCatFeeding.exe /link user32.lib gdi32.lib comctl32.lib shell32.lib gdiplus.lib /SUBSYSTEM:WINDOWS