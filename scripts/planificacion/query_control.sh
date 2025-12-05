#!/bin/bash

echo "=== Ejecutando queries en consolas separadas ==="

gnome-terminal -- bash -c "./../../query_control/bin/query_control ./../../query_control/src/plani.config FIFO_1 4; exec bash"
gnome-terminal -- bash -c "./../../query_control/bin/query_control ./../../query_control/src/plani.config FIFO_2 3; exec bash"

gnome-terminal -- bash -c "./../../query_control/bin/query_control ./../../query_control/src/plani.config FIFO_3 5; exec bash"
gnome-terminal -- bash -c "./../../query_control/bin/query_control ./../../query_control/src/plani.config FIFO_4 1; exec bash"

echo "=== Queries iniciadas ==="
