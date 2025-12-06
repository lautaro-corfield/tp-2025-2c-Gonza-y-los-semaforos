#!/bin/bash

echo "=== Ejecutando workers en consolas separadas ==="

bash -c "cd ../../worker; ./bin/worker ./src/plani1.config 001"

echo "=== Workers iniciados ==="
