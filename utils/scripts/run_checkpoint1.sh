#!/bin/bash

# Script para compilar y ejecutar la prueba del Checkpoint 1
# Ubicación: utils/scripts/run_checkpoint1.sh
# Se puede ejecutar desde cualquier carpeta; resuelve el root del repo automáticamente.

set -euo pipefail

# Resolver paths
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"

preclean() {
    echo "--- Pre-clean: matando procesos previos de master/storage/worker/query_control ---"
    for bin in "$REPO_DIR/master/bin/master" \
               "$REPO_DIR/storage/bin/storage" \
               "$REPO_DIR/worker/bin/worker" \
               "$REPO_DIR/query_control/bin/query_control"; do
        mapfile -t PIDS < <(pgrep -f "^${bin}$" 2>/dev/null || true)
        if [[ ${#PIDS[@]} -gt 0 ]]; then
            for pid in "${PIDS[@]}"; do
                echo "Matando $bin (PID: $pid)"
                kill "$pid" 2>/dev/null || true
                sleep 0.2
                kill -9 "$pid" 2>/dev/null || true
            done
        fi
    done
}

# --- Función de Limpieza ---
cleanup() {
    echo ""
    echo "--- Limpiando procesos en segundo plano ---"
    if [[ -n "${MASTER_PID:-}" ]] && kill -0 "$MASTER_PID" 2>/dev/null; then
        kill "$MASTER_PID" || true
        echo "Proceso Master (PID: $MASTER_PID) finalizado."
    fi
    if [[ -n "${STORAGE_PID:-}" ]] && kill -0 "$STORAGE_PID" 2>/dev/null; then
        kill "$STORAGE_PID" || true
        echo "Proceso Storage (PID: $STORAGE_PID) finalizado."
    fi
}

trap cleanup EXIT

# --- Compilación ---
echo "--- Compilando todos los módulos ---"
preclean
(cd "$REPO_DIR/utils" && make)
(cd "$REPO_DIR/storage" && make)
(cd "$REPO_DIR/master" && make)
(cd "$REPO_DIR/worker" && make)
(cd "$REPO_DIR/query_control" && make)
echo "--- Compilación completa ---"
echo ""

# --- Preparación de la Prueba ---
QUERY_FILE="/tmp/mi_query_de_prueba.txt"
touch "$QUERY_FILE"
echo "Archivo de query de prueba en: $QUERY_FILE"
echo ""

# --- Ejecución ---
echo "--- Iniciando los módulos para la prueba del Checkpoint 1 ---"

echo "Iniciando Storage..."
(cd "$REPO_DIR/storage" && ./bin/storage src/.config) &
STORAGE_PID=$!

echo "Iniciando Master..."
(cd "$REPO_DIR/master" && ./bin/master src/.config) &
MASTER_PID=$!

sleep 2

echo "Iniciando Worker..."
(cd "$REPO_DIR/worker" && ./bin/worker src/.config 1) &

echo "Iniciando Query Control..."
(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "$QUERY_FILE" 5)

echo ""
echo "--- Prueba finalizada ---"
echo "Puedes revisar los archivos .log en los directorios de cada módulo para ver el resultado."
echo ""
