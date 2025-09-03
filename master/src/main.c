// --- Modo multicliente: Master acepta múltiples QCs y Workers y enruta mensajes ---

#include <pthread.h>
#include <commons/collections/list.h>
#include <utils/hello.h>
#include <utils/logger.h>
#include <utils/config-file.h>
#include <utils/protocol.h>
#include <utils/keys.h>
#include <utils/comunication/comunication.h>
#include <commons/log.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    int fd;
    char id[64];
    bool busy;
    int current_qid;
} worker_t;

typedef struct {
    int fd;
    int query_id;
    char path[1024];
    char prioridad[32];
} qc_t;


static void* atender_conexion(void* arg);
static void manejar_qc(int fd);
static void manejar_worker(int fd, const char* worker_id);
static worker_t* tomar_worker_libre();
static void liberar_worker(worker_t* w);
static void asignar_query_a_worker(worker_t* w, qc_t* q);
static qc_t* buscar_qc_por_id(int qid);

static t_log* g_logger;
static t_list* g_workers;       // worker_t*
static t_list* g_qcs;           // qc_t*
static t_list* g_pendientes;    // qc_t*
static pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;
static int g_next_query_id = 0;

int main(int argc, char* argv[]) {
    t_config* config = iniciar_config("src/.config");
    if (!config) {
        fprintf(stderr, "No se pudo abrir src/.config del Master\n");
        return 1;
    }

    char* puerto_escucha = obtener_valor_string_config(config, KEY_PUERTO_ESCUCHA);

    g_logger = iniciar_logger("master.log", "MASTER", true, LOG_LEVEL_INFO);
    saludar("master");

    g_workers = list_create();
    g_qcs = list_create();
    g_pendientes = list_create();

    int server_fd = iniciar_servidor(NULL, puerto_escucha);
    if (server_fd < 0) {
        log_error(g_logger, "No se pudo iniciar el servidor en puerto %s", puerto_escucha);
        config_destroy(config);
        return 2;
    }
    log_info(g_logger, "Master escuchando en puerto %s", puerto_escucha);

    // Loop de aceptación
    while (1) {
        int fd = esperar_cliente(server_fd);
        if (fd < 0) continue;
        pthread_t th;
        int* arg_fd = malloc(sizeof(int));
        *arg_fd = fd;
        pthread_create(&th, NULL, atender_conexion, arg_fd);
        pthread_detach(th);
    }

    // Nunca se llega
    liberar_conexion(server_fd);
    config_destroy(config);
    
    return 0;
}

static void* atender_conexion(void* arg) {
    int fd = *(int*)arg;
    free(arg);

    char* msg = recibir_mensaje(fd);
    if (!msg) { liberar_conexion(fd); return NULL; }

    if (strcmp(msg, PROTO_HANDSHAKE_QC) == 0) {
        enviar_mensaje(PROTO_HANDSHAKE_OK, fd);
        free(msg);
        manejar_qc(fd);
        return NULL;
    }

    if (strncmp(msg, PROTO_HANDSHAKE_WORKER, 16) == 0) {
        const char* worker_id = NULL;
        if (msg[16] == ':' && msg[17] != '\0') worker_id = msg + 17; else worker_id = "0";
        enviar_mensaje(PROTO_HANDSHAKE_OK, fd);
        manejar_worker(fd, worker_id);
        free(msg);
        return NULL;
    }

    // Desconocido
    free(msg);
    liberar_conexion(fd);
    return NULL;
}

static int cantidad_workers_conectados() {
    pthread_mutex_lock(&g_mutex);
    int cant = list_size(g_workers);
    pthread_mutex_unlock(&g_mutex);
    return cant;
}

