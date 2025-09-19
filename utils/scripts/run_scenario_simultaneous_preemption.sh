#!/bin/bash

# Script para probar múltiples preemptions simultáneas
# Este escenario verifica que el sistema maneja correctamente múltiples desalojos concurrentes

set -e

cd "$(dirname "$0")/../.."

# Configuración del escenario
SCENARIO_NAME="SIMULTANEOUS_PREEMPTION"
TIMESTAMP=$(date +"%Y%m%d_%H%M%S")
LOG_FILE="utils/scripts/scenario_simultaneous_${TIMESTAMP}.log"

# Función para loggear con timestamp
log_with_timestamp() {
    echo "[$(date '+%Y-%m-%d %H:%M:%S')] $1" | tee -a "$LOG_FILE"
}

# Función de limpieza
cleanup() {
    log_with_timestamp "=== LIMPIEZA: Terminando procesos ==="
    pkill -f "bin/master" 2>/dev/null || true
    pkill -f "bin/worker" 2>/dev/null || true
    pkill -f "bin/query_control" 2>/dev/null || true
    sleep 2
    log_with_timestamp "Limpieza completada."
}

# Configurar trap para limpieza
trap cleanup EXIT

log_with_timestamp "=================================================="
log_with_timestamp "ESCENARIO: Preemptions Simultáneas"
log_with_timestamp "Descripción: Múltiples workers ejecutando, múltiples preemptions"
log_with_timestamp "Objetivo: Verificar manejo de concurrencia en preemption"
log_with_timestamp "=================================================="

# 1. Limpiar logs previos
log_with_timestamp "=== PASO 1: Limpiando logs previos ==="
rm -f utils/scripts/master.log utils/scripts/query_control*.log utils/scripts/worker_*.log 2>/dev/null || true

# 2. Compilar todos los módulos
log_with_timestamp "=== PASO 2: Compilando módulos ==="
make -C utils > /dev/null 2>&1
make -C master > /dev/null 2>&1
make -C worker > /dev/null 2>&1
make -C query_control > /dev/null 2>&1
log_with_timestamp "Compilación exitosa."

# 3. Iniciar Master con planificador de prioridades
log_with_timestamp "=== PASO 3: Iniciando Master (PRIORIDADES) ==="
cd master
./bin/master src/.config PRIORIDADES > ../utils/scripts/master.log 2>&1 &
MASTER_PID=$!
cd ..
sleep 3
log_with_timestamp "Master iniciado (PID: $MASTER_PID)"

# 4. Iniciar múltiples workers
log_with_timestamp "=== PASO 4: Iniciando 4 workers ==="
cd worker

./bin/worker src/.config worker_1 > ../utils/scripts/worker_1.log 2>&1 &
WORKER1_PID=$!
sleep 1

./bin/worker src/.config worker_2 > ../utils/scripts/worker_2.log 2>&1 &
WORKER2_PID=$!
sleep 1

./bin/worker src/.config worker_3 > ../utils/scripts/worker_3.log 2>&1 &
WORKER3_PID=$!
sleep 1

./bin/worker src/.config worker_4 > ../utils/scripts/worker_4.log 2>&1 &
WORKER4_PID=$!
cd ..
sleep 2
log_with_timestamp "4 workers iniciados (PIDs: $WORKER1_PID, $WORKER2_PID, $WORKER3_PID, $WORKER4_PID)"

# 5. Crear instrucciones para queries de baja prioridad
log_with_timestamp "=== PASO 5: Creando queries de baja prioridad ==="
cd utils/scripts/query_control

# Query larga 1
echo "CALCULATE 4000" > instructions_low1.txt
echo "CALCULATE 3000" >> instructions_low1.txt
echo "CALCULATE 2000" >> instructions_low1.txt

# Query larga 2
echo "CALCULATE 3500" > instructions_low2.txt
echo "CALCULATE 2500" >> instructions_low2.txt
echo "CALCULATE 1500" >> instructions_low2.txt

# Query larga 3
echo "CALCULATE 3000" > instructions_low3.txt
echo "CALCULATE 4000" >> instructions_low3.txt
echo "CALCULATE 1000" >> instructions_low3.txt

# Query larga 4
echo "CALCULATE 2500" > instructions_low4.txt
echo "CALCULATE 3500" >> instructions_low4.txt
echo "CALCULATE 2000" >> instructions_low4.txt

cd ../../..

# 6. Enviar queries de baja prioridad para ocupar todos los workers
log_with_timestamp "=== PASO 6: Enviando 4 queries de baja prioridad (prioridad 10) ==="
cd query_control

for i in {1..4}; do
    echo "PATH_QUERY=../utils/scripts/query_control/instructions_low${i}.txt" > src/.config_low${i}
    echo "PRIORIDAD=10" >> src/.config_low${i}
    echo "IP_MASTER=127.0.0.1" >> src/.config_low${i}
    echo "PUERTO_MASTER=8080" >> src/.config_low${i}
    echo "LOG_LEVEL=INFO" >> src/.config_low${i}

    ./bin/query_control src/.config_low${i} > ../utils/scripts/query_control_low${i}.log 2>&1 &
    QC_LOW_PIDS[i]=$!
    log_with_timestamp "Query de baja prioridad ${i} enviada (PID: ${QC_LOW_PIDS[i]})"
    sleep 0.5
done

cd ..
sleep 3
log_with_timestamp "Todas las queries de baja prioridad enviadas, workers ejecutando..."

# 7. Crear queries de alta prioridad para forzar preemptions simultáneas
log_with_timestamp "=== PASO 7: Creando queries de alta prioridad ==="
cd utils/scripts/query_control

