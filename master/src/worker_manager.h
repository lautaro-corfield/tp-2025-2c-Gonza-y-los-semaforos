#ifndef WORKER_MANAGER_H
#define WORKER_MANAGER_H

#include "master.h"

void atender_worker_manager(master_t* master, int fd, const char* worker_id);

#endif