static void manejar_qc(int fd) {
    // Recibir PATH_QUERY y PRIORIDAD
    char* path_query_msg = recibir_mensaje(fd);
    char* prioridad_msg = recibir_mensaje(fd);

    const char* path_query = path_query_msg ? proto_payload_if_prefixed(path_query_msg, PROTO_PATH_QUERY) : NULL;
    const char* prioridad = prioridad_msg ? proto_payload_if_prefixed(prioridad_msg, PROTO_PRIORIDAD) : NULL;
    if (!path_query) path_query = "/home/utnso/queries/demo.sql";
    if (!prioridad) prioridad = "1";

    // Asignar ID y registrar QC
    pthread_mutex_lock(&g_mutex);
    int qid = g_next_query_id++;
    qc_t* qc = malloc(sizeof(qc_t));
    qc->fd = fd;
    qc->query_id = qid;
    snprintf(qc->path, sizeof(qc->path), "%s", path_query);
    snprintf(qc->prioridad, sizeof(qc->prioridad), "%s", prioridad);
    list_add(g_qcs, qc);
    int nworkers = list_size(g_workers);
    pthread_mutex_unlock(&g_mutex);

    log_info(g_logger, "## Se conecta un Query Control para ejecutar la Query %s con prioridad %s - Id asignado: %d. Nivel multiprogramación %d", qc->path, qc->prioridad, qc->query_id, nworkers);

    // Intentar asignar a un worker libre
    worker_t* w = tomar_worker_libre();
    if (w) asignar_query_a_worker(w, qc); else {
        pthread_mutex_lock(&g_mutex);
        list_add(g_pendientes, qc);
        pthread_mutex_unlock(&g_mutex);
    }

    // Esperar a que el QC cierre (para log de desconexión)
    char* any = recibir_mensaje(fd); // bloqueará hasta cierre
    free(any);
    log_info(g_logger, "## Se desconecta un Query Control. Se finaliza la Query %d con prioridad %s. Nivel multiprogramación %d", qc->query_id, qc->prioridad, cantidad_workers_conectados());

    // Limpiar registro del QC
    pthread_mutex_lock(&g_mutex);
    for (int i = 0; i < list_size(g_qcs); ++i) {
        qc_t* it = list_get(g_qcs, i);
        if (it->fd == fd) {
            qc_t* qc_a_liberar = list_remove(g_qcs, i);
            free(qc_a_liberar);
            break;
        }
    }
    pthread_mutex_unlock(&g_mutex);
    liberar_conexion(fd);
    free(path_query_msg);
    free(prioridad_msg);
}

