#!/bin/bash

echo "=== Ejecutando worker 3 - Prueba Estabilidad ==="

bash -c "cd ../../worker; ./bin/worker ./src/estabilidad3.config 003"

echo "=== Worker iniciado ==="
