#!/usr/bin/env bash
set -euo pipefail

echo "==> [Plannex Vercel Build] Compilation du moteur C11 (si compilateur présent)"
mkdir -p engine/build
CC_BIN=""
if command -v gcc >/dev/null 2>&1; then
  CC_BIN="gcc"
elif command -v cc >/dev/null 2>&1; then
  CC_BIN="cc"
elif command -v clang >/dev/null 2>&1; then
  CC_BIN="clang"
fi

if [ -n "$CC_BIN" ]; then
  echo "    Compilateur détecté : $CC_BIN"
  "$CC_BIN" -O2 -std=c11 \
    -Iengine/include -Iengine/third_party -Iengine/src \
    engine/third_party/cJSON.c \
    engine/src/rng.c \
    engine/src/json_io.c \
    engine/src/validate.c \
    engine/src/tt_solver.c \
    engine/src/exam_solver.c \
    engine/src/verify.c \
    engine/src/main.c \
    -lm -o engine/build/planc
  chmod +x engine/build/planc
  echo "    Moteur C11 compilé -> engine/build/planc"
else
  echo "    [INFO] Aucun compilateur C détecté dans l'image de build Vercel."
  echo "           L'API restera opérationnelle (CRUD, import/export, dashboard) ;"
  echo "           pour l'optimisation C11 sans limite de durée, reliez VITE_API_BASE_URL vers le Dockerfile."
fi

echo "==> [Plannex Vercel Build] Build Frontend Vite/React"
cd frontend
npm ci
npm run build
