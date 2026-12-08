@echo off
setlocal
cd /d "%~dp0"
set CHERE_INVOKING=1
"C:\devkitPro\msys2\usr\bin\bash.exe" -l -c "make dist"
if errorlevel 1 (
    echo.
    echo [ERRO] Falha na compilacao.
    pause
    exit /b 1
)
echo.
echo [OK] FNS-Doctor.nro e FNS-Doctor.ovl compilados com sucesso em dist\!
pause
