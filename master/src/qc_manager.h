#ifndef QC_MANAGER_H
#define QC_MANAGER_H

#include "master.h"
#include "thread_args.h"
#include "utils/serialization/package.h"
#include "utils/serialization/buffer.h"

void atender_qc_manager(thread_args_t* args);

#endif