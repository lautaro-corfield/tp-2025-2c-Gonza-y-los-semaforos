#!/bin/bash

SESSION="aging_prueba1"

tmux kill-session -t $SESSION 2>/dev/null

echo "=== Iniciando 25 instancias ==="

tmux new-session -d -s $SESSION -n "instancia_1"
tmux send-keys -t $SESSION:instancia_1 \
    "cd ../../query_control; ./bin/query_control ./src/plani.config AGING_1 20; exec bash" \
    C-m

for i in {2..25}
do
    tmux new-window -t $SESSION -n "instancia_$i"
    
    tmux send-keys -t $SESSION:instancia_$i \
        "cd ../../query_control; ./bin/query_control ./src/plani.config AGING_1 20; exec bash" \
        C-m
done

echo "Listo. Entrando..."
sleep 1
tmux attach -t $SESSION