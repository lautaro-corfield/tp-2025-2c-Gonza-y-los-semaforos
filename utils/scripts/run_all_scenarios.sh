#!/bin/bash

# Script Supervisor: Ejecuta todos los escenarios de prueba en secuencia.
# Se detiene si alguno de los escenarios falla.

set -euo pipefail

# --- Configuración y Paths ---
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
SCENARIOS_DIR="$REPO_DIR/utils/scripts"

# --- Configuración de Log ---
TIMESTAMP=$(date '+%Y%m%d_%H%M%S')
LOG_FILE="$SCRIPT_DIR/scenarios_execution_${TIMESTAMP}.log"

# --- Función Auxiliar para Ejecutar Escenarios ---
run_scenario() {
    local scenario_name="$1"
    local scenario_path="$SCENARIOS_DIR/$scenario_name"

    echo "======================================================================" | tee -a "$LOG_FILE"
    echo "--- EJECUTANDO ESCENARIO: $scenario_name ---" | tee -a "$LOG_FILE"
    echo "--- INICIO: $(date '+%Y-%m-%d %H:%M:%S') ---" | tee -a "$LOG_FILE"
    echo "======================================================================" | tee -a "$LOG_FILE"

    if [ ! -f "$scenario_path" ]; then
        echo "Error: El script de escenario '$scenario_path' no existe." >&2 | tee -a "$LOG_FILE"
        exit 1
    fi

    local start_time=$(date +%s)

    # Ejecutar el script y capturar la salida. Si falla, el 'set -e' detendrá este script.
    if bash "$scenario_path" 2>&1 | tee -a "$LOG_FILE"; then
        local end_time=$(date +%s)
        local duration=$((end_time - start_time))
        echo "--- ÉXITO: El escenario '$scenario_name' finalizó correctamente en ${duration}s ---" | tee -a "$LOG_FILE"
    else
        local exit_code=$?
        local end_time=$(date +%s)
        local duration=$((end_time - start_time))
        echo "--- ERROR: El escenario '$scenario_name' falló con código $exit_code después de ${duration}s ---" | tee -a "$LOG_FILE"
        exit $exit_code
    fi

    echo "--- FIN: $(date '+%Y-%m-%d %H:%M:%S') ---" | tee -a "$LOG_FILE"
    echo "" | tee -a "$LOG_FILE"
    sleep 2 # Pausa para poder leer la salida
}

# --- Ejecución Principal ---
echo "**********************************************************************" | tee "$LOG_FILE"
echo "*** INICIANDO SUITE DE PRUEBAS DE ESCENARIOS ***" | tee -a "$LOG_FILE"
echo "*** TIMESTAMP: $(date '+%Y-%m-%d %H:%M:%S') ***" | tee -a "$LOG_FILE"
echo "*** LOG FILE: $LOG_FILE ***" | tee -a "$LOG_FILE"
echo "**********************************************************************" | tee -a "$LOG_FILE"
echo "" | tee -a "$LOG_FILE"

SUITE_START_TIME=$(date +%s)

run_scenario "run_scenario_fifo.sh"
run_scenario "run_scenario_multi_worker.sh"
run_scenario "run_scenario_worker_disconnect.sh"
run_scenario "run_scenario_priorities.sh"

SUITE_END_TIME=$(date +%s)
SUITE_DURATION=$((SUITE_END_TIME - SUITE_START_TIME))

echo "**********************************************************************" | tee -a "$LOG_FILE"
echo "*** ¡TODOS LOS ESCENARIOS FINALIZARON EXITOSAMENTE! ***" | tee -a "$LOG_FILE"
echo "*** DURACIÓN TOTAL: ${SUITE_DURATION}s ***" | tee -a "$LOG_FILE"
echo "*** FINALIZADO: $(date '+%Y-%m-%d %H:%M:%S') ***" | tee -a "$LOG_FILE"
echo "*** LOG GUARDADO EN: $LOG_FILE ***" | tee -a "$LOG_FILE"
echo "**********************************************************************" | tee -a "$LOG_FILE"

exit 0
