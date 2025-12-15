#!/bin/bash

echo "=== Ejecutando worker 6 - Prueba Estabilidad ==="

bash -c "cd ../../worker; ./bin/worker ./src/estabilidad6.config 006"

echo "=== Worker iniciado ==="
