@echo off
python -c "import sys; sys.exit(sys.version_info < (3,11))" >nul 2>&1
if not errorlevel 1 (
    python "%~dp0bench_console.py" %*
    goto finished
)
py -3 -c "import sys; sys.exit(sys.version_info < (3,11))" >nul 2>&1
if not errorlevel 1 (
    py -3 "%~dp0bench_console.py" %*
    goto finished
)
echo Install Python 3.11 or newer, then open Run-LTE-Bench.cmd again.
if "%~1"=="" pause
exit /b 2

:finished
set "loom_bench_exit=%errorlevel%"
if "%~1"=="" pause
exit /b %loom_bench_exit%
