#pragma once

#include <vector>

namespace CrtGeometry {

struct Settings {
    double topLeft = 0.20;
    double topRight = 0.12;
    double bottomLeft = 0.08;
    double bottomRight = 0.04;

    double top = 0.08;
    double bottom = 0.05;
    double left = 0.04;
    double right = 0.06;

    double horizontalSkewPercent = 0.0;
    double verticalSkewPercent = 0.0;
    double horizontalTrapezoidPercent = 0.0;
    double verticalTrapezoidPercent = 0.0;

    double aspect = 16.0 / 9.0;
};

struct Grid {
    int width = 0;
    int height = 0;
    std::vector<double> x;
    std::vector<double> y;
    double aspect = 16.0 / 9.0;
};

Grid solve(const Settings &settings,
           int width = 321,
           int height = 181,
           int iterations = 10000);

} // namespace CrtGeometry
