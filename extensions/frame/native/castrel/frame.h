#ifndef CASTREL_FRAME_H
#define CASTREL_FRAME_H

#include <stdint.h>

#define CASTREL_FRAME_CAPABILITY "castrel.frame"
#define CASTREL_FRAME_VERSION 1u

/* Borrow this immutable snapshot only for the duration of the current
   synchronous plugin call. It is available on the game thread after window()
   and while running(). Multiple fixed updates may share a presentation index. */
typedef struct CastrelFrameV1 {
    uint32_t struct_size;
    uint32_t version;
    uint64_t index;
    double fixed_seconds;
} CastrelFrameV1;

#endif
