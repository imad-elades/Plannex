@echo off
chcp 65001 >nul
setlocal EnableExtensions
title Plannex — Lanceur Automatique (Emplois du temps & Examens)
cd /d "%~dp0"

echo ============================================================
echo   Plannex - Planification Academique (FastAPI + C11 + React)
echo ============================================================
echo.

REM 1. Localiser l'interpreteur Python (.venv prioritaire, puis python / py)
set "PY_CMD="
if exist ".venv\Scripts\python.exe" (
    set "PY_CMD=.venv\Scripts\python.exe"
) else (
    where python >nul 2>&1
    if not errorlevel 1 (
        set "PY_CMD=python"
    ) else (
        where py >nul 2>&1
        if not errorlevel 1 set "PY_CMD=py -3"
    )
)

if "%PY_CMD%"=="" (
    echo [ERREUR] Python 3 est introuvable dans le PATH.
    echo Installez Python 3.10+ depuis https://www.python.org/ et cochez "Add Python to PATH".
    pause
    exit /b 1
)

REM 2. Verifier les dependances Python (fastapi, uvicorn, sqlalchemy, openpyxl, reportlab, PIL, multipart)
%PY_CMD% -c "import fastapi, uvicorn, sqlalchemy, openpyxl, reportlab, PIL, multipart" >nul 2>&1
if errorlevel 1 (
    echo [INFO] Installation des dependances Python manquantes...
    %PY_CMD% -m pip install -r backend\requirements.txt
    if errorlevel 1 (
        echo [ERREUR] Echec de l'installation des dependances Python.
        pause
        exit /b 1
    )
)

REM 3. Verifier que le moteur C11 planc.exe est compile
if not exist "engine\build\Release\planc.exe" (
    if not exist "engine\build\Debug\planc.exe" (
        if not exist "engine\build\planc.exe" (
            echo [INFO] Compilation du moteur C11 ^(planc.exe^)...
            cmake -S engine -B engine/build
            if errorlevel 1 (
                echo [ERREUR] CMake introuvable ou echec de configuration.
                pause
                exit /b 1
            )
            cmake --build engine/build --config Release
            if errorlevel 1 (
                echo [ERREUR] Echec de compilation du moteur C11.
                pause
                exit /b 1
            )
        )
    )
)

REM 4. Verifier que l'interface React est buildee
if not exist "frontend\dist\index.html" (
    echo [INFO] Compilation de l'interface React ^(frontend\dist^)...
    pushd frontend
    if not exist "node_modules" call npm install
    call npm run build
    if errorlevel 1 (
        popd
        echo [ERREUR] Echec du build frontend.
        pause
        exit /b 1
    )
    popd
)

echo [OK] Lancement du serveur Plannex et ouverture automatique du navigateur...
echo [ASTUCE] Ne fermez pas cette fenetre tant que vous utilisez l'application ^(Ctrl+C pour arreter^).
echo.

%PY_CMD% run.py
if errorlevel 1 (
    echo.
    echo [ERREUR] Le serveur s'est arrete de maniere inattendue.
    pause
    exit /b 1
)
