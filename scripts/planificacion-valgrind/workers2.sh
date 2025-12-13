#!/bin/bash

echo "=== Ejecutando workers en consolas separadas ==="

bash -c "cd ../../worker; valgrind --leak-check=full ./bin/worker ./src/plani2.config 002"

echo "=== Workers iniciados ==="
