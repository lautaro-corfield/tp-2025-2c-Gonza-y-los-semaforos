#include "qc_aging.h"

#include <time.h>
#include <unistd.h>
#include <stdint.h>

void* aging(void* arg) {
    qc_t* qc = (qc_t*) arg;
    if (qc == NULL) {
        return NULL;
    }

    int aging_ms = master_aging_time();
    if (aging_ms <= 0) {
        return NULL;
    }
    
    bool* flag = malloc(sizeof(bool));
    *flag = false;

    sem_wait(&qc->aging_activos); // Tomo el semaforo para evitar que finalice la QC mientras hace aging

    pthread_mutex_lock(&qc->aging_mutex);
    qc->age_flag = flag;
    pthread_mutex_unlock(&qc->aging_mutex);

    while (true)
    {
        if (qc_get_prioridad(qc) == 0)
        {
            pthread_mutex_lock(&qc->aging_mutex);
            qc->age_flag = NULL;
            pthread_mutex_unlock(&qc->aging_mutex);
            free(flag);
            sem_post(&qc->aging_activos);

            return NULL;
        }
        
        usleep(aging_ms * 1000);

        pthread_mutex_lock(&qc->aging_mutex);
        if (*flag){
            qc->age_flag = NULL;
            pthread_mutex_unlock(&qc->aging_mutex);
            free(flag);
            sem_post(&qc->aging_activos);
            return NULL;
        } 
        pthread_mutex_unlock(&qc->aging_mutex);

        bool reemplazo = master_age_query(qc);


        if (reemplazo) {
            pthread_mutex_lock(&qc->aging_mutex);
            qc->age_flag = NULL;
            pthread_mutex_unlock(&qc->aging_mutex);
            free(flag);
        
            sem_post(&qc->aging_activos);
            return NULL;
        }
    }
}
