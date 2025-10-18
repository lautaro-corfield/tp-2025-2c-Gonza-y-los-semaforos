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
        sleep(aging_ms);

        pthread_mutex_lock(&qc->age_flag);
        if (qc->age_flag){
            pthread_mutex_unlock(&qc->age_flag);
            return NULL;
        } 
        pthread_mutex_unlock(&qc->age_flag);

        bool reemplazo = master_age_query(qc);

        if (reemplazo) {
            return NULL;
        }
    }
    
    return NULL;
}
