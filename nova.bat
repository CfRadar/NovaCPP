@echo off
if "%1"=="" goto :usage
if "%1"=="clean" (
    echo [NovaCPP] Cleaning build artifacts...
    if exist build rmdir /s /q build
    echo [NovaCPP] Done.
    exit /b 0
)
if "%1"=="agent" (
    node scripts\agent-cli.js %2 %3 %4 %5
    exit /b %ERRORLEVEL%
)
if "%1"=="add" (
    node scripts\novaui-registry.js %2 %3 %4 %5 %6
    exit /b %ERRORLEVEL%
)

if not exist build\CMakeCache.txt (
    cmake -B build
    if errorlevel 1 exit /b 1
)

if "%1"=="dev" (
    node scripts\dev-watcher.js
    exit /b %ERRORLEVEL%
)
if "%1"=="watch" (
    node scripts\dev-watcher.js
    exit /b %ERRORLEVEL%
)
if "%1"=="build" (
    if "%2"=="--release" (
        cmake --build build --target NovaCPP --config Release --parallel
        if errorlevel 1 exit /b 1
    ) else (
        cmake --build build --target NovaCPP --config Debug --parallel
        if errorlevel 1 exit /b 1
    )
    exit /b 0
)
if "%1"=="run" (
    if "%2"=="--release" (
        cmake --build build --target NovaCPP --config Release --parallel
        if errorlevel 1 exit /b 1
        set ENVIRONMENT=production
        build\Release\NovaCPP.exe
    ) else (
        cmake --build build --target NovaCPP --config Debug --parallel
        if errorlevel 1 exit /b 1
        build\Debug\NovaCPP.exe
    )
    exit /b %ERRORLEVEL%
)
if "%1"=="test" (
    cmake -B build -DNOVACPP_BUILD_TESTS=ON
    if errorlevel 1 exit /b 1
    cmake --build build --parallel
    if errorlevel 1 exit /b 1
    if exist scripts\run-all-tests.py (
        python scripts\run-all-tests.py
    ) else (
        ctest --test-dir build --output-on-failure
    )
    exit /b %ERRORLEVEL%
)

:usage
echo Usage: nova [dev^|watch^|build [--release]^|run [--release]^|test^|clean^|agent^|add ^<component^>]
