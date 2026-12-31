// Source-port helpers. The individual headers can also be included separately.
// Only planes.h needs 3DS GPU registers. The remaining modules are plain C.
#ifndef CITROGX_SNES_H
#define CITROGX_SNES_H
#include <citrogx/snes/audio.h>
#include <citrogx/snes/objects.h>
#include <citrogx/snes/rows.h>
#include <citrogx/snes/scanline.h>
#include <citrogx/snes/tiles.h>
#include <citrogx/snes/transfers.h>
#ifdef __3DS__
#include <citrogx/snes/planes.h>
#endif
#endif
