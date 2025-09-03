#!/bin/bash

# Script para compilar y ejecutar la prueba del Checkpoint 1
# Se levantan los módulos, se ejecuta una query de prueba y luego se limpian los procesos.

# Salir inmediatamente si un comando falla
set -e

# --- Función de Limpieza ---
# Se asegura de que los servidores en segundo plano se terminen al salir del script.
cleanup() {
    echo ""
    echo "--- Limpiando procesos en segundo plano ---"
    if kill -0 $MASTER_PID 2>/dev/null; then
        kill $MASTER_PID
        echo "Proceso Master (PID: $MASTER_PID) finalizado."
    fi
    if kill -0 $STORAGE_PID 2>/dev/null; then
        kill $STORAGE_PID
        echo "Proceso Storage (PID: $STORAGE_PID) finalizado."
    fi
}

# Registrar la función de limpieza para que se ejecute al salir del script (EXIT)
trap cleanup EXIT

# --- Compilación ---
echo "--- Compilando todos los módulos ---"
(cd utils && make)
(cd storage && make)
(cd master && make)
(cd worker && make)
(cd query_control && make)
echo "--- Compilación completa ---"
echo ""

# --- Preparación de la Prueba ---
# Crear un archivo de query de ejemplo si no existe
QUERY_FILE="/tmp/mi_query_de_prueba.txt"
touch $QUERY_FILE
echo "Archivo de query de prueba en: $QUERY_FILE"
echo ""

# --- Ejecución ---
echo "--- Iniciando los módulos para la prueba del Checkpoint 1 ---"

# 1. Iniciar Storage en segundo plano
echo "Iniciando Storage..."
(cd storage && ./bin/storage) &
STORAGE_PID=$!

# 2. Iniciar Master en segundo plano
echo "Iniciando Master..."
(cd master && ./bin/master) &
MASTER_PID=$!

# Darle un segundo a los servidores para que inicien
sleep 2

# 3. Iniciar Worker
echo "Iniciando Worker..."
(cd worker && ./bin/worker 1) &

# 4. Iniciar Query Control para disparar el flujo
echo "Iniciando Query Control..."
(cd query_control && ./bin/query_control src/.config $QUERY_FILE 5)

echo ""
echo "--- Prueba finalizada ---"
echo "Puedes revisar los archivos .log en los directorios de cada módulo para ver el resultado."
echo ""

# La función de limpieza se ejecutará automáticamente al salir
