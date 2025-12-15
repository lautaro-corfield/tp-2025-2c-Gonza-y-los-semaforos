#!/bin/bash

echo "=== Ejecutando querie MEMORIA_WORKER ==="

bash -c "cd ../../query_control; ./bin/query_control ./src/plani.config MEMORIA_WORKER 0"

echo "=== Queries iniciadas ==="
