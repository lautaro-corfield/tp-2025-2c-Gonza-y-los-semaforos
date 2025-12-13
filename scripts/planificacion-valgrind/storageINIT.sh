#!/bin/bash

echo "=== Ejecutando Storage en consola ==="

bash -c "cd ../../storage; valgrind --leak-check=full ./bin/storage ./src/plani2.config"

echo "=== Storage iniciado ==="

