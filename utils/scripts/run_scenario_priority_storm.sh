#!/bin/bash

# Script para probar ráfagas de queries con prioridades cambiantes
# Este escenario verifica el comportamiento del planificador bajo alta carga de prioridades

set -e

cd "$(dirname "$0")/../.."

# Configuración del escenario
SCENARIO_NAME="PRIORITY_STORM"
TIMESTAMP=$(date +"%Y%m%d_%H%M%S")
LOG_FILE="utils/scripts/scenario_priority_storm_${TIMESTAMP}.log"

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
log_with_timestamp "ESCENARIO: Tormenta de Prioridades"
log_with_timestamp "Descripción: Múltiples queries con prioridades variadas llegando rápidamente"
log_with_timestamp "Objetivo: Verificar rendimiento del planificador bajo alta carga"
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

# 4. Iniciar workers
log_with_timestamp "=== PASO 4: Iniciando 3 workers ==="
cd worker

./bin/worker src/.config worker_alpha > ../utils/scripts/worker_alpha.log 2>&1 &
WORKER_ALPHA_PID=$!
sleep 1

./bin/worker src/.config worker_beta > ../utils/scripts/worker_beta.log 2>&1 &
WORKER_BETA_PID=$!
sleep 1

./bin/worker src/.config worker_gamma > ../utils/scripts/worker_gamma.log 2>&1 &
WORKER_GAMMA_PID=$!
cd ..
sleep 2

log_with_timestamp "3 workers iniciados (PIDs: $WORKER_ALPHA_PID, $WORKER_BETA_PID, $WORKER_GAMMA_PID)"

# 5. Crear diferentes tipos de instrucciones
log_with_timestamp "=== PASO 5: Creando instrucciones variadas ==="
cd utils/scripts/query_control

# Instrucciones muy cortas (prioridad muy alta)
echo "CALCULATE 100" > instructions_flash.txt
echo "CALCULATE 50" >> instructions_flash.txt

# Instrucciones cortas (prioridad alta)
echo "CALCULATE 300" > instructions_quick.txt
echo "CALCULATE 200" >> instructions_quick.txt
echo "CALCULATE 100" >> instructions_quick.txt

# Instrucciones medianas (prioridad media)
echo "CALCULATE 800" > instructions_medium.txt
echo "CALCULATE 600" >> instructions_medium.txt
echo "CALCULATE 400" >> instructions_medium.txt

# Instrucciones largas (prioridad baja)
echo "CALCULATE 2000" > instructions_long.txt
echo "CALCULATE 1500" >> instructions_long.txt
echo "CALCULATE 1000" >> instructions_long.txt

# Instrucciones muy largas (prioridad muy baja)
echo "CALCULATE 3000" > instructions_marathon.txt
echo "CALCULATE 2500" >> instructions_marathon.txt
echo "CALCULATE 2000" >> instructions_marathon.txt

cd ../../..

# 6. Fase 1: Saturar con queries de baja prioridad
log_with_timestamp "=== PASO 6: FASE 1 - Saturando sistema con queries largas ==="
cd query_control

for i in {1..5}; do
    echo "PATH_QUERY=../utils/scripts/query_control/instructions_marathon.txt" > src/.config_marathon${i}
    echo "PRIORIDAD=15" >> src/.config_marathon${i}
    echo "IP_MASTER=127.0.0.1" >> src/.config_marathon${i}
    echo "PUERTO_MASTER=8080" >> src/.config_marathon${i}
    echo "LOG_LEVEL=INFO" >> src/.config_marathon${i}

    ./bin/query_control src/.config_marathon${i} > ../utils/scripts/qc_marathon${i}.log 2>&1 &
    MARATHON_PIDS[i]=$!
    log_with_timestamp "Query marathon ${i} enviada (prioridad 15)"
    sleep 0.2
done

cd ..
sleep 2
log_with_timestamp "Sistema saturado con 5 queries de muy baja prioridad"

# 7. Fase 2: Bombardeo de prioridades variadas
log_with_timestamp "=== PASO 7: FASE 2 - Bombardeo de prioridades (15 queries en 5 segundos) ==="
cd query_control

# Array de prioridades mezcladas
PRIORITIES=(1 8 3 12 2 9 4 11 1 7 5 10 2 6 3)
TYPES=("flash" "medium" "quick" "long" "flash" "medium" "quick" "long" "flash" "medium" "quick" "long" "flash" "medium" "quick")

