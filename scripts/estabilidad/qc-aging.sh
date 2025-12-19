#!/bin/bash

SESSION="aging_100"
# Usamos ruta absoluta para mayor seguridad
BASE_DIR=$(realpath "../../query_control")
CMD="./bin/query_control ./src/plani.config"

# 1. Limpiar todo lo anterior
tmux kill-session -t $SESSION 2>/dev/null

echo "=== Iniciando 100 instancias con direccionamiento directo ==="

count=0
for tipo in {1..4}
do
    for i in {1..25}
    do
        WINDOW_NAME="aging_${tipo}_$i"
        
        if [ $count -eq 0 ]; then
            PANE_ID=$(tmux new-session -d -s $SESSION -n "$WINDOW_NAME" -P -F "#{pane_id}")
        else
            PANE_ID=$(tmux new-window -t $SESSION -n "$WINDOW_NAME" -P -F "#{pane_id}")
        fi

        sleep 0.1
        tmux send-keys -t "$PANE_ID" "cd $BASE_DIR && $CMD AGING_$tipo 20; exec bash" C-m
        
        count=$((count + 1))
        echo -ne "Progreso: $count/100\r"
    done
done

echo -e "\nFinalizado. Entrando a la sesión..."
tmux attach -t $SESSION