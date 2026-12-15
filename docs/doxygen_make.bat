@echo off
rem Builds the source manual (HTML) with Doxygen and opens it in the browser.
rem Double-click this file, or run it from a terminal:  docs\doxygen_make.bat
rem   docs\doxygen_make.bat noopen   builds only (does not open the browser)
rem The settings are in Doxyfile (repository root). The output goes to docs\doxygen\ (not committed).
setlocal
cd /d "%~dp0.."

set "DOXYGEN=doxygen"
where doxygen >nul 2>nul
if errorlevel 1 set "DOXYGEN=C:\Program Files\doxygen\bin\doxygen.exe"
if "%DOXYGEN%"=="doxygen" goto build
if exist "%DOXYGEN%" goto build
echo Doxygen was not found. Install it with:
echo   winget install -e --id DimitriVanHeesch.Doxygen
echo   winget install -e --id Graphviz.Graphviz
pause
exit /b 1

:build
echo Building the manual from Source\Engine and Source\Game ... (about 40 seconds)
"%DOXYGEN%" Doxyfile >nul
if errorlevel 1 goto failed

set "WARNSIZE=0"
for %%A in (doxygen_warnings.txt) do set "WARNSIZE=%%~zA"
if "%WARNSIZE%"=="0" (
    echo Done. Warnings: none
) else (
    echo Done. Warnings ^(doxygen_warnings.txt^):
    type doxygen_warnings.txt
)

if /i not "%~1"=="noopen" start "" "docs\doxygen\html\index.html"
if not "%WARNSIZE%"=="0" if /i not "%~1"=="noopen" pause
exit /b 0

:failed
echo Doxygen failed. See the messages above.
pause
exit /b 1
