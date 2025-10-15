#ifndef QC_OBSERVER_H
#define QC_OBSERVER_H

#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>

#include "structs/qc_struct.h"

#include "utils/logger.h"
#include "utils/serialization/package.h"
#include "utils/serialization/buffer.h"

#include "master.h"

extern t_logger* logger;

void* qc_observer(void* args);

#endif