static void manejar_worker(int fd, const char* worker_id) {
    worker_t* w = malloc(sizeof(worker_t));
    w->fd = fd;
    snprintf(w->id, sizeof(w->id), "%s", worker_id ? worker_id : "0");
    w->busy = false;
    w->current_qid = -1;

    pthread_mutex_lock(&g_mutex);
    list_add(g_workers, w);
    int cant = list_size(g_workers);
    pthread_mutex_unlock(&g_mutex);

    log_info(g_logger, "## Se conecta el Worker %s - Cantidad total de Workers: %d", w->id, cant);

    // Si hay QC pendiente, asignar
    pthread_mutex_lock(&g_mutex);
    qc_t* qc = list_size(g_pendientes) > 0 ? list_remove(g_pendientes, 0) : NULL;
    pthread_mutex_unlock(&g_mutex);
    if (qc) asignar_query_a_worker(w, qc);

    // Loop de mensajes del Worker
    while (1) {
        char* msg = recibir_mensaje(fd);
        if (!msg) break;
        if (strncmp(msg, PROTO_READ, 5) == 0) {
            char* p = msg + 5; // id
            int qid = atoi(p);
            char* sep1 = strchr(p, ':');
            if (sep1) {
                const char* rest = sep1 + 1; // <File:Tag>:<Contenido>
                qc_t* dest = buscar_qc_por_id(qid);
                if (dest) {
                    char out[1200];
                    snprintf(out, sizeof(out), PROTO_QC_READ "%s", rest);
                    enviar_mensaje(out, dest->fd);
                    log_info(g_logger, "## Se envía un mensaje de lectura de la Query %d en el Worker %s al Query Control", qid, w->id);
                }
            }
        } else if (strncmp(msg, PROTO_FIN, 4) == 0) {
            char* p = msg + 4; // id
            int qid = atoi(p);
            char* sep = strchr(p, ':');
            const char* motivo = sep ? sep + 1 : "OK";
            qc_t* dest = buscar_qc_por_id(qid);
            if (dest) {
                char out[256];
                snprintf(out, sizeof(out), PROTO_QC_FIN "%s", motivo);
                enviar_mensaje(out, dest->fd);
            }
            // Marcar worker libre y asignar siguiente pendiente si hay
            w->busy = false; w->current_qid = -1;
            pthread_mutex_lock(&g_mutex);
            qc_t* next = list_size(g_pendientes) > 0 ? list_remove(g_pendientes, 0) : NULL;
            pthread_mutex_unlock(&g_mutex);
            if (next) asignar_query_a_worker(w, next);
        }
        free(msg);
    }

    // Desconexión del worker
    char worker_id_copy[64];
    snprintf(worker_id_copy, sizeof(worker_id_copy), "%s", w->id);
    int last_qid = w->current_qid;

    pthread_mutex_lock(&g_mutex);
    for (int i = 0; i < list_size(g_workers); ++i) {
        worker_t* it = list_get(g_workers, i);
        if (it->fd == fd) {
            worker_t* w_a_liberar = list_remove(g_workers, i);
            free(w_a_liberar);
            break;
        }
    }
    cant = list_size(g_workers);
    pthread_mutex_unlock(&g_mutex);

    if (last_qid >= 0) {
        log_info(g_logger, "## Se desconecta el Worker %s - Se finaliza la Query %d - Cantidad total de Workers: %d", worker_id_copy, last_qid, cant);
        // Notificar al QC que la Query finaliza con error por desconexión del Worker
        qc_t* dest = buscar_qc_por_id(last_qid);
        if (dest) {
            char out[256];
            snprintf(out, sizeof(out), PROTO_QC_FIN "%s", "WORKER_DOWN");
            enviar_mensaje(out, dest->fd);
        }
    } else {
        log_info(g_logger, "## Se desconecta el Worker %s - Cantidad total de Workers: %d", worker_id_copy, cant);
    }
    liberar_conexion(fd);
}

static worker_t* tomar_worker_libre() {
    pthread_mutex_lock(&g_mutex);
    for (int i = 0; i < list_size(g_workers); ++i) {
        worker_t* w = list_get(g_workers, i);
        if (!w->busy) { w->busy = true; pthread_mutex_unlock(&g_mutex); return w; }
    }
    pthread_mutex_unlock(&g_mutex);
    return NULL;
}

static qc_t* buscar_qc_por_id(int qid) {
    pthread_mutex_lock(&g_mutex);
    for (int i = 0; i < list_size(g_qcs); ++i) {
        qc_t* q = list_get(g_qcs, i);
        if (q->query_id == qid) { pthread_mutex_unlock(&g_mutex); return q; }
    }
    pthread_mutex_unlock(&g_mutex);
    return NULL;
}

static void asignar_query_a_worker(worker_t* w, qc_t* q) {
    if (!w || !q) return;
    char buffer_msg[1200];
    snprintf(buffer_msg, sizeof(buffer_msg), PROTO_QUERY_ID "%d", q->query_id);
    enviar_mensaje(buffer_msg, w->fd);
    snprintf(buffer_msg, sizeof(buffer_msg), PROTO_PATH_QUERY "%s", q->path);
    enviar_mensaje(buffer_msg, w->fd);
    w->busy = true;
    w->current_qid = q->query_id;
    log_info(g_logger, "## Se envía la Query %d al Worker %s", q->query_id, w->id);
}

static void liberar_worker(worker_t* w) {
    if (!w) return;
    w->busy = false; w->current_qid = -1;
}
