#ifndef QC_STRUCT_H_
#define QC_STRUCT_H_

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>

#include <commons/string.h>

struct worker; 
typedef struct worker worker_t;

typedef enum {
    EXEC,
    READY,
    NEW,
    EXIT
} estado_t;

typedef struct {
    int* fd;
    char* nombre_archivo;
    int32_t prioridad;
    pthread_mutex_t prioridad_mutex;
    worker_t * worker_asignado;
    int id;
    int pc;
    estado_t estado;
} qc_t;

/**
 * INFO: Debe liberarse con qc_destroy(qc_t * qc)
 */
qc_t * qc_create(int* fd_client, char* nombre_archivo, int32_t prioridad);

/**
 * 
 * WARNING: Cierra el fd del QC
 */
void qc_destroy(qc_t * qc);

#endif // QC_STRUCT_H_
