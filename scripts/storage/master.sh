#!/bin/bash

echo "=== Ejecutando Master en consola ==="

bash -c "cd ../../master; ./bin/master ./src/storage.config"

echo "=== Master iniciados ==="
