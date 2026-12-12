@echo off
setlocal
set SCRIPT_DIR=%~dp0
set BUILD_DIR=%SCRIPT_DIR%build
if not exist "%BUILD_DIR%" mkdir "%BUILD_DIR%"

set PATH=C:\msys64\ucrt64\bin;%PATH%

echo Compiling Smart Milk ATM C++ Backend...
g++.exe -std=c++17 -O2 -Wall -Wextra ^
  -I"%SCRIPT_DIR%include" ^
  -I"%SCRIPT_DIR%models" ^
  -I"%SCRIPT_DIR%database" ^
  -I"%SCRIPT_DIR%services" ^
  -I"%SCRIPT_DIR%controllers" ^
  "%SCRIPT_DIR%src\config.cpp" ^
  "%SCRIPT_DIR%src\security.cpp" ^
  "%SCRIPT_DIR%src\http_server.cpp" ^
  "%SCRIPT_DIR%database\database.cpp" ^
  "%SCRIPT_DIR%services\auth_service.cpp" ^
  "%SCRIPT_DIR%services\milk_service.cpp" ^
  "%SCRIPT_DIR%services\order_service.cpp" ^
  "%SCRIPT_DIR%services\report_service.cpp" ^
  "%SCRIPT_DIR%controllers\auth_controller.cpp" ^
  "%SCRIPT_DIR%controllers\atm_controller.cpp" ^
  "%SCRIPT_DIR%controllers\customer_controller.cpp" ^
  "%SCRIPT_DIR%controllers\admin_controller.cpp" ^
  "%SCRIPT_DIR%src\main.cpp" ^
  -o "%BUILD_DIR%\milk_atm_server.exe" ^
  -lmariadb -lcrypto -lws2_32

if errorlevel 1 (
  echo Compilation failed.
  exit /b 1
)

echo Build succeeded: %BUILD_DIR%\milk_atm_server.exe
