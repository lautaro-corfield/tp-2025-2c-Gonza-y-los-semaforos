#ifndef WORKER_MANAGER_H
#define WORKER_MANAGER_H

#include "master.h"
#include "utils/thread_args.h"
#include "utils/serialization/package.h"
#include "utils/serialization/buffer.h"

#include "structs/worker_struct.h"
#include "structs/qc_struct.h"



extern t_logger* logger;

void * atender_worker(void* args);

void enviar_lectura(worker_t* worker,char* lectura);
#endif