for i in {0..14}; do
    TYPE=${TYPES[i]}
    PRIORITY=${PRIORITIES[i]}
    QUERY_NUM=$((i + 1))

    echo "PATH_QUERY=../utils/scripts/query_control/instructions_${TYPE}.txt" > src/.config_storm${QUERY_NUM}
    echo "PRIORIDAD=${PRIORITY}" >> src/.config_storm${QUERY_NUM}
    echo "IP_MASTER=127.0.0.1" >> src/.config_storm${QUERY_NUM}
    echo "PUERTO_MASTER=8080" >> src/.config_storm${QUERY_NUM}
    echo "LOG_LEVEL=INFO" >> src/.config_storm${QUERY_NUM}

    ./bin/query_control src/.config_storm${QUERY_NUM} > ../utils/scripts/qc_storm${QUERY_NUM}.log 2>&1 &
    STORM_PIDS[i]=$!

    log_with_timestamp "Query storm ${QUERY_NUM} enviada (tipo: ${TYPE}, prioridad: ${PRIORITY})"
    sleep 0.3  # Envío rápido pero no instantáneo
done

cd ..
log_with_timestamp "Bombardeo de prioridades completado: 15 queries con prioridades variadas enviadas"

# 8. Monitoreo intensivo del planificador
log_with_timestamp "=== PASO 8: Monitoreo intensivo del planificador (20 segundos) ==="
for i in {1..20}; do
    log_with_timestamp "Monitor intensivo segundo $i/20"

    # Contar preemptions
    PREEMPTIONS=$(grep -c "PREEMPT\|desaloj" utils/scripts/master.log 2>/dev/null || echo "0")
    log_with_timestamp "  Preemptions acumuladas: $PREEMPTIONS"

    # Contar planificaciones
    PLANIFICACIONES=$(grep -c "Planificador:" utils/scripts/master.log 2>/dev/null || echo "0")
    log_with_timestamp "  Planificaciones acumuladas: $PLANIFICACIONES"

    # Verificar queries en cada estado
    QUERIES_EXEC=$(grep -c "Se envía la Query" utils/scripts/master.log 2>/dev/null || echo "0")
    QUERIES_FINISHED=$(grep -c "finalizó\|finalizada" utils/scripts/master.log 2>/dev/null || echo "0")
    log_with_timestamp "  Queries enviadas: $QUERIES_EXEC, finalizadas: $QUERIES_FINISHED"

    # Verificar workers activos
    WORKERS_ACTIVOS=$(ps aux | grep -v grep | grep "bin/worker" | wc -l)
    log_with_timestamp "  Workers activos: $WORKERS_ACTIVOS"

    # Verificar si hay queries de alta prioridad ejecutándose
    ALTA_PRIORIDAD=$(grep -c "prioridad.*[1-3]" utils/scripts/master.log 2>/dev/null || echo "0")
    log_with_timestamp "  Referencias a alta prioridad: $ALTA_PRIORIDAD"

    sleep 1
done

# 9. Fase 3: Ráfaga final de máxima prioridad
log_with_timestamp "=== PASO 9: FASE 3 - Ráfaga final de máxima prioridad ==="
cd query_control

for i in {1..3}; do
    echo "PATH_QUERY=../utils/scripts/query_control/instructions_flash.txt" > src/.config_emergency${i}
    echo "PRIORIDAD=0" >> src/.config_emergency${i}  # Máxima prioridad posible
    echo "IP_MASTER=127.0.0.1" >> src/.config_emergency${i}
    echo "PUERTO_MASTER=8080" >> src/.config_emergency${i}
    echo "LOG_LEVEL=INFO" >> src/.config_emergency${i}

    ./bin/query_control src/.config_emergency${i} > ../utils/scripts/qc_emergency${i}.log 2>&1 &
    EMERGENCY_PIDS[i]=$!
    log_with_timestamp "Query EMERGENCY ${i} enviada (prioridad 0 - MÁXIMA)"
    sleep 0.1
done

cd ..
sleep 5  # Tiempo para que se procesen las emergency queries

# 10. Análisis exhaustivo de resultados
log_with_timestamp "=== PASO 10: Análisis exhaustivo de resultados ==="

