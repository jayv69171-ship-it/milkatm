@echo off
setlocal
set ROOT_DIR=%~dp0
set PATH=C:\msys64\ucrt64\bin;%PATH%

if not exist "%ROOT_DIR%backend\build\milk_atm_server.exe" (
  echo Backend executable not found. Building first...
  call "%ROOT_DIR%backend\build.bat"
  if errorlevel 1 exit /b 1
)

echo Starting Smart Milk ATM C++ Server...
"%ROOT_DIR%backend\build\milk_atm_server.exe" "%ROOT_DIR%backend\config\db.env"
