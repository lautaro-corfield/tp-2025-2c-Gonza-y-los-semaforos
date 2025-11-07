#ifndef FS_H_
#define FS_H_

#include <stdbool.h>
#include <utils/logger.h>

extern t_logger * logger;
bool fs_init(const char* mount_point);

#endif /* FS_H_ */
