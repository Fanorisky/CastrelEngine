#include "castrel/frame.h"
#include <rook/plugin.h>
#include <string.h>

typedef RookPluginValueV1 Value;
typedef RookPluginErrorV1 Error;

static int32_t ROOK_PLUGIN_CALL start(const RookPluginHostV1* host, void** state, Error* error) {
    (void)error;
    if (!host || host->struct_size < sizeof(*host) || host->abi_major != ROOK_PLUGIN_ABI_MAJOR ||
        !host->capability)
        return 1;
    *state = (void*)host;
    return 0;
}
static void ROOK_PLUGIN_CALL stop(void* state) {
    (void)state;
}

static const CastrelFrameV1* snapshot(const RookPluginHostV1* host) {
    const CastrelFrameV1* data =
        host->capability(host->context, CASTREL_FRAME_CAPABILITY, CASTREL_FRAME_VERSION);
    if (!data || data->struct_size < sizeof(*data) || data->version != CASTREL_FRAME_VERSION)
        return NULL;
    return data;
}
static int32_t ROOK_PLUGIN_CALL available(void* state, const Value* args, uint32_t count,
                                          Value* out, Error* error) {
    (void)args;
    (void)error;
    if (count) return 1;
    out->tag = ROOK_PLUGIN_BOOL;
    out->value.boolean = snapshot(state) != NULL;
    return 0;
}
static int32_t ROOK_PLUGIN_CALL fixedSeconds(void* state, const Value* args, uint32_t count,
                                             Value* out, Error* error) {
    (void)args;
    const CastrelFrameV1* frame = snapshot(state);
    if (count || !frame) {
        strcpy(error->message, "castrel.frame v1 requires a running Castrel window");
        return 1;
    }
    out->tag = ROOK_PLUGIN_FLOAT;
    out->value.floating = frame->fixed_seconds;
    return 0;
}
static int32_t ROOK_PLUGIN_CALL frameIndex(void* state, const Value* args, uint32_t count,
                                           Value* out, Error* error) {
    (void)args;
    const CastrelFrameV1* frame = snapshot(state);
    if (count || !frame || frame->index > INT64_MAX) {
        strcpy(error->message, "castrel.frame v1 presentation index unavailable");
        return 1;
    }
    out->tag = ROOK_PLUGIN_INT;
    out->value.integer = (int64_t)frame->index;
    return 0;
}
ROOK_PLUGIN_ENTRY(castrel_frame) {
    static const RookPluginFunctionV1 exports[] = {
        ROOK_PLUGIN_FUNCTION("available", "Bool()", available),
        ROOK_PLUGIN_FUNCTION("fixedSeconds", "Float()", fixedSeconds),
        ROOK_PLUGIN_FUNCTION("index", "Int()", frameIndex),
    };
    static const RookPluginDescriptorV1 descriptor = {
        ROOK_PLUGIN_HEADER, "castrel_frame", "1.0.0", 3, exports, start, stop, 0, NULL};
    return &descriptor;
}
