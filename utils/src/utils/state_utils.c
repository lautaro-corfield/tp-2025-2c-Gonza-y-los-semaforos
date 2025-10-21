#include "commons_structs.h"
#include <stdlib.h>
#include <string.h>

const char* worker_state_to_string(worker_state_t state) {
    switch (state) {
        case WORKER_STATE_FREE: return "FREE";
        case WORKER_STATE_EXECUTING: return "EXECUTING";
        case WORKER_STATE_PREEMPTING: return "PREEMPTING";
        case WORKER_STATE_TIMEOUT: return "TIMEOUT";
        case WORKER_STATE_DISCONNECTED: return "DISCONNECTED";
        default: return "UNKNOWN";
    }
}

const char* query_status_to_string(query_status_t status) {
    switch (status) {
        case QUERY_PENDING: return "PENDING";
        case QUERY_EXECUTING: return "EXECUTING";
        case QUERY_PAUSED: return "PAUSED";
        //case QUERY_FINISHED: return "FINISHED";
        default: return "UNKNOWN";
    }
}

// Funciones auxiliares para manejo de contexto
query_execution_context_t* create_execution_context(int pc, int lines_processed, const char* instruction) {
    query_execution_context_t* ctx = malloc(sizeof(query_execution_context_t));
    if (!ctx) return NULL;

    ctx->program_counter = pc;
    ctx->lines_processed = lines_processed;
    ctx->current_instruction = instruction ? strdup(instruction) : NULL;

    return ctx;
}

void destroy_execution_context(query_execution_context_t* ctx) {
    if (!ctx) return;

    if (ctx->current_instruction) {
        free(ctx->current_instruction);
    }
    free(ctx);
}

// Funciones auxiliares para preemption context
void init_preemption_context(preemption_context_t* ctx) {
    ctx->preempt_sent_time = 0;
    ctx->waiting_ack = false;
    ctx->timeout_seconds = PREEMPT_TIMEOUT_SECONDS;
}

bool is_preemption_timeout(const preemption_context_t* ctx) {
    if (!ctx->waiting_ack) return false;

    time_t now = time(NULL);
    return (now - ctx->preempt_sent_time) > ctx->timeout_seconds;
}

void start_preemption_timeout(preemption_context_t* ctx) {
    ctx->preempt_sent_time = time(NULL);
    ctx->waiting_ack = true;
}

void clear_preemption_timeout(preemption_context_t* ctx) {
    ctx->waiting_ack = false;
    ctx->preempt_sent_time = 0;
}