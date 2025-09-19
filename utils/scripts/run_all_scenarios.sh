#!/bin/bash

# Script Supervisor Interactivo: Menu completo para probar algoritmos de planificación
# Incluye escenarios básicos, casos border, preemption robusto y logging detallado

set -euo pipefail

# --- Configuración y Paths ---
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
SCENARIOS_DIR="$SCRIPT_DIR"

# --- Configuración de Log ---
TIMESTAMP=$(date '+%Y%m%d_%H%M%S')
LOG_FILE="$SCRIPT_DIR/scenarios_execution_${TIMESTAMP}.log"

# --- Colores para mejor UX ---
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
PURPLE='\033[0;35m'
CYAN='\033[0;36m'
BOLD='\033[1m'
NC='\033[0m'

# --- Función de logging con timestamp ---
log_with_timestamp() {
    echo "[$(date '+%Y-%m-%d %H:%M:%S')] $1" | tee -a "$LOG_FILE"
}

# --- Función para mostrar banner ---
show_banner() {
    clear
    echo -e "${BOLD}${BLUE}"
    echo "╔══════════════════════════════════════════════════════════════════════════════╗"
    echo "║                    SUITE DE PRUEBAS DE PLANIFICACIÓN                        ║"
    echo "║                       Sistema Master-Worker Robusto                         ║"
    echo "╠══════════════════════════════════════════════════════════════════════════════╣"
    echo "║  Características implementadas:                                             ║"
    echo "║  • Estados robustos de workers (FREE, EXECUTING, PREEMPTING, TIMEOUT)      ║"
    echo "║  • Timeout handling para preemption                                         ║"
    echo "║  • Atomic state transitions                                                  ║"
    echo "║  • Context switching completo con program counter                           ║"
    echo "║  • Manejo robusto de queries pausadas                                       ║"
    echo "║  • Casos border y recuperación ante fallos                                  ║"
    echo "╚══════════════════════════════════════════════════════════════════════════════╝"
    echo -e "${NC}"
    echo ""
}

# --- Función para mostrar el menú principal ---
show_main_menu() {
    echo -e "${BOLD}${CYAN}MENÚ PRINCIPAL - SELECCIONA UNA OPCIÓN:${NC}"
    echo ""
    echo -e "${GREEN}=== ESCENARIOS BÁSICOS ===${NC}"
    echo "  1) Planificación FIFO básica"
    echo "  2) Planificación por Prioridades"
    echo "  3) Múltiples Workers coordinados"
    echo "  4) Desconexión de Workers"
    echo ""
    echo -e "${YELLOW}=== PREEMPTION ROBUSTO ===${NC}"
    echo "  5) Test principal de Preemption (RECOMENDADO)"
    echo "  6) Preemptions simultáneas"
    echo "  7) Tormenta de prioridades (stress test)"
    echo ""
    echo -e "${RED}=== CASOS BORDER Y FALLOS ===${NC}"
    echo "  8) Timeout de Workers"
    echo "  9) Fallo y recuperación de Workers"
    echo ""
    echo -e "${PURPLE}=== SUITES COMPLETAS ===${NC}"
    echo " 10) Ejecutar TODOS los escenarios básicos"
    echo " 11) Ejecutar TODOS los casos de preemption"
    echo " 12) Ejecutar TODOS los casos border"
    echo " 13) Ejecutar SUITE COMPLETA (¡Todo!)"
    echo ""
    echo -e "${BLUE}=== UTILIDADES ===${NC}"
    echo " 14) Limpiar logs antiguos"
    echo " 15) Ver estadísticas de ejecuciones"
    echo "  0) Salir"
    echo ""
    echo -e "${BOLD}Logs se guardan en: ${LOG_FILE}${NC}"
    echo ""
}

# --- Función para ejecutar un escenario individual ---
run_scenario() {
    local scenario_name="$1"
    local scenario_description="$2"
    local scenario_path="$SCENARIOS_DIR/$scenario_name"

    log_with_timestamp "======================================================================="
    log_with_timestamp "EJECUTANDO: $scenario_description"
    log_with_timestamp "Script: $scenario_name"
    log_with_timestamp "======================================================================="

    if [ ! -f "$scenario_path" ]; then
        echo -e "${RED}Error: El script '$scenario_path' no existe.${NC}" >&2
        log_with_timestamp "ERROR: Script no encontrado: $scenario_path"
        return 1
    fi

    if [ ! -x "$scenario_path" ]; then
        echo -e "${YELLOW}Aviso: Haciendo ejecutable el script $scenario_name${NC}"
        chmod +x "$scenario_path"
    fi

    local start_time=$(date +%s)
    echo -e "${BLUE}Iniciando escenario: $scenario_description${NC}"

    if timeout 300 bash "$scenario_path" 2>&1 | tee -a "$LOG_FILE"; then
        local end_time=$(date +%s)
        local duration=$((end_time - start_time))
        echo -e "${GREEN}✅ ÉXITO: '$scenario_description' completado en ${duration}s${NC}"
        log_with_timestamp "ÉXITO: Escenario completado en ${duration}s"
        return 0
    else
        local exit_code=$?
        local end_time=$(date +%s)
        local duration=$((end_time - start_time))
        if [ $exit_code -eq 124 ]; then
            echo -e "${RED}⏰ TIMEOUT: '$scenario_description' excedió 5 minutos${NC}"
            log_with_timestamp "TIMEOUT: Escenario excedió tiempo límite"
        else
            echo -e "${RED}❌ ERROR: '$scenario_description' falló (código $exit_code) después de ${duration}s${NC}"
            log_with_timestamp "ERROR: Escenario falló con código $exit_code después de ${duration}s"
        fi
        return $exit_code
    fi
}

