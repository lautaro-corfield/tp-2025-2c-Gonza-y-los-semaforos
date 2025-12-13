#!/bin/bash

echo "=== Ejecutando Master en consola ==="

bash -c "cd ../../master; valgrind --leak-check=full ./bin/master ./src/plani-FIFO.config; exec bash"

echo "=== Master iniciados ==="
