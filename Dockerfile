# ==============================================================================
# Plannex — Full-Stack Container (C11 Engine + FastAPI + Built React SPA)
# Utilisable tel quel ou comme backend distant derrière Vercel (VITE_API_BASE_URL)
# ==============================================================================
FROM node:20-slim AS frontend-build
WORKDIR /app/frontend
COPY frontend/package*.json ./
RUN npm ci
COPY frontend/ ./
RUN npm run build

FROM python:3.12-slim
WORKDIR /app

RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential cmake \
    && rm -rf /var/lib/apt/lists/*

COPY engine/ ./engine/
RUN cmake -S engine -B engine/build -DCMAKE_BUILD_TYPE=Release \
    && cmake --build engine/build -j2

COPY requirements.txt backend/requirements.txt ./
RUN pip install --no-cache-dir -r requirements.txt

COPY backend/ ./backend/
COPY data/modele_import.xlsx ./data/modele_import.xlsx
COPY --from=frontend-build /app/frontend/dist ./frontend/dist

ENV PYTHONUNBUFFERED=1
ENV PORT=8765
EXPOSE 8765

CMD ["sh", "-c", "PYTHONPATH=/app/backend uvicorn main:app --host 0.0.0.0 --port ${PORT:-8765}"]
