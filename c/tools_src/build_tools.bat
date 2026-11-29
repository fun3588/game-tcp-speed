@echo off
setlocal
cd /d "%~dp0"

set "GCC=g++.exe"
where %GCC% >nul 2>&1
if errorlevel 1 (
  echo [X] g++ not found on PATH
  exit /b 1
)

echo [1/2] building mm_inject.exe ...
%GCC% -O2 -static -s -municode -DUNICODE -D_UNICODE -I..\gui mm_inject.cpp ..\gui\manual_map.cpp -o mm_inject.exe -lpsapi
if errorlevel 1 ( echo [X] mm_inject build failed & exit /b 1 )

echo [2/2] building listmods.exe ...
%GCC% -O2 -static -s -municode -DUNICODE -D_UNICODE listmods.cpp -o listmods.exe
if errorlevel 1 ( echo [X] listmods build failed & exit /b 1 )

echo [OK] built.
