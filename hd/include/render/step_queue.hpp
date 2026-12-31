#pragma once

namespace render {
// A game-thread snapshot before recording. The builder and GPU only
// release slots between this query and beginStep(). Keep the real fences.
struct StepQueue {
    unsigned pending; // Submitted pictures whose command lists have not retired
    bool busy;        // The builder or GPU still reads the next record slot
};
StepQueue stepQueue();
}
