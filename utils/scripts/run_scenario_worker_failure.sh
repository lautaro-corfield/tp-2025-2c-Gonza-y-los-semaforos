#!/bin/bash

# Script para probar fallos de workers y recuperación del sistema
# Este escenario simula workers que fallan abruptamente durante la ejecución

set -e

cd "$(dirname "$0")/../.."

# Configuración del escenario
SCENARIO_NAME="WORKER_FAILURE_RECOVERY"
TIMESTAMP=$(date +"%Y%m%d_%H%M%S")
LOG_FILE="utils/scripts/scenario_failure_${TIMESTAMP}.log"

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
log_with_timestamp "ESCENARIO: Fallo de Workers y Recuperación"
log_with_timestamp "Descripción: Workers fallan abruptamente, sistema debe recuperarse"
log_with_timestamp "Objetivo: Verificar robustez ante fallos y replanificación"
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

# 4. Iniciar workers iniciales
log_with_timestamp "=== PASO 4: Iniciando 3 workers iniciales ==="
cd worker

./bin/worker src/.config worker_stable > ../utils/scripts/worker_stable.log 2>&1 &
WORKER_STABLE_PID=$!
sleep 1

./bin/worker src/.config worker_victim1 > ../utils/scripts/worker_victim1.log 2>&1 &
WORKER_VICTIM1_PID=$!
sleep 1

./bin/worker src/.config worker_victim2 > ../utils/scripts/worker_victim2.log 2>&1 &
WORKER_VICTIM2_PID=$!
cd ..
sleep 2

log_with_timestamp "3 workers iniciados:"
log_with_timestamp "  - worker_stable (PID: $WORKER_STABLE_PID) - Se mantendrá"
log_with_timestamp "  - worker_victim1 (PID: $WORKER_VICTIM1_PID) - Fallará durante ejecución"
log_with_timestamp "  - worker_victim2 (PID: $WORKER_VICTIM2_PID) - Fallará durante preemption"

# 5. Crear queries largas para ocupar workers
log_with_timestamp "=== PASO 5: Creando queries largas ==="
cd utils/scripts/query_control

# Query larga para worker estable
echo "CALCULATE 5000" > instructions_stable.txt
echo "CALCULATE 3000" >> instructions_stable.txt
echo "CALCULATE 2000" >> instructions_stable.txt

# Query larga para worker víctima 1
echo "CALCULATE 4000" > instructions_victim1.txt
echo "CALCULATE 4000" >> instructions_victim1.txt
echo "CALCULATE 4000" >> instructions_victim1.txt

# Query larga para worker víctima 2
echo "CALCULATE 3500" > instructions_victim2.txt
echo "CALCULATE 3500" >> instructions_victim2.txt
echo "CALCULATE 3500" >> instructions_victim2.txt

# Query prioritaria que causará preemption
echo "CALCULATE 1000" > instructions_priority.txt
echo "CALCULATE 500" >> instructions_priority.txt

cd ../../..

# 6. Enviar queries a todos los workers
log_with_timestamp "=== PASO 6: Enviando queries de baja prioridad ==="
cd query_control

for i in stable victim1 victim2; do
    echo "PATH_QUERY=../utils/scripts/query_control/instructions_${i}.txt" > src/.config_${i}
    echo "PRIORIDAD=8" >> src/.config_${i}
    echo "IP_MASTER=127.0.0.1" >> src/.config_${i}
    echo "PUERTO_MASTER=8080" >> src/.config_${i}
    echo "LOG_LEVEL=INFO" >> src/.config_${i}

    ./bin/query_control src/.config_${i} > ../utils/scripts/query_control_${i}.log 2>&1 &
    QC_PIDS[$i]=$!
    log_with_timestamp "Query para ${i} enviada (PID: ${QC_PIDS[$i]})"
    sleep 1
done

cd ..
sleep 3
log_with_timestamp "Todas las queries enviadas, workers ejecutando..."

# 7. Simular fallo abrupto del worker_victim1
log_with_timestamp "=== PASO 7: Simulando fallo abrupto de worker_victim1 ==="
log_with_timestamp "Matando worker_victim1 (PID: $WORKER_VICTIM1_PID) abruptamente..."
kill -9 $WORKER_VICTIM1_PID 2>/dev/null || true
sleep 2

log_with_timestamp "Worker_victim1 terminado. El sistema debe detectar la desconexión."

# 8. Monitorear recuperación del sistema
log_with_timestamp "=== PASO 8: Monitoreando recuperación del sistema (5 segundos) ==="
for i in {1..5}; do
    log_with_timestamp "Monitor de recuperación segundo $i/5"

    # Verificar detección de desconexión
    DESCONEXIONES=$(grep -c "desconect\|eliminado\|removed" utils/scripts/master.log 2>/dev/null || echo "0")
    log_with_timestamp "  Desconexiones detectadas: $DESCONEXIONES"

    # Verificar replanificación
    REPLANIFICACIONES=$(grep -c "replanifica\|pendientes" utils/scripts/master.log 2>/dev/null || echo "0")
    log_with_timestamp "  Replanificaciones: $REPLANIFICACIONES"

    sleep 1
done

# 9. Enviar query prioritaria para forzar preemption en worker_victim2
log_with_timestamp "=== PASO 9: Enviando query prioritaria para preemption ==="
cd query_control

echo "PATH_QUERY=../utils/scripts/query_control/instructions_priority.txt" > src/.config_priority
echo "PRIORIDAD=1" >> src/.config_priority
echo "IP_MASTER=127.0.0.1" >> src/.config_priority
echo "PUERTO_MASTER=8080" >> src/.config_priority
echo "LOG_LEVEL=INFO" >> src/.config_priority

