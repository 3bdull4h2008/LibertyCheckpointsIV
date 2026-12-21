@echo off
setlocal
set PROJ=C:\Users\abdullah\.gemini\antigravity\scratch\LibertyCheckpointsIV
if not exist "%PROJ%\build" mkdir "%PROJ%\build"

call "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 (
    echo ERROR: Failed to initialize VS2022 x86 BuildTools environment.
    exit /b 1
)

echo [1/3] Compiling LibertyCheckpointsIV.asi (x86 Release)...
cl.exe /nologo /std:c++17 /O2 /W4 /MT /EHsc /LD /I"%PROJ%\include" "%PROJ%\src\dllmain.cpp" /Fe:"%PROJ%\build\LibertyCheckpointsIV.asi" /Fo:"%PROJ%\build\dllmain.obj" /link user32.lib
if errorlevel 1 (
    echo ERROR: Failed to compile LibertyCheckpointsIV.asi
    exit /b 1
)

echo [2/3] Compiling unit tests...
cl.exe /nologo /std:c++17 /O2 /W4 /MT /EHsc /I"%PROJ%\include" "%PROJ%\tests\test_checkpoint_core.cpp" /Fe:"%PROJ%\build\test_checkpoint_core.exe" /Fo:"%PROJ%\build\test_checkpoint_core.obj"
if errorlevel 1 (
    echo ERROR: Failed to compile unit tests
    exit /b 1
)

echo [3/3] Running unit tests...
"%PROJ%\build\test_checkpoint_core.exe"
if errorlevel 1 (
    echo ERROR: Unit tests failed!
    exit /b 1
)

echo === BUILD AND ALL TESTS PASSED ===
exit /b 0
