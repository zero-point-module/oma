@echo off
setlocal

for %%I in ("%~dp0..") do set "OMA_ROOT=%%~fI"
set "MSYSTEM="
set "PYTHONPATH="
set "PYTHONHOME="
set "IDF_TOOLS_PATH=%OMA_ROOT%\.tools\espressif"
set "IDF_PATH=%OMA_ROOT%\.tools\esp-idf-v6.0.2"
set "IDF_PYTHON=%IDF_TOOLS_PATH%\python_env\idf6.0_py3.11_env\Scripts\python.exe"
set "BUILD_DIR=%OMA_ROOT%\build-clean-20260823"

call "%IDF_PATH%\export.bat" >nul
if errorlevel 1 exit /b 1

if /I "%~1"=="clean" (
    "%IDF_PYTHON%" "%IDF_PATH%\tools\idf.py" -C "%OMA_ROOT%\firmware" -B "%BUILD_DIR%" -D SDKCONFIG=sdkconfig.clean-20260823 -D SDKCONFIG_DEFAULTS=sdkconfig.defaults fullclean
    if errorlevel 1 exit /b 1
)

"%IDF_PYTHON%" "%IDF_PATH%\tools\idf.py" -C "%OMA_ROOT%\firmware" -B "%BUILD_DIR%" -D SDKCONFIG=sdkconfig.clean-20260823 -D SDKCONFIG_DEFAULTS=sdkconfig.defaults build
exit /b %errorlevel%
