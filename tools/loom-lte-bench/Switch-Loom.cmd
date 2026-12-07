@echo off
python "%~dp0profile.py" %*
set "loom_profile_exit=%ERRORLEVEL%"
if "%~1"=="" pause
exit /b %loom_profile_exit%
