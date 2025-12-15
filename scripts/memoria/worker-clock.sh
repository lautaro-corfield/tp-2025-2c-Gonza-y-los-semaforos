#!/bin/bash

echo "=== Ejecutando worker - Prueba Memoria ==="

bash -c "cd ../../worker; ./bin/worker ./src/mem-worker-CLOCK.config 001"

echo "=== Worker iniciado ==="
