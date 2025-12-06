#!/bin/bash

echo "=== Ejecutando Master en consola ==="

bash -c "cd ../../master; ./bin/master ./src/plani-FIFO.config; exec bash"

echo "=== Master iniciados ==="
