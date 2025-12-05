#!/bin/bash

echo "=== Ejecutando Master en consola ==="

gnome-terminal -- bash -c "./../../master/bin/master ./../../master/src/plani.config; exec bash"

echo "=== Master iniciados ==="
