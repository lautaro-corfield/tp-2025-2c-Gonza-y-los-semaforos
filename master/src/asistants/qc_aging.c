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

    while (true)
    {
        usleep(aging_ms * 1000);

        pthread_mutex_lock(&qc->aging_mutex);
        if (qc->age_flag){
            qc->age_flag = false;
            pthread_mutex_unlock(&qc->aging_mutex);
            return NULL;
        } 
        pthread_mutex_unlock(&qc->aging_mutex);

        bool reemplazo = master_age_query(qc);

        if (reemplazo) {
            return NULL;
        }
    }
    
    return NULL;
}
