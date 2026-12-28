@echo off
setlocal EnableExtensions

rem Build all 7 Far Cry 3 Weather Mod v1.0 ReShade add-ons (32-bit x86).
rem Usage:
rem   build_all_addons.bat [RESHADE_INCLUDE_DIR] [IMGUI_DIR] [OUT_DIR]
rem
rem Defaults:
rem   RESHADE_INCLUDE_DIR = deps\reshade\include
rem   IMGUI_DIR           = deps\imgui
rem   OUT_DIR             = build

set "RESHADE_INC=%~1"
set "IMGUI_DIR=%~2"
set "OUT_DIR=%~3"

if "%RESHADE_INC%"=="" set "RESHADE_INC=deps\reshade\include"
if "%IMGUI_DIR%"=="" set "IMGUI_DIR=deps\imgui"
if "%OUT_DIR%"=="" set "OUT_DIR=build"

where g++ >nul 2>nul
if errorlevel 1 (
    echo [ERROR] 32-bit MinGW g++ not found in PATH.
    echo Install w64devkit ^(i686^) or MinGW-w64 i686 and add its bin folder to PATH.
    exit /b 1
)

if not exist "%RESHADE_INC%\reshade.hpp" (
    echo [ERROR] Missing "%RESHADE_INC%\reshade.hpp"
    echo Pass the ReShade include folder as argument 1, or place it at deps\reshade\include.
    exit /b 1
)

if not exist "%IMGUI_DIR%\imgui.h" (
    echo [ERROR] Missing "%IMGUI_DIR%\imgui.h"
    echo Pass the Dear ImGui folder as argument 2, or place it at deps\imgui.
    exit /b 1
)

if not exist "%OUT_DIR%" mkdir "%OUT_DIR%"

set "FLAGS=-m32 -O2 -std=c++17 -shared -Wall -Wextra -s -static-libgcc -static-libstdc++"

echo [1/7] Building FC3_WM_1_Weather.addon ...
g++ %FLAGS% -isystem "%RESHADE_INC%" -isystem "%IMGUI_DIR%" "addons\1_Weather\FC3_WeatherControl_Addon.cpp" -o "%OUT_DIR%\FC3_WM_1_Weather.addon" || goto :fail

echo [2/7] Building FC3_WM_2_Graphics.addon ...
g++ %FLAGS% -isystem "%RESHADE_INC%" -isystem "%IMGUI_DIR%" "addons\2_Graphics\FC3_Graphics_Addon.cpp" -o "%OUT_DIR%\FC3_WM_2_Graphics.addon" || goto :fail

echo [3/7] Building FC3_WM_3_FOV.addon ...
g++ %FLAGS% -isystem "%RESHADE_INC%" -isystem "%IMGUI_DIR%" "addons\3_FOV\FC3_FOV_Addon.cpp" -o "%OUT_DIR%\FC3_WM_3_FOV.addon" || goto :fail

echo [4/7] Building FC3_WM_4_Mouse.addon ...
g++ %FLAGS% -isystem "%RESHADE_INC%" -isystem "%IMGUI_DIR%" "addons\4_Mouse\FC3_Mouse_Addon.cpp" -o "%OUT_DIR%\FC3_WM_4_Mouse.addon" || goto :fail

echo [5/7] Building FC3_WM_5_Controller.addon ...
g++ %FLAGS% -isystem "%RESHADE_INC%" -isystem "%IMGUI_DIR%" "addons\5_Controller\FC3_ControllerControl_Addon.cpp" -o "%OUT_DIR%\FC3_WM_5_Controller.addon" || goto :fail

echo [6/7] Building FC3_WM_6_HUD.addon ...
g++ %FLAGS% -isystem "%RESHADE_INC%" -isystem "%IMGUI_DIR%" "addons\6_HUD\FC3_HUD_Addon.cpp" -o "%OUT_DIR%\FC3_WM_6_HUD.addon" || goto :fail

echo [7/7] Building FC3_WM_7_Trainer.addon ...
g++ %FLAGS% -isystem "%RESHADE_INC%" -isystem "%IMGUI_DIR%" "addons\7_Trainer\FC3_Trainer_Addon.cpp" -o "%OUT_DIR%\FC3_WM_7_Trainer.addon" || goto :fail

echo.
echo Done. All 7 add-ons built in "%OUT_DIR%".
exit /b 0

:fail
echo.
echo [ERROR] Build failed.
exit /b 1
