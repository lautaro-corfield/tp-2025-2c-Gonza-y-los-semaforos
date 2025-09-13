#ifndef QC_MANAGER_H
#define QC_MANAGER_H

#include "master.h"
#include "globals.h"
#include <utils/logger.h>
#include "utils/thread_args.h"
#include "utils/comunication/comunication.h"
#include "utils/serialization/package.h"
#include "utils/serialization/buffer.h"

void atender_qc_manager(thread_args_t* args);

#endif