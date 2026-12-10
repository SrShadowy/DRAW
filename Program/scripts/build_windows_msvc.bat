@echo off
setlocal enabledelayedexpansion

:: ============================================================================
:: DRAW Studio: Build e Empacotamento para Windows (MSVC / Visual Studio 2022)
::
:: Alternativa ao build_windows.ps1 quando voce quer o toolchain MSVC.
:: Gera pacote PORTATIL em dist\DRAW-Windows-x64 + zip.
::
:: Requer: "x64 Native Tools Command Prompt for VS 2022" OU o script carrega
:: o ambiente via vswhere/VsDevCmd automaticamente.
:: ============================================================================

set "SCRIPT_DIR=%~dp0"
pushd "%SCRIPT_DIR%..\.." >nul
set "ROOT_DIR=%CD%"
popd >nul

set "BUILD_DIR=%ROOT_DIR%\build\Windows_MSVC_Release"
set "DIST_DIR=%ROOT_DIR%\dist\DRAW-Windows-x64"
set "ZIP_FILE=%ROOT_DIR%\dist\DRAW-Windows-x64.zip"

:: --- Localiza o Qt (QT_DIR tem prioridade) ----------------------------------
set "QT_ROOT=%QT_DIR%"
if not defined QT_ROOT set "QT_ROOT=%QT_ROOT_DIR%"
if not defined QT_ROOT set "QT_ROOT=%QTDIR%"

if not defined QT_ROOT (
    :: Varre C:\Qt\<versao>\msvc*_64 e usa a maior versao encontrada.
    for /d %%V in ("C:\Qt\*") do (
        for /d %%K in ("%%~V\msvc*_64") do (
            if exist "%%~K\lib\cmake\Qt6\Qt6Config.cmake" set "QT_ROOT=%%~K"
        )
    )
)
if not exist "%QT_ROOT%\lib\cmake\Qt6\Qt6Config.cmake" (
    echo ERRO: Qt 6 nao encontrado.
    echo   Defina QT_DIR, por exemplo:  set QT_DIR=C:\Qt\6.9.1\msvc2022_64
    exit /b 1
)
if not exist "%QT_ROOT%\bin\windeployqt.exe" (
    echo ERRO: windeployqt.exe ausente em %QT_ROOT%\bin
    exit /b 1
)
echo Qt: %QT_ROOT%

:: --- Carrega ambiente MSVC se necessario ------------------------------------
where cl.exe >nul 2>nul
if errorlevel 1 (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if not exist "!VSWHERE!" (
        echo ERRO: Visual Studio 2022 com C++ nao encontrado.
        echo   Abra o "x64 Native Tools Command Prompt for VS 2022" e rode este .bat.
        exit /b 1
    )
    for /f "usebackq delims=" %%I in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS_PATH=%%I"
    if not exist "!VS_PATH!\Common7\Tools\VsDevCmd.bat" (
        echo ERRO: VsDevCmd.bat nao encontrado.
        exit /b 1
    )
    echo Carregando ambiente do Visual Studio...
    call "!VS_PATH!\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
    if errorlevel 1 (
        echo ERRO: falha ao carregar o ambiente do MSVC.
        exit /b 1
    )
)

:: --- Configuracao -----------------------------------------------------------
echo [1/4] Configurando CMake...
cmake -S "%ROOT_DIR%" -B "%BUILD_DIR%" ^
      -G "Visual Studio 17 2022" -A x64 ^
      -DCMAKE_BUILD_TYPE=Release ^
      -DCMAKE_PREFIX_PATH="%QT_ROOT%" ^
      -DDRAW_BUILD_TESTS=OFF ^
      -DDRAW_ENABLE_NATIVE_ARCH=OFF
if errorlevel 1 (
    echo ERRO: falha ao configurar o CMake.
    echo   Se houver cache antigo, apague: %BUILD_DIR%
    exit /b 1
)

:: --- Compilacao -------------------------------------------------------------
echo [2/4] Compilando DRAW em Release...
cmake --build "%BUILD_DIR%" --config Release --parallel
if errorlevel 1 (
    echo ERRO: falha na compilacao.
    exit /b 1
)

:: --- Pasta portatil ---------------------------------------------------------
echo [3/4] Montando pasta portatil...
if exist "%DIST_DIR%" rmdir /s /q "%DIST_DIR%"
mkdir "%DIST_DIR%"

set "EXE_SRC=%BUILD_DIR%\DRAW.exe"
if not exist "%EXE_SRC%" set "EXE_SRC=%BUILD_DIR%\Release\DRAW.exe"
if not exist "%EXE_SRC%" set "EXE_SRC=%BUILD_DIR%\Program\Release\DRAW.exe"
if not exist "%EXE_SRC%" (
    echo ERRO: DRAW.exe nao encontrado em %BUILD_DIR%
    exit /b 1
)
copy /y "%EXE_SRC%" "%DIST_DIR%\DRAW.exe" >nul

:: --- Dependencias do Qt -----------------------------------------------------
echo [4/4] Empacotando dependencias Qt com windeployqt...
"%QT_ROOT%\bin\windeployqt.exe" --release --no-translations ^
    --no-system-d3d-compiler --no-opengl-sw --compiler-runtime ^
    --dir "%DIST_DIR%" "%DIST_DIR%\DRAW.exe"
if errorlevel 1 (
    echo ERRO: windeployqt falhou.
    exit /b 1
)

:: --- Zip --------------------------------------------------------------------
if exist "%ZIP_FILE%" del /q "%ZIP_FILE%"
powershell -NoProfile -Command "Compress-Archive -Path '%DIST_DIR%\*' -DestinationPath '%ZIP_FILE%' -Force"
if errorlevel 1 (
    echo ERRO: falha ao criar o zip.
    exit /b 1
)

echo.
echo ============================================================
echo   SUCESSO: pacote portatil gerado
echo   Pasta: %DIST_DIR%
echo   Zip:   %ZIP_FILE%
echo ============================================================
endlocal
