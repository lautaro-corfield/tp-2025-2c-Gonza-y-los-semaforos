#!/bin/bash

# Script mejorado para probar algoritmo de desalojo con características robustas
# Incluye timeout handling, atomic state transitions, context switching y logging detallado

# --- Configuración ---
SCRIPT_DIR=$( cd -- "$( dirname -- "${BASH_SOURCE[0]}" )" &> /dev/null && pwd )
BASE_DIR=$( dirname "$( dirname "$SCRIPT_DIR" )" )

MASTER_BIN="$BASE_DIR/master/bin/master"
WORKER_BIN="$BASE_DIR/worker/bin/worker"
QC_BIN="$BASE_DIR/query_control/bin/query_control"

MASTER_CONFIG="$BASE_DIR/master/src/.config"
WORKER_CONFIG="$BASE_DIR/worker/src/.config"
QC_CONFIG="$BASE_DIR/query_control/src/.config"

QUERY_FILE="$BASE_DIR/worker/src/instructions.txt"

# Colores
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
RED='\033[0;31m'
NC='\033[0m'

# Limpieza
cleanup() {
    echo -e "\n${YELLOW}[CLEANUP]${NC} Terminando procesos..."
    pkill -P $$
    pkill -f "bin/master" 2>/dev/null
    pkill -f "bin/worker" 2>/dev/null
    pkill -f "bin/query_control" 2>/dev/null
}
trap cleanup EXIT

echo -e "${BLUE}=== PRUEBA DE ALGORITMO DE DESALOJO ===${NC}\n"

# Generar timestamp para logs únicos
TIMESTAMP=$(date +"%Y%m%d_%H%M%S")

# Definir rutas de logs con timestamp
MASTER_LOG_PATH="$BASE_DIR/master/master_preemption_${TIMESTAMP}.log"
WORKER_LOG_PATH="$BASE_DIR/worker/worker_preemption_${TIMESTAMP}.log"

# Preparar logs con timestamp
echo -e "${GREEN}[1]${NC} Preparando logs con timestamp..."
echo "   • Master log: $MASTER_LOG_PATH"
echo "   • Worker log: $WORKER_LOG_PATH"
echo "   • Timestamp: $TIMESTAMP"

# Crear los archivos de log vacíos
touch "$MASTER_LOG_PATH" "$WORKER_LOG_PATH"

# Compilar
echo -e "${GREEN}[2]${NC} Compilando módulos..."
make -C "$BASE_DIR/master" >/dev/null && echo "   ✓ Master compilado"
make -C "$BASE_DIR/worker" >/dev/null && echo "   ✓ Worker compilado"
make -C "$BASE_DIR/query_control" >/dev/null && echo "   ✓ Query Control compilado"

# Iniciar Master con planificador de prioridades
echo -e "\n${GREEN}[3]${NC} Iniciando Master con planificador PRIORIDADES..."
# Redirigir stdout a nuestro log personalizado
$MASTER_BIN $MASTER_CONFIG PRIORIDADES > "$MASTER_LOG_PATH" 2>&1 &
MASTER_PID=$!
sleep 1
echo "   ✓ Master iniciado (PID: $MASTER_PID)"
echo "   ✓ Planificador: PRIORIDADES (con desalojo)"
echo "   ✓ Logs redirigidos a: $(basename $MASTER_LOG_PATH)"

# Iniciar Worker
echo -e "\n${GREEN}[4]${NC} Iniciando Worker..."
# Redirigir stdout a nuestro log personalizado
$WORKER_BIN $WORKER_CONFIG WORKER_TEST > "$WORKER_LOG_PATH" 2>&1 &
WORKER_PID=$!
sleep 2
echo "   ✓ Worker iniciado (PID: $WORKER_PID)"
echo "   ✓ Logs redirigidos a: $(basename $WORKER_LOG_PATH)"

# Crear instrucciones para las queries
echo -e "\n${GREEN}[5]${NC} Preparando instrucciones para queries..."
QUERY_LOW_FILE="$SCRIPT_DIR/query_control/instructions_low_priority.txt"
QUERY_HIGH_FILE="$SCRIPT_DIR/query_control/instructions_high_priority.txt"

mkdir -p "$SCRIPT_DIR/query_control"

# Query de baja prioridad (larga para observar el desalojo)
echo "CALCULATE 3000" > "$QUERY_LOW_FILE"
echo "CALCULATE 2000" >> "$QUERY_LOW_FILE"
echo "CALCULATE 1000" >> "$QUERY_LOW_FILE"
echo "   ✓ Query de baja prioridad creada (6 segundos de ejecución)"

