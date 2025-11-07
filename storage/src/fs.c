
#include "fs.h"

static bool ensure_mount_point(const char* mount_point);
static bool ensure_directory(const char* path, mode_t mode);
static bool ensure_file(const char* path);
static char* join_path(const char* base, const char* child);

bool fs_init(const char* mount_point) {
    if (!ensure_mount_point(mount_point)) {
        return false;
    }

    char* path = join_path(mount_point, "physical_blocks");
    if (path == NULL) {
        return false;
    }
    bool result = ensure_directory(path, 0775);
    free(path);
    if (!result) {
        return false;
    }

    path = join_path(mount_point, "files");
    if (path == NULL) {
        return false;
    }
    result = ensure_directory(path, 0775);
    free(path);
    if (!result) {
        return false;
    }

    path = join_path(mount_point, "superblock.config");
    if (path == NULL) {
        return false;
    }
    result = ensure_file(path);
    free(path);
    if (!result) {
        return false;
    }

    path = join_path(mount_point, "bitmap.bin");
    if (path == NULL) {
        return false;
    }
    result = ensure_file(path);
    free(path);
    if (!result) {
        return false;
    }

    path = join_path(mount_point, "blocks_hash_index.config");
    if (path == NULL) {
        return false;
    }
    result = ensure_file(path);
    free(path);
    if (!result) {
        return false;
    }

    return true;
}

static bool ensure_mount_point(const char* mount_point) {
    struct stat st = {0};

    if (stat(mount_point, &st) == -1) {
        if (errno != ENOENT) {
            loggear_error(logger, "Error accediendo al punto de montaje %s: %s", mount_point, strerror(errno));
            return false;
        }

        if (mkdir(mount_point, 0775) == -1) {
            loggear_error(logger, "No se pudo crear el punto de montaje %s: %s", mount_point, strerror(errno));
            return false;
        }

        loggear_info(logger, "Punto de montaje %s creado correctamente", mount_point);
        return true;
    }

    if (!S_ISDIR(st.st_mode)) {
        loggear_error(logger, "El path %s existe pero no es un directorio", mount_point);
        return false;
    }

    loggear_info(logger, "Punto de montaje %s disponible", mount_point);
    return true;
}

static bool ensure_directory(const char* path, mode_t mode) {
    struct stat st = {0};
    if (stat(path, &st) == -1) {
        if (errno != ENOENT) {
            loggear_error(logger, "Error accediendo al directorio %s: %s", path, strerror(errno));
            return false;
        }

        if (mkdir(path, mode) == -1) {
            loggear_error(logger, "No se pudo crear el directorio %s: %s", path, strerror(errno));
            return false;
        }

        loggear_info(logger, "Directorio %s creado", path);
        return true;
    }

    if (!S_ISDIR(st.st_mode)) {
        loggear_error(logger, "El path %s existe pero no es un directorio", path);
        return false;
    }

    return true;
}

static bool ensure_file(const char* path) {
    FILE* file = fopen(path, "rb");
    if (file != NULL) {
        fclose(file);
        return true;
    }

    if (errno != ENOENT) {
        loggear_error(logger, "Error accediendo al archivo %s: %s", path, strerror(errno));
        return false;
    }

    file = fopen(path, "wb");
    if (file == NULL) {
        loggear_error(logger, "No se pudo crear el archivo %s: %s", path, strerror(errno));
        return false;
    }

    fclose(file);
    loggear_info(logger, "Archivo %s creado", path);
    return true;
}

static char* join_path(const char* base, const char* child) {
    size_t base_len = strlen(base);
    size_t child_len = strlen(child);

    // Espacio para base + '/' + child + '\0'
    size_t total_len = base_len + 1 + child_len + 1;
    if (total_len > PATH_MAX) {
        loggear_error(logger, "El path %s/%s excede la longitud permitida", base, child);
        return NULL;
    }

    char* path = malloc(total_len);
    if (path == NULL) {
        loggear_error(logger, "No se pudo reservar memoria para construir el path %s/%s", base, child);
        return NULL;
    }

    int written = snprintf(path, total_len, "%s/%s", base, child);
    if (written < 0 || (size_t)written >= total_len) {
        free(path);
        loggear_error(logger, "No se pudo construir el path para %s", child);
        return NULL;
    }

    return path;
}
