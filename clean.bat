@echo off
chcp 65001 >nul

where /R "%CD%\build" "*" /Q
if "%ERRORLEVEL%"=="1" (
    echo La carpeta 'build\' está vacía.
    echo No se hizo ninguna acción.
    exit /b 1
)

if not exist "build" ( mkdir build && echo Se creó "build\" para arreglar un error del Makefile. )
echo  Iniciando limpieza de archivos temporales
echo ===========================================
del /F /S /Q build\*
echo ===========================================
echo Proceso de limpieza finalizado.
exit /b