# --- Función para ejecutar suite de escenarios ---
run_suite() {
    local suite_name="$1"
    shift
    local scenarios=("$@")

    echo -e "${BOLD}${PURPLE}Ejecutando suite: $suite_name${NC}"
    log_with_timestamp "INICIANDO SUITE: $suite_name"

    local suite_start_time=$(date +%s)
    local successful=0
    local failed=0

    for scenario_info in "${scenarios[@]}"; do
        IFS='|' read -r script_name description <<< "$scenario_info"

        echo ""
        echo -e "${CYAN}Preparando escenario: $description${NC}"
        sleep 2

        if run_scenario "$script_name" "$description"; then
            ((successful++))
        else
            ((failed++))
            echo -e "${YELLOW}Continuando con el siguiente escenario...${NC}"
        fi

        echo ""
        echo -e "${BOLD}Presiona Enter para continuar al siguiente escenario...${NC}"
        read -r
    done

    local suite_end_time=$(date +%s)
    local suite_duration=$((suite_end_time - suite_start_time))

    echo ""
    echo -e "${BOLD}${PURPLE}RESUMEN DE SUITE: $suite_name${NC}"
    echo -e "${GREEN}Exitosos: $successful${NC}"
    echo -e "${RED}Fallidos: $failed${NC}"
    echo -e "${BLUE}Duración total: ${suite_duration}s${NC}"
    log_with_timestamp "SUITE COMPLETADA: $suite_name - Exitosos: $successful, Fallidos: $failed, Duración: ${suite_duration}s"
}

# --- Función para limpiar logs antiguos ---
cleanup_logs() {
    echo -e "${YELLOW}Limpiando logs antiguos...${NC}"

    local log_count=$(find "$SCRIPT_DIR" -name "scenarios_execution_*.log" -mtime +7 | wc -l)

    if [ "$log_count" -gt 0 ]; then
        echo -e "${BLUE}Encontrados $log_count logs de más de 7 días.${NC}"
        echo "¿Deseas eliminarlos? (y/N):"
        read -r response
        if [[ "$response" =~ ^[Yy]$ ]]; then
            find "$SCRIPT_DIR" -name "scenarios_execution_*.log" -mtime +7 -delete
            echo -e "${GREEN}Logs antiguos eliminados.${NC}"
        else
            echo -e "${YELLOW}Operación cancelada.${NC}"
        fi
    else
        echo -e "${GREEN}No hay logs antiguos para eliminar.${NC}"
    fi
}