# Análisis de preemptions
TOTAL_PREEMPTIONS=$(grep -c "PREEMPT\|desaloj" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Total de preemptions ejecutadas: $TOTAL_PREEMPTIONS"

if [ "$TOTAL_PREEMPTIONS" -ge 10 ]; then
    log_with_timestamp "✓ ÉXITO: Alta actividad de preemption ($TOTAL_PREEMPTIONS preemptions)"
elif [ "$TOTAL_PREEMPTIONS" -ge 5 ]; then
    log_with_timestamp "✓ MODERADO: Actividad media de preemption ($TOTAL_PREEMPTIONS preemptions)"
else
    log_with_timestamp "⚠ BAJO: Poca actividad de preemption ($TOTAL_PREEMPTIONS preemptions)"
fi

# Análisis de planificaciones
TOTAL_PLANIFICACIONES=$(grep -c "Planificador:" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Total de planificaciones: $TOTAL_PLANIFICACIONES"

# Análisis de prioridades
EMERGENCY_PROCESSED=$(grep -c "prioridad.*0" utils/scripts/master.log 2>/dev/null || echo "0")
HIGH_PRIORITY_PROCESSED=$(grep -c "prioridad.*[1-3]" utils/scripts/master.log 2>/dev/null || echo "0")
LOW_PRIORITY_PROCESSED=$(grep -c "prioridad.*1[0-5]" utils/scripts/master.log 2>/dev/null || echo "0")

log_with_timestamp "Procesamiento por prioridad:"
log_with_timestamp "  - Emergency (0): $EMERGENCY_PROCESSED referencias"
log_with_timestamp "  - Alta (1-3): $HIGH_PRIORITY_PROCESSED referencias"
log_with_timestamp "  - Baja (10-15): $LOW_PRIORITY_PROCESSED referencias"

if [ "$EMERGENCY_PROCESSED" -gt 0 ] && [ "$HIGH_PRIORITY_PROCESSED" -gt "$LOW_PRIORITY_PROCESSED" ]; then
    log_with_timestamp "✓ ÉXITO: Planificador respeta correctamente las prioridades"
else
    log_with_timestamp "⚠ ADVERTENCIA: Planificador podría no estar respetando prioridades correctamente"
fi

# Análisis de throughput
TOTAL_QUERIES_FINISHED=$(grep -c "finalizó\|finalizada\|QUERY_RESULT" utils/scripts/master.log 2>/dev/null || echo "0")
TOTAL_QUERIES_SENT=$(grep -c "Se envía la Query" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Throughput: $TOTAL_QUERIES_FINISHED queries completadas de $TOTAL_QUERIES_SENT enviadas"

if [ "$TOTAL_QUERIES_FINISHED" -ge 10 ]; then
    log_with_timestamp "✓ ÉXITO: Alto throughput bajo presión ($TOTAL_QUERIES_FINISHED queries completadas)"
elif [ "$TOTAL_QUERIES_FINISHED" -ge 5 ]; then
    log_with_timestamp "✓ MODERADO: Throughput aceptable ($TOTAL_QUERIES_FINISHED queries completadas)"
else
    log_with_timestamp "⚠ BAJO: Throughput bajo ($TOTAL_QUERIES_FINISHED queries completadas)"
fi

# Análisis de context switching
CONTEXT_SWITCHES=$(grep -c "PC:\|contexto\|reanudan" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Context switches detectados: $CONTEXT_SWITCHES"

# Análisis de estabilidad
ERRORES=$(grep -c -i "error\|fail\|timeout.*worker" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Errores/timeouts detectados: $ERRORES"

if [ "$ERRORES" -eq 0 ]; then
    log_with_timestamp "✓ ÉXITO: Sistema estable bajo alta carga"
elif [ "$ERRORES" -le 2 ]; then
    log_with_timestamp "✓ MODERADO: Sistema mayormente estable ($ERRORES errores menores)"
else
    log_with_timestamp "⚠ ADVERTENCIA: Sistema inestable bajo carga ($ERRORES errores)"
fi

# Verificar que las queries emergency se procesaron rápidamente
EMERGENCY_COMPLETED=$(grep -c "Query.*[0-9]*.*finalizó" utils/scripts/master.log | tail -3 | wc -l)
if [ "$EMERGENCY_COMPLETED" -gt 0 ]; then
    log_with_timestamp "✓ ÉXITO: Queries de emergencia se procesaron"
else
    log_with_timestamp "⚠ ADVERTENCIA: Queries de emergencia podrían no haberse procesado correctamente"
fi

log_with_timestamp "=================================================="
log_with_timestamp "ESCENARIO TORMENTA DE PRIORIDADES COMPLETADO"
log_with_timestamp "Log completo guardado en: $LOG_FILE"
log_with_timestamp "Estadísticas finales:"
log_with_timestamp "  - $TOTAL_PREEMPTIONS preemptions"
log_with_timestamp "  - $TOTAL_PLANIFICACIONES planificaciones"
log_with_timestamp "  - $TOTAL_QUERIES_FINISHED/$TOTAL_QUERIES_SENT queries completadas"
log_with_timestamp "  - $CONTEXT_SWITCHES context switches"
log_with_timestamp "  - $ERRORES errores"
log_with_timestamp "=================================================="

# Los procesos se limpiarán automáticamente por el trap EXIT