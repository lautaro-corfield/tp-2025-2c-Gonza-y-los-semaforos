#!/bin/bash

echo "=== Ejecutando worker 2 - Prueba Estabilidad ==="

bash -c "cd ../../worker; ./bin/worker ./src/estabilidad2.config 002"

echo "=== Worker iniciado ==="
