#ifndef MEMORY_WORKER_H
#define MEMORY_WORKER_H

#include <utils/commons_structs.h>
#include <utils/logger.h>
#include <commons/config.h>
#include <utils/comunication/comunication.h>
#include <utils/protocol.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>

typedef struct {
    char* file_tag;
    char* data;
    int numero_pagina;
    time_t ultima_referencia;
    bool modificada;
    bool en_uso;
} t_pagina;

typedef struct {
    int tamanio_total;
    int tamanio_pagina;
    int cantidad_paginas;
    t_list* tabla_paginas;
} t_memoria;

typedef struct {
    char* file_tag;
} filtro_file_tag_param;

void reemplazo_lru();
void reemplazo_clock();

void destruir_memoria(t_memoria* memoria);

t_memoria* inicializar_memoria(worker_resources_t *res, int tamanio_total);

bool cumple_file_tag(t_pagina* pagina, void* param);
bool _modificada(t_pagina* pagina);

t_list* paginas_filter_param(t_list* paginas, bool (*condition)(t_pagina*, void*), void* param);
t_list* obtener_paginas_por_file_tag(t_list* tabla_paginas, char* file_tag);
t_list* obtener_paginas_modificadas(t_list* paginas);
t_list* pedir_frames_storage(int storage_fd, t_list* numero_paginas_solicitadas);

#endif