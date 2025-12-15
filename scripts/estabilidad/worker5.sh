#!/bin/bash

echo "=== Ejecutando worker 5 - Prueba Estabilidad ==="

bash -c "cd ../../worker; ./bin/worker ./src/estabilidad5.config 005"

echo "=== Worker iniciado ==="
