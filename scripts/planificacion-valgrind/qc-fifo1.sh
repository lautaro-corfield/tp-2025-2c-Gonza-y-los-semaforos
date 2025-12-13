#!/bin/bash

echo "=== Ejecutando queries en consolas separadas ==="

bash -c "cd ../../query_control; ./bin/query_control ./src/plani.config FIFO_1 4"

echo "=== Queries iniciadas ==="
