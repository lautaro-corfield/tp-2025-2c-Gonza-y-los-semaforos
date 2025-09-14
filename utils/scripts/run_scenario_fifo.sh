#!/bin/bash

# Escenario más complejo: 2 Workers iniciales, 3 Query Controls concurrentes,
# y un 3er Worker tardío para atender la pendiente. Imprime resumen de logs.

set -euo pipefail

MASTER_PID=""; STORAGE_PID=""; W1_PID=""; W2_PID=""; W3_PID="";
QC1_PID=""; QC2_PID=""; QC3_PID="";

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"

preclean() {
  echo "--- Pre-clean: matando procesos previos de master/storage/worker/query_control ---"
  # Matar por ruta de binario si están vivos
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

cleanup() {
  echo "\n--- Limpiando procesos ---"
  for pid in $QC1_PID $QC2_PID $QC3_PID $W1_PID $W2_PID $W3_PID $MASTER_PID $STORAGE_PID; do
    if [[ -n "${pid}" ]] && kill -0 "$pid" 2>/dev/null; then
      kill "$pid" 2>/dev/null || true
    fi
  done
}
trap cleanup EXIT

echo "--- Compilando módulos ---"
# Asegurar que no haya instancias previas ocupando puertos
preclean
(cd "$REPO_DIR/utils" && make -s)
(cd "$REPO_DIR/storage" && make -s)
(cd "$REPO_DIR/master" && make -s)
(cd "$REPO_DIR/worker" && make -s)
(cd "$REPO_DIR/query_control" && make -s)
echo "OK"

echo "\n--- Preparando queries temporales ---"
Q1="/tmp/query_A.txt"; echo "-- Q1 --" > "$Q1"
Q2="/tmp/query_B.txt"; echo "-- Q2 --" > "$Q2"
Q3="/tmp/query_C.txt"; echo "-- Q3 --" > "$Q3"
echo "Q1=$Q1; Q2=$Q2; Q3=$Q3"

echo "\n--- Iniciando Storage y Master ---"
(cd "$REPO_DIR/storage" && ./bin/storage src/.config) & STORAGE_PID=$!
(cd "$REPO_DIR/master" && ./bin/master src/.config) & MASTER_PID=$!
sleep 1

echo "\n--- Iniciando 2 Workers (1 y 2) ---"
(cd "$REPO_DIR/worker" && ./bin/worker src/.config 1) & W1_PID=$!
(cd "$REPO_DIR/worker" && ./bin/worker src/.config 2) & W2_PID=$!
sleep 0.5

echo "\n--- Lanzando 3 Query Controls ---"
(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "$Q1" 5) & QC1_PID=$!
sleep 0.2
(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "$Q2" 2) & QC2_PID=$!
sleep 0.2
(cd "$REPO_DIR/query_control" && ./bin/query_control src/.config "$Q3" 9) & QC3_PID=$!

# Un worker tardío para tomar la query pendiente (si quedó alguna)
sleep 0.8
echo "\n--- Iniciando Worker tardío (3) ---"
(cd "$REPO_DIR/worker" && ./bin/worker src/.config 3) & W3_PID=$!

echo "\n--- Esperando finalización de Query Controls ---"
wait $QC1_PID $QC2_PID $QC3_PID
sleep 0.4

echo "\n--- Resumen de logs (últimas 40 líneas) ---"
echo "[MASTER] $REPO_DIR/master/master.log:"; tail -n 40 "$REPO_DIR/master/master.log" || true
echo
echo "[WORKER] $REPO_DIR/worker/worker.log:"; tail -n 40 "$REPO_DIR/worker/worker.log" || true
echo
echo "[QUERY_CONTROL] $REPO_DIR/query_control/query_control.log:"; tail -n 40 "$REPO_DIR/query_control/query_control.log" || true
echo
echo "[STORAGE] $REPO_DIR/storage/storage.log:"; tail -n 40 "$REPO_DIR/storage/storage.log" || true

echo "\n--- Fin del escenario ---"
