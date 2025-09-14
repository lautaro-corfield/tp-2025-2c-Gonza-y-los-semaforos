#!/bin/bash

# Escenario 3: Demostración de Planificación por Prioridades
# Prueba cómo el master encola y despacha queries con distintas prioridades.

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
for i in {1..4}; do
    touch "/tmp/query_prio_${i}.sql"
    echo "Query con ID de archivo ${i}" > "/tmp/query_prio_${i}.sql"
done
echo "Archivos de query de prueba creados en /tmp/"
echo ""

# --- Ejecución del Escenario ---
echo "--- Iniciando Escenario: Planificación por Prioridades ---"

echo "Iniciando Storage..."
(cd "$REPO_DIR/storage" && ./bin/storage src/.config) & BG_PIDS+=($!)

echo "Iniciando Master... (Planificador actual: FIFO)"
(cd "$REPO_DIR/master" && ./bin/master src/.config) & BG_PIDS+=($!)

sleep 2

echo "Iniciando 1 Worker (para ver la cola en acción)..."
(cd "$REPO_DIR/worker" && ./bin/worker src/.config 1) & BG_PIDS+=($!)

sleep 1

echo "Lanzando queries con distintas prioridades..."
echo "(El planificador FIFO actual debería ignorar la prioridad)"

(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "/tmp/query_prio_1.sql" 5) & BG_PIDS+=($!)
echo "Enviada Query 1 (Prioridad BAJA: 5)"
sleep 0.2 # Pequeña pausa para asegurar el orden de llegada

(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "/tmp/query_prio_2.sql" 5) & BG_PIDS+=($!)
echo "Enviada Query 2 (Prioridad BAJA: 5)"
sleep 0.2

(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "/tmp/query_prio_3.sql" 1) & BG_PIDS+=($!)
echo "Enviada Query 3 (Prioridad ALTA: 1)"
sleep 0.2

(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "/tmp/query_prio_4.sql" 5) & BG_PIDS+=($!)
echo "Enviada Query 4 (Prioridad BAJA: 5)"

echo ""
echo "Escenario en ejecución. Esperando 15 segundos para observar..."
sleep 15

echo ""
echo "--- Prueba finalizada --- "