# Queries rápidas y prioritarias
echo "CALCULATE 500" > instructions_high1.txt
echo "CALCULATE 200" >> instructions_high1.txt

echo "CALCULATE 400" > instructions_high2.txt
echo "CALCULATE 300" >> instructions_high2.txt

echo "CALCULATE 350" > instructions_high3.txt
echo "CALCULATE 250" >> instructions_high3.txt

cd ../../..

# 8. Enviar queries de alta prioridad SIMULTANEAMENTE
log_with_timestamp "=== PASO 8: Enviando 3 queries de alta prioridad SIMULTANEAMENTE ==="
cd query_control

for i in {1..3}; do
    echo "PATH_QUERY=../utils/scripts/query_control/instructions_high${i}.txt" > src/.config_high${i}
    echo "PRIORIDAD=${i}" >> src/.config_high${i}  # Prioridades 1, 2, 3
    echo "IP_MASTER=127.0.0.1" >> src/.config_high${i}
    echo "PUERTO_MASTER=8080" >> src/.config_high${i}
    echo "LOG_LEVEL=INFO" >> src/.config_high${i}
done

# Enviar todas al mismo tiempo (en background)
./bin/query_control src/.config_high1 > ../utils/scripts/query_control_high1.log 2>&1 &
QC_HIGH1_PID=$!

./bin/query_control src/.config_high2 > ../utils/scripts/query_control_high2.log 2>&1 &
QC_HIGH2_PID=$!

./bin/query_control src/.config_high3 > ../utils/scripts/query_control_high3.log 2>&1 &
QC_HIGH3_PID=$!

log_with_timestamp "3 queries de alta prioridad enviadas SIMULTANEAMENTE"
log_with_timestamp "PIDs: $QC_HIGH1_PID, $QC_HIGH2_PID, $QC_HIGH3_PID"

cd ..

# 9. Monitorear el sistema durante la fase crítica
log_with_timestamp "=== PASO 9: Monitoreando preemptions simultáneas (10 segundos) ==="
for i in {1..10}; do
    log_with_timestamp "Monitor segundo $i/10"

    # Contar preemptions en curso
    PREEMPTIONS=$(grep -c "PREEMPT\|preempt" utils/scripts/master.log 2>/dev/null || echo "0")
    log_with_timestamp "  Preemptions detectadas hasta ahora: $PREEMPTIONS"

    # Verificar queries en ejecución
    QUERIES_EXEC=$(grep -c "ejecutando\|EXECUTING" utils/scripts/master.log 2>/dev/null || echo "0")
    log_with_timestamp "  Referencias a queries ejecutándose: $QUERIES_EXEC"

    # Verificar workers activos
    WORKERS_ACTIVOS=$(ps aux | grep -v grep | grep "bin/worker" | wc -l)
    log_with_timestamp "  Workers activos: $WORKERS_ACTIVOS"

    sleep 1
done

# 10. Análisis de resultados
log_with_timestamp "=== PASO 10: Análisis de resultados ==="

# Verificar preemptions
TOTAL_PREEMPTS=$(grep -c "PREEMPT\|desaloj" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Total de preemptions detectadas: $TOTAL_PREEMPTS"

if [ "$TOTAL_PREEMPTS" -ge 3 ]; then
    log_with_timestamp "✓ ÉXITO: Se detectaron múltiples preemptions ($TOTAL_PREEMPTS)"
else
    log_with_timestamp "⚠ ADVERTENCIA: Pocas preemptions detectadas ($TOTAL_PREEMPTS)"
fi

# Verificar manejo de concurrencia
PREEMPT_ACKS=$(grep -c "PREEMPT_ACK" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "PREEMPT_ACKs recibidos: $PREEMPT_ACKS"

# Verificar context switching
CONTEXT_SWITCHES=$(grep -c "contexto\|context\|PC:" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Context switches detectados: $CONTEXT_SWITCHES"

# Verificar que no hay deadlocks (al menos algunas queries completadas)
QUERIES_FINALIZADAS=$(grep -c "finalizó\|finalizada\|QUERY_RESULT" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Queries finalizadas: $QUERIES_FINALIZADAS"

if [ "$QUERIES_FINALIZADAS" -ge 1 ]; then
    log_with_timestamp "✓ ÉXITO: Al menos una query se completó (no hay deadlock)"
else
    log_with_timestamp "⚠ ADVERTENCIA: Ninguna query se completó (posible deadlock)"
fi

# Verificar replanificación de queries pausadas
QUERIES_PAUSADAS=$(grep -c "pausad\|PAUSED\|reanudan" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Referencias a queries pausadas/reanudadas: $QUERIES_PAUSADAS"

# Verificar la integridad del sistema
ERRORES=$(grep -c -i "error\|fail\|abort" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Errores detectados: $ERRORES"

if [ "$ERRORES" -eq 0 ]; then
    log_with_timestamp "✓ ÉXITO: No se detectaron errores críticos"
else
    log_with_timestamp "⚠ ADVERTENCIA: Se detectaron $ERRORES errores"
fi

log_with_timestamp "=================================================="
log_with_timestamp "ESCENARIO PREEMPTIONS SIMULTÁNEAS COMPLETADO"
log_with_timestamp "Log completo guardado en: $LOG_FILE"
log_with_timestamp "Resumen: $TOTAL_PREEMPTS preemptions, $QUERIES_FINALIZADAS queries completadas, $ERRORES errores"
log_with_timestamp "=================================================="

# Los procesos se limpiarán automáticamente por el trap EXIT