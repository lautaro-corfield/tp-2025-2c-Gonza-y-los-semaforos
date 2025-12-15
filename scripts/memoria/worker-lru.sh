#!/bin/bash

echo "=== Ejecutando worker - Prueba Memoria ==="

bash -c "cd ../../worker; ./bin/worker ./src/mem-worker-LRU.config 001"

echo "=== Worker iniciado ==="
