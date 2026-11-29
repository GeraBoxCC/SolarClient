@echo off
chcp 65001 >nul

mkdir build\windows\src >nul 2>&1
mkdir build\windows\third_party\bearssl >nul 2>&1

echo Compilando...
if "%~1"=="" ( make windows RELEASE=1 -j%NUMBER_OF_PROCESSORS% )
if /i "%~1"=="--opengl" ( make windows RELEASE=1 -j%NUMBER_OF_PROCESSORS% CFLAGS="-DCC_GFX_BACKEND=CC_GFX_BACKEND_GL1 -DCC_BUILD_GL11" )

if not exist output mkdir output
if exist "output\ClassiCube.exe" del /Q "output\ClassiCube.exe"
move ClassiCube.exe output

:: Crear ZIP
:ZIP
set /P packageStart="¿Empaquetar en un ZIP? (S/N)"
if /i "%packageStart%"=="S" goto :makeZip
if /i "%packageStart%"=="N" echo Se terminó el proceso '%~0'. && exit /b
goto :ZIP

:makeZip
echo Empaquetando...
if exist "ClassiCube.zip" del /Q /F ClassiCube.zip
ren output ClassiCube
tar -a -c -f ClassiCube.zip ClassiCube
ren ClassiCube output

echo Se terminó el proceso '%~0'.
exit /b