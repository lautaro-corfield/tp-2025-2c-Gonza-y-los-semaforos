#!/bin/bash

echo "=== Ejecutando queries en consolas separadas ==="

bash -c "cd ../../query_control; ./bin/query_control ./src/plani.config STORAGE_1 0"

echo "=== Queries iniciadas ==="