./bin/query_control src/.config_priority > ../utils/scripts/query_control_priority.log 2>&1 &
QC_PRIORITY_PID=$!
cd ..
sleep 2

log_with_timestamp "Query prioritaria enviada, debe causar preemption en worker_victim2"

# 10. Simular fallo durante preemption
log_with_timestamp "=== PASO 10: Simulando fallo durante preemption ==="
# Esperar un poco para que llegue la orden de preemption
sleep 1
log_with_timestamp "Matando worker_victim2 (PID: $WORKER_VICTIM2_PID) durante preemption..."
kill -9 $WORKER_VICTIM2_PID 2>/dev/null || true
sleep 2

# 11. Iniciar worker de reemplazo
log_with_timestamp "=== PASO 11: Iniciando worker de reemplazo ==="
cd worker
./bin/worker src/.config worker_replacement > ../utils/scripts/worker_replacement.log 2>&1 &
WORKER_REPLACEMENT_PID=$!
cd ..
sleep 2
log_with_timestamp "Worker de reemplazo iniciado (PID: $WORKER_REPLACEMENT_PID)"

# 12. Monitorear estabilización del sistema
log_with_timestamp "=== PASO 12: Monitoreando estabilización (8 segundos) ==="
for i in {1..8}; do
    log_with_timestamp "Monitor de estabilización segundo $i/8"

    # Verificar workers activos
    WORKERS_ACTIVOS=$(ps aux | grep -v grep | grep "bin/worker" | wc -l)
    log_with_timestamp "  Workers activos: $WORKERS_ACTIVOS"

    # Verificar queries completadas
    QUERIES_FINALIZADAS=$(grep -c "finalizó\|finalizada\|QUERY_RESULT" utils/scripts/master.log 2>/dev/null || echo "0")
    log_with_timestamp "  Queries finalizadas: $QUERIES_FINALIZADAS"

    sleep 1
done

# 13. Análisis de resultados
log_with_timestamp "=== PASO 13: Análisis de resultados ==="

# Verificar detección de fallos
DESCONEXIONES_TOTAL=$(grep -c "desconect\|eliminado\|removed\|timeout" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Total de desconexiones/fallos detectados: $DESCONEXIONES_TOTAL"

if [ "$DESCONEXIONES_TOTAL" -ge 2 ]; then
    log_with_timestamp "✓ ÉXITO: Sistema detectó los fallos de workers ($DESCONEXIONES_TOTAL detecciones)"
else
    log_with_timestamp "⚠ ADVERTENCIA: Sistema no detectó todos los fallos ($DESCONEXIONES_TOTAL detecciones)"
fi

# Verificar recuperación de queries
QUERIES_RECUPERADAS=$(grep -c "vuelto a pendientes\|replanifica" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Queries recuperadas/replanificadas: $QUERIES_RECUPERADAS"

if [ "$QUERIES_RECUPERADAS" -ge 1 ]; then
    log_with_timestamp "✓ ÉXITO: Sistema recuperó queries huérfanas ($QUERIES_RECUPERADAS recuperaciones)"
else
    log_with_timestamp "⚠ ADVERTENCIA: No se detectó recuperación de queries huérfanas"
fi

# Verificar continuidad del servicio
QUERIES_FINALIZADAS_TOTAL=$(grep -c "finalizó\|finalizada\|QUERY_RESULT" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Total de queries finalizadas: $QUERIES_FINALIZADAS_TOTAL"

if [ "$QUERIES_FINALIZADAS_TOTAL" -ge 1 ]; then
    log_with_timestamp "✓ ÉXITO: Sistema continuó procesando queries a pesar de los fallos"
else
    log_with_timestamp "⚠ ADVERTENCIA: Sistema no completó ninguna query tras los fallos"
fi

# Verificar estabilidad del worker de reemplazo
WORKER_REPLACEMENT_ACTIVO=$(ps aux | grep -v grep | grep "worker_replacement" | wc -l)
if [ "$WORKER_REPLACEMENT_ACTIVO" -eq 1 ]; then
    log_with_timestamp "✓ ÉXITO: Worker de reemplazo está activo y estable"
else
    log_with_timestamp "⚠ ADVERTENCIA: Worker de reemplazo no está activo"
fi

# Verificar integridad del sistema
ERRORES_CRITICOS=$(grep -c -i "segmentation\|abort\|core dump" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Errores críticos detectados: $ERRORES_CRITICOS"

if [ "$ERRORES_CRITICOS" -eq 0 ]; then
    log_with_timestamp "✓ ÉXITO: No se detectaron errores críticos del sistema"
else
    log_with_timestamp "⚠ ADVERTENCIA: Se detectaron $ERRORES_CRITICOS errores críticos"
fi

# Verificar workers finales activos
WORKERS_FINALES=$(ps aux | grep -v grep | grep "bin/worker" | wc -l)
log_with_timestamp "Workers activos al final: $WORKERS_FINALES"

log_with_timestamp "=================================================="
log_with_timestamp "ESCENARIO FALLO DE WORKERS COMPLETADO"
log_with_timestamp "Log completo guardado en: $LOG_FILE"
log_with_timestamp "Resumen: $DESCONEXIONES_TOTAL fallos detectados, $QUERIES_RECUPERADAS queries recuperadas, $QUERIES_FINALIZADAS_TOTAL queries completadas"
log_with_timestamp "Workers finales: $WORKERS_FINALES activos"
log_with_timestamp "=================================================="

# Los procesos se limpiarán automáticamente por el trap EXIT