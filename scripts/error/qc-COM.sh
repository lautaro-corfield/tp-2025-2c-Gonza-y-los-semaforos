#!/bin/bash

echo "=== Ejecutando queries en consolas separadas ==="

bash -c "cd ../../query_control; ./bin/query_control ./src/plani.config ESCRITURA_ARCHIVO_COMMITED 1"

echo "=== Queries iniciadas ==="
