#!/bin/bash

echo "=== Ejecutando Master en consola ==="

bash -c "cd ../../master; ./bin/master ./src/mem-worker.config;"

echo "=== Master iniciados ==="
