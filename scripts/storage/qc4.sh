#!/bin/bash

echo "=== Ejecutando queries en consolas separadas ==="

bash -c "cd ../../query_control; ./bin/query_control ./src/plani.config STORAGE_4 6"

echo "=== Queries iniciadas ==="
