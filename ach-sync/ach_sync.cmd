@echo off
setlocal
set "HERE=%~dp0"
where py >nul 2>nul
if not errorlevel 1 (
  py -3 "%HERE%ach_sync.py" %*
  if errorlevel 1 pause
  exit /b
)
where python >nul 2>nul
if not errorlevel 1 (
  python "%HERE%ach_sync.py" %*
  if errorlevel 1 pause
  exit /b
)
echo No se encontro Python 3. Instala Python 3 (con Tkinter) o usa ACH Sync.exe en Windows.
pause
