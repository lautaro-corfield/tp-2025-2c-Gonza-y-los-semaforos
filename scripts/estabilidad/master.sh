#!/bin/bash

echo "=== Ejecutando Master - Prueba Estabilidad ==="

bash -c "cd ../../master; ./bin/master ./src/estabilidad.config;"

echo "=== Master iniciado ==="
