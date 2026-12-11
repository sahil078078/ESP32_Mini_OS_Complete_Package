@echo off
cd /d "%~dp0"
py -3 minios_mp4_converter.py
if errorlevel 1 (
 echo.
 echo Could not start converter. Run INSTALL_DEPENDENCIES.bat first.
 pause
)
