#!/bin/bash

echo "=== Ejecutando queries en consolas separadas ==="

bash -c "cd ../../query_control; ./bin/query_control ./src/plani.config LECTURA_FUERA_DEL_LIMITE 1"

echo "=== Queries iniciadas ==="
