#!/bin/bash

# Lista de carpetas donde ejecutar make
DIRS=(
    "query_control"
    "master"
    "worker"
    "storage"
)

echo "=== Iniciando builds ==="

for dir in "${DIRS[@]}"; do
    echo ""
    echo ">>> Entrando en carpeta: $dir"

    if [ -d "$dir" ]; then
        cd "$dir"
        
        if [ -f "Makefile" ]; then
            echo "Ejecutando make..."
            if make -f Makefile; then
                echo "Build de $dir completado correctamente."
            else
                echo "ERROR: Falló el build en $dir"
                cd ..
                exit 1
            fi
        else
            echo "ERROR: No existe Makefile en $dir"
            cd ..
            exit 1
        fi

        cd ..
    else
        echo "ERROR: Carpeta $dir no existe"
        exit 1
    fi
done

echo ""
echo "=== Builds completados exitosamente ==="
