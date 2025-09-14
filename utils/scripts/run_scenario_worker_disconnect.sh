#!/bin/bash

# Escenario 2: Desconexión Abrupta de un Worker
# Prueba la resiliencia del master ante la caída de un worker.

set -euo pipefail

# --- Configuración y Paths ---
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"

declare -a BG_PIDS

# --- Funciones de Limpieza ---
preclean() {
    echo "--- Pre-clean: Matando procesos previos... ---"
    pkill -f "master/bin/master" || true
    pkill -f "storage/bin/storage" || true
    pkill -f "worker/bin/worker" || true
    pkill -f "query_control/bin/query_control" || true
    sleep 1
}

cleanup() {
    echo ""
    echo "--- Limpiando procesos en segundo plano --- "
    if [ ${#BG_PIDS[@]} -ne 0 ]; then
        kill "${BG_PIDS[@]}" 2>/dev/null || true
    fi
    preclean
    echo "Limpieza completa."
}

trap cleanup EXIT

# --- Compilación ---
echo "--- Compilando todos los módulos ---"
preclean
(cd "$REPO_DIR/utils" && make -s)
(cd "$REPO_DIR/storage" && make -s)
(cd "$REPO_DIR/master" && make -s)
(cd "$REPO_DIR/worker" && make -s)
(cd "$REPO_DIR/query_control" && make -s)

echo "--- Compilación completa ---"
echo ""

# --- Preparación de la Prueba ---
touch "/tmp/query_disconnect.sql"
echo "SELECT * FROM tabla_grande;" > "/tmp/query_disconnect.sql"
echo "Archivo de query de prueba creado en /tmp/"
echo ""

# --- Ejecución del Escenario ---
echo "--- Iniciando Escenario: Desconexión de Worker ---"

echo "Iniciando Storage..."
(cd "$REPO_DIR/storage" && ./bin/storage src/.config) & BG_PIDS+=($!)

echo "Iniciando Master..."
(cd "$REPO_DIR/master" && ./bin/master src/.config) & BG_PIDS+=($!)

sleep 2

echo "Iniciando Worker original (ID 100)..."
(cd "$REPO_DIR/worker" && ./bin/worker src/.config 100) & 
WORKER_PID=$!
BG_PIDS+=($!)

sleep 1

echo "Lanzando una query para que sea tomada por el worker..."
(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "/tmp/query_disconnect.sql" 1)

echo ""
echo "---> Escenario: El Worker (PID: $WORKER_PID) está 'procesando' la query."
sleep 4

echo "---> ¡ERROR SIMULADO! Matando al Worker (PID: $WORKER_PID) abruptamente..."
kill -9 $WORKER_PID || echo "El worker ya había muerto."
# Quitamos el PID de la lista de limpieza general
BG_PIDS=("${BG_PIDS[@]/$WORKER_PID}") 

echo "El master debería detectar la desconexión y (idealmente) re-encolar la query."
sleep 2

echo "Iniciando un nuevo Worker de reemplazo (ID 101)..."
(cd "$REPO_DIR/worker" && ./bin/worker src/.config 101) & BG_PIDS+=($!)

echo "El nuevo worker se ha conectado. Observando por 8 segundos..."
sleep 8

echo ""
echo "--- Prueba finalizada --- "
