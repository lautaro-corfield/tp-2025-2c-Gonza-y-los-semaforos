#ifndef QC_MANAGER_H
#define QC_MANAGER_H

#include "master.h"
#include "utils/serialization/package.h"
#include "utils/serialization/buffer.h"

#include "structs/worker_struct.h"
#include "structs/qc_struct.h"

#include "qc_observer.h"

extern t_logger* logger;

void * atender_qc(void* args);

#endif