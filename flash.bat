@echo off
setlocal
cd /d "%~dp0"

set "MODE=%~1"
set "PORT=%~2"
if not defined MODE set "MODE=arcade"
if /I "%MODE:~0,3%"=="COM" (
  set "PORT=%MODE%"
  set "MODE=arcade"
)

if /I "%MODE%"=="snake" (
  set "SKETCH=%~dp0snake."
) else if /I "%MODE%"=="space" (
  set "SKETCH=%~dp0space_shooter."
) else if /I "%MODE%"=="arcade" (
  set "SKETCH=%~dp0."
) else (
  echo Unknown game "%MODE%". Use arcade, space, or snake.
  pause
  exit /b 1
)

set "FQBN=esp32:esp32:nodemcu-32s"
set "CLI=%LOCALAPPDATA%\Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"

if not exist "%CLI%" (
  set "CLI="
  for /f "delims=" %%C in ('where arduino-cli 2^>nul') do if not defined CLI set "CLI=%%C"
)
if not defined CLI (
  echo Arduino CLI was not found. Install Arduino IDE or add arduino-cli to PATH.
  pause
  exit /b 1
)

if not defined PORT (
  for /f "usebackq delims=" %%P in (`powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0find-port.ps1" 2^>nul`) do set "PORT=%%P"
)
if not defined PORT (
  echo Could not identify a single USB serial port automatically.
  set /p "PORT=Enter the ESP32 port, for example COM3: "
)
if not defined PORT (
  echo No port was selected.
  pause
  exit /b 1
)

"%CLI%" core list | findstr /I /C:"esp32:esp32" >nul
if errorlevel 1 (
  echo Installing the ESP32 board package...
  "%CLI%" core install esp32:esp32
  if errorlevel 1 goto :failed
)

"%CLI%" lib list | findstr /I /C:"GFX Library for Arduino" >nul
if errorlevel 1 (
  echo Installing GFX Library for Arduino...
  "%CLI%" lib install "GFX Library for Arduino"
  if errorlevel 1 goto :failed
)

echo.
echo Compiling and uploading %MODE% to %PORT% using %FQBN%...
echo Close Arduino Serial Monitor if it is open.
"%CLI%" compile --fqbn "%FQBN%" --port "%PORT%" --upload --verify "%SKETCH%"
if errorlevel 1 goto :failed

echo.
echo Upload and verification completed successfully.
pause
exit /b 0

:failed
echo.
echo Compile or upload failed. If the board did not enter download mode, hold BOOT while upload starts.
pause
exit /b 1
