#ifndef CITROGX_GBA_FLOW_H
#define CITROGX_GBA_FLOW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A port compiles its own byte ranges into trusted C functions. Positions
 * are zero-based byte offsets in one range. The player owns all state. */
#define CGX_GBA_FLOW_END UINT32_MAX

typedef struct CgxGbaFlow CgxGbaFlow;

typedef struct {
    uint32_t position;
    uint32_t* returns;
    size_t depth, capacity;
} CgxGbaCursor;

typedef bool (*CgxGbaFunction)(const CgxGbaFlow* flow, CgxGbaCursor* cursor, void* user);

/* Bit n selects byte n of a 32-byte page. first is the function index
 * of the lowest set bit. A zero bit has no executable entry. */
typedef struct {
    uint32_t mask, first;
} CgxGbaPage;

struct CgxGbaFlow {
    uint32_t bytes;
    const CgxGbaPage* pages;
    size_t pageCount;
    const CgxGbaFunction* functions;
    size_t functionCount;
};

static inline bool cgxGbaFlowSpan(const CgxGbaFlow* flow, uint32_t position, size_t bytes) {
    return flow && position < flow->bytes && bytes > 0 && bytes <= flow->bytes - position;
}

/* Count only the occupied slots before the selected one. This avoids a
 * pointer per glyph in text and a loop proportional to the page density. */
static inline uint32_t cgxGbaFlowRank(uint32_t bits) {
    bits -= (bits >> 1) & 0x55555555u;
    bits = (bits & 0x33333333u) + ((bits >> 2) & 0x33333333u);
    bits = (bits + (bits >> 4)) & 0x0f0f0f0fu;
    return (uint32_t)(bits * 0x01010101u) >> 24;
}

static inline CgxGbaFunction cgxGbaFlowFind(const CgxGbaFlow* flow, uint32_t position) {
    const uint32_t index = position >> 5;
    if (!flow || position >= flow->bytes || !flow->pages || index >= flow->pageCount ||
        !flow->functions) {
        return NULL;
    }
    const CgxGbaPage page = flow->pages[index];
    const uint32_t bit = UINT32_C(1) << (position & 31u);
    if (!(page.mask & bit) || page.first >= flow->functionCount) {
        return NULL;
    }
    const size_t rank = cgxGbaFlowRank(page.mask & (bit - 1u));
    if (rank >= flow->functionCount - page.first) {
        return NULL;
    }
    return flow->functions[page.first + rank];
}

/* Save a continuation only if both destinations exist. Positions in the
 * stack can come from stored state, so check again before restoring one. */
static inline bool cgxGbaFlowCall(const CgxGbaFlow* flow, CgxGbaCursor* cursor, uint32_t entry,
                                  uint32_t resume) {
    if (!cursor || !cursor->returns || cursor->depth >= cursor->capacity ||
        !cgxGbaFlowFind(flow, entry) || !cgxGbaFlowFind(flow, resume)) {
        return false;
    }
    cursor->returns[cursor->depth++] = resume;
    cursor->position = entry;
    return true;
}

static inline bool cgxGbaFlowReturn(const CgxGbaFlow* flow, CgxGbaCursor* cursor) {
    if (!cursor || !cursor->returns || !cursor->depth || cursor->depth > cursor->capacity) {
        return false;
    }
    const uint32_t next = cursor->returns[cursor->depth - 1];
    if (!cgxGbaFlowFind(flow, next)) {
        return false;
    }
    --cursor->depth;
    cursor->position = next;
    return true;
}

/* Execute one native block. The caller supplies a per-tick budget for loops.
 * Missing positions fail without reading an opcode or calling a fallback. */
static inline bool cgxGbaFlowStep(const CgxGbaFlow* flow, CgxGbaCursor* cursor, void* user) {
    if (!cursor || cursor->depth > cursor->capacity || (cursor->capacity && !cursor->returns)) {
        return false;
    }
    CgxGbaFunction fn = cgxGbaFlowFind(flow, cursor->position);
    return fn && fn(flow, cursor, user);
}

#ifdef __cplusplus
}
#endif
#endif
