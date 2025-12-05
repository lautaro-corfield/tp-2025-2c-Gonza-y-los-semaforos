#!/bin/bash

echo "=== Ejecutando workers en consolas separadas ==="

gnome-terminal -- bash -c "./../../worker/bin/worker ./../../worker/src/plani1.config 001; exec bash"
gnome-terminal -- bash -c "./../../worker/bin/worker ./../../worker/src/plani2.config 002; exec bash"

echo "=== Workers iniciados ==="
