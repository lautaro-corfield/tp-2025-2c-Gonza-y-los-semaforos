#ifndef WORKER_MANAGER_H
#define WORKER_MANAGER_H

#include "master.h"
#include "globals.h"
#include "utils/thread_args.h"
#include "utils/serialization/package.h"

void * atender_worker_manager(void* args);
void handle_worker_timeout(worker_t* worker);

#endif