# --- Función para mostrar estadísticas ---
show_statistics() {
    echo -e "${BOLD}${CYAN}ESTADÍSTICAS DE EJECUCIONES:${NC}"
    echo ""

    local total_logs=$(find "$SCRIPT_DIR" -name "scenarios_execution_*.log" | wc -l)
    echo -e "${BLUE}Total de logs generados: $total_logs${NC}"

    if [ "$total_logs" -gt 0 ]; then
        local latest_log=$(find "$SCRIPT_DIR" -name "scenarios_execution_*.log" -printf '%T@ %p\n' | sort -n | tail -1 | cut -d' ' -f2-)
        echo -e "${GREEN}Log más reciente: $(basename "$latest_log")${NC}"

        local size_mb=$(du -sh "$SCRIPT_DIR"/*.log 2>/dev/null | awk '{total+=$1} END {print total "M"}' || echo "0M")
        echo -e "${YELLOW}Espacio usado por logs: $size_mb${NC}"

        echo ""
        echo -e "${PURPLE}Últimas 5 ejecuciones:${NC}"
        find "$SCRIPT_DIR" -name "scenarios_execution_*.log" -printf '%T@ %p\n' | sort -nr | head -5 | while read -r timestamp path; do
            local date_str=$(date -d "@${timestamp%.*}" '+%Y-%m-%d %H:%M:%S')
            echo "  • $(basename "$path") - $date_str"
        done
    fi
}

# --- Arrays de escenarios ---
BASIC_SCENARIOS=(
    "run_scenario_fifo.sh|Planificación FIFO básica"
    "run_scenario_priorities.sh|Planificación por Prioridades"
    "run_scenario_multi_worker.sh|Múltiples Workers coordinados"
    "run_scenario_worker_disconnect.sh|Desconexión de Workers"
)

PREEMPTION_SCENARIOS=(
    "test_preemption.sh|Test principal de Preemption (Robusto)"
    "run_scenario_simultaneous_preemption.sh|Preemptions simultáneas"
    "run_scenario_priority_storm.sh|Tormenta de prioridades"
)

BORDER_SCENARIOS=(
    "run_scenario_timeout.sh|Timeout de Workers"
    "run_scenario_worker_failure.sh|Fallo y recuperación de Workers"
)

ALL_SCENARIOS=(
    "${BASIC_SCENARIOS[@]}"
    "${PREEMPTION_SCENARIOS[@]}"
    "${BORDER_SCENARIOS[@]}"
)

# --- Función principal ---
main() {
    # Inicializar log
    log_with_timestamp "INICIO DE SESIÓN - Suite de Pruebas de Planificación"
    log_with_timestamp "Directorio de trabajo: $SCRIPT_DIR"

    while true; do
        show_banner
        show_main_menu

        echo -n -e "${BOLD}Tu selección: ${NC}"
        read -r choice

        case $choice in
            1)
                run_scenario "run_scenario_fifo.sh" "Planificación FIFO básica"
                ;;
            2)
                run_scenario "run_scenario_priorities.sh" "Planificación por Prioridades"
                ;;
            3)
                run_scenario "run_scenario_multi_worker.sh" "Múltiples Workers coordinados"
                ;;
            4)
                run_scenario "run_scenario_worker_disconnect.sh" "Desconexión de Workers"
                ;;
            5)
                run_scenario "test_preemption.sh" "Test principal de Preemption (RECOMENDADO)"
                ;;
            6)
                run_scenario "run_scenario_simultaneous_preemption.sh" "Preemptions simultáneas"
                ;;
            7)
                run_scenario "run_scenario_priority_storm.sh" "Tormenta de prioridades (stress test)"
                ;;
            8)
                run_scenario "run_scenario_timeout.sh" "Timeout de Workers"
                ;;
            9)
                run_scenario "run_scenario_worker_failure.sh" "Fallo y recuperación de Workers"
                ;;
            10)
                run_suite "ESCENARIOS BÁSICOS" "${BASIC_SCENARIOS[@]}"
                ;;
            11)
                run_suite "CASOS DE PREEMPTION" "${PREEMPTION_SCENARIOS[@]}"
                ;;
            12)
                run_suite "CASOS BORDER" "${BORDER_SCENARIOS[@]}"
                ;;
            13)
                run_suite "SUITE COMPLETA" "${ALL_SCENARIOS[@]}"
                ;;
            14)
                cleanup_logs
                ;;
            15)
                show_statistics
                ;;
            0)
                echo -e "${GREEN}¡Gracias por usar la Suite de Pruebas!${NC}"
                log_with_timestamp "FIN DE SESIÓN"
                echo -e "${BLUE}Log de esta sesión guardado en: $LOG_FILE${NC}"
                exit 0
                ;;
            *)
                echo -e "${RED}Opción inválida. Por favor selecciona un número del 0 al 15.${NC}"
                ;;
        esac

        echo ""
        echo -e "${BOLD}Presiona Enter para volver al menú principal...${NC}"
        read -r
    done
}

# --- Verificar prerrequisitos ---
echo -e "${BLUE}Verificando prerrequisitos...${NC}"

# Verificar que estamos en el directorio correcto
if [ ! -d "$REPO_DIR/master" ] || [ ! -d "$REPO_DIR/worker" ] || [ ! -d "$REPO_DIR/query_control" ]; then
    echo -e "${RED}Error: No se encontraron los directorios del proyecto.${NC}"
    echo "Asegúrate de ejecutar este script desde utils/scripts/"
    exit 1
fi

# Compilar todos los módulos
echo -e "${YELLOW}Compilando módulos...${NC}"
make -C "$REPO_DIR/utils" >/dev/null 2>&1 || { echo -e "${RED}Error compilando utils${NC}"; exit 1; }
make -C "$REPO_DIR/master" >/dev/null 2>&1 || { echo -e "${RED}Error compilando master${NC}"; exit 1; }
make -C "$REPO_DIR/worker" >/dev/null 2>&1 || { echo -e "${RED}Error compilando worker${NC}"; exit 1; }
make -C "$REPO_DIR/query_control" >/dev/null 2>&1 || { echo -e "${RED}Error compilando query_control${NC}"; exit 1; }

echo -e "${GREEN}✅ Prerrequisitos verificados. Iniciando suite...${NC}"
sleep 2

# Ejecutar función principal
main