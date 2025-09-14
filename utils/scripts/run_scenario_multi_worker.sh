#!/bin/bash

# Escenario 1: Múltiples Workers y Múltiples Queries
# Prueba la capacidad del master para manejar concurrencia.

set -euo pipefail

# --- Configuración y Paths ---
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"

# Array para guardar PIDs de procesos en background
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
    # Matar todos los PIDs guardados
    if [ ${#BG_PIDS[@]} -ne 0 ]; then
        kill "${BG_PIDS[@]}" 2>/dev/null || true
    fi
    preclean
    echo "Limpieza completa."
}

trap cleanup EXIT

# --- Compilación ---
echo "--- Compilando todos los módulos ---"
preclean # Limpieza inicial por si quedó algo corriendo
(cd "$REPO_DIR/utils" && make -s)
(cd "$REPO_DIR/storage" && make -s)
(cd "$REPO_DIR/master" && make -s)
(cd "$REPO_DIR/worker" && make -s)
(cd "$REPO_DIR/query_control" && make -s)

echo "--- Compilación completa ---"
echo ""

# --- Preparación de la Prueba ---
# Crear archivos de query de prueba
for i in {1..5}; do
    touch "/tmp/query_${i}.sql"
    echo "SELECT * FROM tabla WHERE id=${i};" > "/tmp/query_${i}.sql"
done
echo "Archivos de query de prueba creados en /tmp/"
echo ""

# --- Ejecución del Escenario ---
echo "--- Iniciando Escenario: Múltiples Workers y Queries ---"

echo "Iniciando Storage..."
(cd "$REPO_DIR/storage" && ./bin/storage src/.config) & BG_PIDS+=($!)

echo "Iniciando Master..."
(cd "$REPO_DIR/master" && ./bin/master src/.config) & BG_PIDS+=($!)

sleep 2 # Dar tiempo a que master y storage se levanten

echo "Iniciando 3 Workers..."
(cd "$REPO_DIR/worker" && ./bin/worker src/.config 1) & BG_PIDS+=($!)
(cd "$REPO_DIR/worker" && ./bin/worker src/.config 2) & BG_PIDS+=($!)
(cd "$REPO_DIR/worker" && ./bin/worker src/.config 3) & BG_PIDS+=($!)

sleep 1 # Dar tiempo a que los workers se conecten

echo "Lanzando 5 queries en ráfaga..."
(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "/tmp/query_1.sql" 1) & BG_PIDS+=($!)
(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "/tmp/query_2.sql" 2) & BG_PIDS+=($!)
(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "/tmp/query_3.sql" 3) & BG_PIDS+=($!)
(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "/tmp/query_4.sql" 4) & BG_PIDS+=($!)
(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "/tmp/query_5.sql" 5) & BG_PIDS+=($!)

echo ""
echo "Escenario en ejecución. Esperando 10 segundos para observar..."
sleep 10

echo ""
echo "--- Prueba finalizada --- "
