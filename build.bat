@echo off
setlocal
set CXX=g++
set RC=windres
where g++ >nul 2>nul
if errorlevel 1 (
    if exist "D:\vscode mingw\mingw64\bin\g++.exe" (
        set "CXX=D:\vscode mingw\mingw64\bin\g++.exe"
        set "RC=D:\vscode mingw\mingw64\bin\windres.exe"
        set "PATH=D:\vscode mingw\mingw64\bin;%PATH%"
    ) else (
        echo g++ not found. Install MinGW-w64 or edit CXX in this file.
        pause
        exit /b 1
    )
)
rem 1) compile the version resource (author / copyright / watermark into the exe)
rem    note: --preprocessor=cpp avoids windres breaking on paths that contain spaces
%RC% --preprocessor=cpp -c 65001 -i version.rc -o version.o
if errorlevel 1 (
    echo Resource compile FAILED.
    pause
    exit /b 1
)
rem 2) link statically so the exe needs no MinGW DLLs
%CXX% -std=c++17 -finput-charset=UTF-8 -O2 -static main.cpp version.o -o ziranzhixi.exe
if errorlevel 1 (
    echo.
    echo Build FAILED.
    pause
    exit /b 1
)
echo.
echo Build OK: ziranzhixi.exe  (single file, author info + watermark included)
pause
