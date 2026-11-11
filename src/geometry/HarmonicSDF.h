#pragma once

#include "HarmonicGeometry.h"
#include "HarmonicLUT.h"

namespace CrtGeometry {

// Replaces LUT channel B with signed boundary distance.
// Positive = inside; negative = outside.
// Channels R/G are preserved.
void addSignedDistance(const Grid &grid, LUT &lut);

}
