#include "HarmonicGeometry.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace {

constexpr double Aspect = 16.0 / 9.0;
constexpr double Pi = std::numbers::pi;

struct Point {
    double x;
    double y;
};

Point cornerArc(double t, double r, bool alongTop)
{
    if (r <= 0.0)
        return alongTop ? Point{t, 0.0} : Point{0.0, t};

    double u = std::clamp(t / r, 0.0, 1.0);
    double correction = 4.0 / Pi - 1.0;

    double progression =
        u + correction * u * (1.0 - u) * (1.0 - 2.0 * u);

    double angle = 5.0 * Pi / 4.0
        + (alongTop ? 1.0 : -1.0)
        * (Pi / 4.0) * progression;

    return {
        r + r * std::cos(angle),
        r + r * std::sin(angle)
    };
}

Point topPoint(double x, double leftRadius,
               double rightRadius, double curvature)
{
    if (x < leftRadius)
        return cornerArc(x, leftRadius, true);

    if (Aspect - x < rightRadius) {
        Point p = cornerArc(Aspect - x, rightRadius, true);
        return {Aspect - p.x, p.y};
    }

    double t = (x - leftRadius)
        / (Aspect - leftRadius - rightRadius);

    double bend = 0.5 * curvature
        * std::pow(std::sin(Pi * t), 2.0);

    return {x, bend};
}

Point leftPoint(double y, double topRadius,
                double bottomRadius, double curvature)
{
    if (y < topRadius)
        return cornerArc(y, topRadius, false);

    if (1.0 - y < bottomRadius) {
        Point p = cornerArc(1.0 - y, bottomRadius, false);
        return {p.x, 1.0 - p.y};
    }

    double t = (y - topRadius)
        / (1.0 - topRadius - bottomRadius);

    double bend = 0.5 * Aspect * curvature
        * std::pow(std::sin(Pi * t), 2.0);

    return {bend, y};
}

} // namespace

namespace CrtGeometry {

Grid solve(const Settings &settings,
           int width, int height, int iterations)
{
    const int W = width;
    const int H = height;
    const double dx = Aspect / (W - 1);
    const double dy = 1.0 / (H - 1);

    const double wx = 1.0 / (dx * dx);
    const double wy = 1.0 / (dy * dy);
    const double denominator = 2.0 * (wx + wy);

    auto index = [W](int i, int j) {
        return j * W + i;
    };

    std::vector<double> X(W * H);
    std::vector<double> Y(W * H);

    for (int j = 0; j < H; ++j) {
        for (int i = 0; i < W; ++i) {
            X[index(i, j)] = i * dx;
            Y[index(i, j)] = j * dy;
        }
    }

    // Boundary conditions matching the Python prototype.
    for (int i = 0; i < W; ++i) {
        double x = i * dx;

        Point top = topPoint(x, settings.topLeft, settings.topRight, settings.top);
        Point bottom = topPoint(x, settings.bottomLeft, settings.bottomRight, settings.bottom);

        X[index(i, 0)] = top.x;
        Y[index(i, 0)] = top.y;

        X[index(i, H - 1)] = bottom.x;
        Y[index(i, H - 1)] = 1.0 - bottom.y;
    }

    for (int j = 0; j < H; ++j) {
        double y = j * dy;

        Point left = leftPoint(y, settings.topLeft, settings.bottomLeft, settings.left);
        Point right = leftPoint(y, settings.topRight, settings.bottomRight, settings.right);

        X[index(0, j)] = left.x;
        Y[index(0, j)] = left.y;

        X[index(W - 1, j)] = Aspect - right.x;
        Y[index(W - 1, j)] = right.y;
    }

    // Jacobi relaxation: both coordinate fields retain
    // fixed boundaries and use the previous iteration's values.
    std::vector<double> nextX = X;
    std::vector<double> nextY = Y;

    for (int iteration = 0; iteration < iterations; ++iteration) {
        for (int j = 1; j < H - 1; ++j) {
            for (int i = 1; i < W - 1; ++i) {
                int k = index(i, j);

                nextX[k] = (
                    wx * (X[k - 1] + X[k + 1]) +
                    wy * (X[k - W] + X[k + W])
                ) / denominator;

                nextY[k] = (
                    wx * (Y[k - 1] + Y[k + 1]) +
                    wy * (Y[k - W] + Y[k + W])
                ) / denominator;
            }
        }

        X.swap(nextX);
        Y.swap(nextY);
    }

    return Grid{
        W, H,
        std::move(X),
        std::move(Y)
    };
}

} // namespace CrtGeometry
