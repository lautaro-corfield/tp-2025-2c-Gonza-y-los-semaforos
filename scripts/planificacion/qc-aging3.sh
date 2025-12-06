#!/bin/bash

echo "=== Ejecutando queries en consolas separadas ==="

bash -c "cd ../../query_control; ./bin/query_control ./src/plani.config AGING_3 5"

echo "=== Queries iniciadas ==="