# Query de alta prioridad (corta pero prioritaria)
echo "CALCULATE 500" > "$QUERY_HIGH_FILE"
echo "CALCULATE 300" >> "$QUERY_HIGH_FILE"
echo "   ✓ Query de alta prioridad creada (0.8 segundos de ejecución)"

# Configurar query de baja prioridad
echo -e "\n${GREEN}[6]${NC} Configurando query BAJA prioridad (10)..."
QC_CONFIG_LOW="$BASE_DIR/query_control/src/.config_low"
echo "PATH_QUERY=$QUERY_LOW_FILE" > "$QC_CONFIG_LOW"
echo "PRIORIDAD=10" >> "$QC_CONFIG_LOW"
echo "IP_MASTER=127.0.0.1" >> "$QC_CONFIG_LOW"
echo "PUERTO_MASTER=8080" >> "$QC_CONFIG_LOW"
echo "LOG_LEVEL=INFO" >> "$QC_CONFIG_LOW"

# Configurar query de alta prioridad
QC_CONFIG_HIGH="$BASE_DIR/query_control/src/.config_high"
echo "PATH_QUERY=$QUERY_HIGH_FILE" > "$QC_CONFIG_HIGH"
echo "PRIORIDAD=1" >> "$QC_CONFIG_HIGH"
echo "IP_MASTER=127.0.0.1" >> "$QC_CONFIG_HIGH"
echo "PUERTO_MASTER=8080" >> "$QC_CONFIG_HIGH"
echo "LOG_LEVEL=INFO" >> "$QC_CONFIG_HIGH"

# Enviar query de baja prioridad
echo -e "\n${GREEN}[7]${NC} Enviando query BAJA prioridad (10)..."
echo "   → Esta query debería empezar a ejecutarse y ocupar el worker"
$QC_BIN "$QC_CONFIG_LOW" > "$SCRIPT_DIR/qc_low_${TIMESTAMP}.log" 2>&1 &
QC_LOW_PID=$!
sleep 3  # Tiempo para que la query se establezca y comience ejecución

# Verificar que la query se está ejecutando
echo "   → Verificando que la query de baja prioridad está ejecutándose..."
if grep -q "ejecutando\|EXECUTING" "$MASTER_LOG_PATH" 2>/dev/null; then
    echo "   ✓ Query de baja prioridad en ejecución detectada"
else
    echo "   ⚠ No se detectó ejecución aún, esperando..."
    sleep 2
fi

# Enviar query de alta prioridad (debe causar desalojo)
echo -e "\n${YELLOW}[8]${NC} Enviando query ALTA prioridad (1)..."
echo -e "   ${RED}→ ESTO DEBERÍA CAUSAR DESALOJO INMEDIATO${NC}"
echo "   → El worker debe pausar la query actual y ejecutar la prioritaria"
$QC_BIN "$QC_CONFIG_HIGH" > "$SCRIPT_DIR/qc_high_${TIMESTAMP}.log" 2>&1 &
QC_HIGH_PID=$!

echo -e "\n${BLUE}=== OBSERVANDO PREEMPTION ROBUSTO POR 12 SEGUNDOS ===${NC}"
echo "Busca estos mensajes clave del ALGORITMO ROBUSTO:"
echo "  • 'Worker libre y query pendiente' (asignación inicial)"
echo "  • 'No hay workers libres. Buscando candidato' (detección de necesidad)"
echo "  • 'Se desalojará al Worker' (orden de preemption)"
echo "  • 'WORKER_PREEMPT enviada' (atomic state transition)"
echo "  • 'PREEMPT_ACK' (confirmación de pausa)"
echo "  • 'PREEMPT_CONTEXT' (context switch - nuevas características)"
echo "  • 'Pausando query' (worker pausando correctamente)"
echo "  • 'Reanudando query pausada' (context switch funcionando)"
echo "  • 'PC:' y 'LP:' (program counter y lines processed)"
echo -e "  • Estados: 'FREE', 'EXECUTING', 'PREEMPTING' (robust states)\n"

