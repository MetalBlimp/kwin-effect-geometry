#pragma once

#include "HarmonicGeometry.h"
#include <vector>

namespace CrtGeometry {

struct LUT {
    int width;
    int height;
    std::vector<float> rgba;
};

[[nodiscard]] bool extrapolateCoordinates(LUT &lut);

LUT generateLUT(const Grid &grid,
                int width = 480,
                int height = 270);

}
