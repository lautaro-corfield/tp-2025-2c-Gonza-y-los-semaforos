#ifndef QC_STRUCT_H_
#define QC_STRUCT_H_

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>

#include <commons/string.h>
#include <utils/commons_structs.h>
#include <semaphore.h>

struct worker; 
typedef struct worker worker_t;

typedef enum {
    EXEC,
    READY,
    NEW,
    EXIT,
    INTERRUPTED
} estado_t;

typedef struct qc {
    int* fd;
    char* nombre_archivo;
    int32_t prioridad;
    worker_t* worker_asignado;
    int id;
    int pc;
    
    estado_t estado;
    bool conectado;

    bool* age_flag;
    sem_t aging_activos;

    uint32_t aging_wait_ms;
    
    pthread_mutex_t estado_mutex;
    pthread_mutex_t aging_mutex;
} qc_t;

/**
 * INFO: Debe liberarse con qc_destroy(qc_t * qc)
 */
qc_t * qc_create(int* fd_client, char* nombre_archivo, int32_t prioridad);

/**
 * WARNING: Cierra el fd del QC
 */
void qc_destroy(qc_t * qc);

int qc_age(qc_t* qc);

void qc_set_worker(qc_t* qc, worker_t* worker);

worker_t* qc_get_worker(qc_t* qc);

void qc_set_estado(qc_t* qc, estado_t estado);

estado_t qc_get_estado(qc_t* qc);

int qc_get_prioridad(qc_t* qc);

void qc_set_prioridad(qc_t* qc,int prioridad);

void qc_set_pc(qc_t* qc,int pc);
int qc_get_pc(qc_t* qc);

#endif // QC_STRUCT_H_