# Mostrar logs en tiempo real con mejor formato
timeout 12 bash -c "
    echo \"[$(date '+%H:%M:%S')] Iniciando monitoreo en tiempo real...\"
    while true; do
        if [ -f \"$MASTER_LOG_PATH\" ]; then
            tail -n 0 -f \"$MASTER_LOG_PATH\" 2>/dev/null | sed 's/^/[MASTER] /' &
        fi
        if [ -f \"$WORKER_LOG_PATH\" ]; then
            tail -n 0 -f \"$WORKER_LOG_PATH\" 2>/dev/null | sed 's/^/[WORKER] /' &
        fi
        sleep 1
    done
" || true

echo -e "\n[$(date '+%H:%M:%S')] Monitoreo completado. Analizando resultados..."

echo -e "\n${BLUE}=== ANÁLISIS FINAL ===${NC}"

# Análisis exhaustivo de los logs
if [ -f "$MASTER_LOG_PATH" ]; then
    echo "📊 Análisis del Master (Características Robustas):"

    # Eventos básicos
    QUERIES_RECEIVED=$(grep -c "Nueva query.*añadida" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    QUERIES_SENT=$(grep -c "Se envía la Query" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    echo "   • Queries recibidas: $QUERIES_RECEIVED"
    echo "   • Queries enviadas a workers: $QUERIES_SENT"

    # Eventos de preemption
    PREEMPT_SEARCH=$(grep -c "candidato para desalojo" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    PREEMPT_SENT=$(grep -c "Se desalojará" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    PREEMPT_ORDERS=$(grep -c "WORKER_PREEMPT enviada" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    echo "   • Búsquedas de desalojo: $PREEMPT_SEARCH"
    echo "   • Órdenes de desalojo: $PREEMPT_SENT"
    echo "   • Señales PREEMPT enviadas: $PREEMPT_ORDERS"

    # Nuevas características robustas
    PREEMPT_ACKS=$(grep -c "PREEMPT_ACK" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    CONTEXT_SWITCHES=$(grep -c "PREEMPT_CONTEXT\|contexto.*actualizado" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    QUERY_PAUSED=$(grep -c "pausadas.*preemption" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    QUERY_RESUMED=$(grep -c "Reanudando query pausada" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    echo "   • ACKs de preemption recibidos: $PREEMPT_ACKS"
    echo "   • Context switches detectados: $CONTEXT_SWITCHES"
    echo "   • Queries pausadas: $QUERY_PAUSED"
    echo "   • Queries reanudadas: $QUERY_RESUMED"

    # Estados robustos
    STATE_FREE=$(grep -c "Estado.*FREE" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    STATE_EXECUTING=$(grep -c "Estado.*EXECUTING" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    STATE_PREEMPTING=$(grep -c "Estado.*PREEMPTING" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    echo "   • Transiciones de estado FREE: $STATE_FREE"
    echo "   • Transiciones de estado EXECUTING: $STATE_EXECUTING"
    echo "   • Transiciones de estado PREEMPTING: $STATE_PREEMPTING"

    # Context information
    PROGRAM_COUNTERS=$(grep -c "PC:" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    LINES_PROCESSED=$(grep -c "LP:" "$MASTER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    echo "   • Referencias a Program Counter: $PROGRAM_COUNTERS"
    echo "   • Referencias a Lines Processed: $LINES_PROCESSED"
fi

if [ -f "$WORKER_LOG_PATH" ]; then
    echo ""
    echo "📊 Análisis del Worker:"

    # Eventos de preemption
    PREEMPT_RECEIVED=$(grep -c "PREEMPT\|desalojo" "$WORKER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    QUERIES_PAUSED=$(grep -c "Pausando query" "$WORKER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    CONTEXT_SENT=$(grep -c "contexto.*Master" "$WORKER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    echo "   • Señales de preemption recibidas: $PREEMPT_RECEIVED"
    echo "   • Queries pausadas por worker: $QUERIES_PAUSED"
    echo "   • Contextos enviados al Master: $CONTEXT_SENT"

    # Ejecución de queries
    QUERIES_STARTED=$(grep -c "Iniciando ejecución" "$WORKER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    QUERIES_FINISHED=$(grep -c "finalizada\|completada" "$WORKER_LOG_PATH" 2>/dev/null | tr -d '\n' || echo "0")
    echo "   • Queries iniciadas: $QUERIES_STARTED"
    echo "   • Queries finalizadas: $QUERIES_FINISHED"
fi

# Evaluación robusta del sistema
echo -e "\n${GREEN}EVALUACIÓN DEL SISTEMA ROBUSTO:${NC}"

# Verificar preemption básico
if [ "$PREEMPT_SENT" -gt 0 ]; then
    echo -e "✅ ${GREEN}PREEMPTION BÁSICO: FUNCIONANDO${NC}"
    echo "   El Master detectó la necesidad de desalojo y envió señales"
else
    echo -e "❌ ${RED}PREEMPTION BÁSICO: FALLANDO${NC}"
    echo "   No se detectaron órdenes de desalojo"
fi

# Verificar características robustas
ROBUST_SCORE=0
MAX_SCORE=6

# 1. Atomic State Transitions
if [ "$PREEMPT_ORDERS" -gt 0 ] && [ "$STATE_PREEMPTING" -gt 0 ]; then
    echo -e "✅ ${GREEN}ATOMIC STATE TRANSITIONS: OK${NC}"
    ROBUST_SCORE=$((ROBUST_SCORE + 1))
else
    echo -e "❌ ${RED}ATOMIC STATE TRANSITIONS: FALTA${NC}"
fi

# 2. ACK Protocol
if [ "$PREEMPT_ACKS" -gt 0 ]; then
    echo -e "✅ ${GREEN}PREEMPTION ACK PROTOCOL: OK${NC}"
    ROBUST_SCORE=$((ROBUST_SCORE + 1))
else
    echo -e "❌ ${RED}PREEMPTION ACK PROTOCOL: FALTA${NC}"
fi

# 3. Context Switching
if [ "$CONTEXT_SWITCHES" -gt 0 ] || [ "$PROGRAM_COUNTERS" -gt 0 ]; then
    echo -e "✅ ${GREEN}CONTEXT SWITCHING: OK${NC}"
    ROBUST_SCORE=$((ROBUST_SCORE + 1))
else
    echo -e "❌ ${RED}CONTEXT SWITCHING: FALTA${NC}"
fi

# 4. Query Pausing/Resuming
if [ "$QUERY_PAUSED" -gt 0 ] || [ "$QUERIES_PAUSED" -gt 0 ]; then
    echo -e "✅ ${GREEN}QUERY PAUSING: OK${NC}"
    ROBUST_SCORE=$((ROBUST_SCORE + 1))
else
    echo -e "❌ ${RED}QUERY PAUSING: FALTA${NC}"
fi

# 5. Robust Worker States
if [ "$STATE_FREE" -gt 0 ] && [ "$STATE_EXECUTING" -gt 0 ]; then
    echo -e "✅ ${GREEN}ROBUST WORKER STATES: OK${NC}"
    ROBUST_SCORE=$((ROBUST_SCORE + 1))
else
    echo -e "❌ ${RED}ROBUST WORKER STATES: FALTA${NC}"
fi

# 6. Query Completion
if [ "$QUERIES_FINISHED" -gt 0 ] || [ "$QUERIES_SENT" -gt 1 ]; then
    echo -e "✅ ${GREEN}QUERY COMPLETION: OK${NC}"
    ROBUST_SCORE=$((ROBUST_SCORE + 1))
else
    echo -e "❌ ${RED}QUERY COMPLETION: FALTA${NC}"
fi

# Puntuación final
echo -e "\n${BLUE}PUNTUACIÓN ROBUSTEZ: ${ROBUST_SCORE}/${MAX_SCORE}${NC}"

if [ "$ROBUST_SCORE" -eq "$MAX_SCORE" ]; then
    echo -e "🎉 ${GREEN}SISTEMA COMPLETAMENTE ROBUSTO${NC}"
elif [ "$ROBUST_SCORE" -ge 4 ]; then
    echo -e "👍 ${YELLOW}SISTEMA MAYORMENTE ROBUSTO${NC}"
elif [ "$ROBUST_SCORE" -ge 2 ]; then
    echo -e "⚠️  ${YELLOW}SISTEMA PARCIALMENTE ROBUSTO${NC}"
else
    echo -e "🚨 ${RED}SISTEMA NECESITA MEJORAS ROBUSTAS${NC}"
fi

echo -e "\n${BLUE}=== ARCHIVOS DE LOG (${TIMESTAMP}) ===${NC}"
echo "Para revisar los logs de esta ejecución:"
echo -e "   📄 Master: ${CYAN}$MASTER_LOG_PATH${NC}"
echo -e "   📄 Worker: ${CYAN}$WORKER_LOG_PATH${NC}"
echo ""
echo "Comandos útiles:"
echo -e "   ${YELLOW}tail -f $MASTER_LOG_PATH${NC}  # Seguir logs del master"
echo -e "   ${YELLOW}tail -f $WORKER_LOG_PATH${NC}  # Seguir logs del worker"
echo -e "   ${YELLOW}grep -i preempt $MASTER_LOG_PATH${NC}  # Buscar eventos de preemption"
echo ""
echo "Ver logs históricos:"
echo -e "   ${YELLOW}ls -la $BASE_DIR/master/master_preemption_*.log${NC}  # Todos los logs del master"
echo -e "   ${YELLOW}ls -la $BASE_DIR/worker/worker_preemption_*.log${NC}  # Todos los logs del worker"

echo -e "\n${BLUE}=== PRUEBA COMPLETADA ===${NC}"