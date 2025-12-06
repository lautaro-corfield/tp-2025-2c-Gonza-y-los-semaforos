#!/bin/bash

echo "=== Ejecutando Master en consola ==="

bash -c "cd ../../master; ./bin/master ./src/plani-PRIO.config; exec bash"

echo "=== Master iniciados ==="
