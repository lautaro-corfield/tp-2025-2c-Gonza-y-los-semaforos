#!/bin/bash

echo "=== Ejecutando Storage en consola ==="

gnome-terminal -- bash -c "cd ../../storage; ./bin/storage ./src/plani.config; exec bash"


echo "=== Storage iniciado ==="

