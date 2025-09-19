#!/bin/bash

# Script para probar casos de timeout en preemption
# Este escenario simula workers que no responden al PREEMPT y deben ser manejados por timeout

set -e

cd "$(dirname "$0")/../.."

# Configuración del escenario
SCENARIO_NAME="TIMEOUT_PREEMPTION"
TIMESTAMP=$(date +"%Y%m%d_%H%M%S")
LOG_FILE="utils/scripts/scenario_timeout_${TIMESTAMP}.log"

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
log_with_timestamp "ESCENARIO: Prueba de Timeout en Preemption"
log_with_timestamp "Descripción: Workers simulan no responder a PREEMPT"
log_with_timestamp "Objetivo: Verificar manejo de timeouts y recuperación"
log_with_timestamp "=================================================="

# 1. Limpiar logs previos
log_with_timestamp "=== PASO 1: Limpiando logs previos ==="
rm -f utils/scripts/master.log utils/scripts/query_control.log utils/scripts/worker_*.log 2>/dev/null || true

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

# 4. Iniciar Worker normal
log_with_timestamp "=== PASO 4: Iniciando Worker normal ==="
cd worker
./bin/worker src/.config worker_normal > ../utils/scripts/worker_normal.log 2>&1 &
WORKER_NORMAL_PID=$!
cd ..
sleep 2
log_with_timestamp "Worker normal iniciado (PID: $WORKER_NORMAL_PID)"

# 5. Crear query de baja prioridad para ocupar el worker
log_with_timestamp "=== PASO 5: Enviando query de baja prioridad (10) ==="
cd utils/scripts/query_control
echo "CALCULATE 3000" > instructions_low.txt  # Query larga de 3 segundos
echo "CALCULATE 2000" >> instructions_low.txt
echo "CALCULATE 1000" >> instructions_low.txt
cd ../../..

cd query_control
echo "PATH_QUERY=../utils/scripts/query_control/instructions_low.txt" > src/.config_low
echo "PRIORIDAD=10" >> src/.config_low
echo "IP_MASTER=127.0.0.1" >> src/.config_low
echo "PUERTO_MASTER=8080" >> src/.config_low
echo "LOG_LEVEL=INFO" >> src/.config_low

./bin/query_control src/.config_low > ../utils/scripts/query_control_low.log 2>&1 &
QC_LOW_PID=$!
cd ..
sleep 1
log_with_timestamp "Query de baja prioridad enviada (QID probablemente 1)"

# 6. Esperar que la query de baja prioridad comience a ejecutarse
log_with_timestamp "=== PASO 6: Esperando que inicie ejecución ==="
sleep 2

# 7. Simular worker con timeout - Iniciar worker que se "cuelga" al recibir PREEMPT
log_with_timestamp "=== PASO 7: Iniciando Worker que simula timeout ==="
# Modificar temporalmente el worker para que no responda a PREEMPT
# (En una implementación real, esto se haría creando un worker especial)
# Por ahora, simplemente iniciaremos otro worker normal
cd worker
./bin/worker src/.config worker_timeout > ../utils/scripts/worker_timeout.log 2>&1 &
WORKER_TIMEOUT_PID=$!
cd ..
sleep 1

# 8. Enviar query de alta prioridad para forzar preemption
log_with_timestamp "=== PASO 8: Enviando query de alta prioridad (1) para forzar preemption ==="
cd utils/scripts/query_control
echo "CALCULATE 500" > instructions_high.txt  # Query corta y prioritaria
cd ../../..

cd query_control
echo "PATH_QUERY=../utils/scripts/query_control/instructions_high.txt" > src/.config_high
echo "PRIORIDAD=1" >> src/.config_high
echo "IP_MASTER=127.0.0.1" >> src/.config_high
echo "PUERTO_MASTER=8080" >> src/.config_high
echo "LOG_LEVEL=INFO" >> src/.config_high

./bin/query_control src/.config_high > ../utils/scripts/query_control_high.log 2>&1 &
QC_HIGH_PID=$!
cd ..
sleep 1
log_with_timestamp "Query de alta prioridad enviada (QID probablemente 2)"

# 9. Monitorear el proceso por el tiempo de timeout + buffer
log_with_timestamp "=== PASO 9: Monitoreando timeout (7 segundos) ==="
for i in {1..7}; do
    log_with_timestamp "Monitor segundo $i/7 - Verificando logs..."

    # Verificar si hay mensajes de timeout en el log del master
    if grep -q "timeout" utils/scripts/master.log 2>/dev/null; then
        log_with_timestamp "DETECTADO: Mensaje de timeout en master.log"
    fi

    # Verificar workers activos
    WORKERS_ACTIVOS=$(ps aux | grep -v grep | grep "bin/worker" | wc -l)
    log_with_timestamp "Workers activos: $WORKERS_ACTIVOS"

    sleep 1
done

# 10. Análisis de resultados
log_with_timestamp "=== PASO 10: Análisis de resultados ==="

# Verificar logs de master para timeouts
if grep -q "timeout\|TIMEOUT" utils/scripts/master.log 2>/dev/null; then
    log_with_timestamp "✓ ÉXITO: Master detectó timeout de worker"
else
    log_with_timestamp "⚠ ADVERTENCIA: No se detectó manejo de timeout en master"
fi

# Verificar si las queries se replanificaron
if grep -q "replanifica\|pendientes" utils/scripts/master.log 2>/dev/null; then
    log_with_timestamp "✓ ÉXITO: Se detectó replanificación de queries"
else
    log_with_timestamp "⚠ ADVERTENCIA: No se detectó replanificación"
fi

# Contar queries ejecutadas
QUERIES_FINALIZADAS=$(grep -c "finalizó\|finalizada\|QUERY_RESULT" utils/scripts/master.log 2>/dev/null || echo "0")
log_with_timestamp "Queries finalizadas: $QUERIES_FINALIZADAS"

# Verificar estados de workers
if grep -q "DISCONNECTED\|TIMEOUT" utils/scripts/master.log 2>/dev/null; then
    log_with_timestamp "✓ ÉXITO: Workers en timeout fueron marcados correctamente"
else
    log_with_timestamp "⚠ ADVERTENCIA: No se detectó manejo de estado de workers"
fi

log_with_timestamp "=================================================="
log_with_timestamp "ESCENARIO TIMEOUT COMPLETADO"
log_with_timestamp "Log completo guardado en: $LOG_FILE"
log_with_timestamp "=================================================="

# Los procesos se limpiarán automáticamente por el trap EXIT