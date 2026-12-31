#ifndef CITROGX_TEST_GBA_FLOW_H
#define CITROGX_TEST_GBA_FLOW_H

#include <citrogx/gba/flow.h>

typedef struct {
    unsigned choice, ticks;
    uint32_t last;
} CgxGbaFixture;

static unsigned cgxGbaFixtureTick(void* user, uint32_t position) {
    CgxGbaFixture* state = (CgxGbaFixture*)user;
    ++state->ticks;
    state->last = position;
    return 0;
}

static unsigned cgxGbaFixtureChoose(void* user, uint32_t position) {
    cgxGbaFixtureTick(user, position);
    return ((CgxGbaFixture*)user)->choice;
}

static bool cgxGbaFixtureTint(const CgxGbaFlow* flow, CgxGbaCursor* cursor, void* user) {
    if (!cgxGbaFlowSpan(flow, cursor->position, 2)) {
        return false;
    }
    cgxGbaFixtureTick(user, cursor->position);
    cursor->position += 2;
    return true;
}

static bool cgxGbaFixtureBreak(const CgxGbaFlow* flow, CgxGbaCursor* cursor, void* user) {
    (void)flow;
    cgxGbaFixtureTick(user, cursor->position);
    ++cursor->position;
    return true;
}

#include "gba_flow_fixture.h"

static unsigned checkGbaFlow(void) {
    const CgxGbaFlow* events = &cgxGbaFixtureEvents;
    const CgxGbaFlow* audio = &cgxGbaFixtureAudio;
    const CgxGbaFlow* text = &cgxGbaFixtureText;
    CgxGbaFixture state = {0, 0, 0};
    uint32_t stack[2] = {0, 0};
    CgxGbaCursor cursor = {0, stack, 0, 2};
    if (!cgxGbaFlowSpan(events, 31, 2) || cgxGbaFlowSpan(events, 32, 2) ||
        cgxGbaFlowSpan(events, 32, SIZE_MAX) || cgxGbaFlowSpan(events, 0, 0) ||
        cgxGbaFlowFind(events, UINT32_MAX) || cgxGbaFlowFind(events, 33) || cgxGbaFlowFind(events, 1) ||
        cgxGbaFlowStep(NULL, &cursor, &state) || cgxGbaFlowStep(events, NULL, &state)) {
        return 1;
    }
    if (cgxGbaFlowFind(events, 2) != cgxGbaFlowFind(events, 4)) {
        return 2;
    }
    const uint32_t rail[] = {2, 4, 6, 2, 4, 6};
    for (unsigned i = 0; i < sizeof(rail) / sizeof(rail[0]); ++i) {
        if (!cgxGbaFlowStep(events, &cursor, &state) || cursor.position != rail[i]) {
            return 3;
        }
    }
    state.choice = 1;
    if (!cgxGbaFlowStep(events, &cursor, &state) || cursor.position != 8 ||
        !cgxGbaFlowStep(events, &cursor, &state) || cursor.position != CGX_GBA_FLOW_END ||
        cgxGbaFlowStep(events, &cursor, &state) || state.ticks != 8 || state.last != 8) {
        return 4;
    }
    cursor.position = 0;
    state.choice = 2;
    if (cgxGbaFlowStep(events, &cursor, &state) || cursor.position != 0) {
        return 5;
    }
    state.choice = 1;
    const uint32_t crossing[] = {30, 31, 32, 8};
    for (unsigned i = 0; i < sizeof(crossing) / sizeof(crossing[0]); ++i) {
        if (!cgxGbaFlowStep(events, &cursor, &state) || cursor.position != crossing[i]) {
            return 6;
        }
    }
    cursor.position = 0;
    for (unsigned i = 0; i < 6; ++i) {
        if (!cgxGbaFlowStep(&cgxGbaFixtureFrames, &cursor, &state) ||
            cursor.position != ((i + 1) % 3) * 4) {
            return 7;
        }
    }

    if (!cgxGbaFlowStep(audio, &cursor, &state) || cursor.position != 32 || cursor.depth != 1 ||
        !cgxGbaFlowStep(audio, &cursor, &state) || cursor.position != 17 || cursor.depth != 2 ||
        stack[0] != 3 || stack[1] != 33 || cgxGbaFlowCall(audio, &cursor, 17, 33)) {
        return 8;
    }
    stack[1] = 15;
    if (cgxGbaFlowStep(audio, &cursor, &state) || cursor.depth != 2 || cursor.position != 17) {
        return 9;
    }
    stack[1] = 33;
    if (!cgxGbaFlowStep(audio, &cursor, &state) || cursor.position != 33 ||
        !cgxGbaFlowStep(audio, &cursor, &state) || cursor.position != 3 || cursor.depth ||
        cgxGbaFlowReturn(audio, &cursor) || cgxGbaFlowCall(audio, &cursor, 17, 1) ||
        cgxGbaFlowCall(audio, &cursor, 16, 3) || cursor.depth || cursor.position != 3) {
        return 10;
    }

    cursor.position = 0;
    if (!cgxGbaFlowStep(text, &cursor, &state) || cursor.position != 2 ||
        cgxGbaFlowStep(text, &cursor, &state) || cgxGbaFlowFind(text, 70) ||
        cgxGbaFlowFind(&cgxGbaFixturePlain, 0) || cgxGbaFlowRank(UINT32_MAX) != 32) {
        return 11;
    }
    cursor.position = 31;
    if (!cgxGbaFlowStep(text, &cursor, &state) || cursor.position != 32 ||
        !cgxGbaFlowStep(text, &cursor, &state) || cursor.position != 33) {
        return 12;
    }
    cursor.position = 97;
    if (cgxGbaFlowStep(text, &cursor, &state) || cursor.position != 97) {
        return 13;
    }
    CgxGbaFlow truncated = *text;
    truncated.pageCount = 1;
    truncated.functionCount = 1;
    if (cgxGbaFlowFind(&truncated, 31) || cgxGbaFlowFind(&truncated, 32)) {
        return 14;
    }
    const CgxGbaPage invalid = {1u, UINT32_MAX};
    truncated.pages = &invalid;
    if (cgxGbaFlowFind(&truncated, 0)) {
        return 15;
    }
    return 0;
}

#endif
