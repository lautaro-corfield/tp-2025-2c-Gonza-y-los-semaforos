#!/bin/bash

echo "=== Ejecutando worker 4 - Prueba Estabilidad ==="

bash -c "cd ../../worker; ./bin/worker ./src/estabilidad4.config 004"

echo "=== Worker iniciado ==="
