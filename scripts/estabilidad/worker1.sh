#!/bin/bash

echo "=== Ejecutando worker 1 - Prueba Estabilidad ==="

bash -c "cd ../../worker; ./bin/worker ./src/estabilidad1.config 001"

echo "=== Worker iniciado ==="
