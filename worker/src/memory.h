#ifndef MEMORY_WORKER_H
#define MEMORY_WORKER_H

#include <utils/commons_structs.h>
#include <utils/logger.h>
#include <commons/config.h>
#include <utils/comunication/comunication.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>

typedef struct {
    char* file_tag;
    char* data;
    int numero_pagina;
    int tamanio_frame;
    int numero_frame;
    long long ultima_referencia;
    bool modificada;
    bool en_uso;
} t_frame;

typedef struct {
    int tamanio_total;
    int tamanio_frame;
    int cantidad_frames;
    char * memoria_interna;
    t_list* tabla_frames;
} t_memoria;

typedef struct {
    char* file_tag;
} filtro_file_tag_param;

extern t_memoria* MEMORIA_INTERNA;

t_memoria* inicializar_memoria(worker_resources_t *res, int tamanio_total);
t_list* obtener_list_frames();
t_list* paginas_filter_param(t_list* paginas, bool (*condition)(t_frame*, void*), void* param);
t_list* obtener_paginas_por_file_tag(t_list* tabla_frames, char* file_tag);
t_list* obtener_paginas_modificadas(t_list* paginas);

t_frame* reemplazo_lru();
t_frame* reemplazo_clock_modificado();
t_frame* ejecutar_algoritmo_desalojo(worker_resources_t* res);
t_frame* obtener_pagina_por_file_tag_y_numero(char* file_tag, int numero_pagina);


void destruir_memoria(t_memoria* memoria);

bool enviar_pagina_storage(worker_resources_t* res, t_frame* pagina);
bool escuchar_storage(worker_resources_t * res, char * informacion);
bool pedir_frames_storage(worker_resources_t* res, char* file_tag, int numero_pagina_solicitada);
bool cumple_file_tag(t_frame* pagina, void* param);
bool _modificada(t_frame* pagina);


long long now_ns();
#endif