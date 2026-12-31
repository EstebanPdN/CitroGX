#include <stdio.h>
#include "gba_runtime.h"
#include "gba_video.h"
#include "gba_composite.h"
#include "gba_flow.h"

int main(void) {
    const struct {
        const char* name;
        unsigned (*check)(void);
    } cases[] = {{"support", checkGbaSupport}, {"assets", checkGbaAssets},
                 {"batches", checkGbaBatches}, {"geometry", checkGbaGeometry},
                 {"video", checkGbaVideo},     {"composition", checkGbaComposite},
                 {"flow", checkGbaFlow}};
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const unsigned failure = cases[i].check();
        if (failure) {
            fprintf(stderr, "Failed %s check %u\n", cases[i].name, failure);
            return 1;
        }
    }
    return 0;
}
