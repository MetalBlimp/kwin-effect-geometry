#include "HarmonicGeometry.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace {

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

Point topPoint(
    double x,
    double leftRadius,
    double rightRadius,
    double aspect)
{
    if (x < leftRadius)
        return cornerArc(x, leftRadius, true);

    if (aspect - x < rightRadius) {
        Point p = cornerArc(
            aspect - x, rightRadius, true
        );
        return {aspect - p.x, p.y};
    }

    return {x, 0.0};
}

Point leftPoint(
    double y,
    double topRadius,
    double bottomRadius)
{
    if (y < topRadius)
        return cornerArc(y, topRadius, false);

    if (1.0 - y < bottomRadius) {
        Point p = cornerArc(
            1.0 - y, bottomRadius, false
        );
        return {p.x, 1.0 - p.y};
    }

    return {0.0, y};
}

} // namespace

namespace CrtGeometry {

// Barrel-style boundary deformation.
//
// Apply the same smooth deformation to straight edges AND rounded
// corners. This avoids the near-flat shoulders of the old sin²
// profile and preserves continuity at edge/corner transitions.
//
// Negative curvature bows an edge outward.
// Positive curvature bows an edge inward.
static Point barrelBoundary(Point p, const Settings &settings)
{
    const double aspect = settings.aspect;
    const double u = std::clamp(p.x / aspect, 0.0, 1.0);
    const double v = std::clamp(p.y, 0.0, 1.0);

    // Parabolic profiles approximate circular-arc bowing.
    const double horizontalArc = 4.0 * u * (1.0 - u);
    const double verticalArc = 4.0 * v * (1.0 - v);

    // Independent left and right edge control.
    const double displacementX =
        0.5 * aspect * verticalArc *
        ((1.0 - u) * settings.left -
         u * settings.right);

    // Independent top and bottom edge control.
    const double displacementY =
        0.5 * horizontalArc *
        ((1.0 - v) * settings.top -
         v * settings.bottom);

    return {
        p.x + displacementX,
        p.y + displacementY
    };
}

Grid solve(const Settings &settings,
           int width, int height, int iterations)
{
    const int W = width;
    const int H = height;

    const double aspect = settings.aspect;

    if (!std::isfinite(aspect) || aspect <= 0.0)
        return {};

    const double dx = aspect / (W - 1);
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

    // Construct rounded boundaries and apply independent
    // barrel deformation to all four sides and corners.

    for (int i = 0; i < W; ++i) {
        const double x = i * dx;

        Point top = topPoint(
            x, settings.topLeft, settings.topRight, aspect
        );

        Point bottomBase = topPoint(
            x, settings.bottomLeft, settings.bottomRight, aspect
        );

        Point bottom{
            bottomBase.x,
            1.0 - bottomBase.y
        };

        top = barrelBoundary(top, settings);
        bottom = barrelBoundary(bottom, settings);

        X[index(i, 0)] = top.x;
        Y[index(i, 0)] = top.y;

        X[index(i, H - 1)] = bottom.x;
        Y[index(i, H - 1)] = bottom.y;
    }

    for (int j = 0; j < H; ++j) {
        const double y = j * dy;

        Point left = leftPoint(
            y, settings.topLeft, settings.bottomLeft
        );

        Point rightBase = leftPoint(
            y, settings.topRight, settings.bottomRight
        );

        Point right{
            aspect - rightBase.x,
            rightBase.y
        };

        left = barrelBoundary(left, settings);
        right = barrelBoundary(right, settings);

        X[index(0, j)] = left.x;
        Y[index(0, j)] = left.y;

        X[index(W - 1, j)] = right.x;
        Y[index(W - 1, j)] = right.y;
    }

    // Experimental SOR solver. The old Jacobi implementation remains
    // available when CRT_HARMONIC_FAST_SOLVER is not set.
    const char *fastSolver = std::getenv("CRT_HARMONIC_FAST_SOLVER");

    if (!fastSolver ||
        (fastSolver[0] == '1' &&
         fastSolver[1] == '\0')) {

        constexpr double omega = 1.90;
        constexpr double tolerance = 1.0e-8;

        for (int iteration = 0; iteration < iterations; ++iteration) {
            double maxChange = 0.0;

            for (int j = 1; j < H - 1; ++j) {
                for (int i = 1; i < W - 1; ++i) {
                    const int k = index(i, j);

                    const double targetX = (
                        wx * (X[k - 1] + X[k + 1]) +
                        wy * (X[k - W] + X[k + W])
                    ) / denominator;

                    const double targetY = (
                        wx * (Y[k - 1] + Y[k + 1]) +
                        wy * (Y[k - W] + Y[k + W])
                    ) / denominator;

                    const double changeX =
                        omega * (targetX - X[k]);
                    const double changeY =
                        omega * (targetY - Y[k]);

                    X[k] += changeX;
                    Y[k] += changeY;

                    maxChange = std::max(
                        maxChange,
                        std::max(
                            std::abs(changeX),
                            std::abs(changeY)
                        )
                    );
                }
            }

            if (iteration >= 50 && maxChange < tolerance)
                break;
        }
    } else {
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

    }


    // CRT_SKEW_TRAPEZOID_V1
    const auto fraction = [](double percent) {
        return std::isfinite(percent)
            ? std::clamp(percent, -25.0, 25.0) / 100.0
            : 0.0;
    };

    const double hs = fraction(settings.horizontalSkewPercent);
    const double vs = fraction(settings.verticalSkewPercent);
    const double ht = fraction(settings.horizontalTrapezoidPercent);
    const double vt = fraction(settings.verticalTrapezoidPercent);

    if (hs != 0.0 || vs != 0.0 ||
        ht != 0.0 || vt != 0.0) {

        for (std::size_t k = 0; k < X.size(); ++k) {
            const double u = X[k] / aspect - 0.5;
            const double v = Y[k] - 0.5;

            const double correctedU =
                u + hs * v + 2.0 * ht * u * v;

            const double correctedV =
                v + vs * u + 2.0 * vt * u * v;

            X[k] = (correctedU + 0.5) * aspect;
            Y[k] = correctedV + 0.5;
        }

        // Reject inverted or degenerate grid cells.
        const auto area = [&](int a, int b, int c) {
            return
                (X[b] - X[a]) * (Y[c] - Y[a]) -
                (Y[b] - Y[a]) * (X[c] - X[a]);
        };

        for (int j = 0; j < H - 1; ++j) {
            for (int i = 0; i < W - 1; ++i) {
                const int a = index(i, j);
                const int b = index(i + 1, j);
                const int c = index(i, j + 1);
                const int d = index(i + 1, j + 1);

                if (!(area(a, b, d) > 0.0 &&
                      area(a, d, c) > 0.0 &&
                      area(a, b, c) > 0.0 &&
                      area(b, d, c) > 0.0)) {

                    std::fprintf(
                        stderr,
                        "CRT geometry rejected: folded cell "
                        "(%d, %d)\n",
                        i, j
                    );

                    return {};
                }
            }
        }

        std::fprintf(
            stderr,
            "CRT geometry correction: "
            "skew=(%.2f, %.2f) "
            "trapezoid=(%.2f, %.2f)\n",
            hs * 100.0, vs * 100.0,
            ht * 100.0, vt * 100.0
        );
    }

    // Automatically preserve outward-bending geometry.
    // Scale both coordinate fields uniformly to maintain
    // their physical aspect ratio.

    const auto [minXi, maxXi] =
        std::minmax_element(X.begin(), X.end());

    const auto [minYi, maxYi] =
        std::minmax_element(Y.begin(), Y.end());

    const double minX = *minXi;
    const double maxX = *maxXi;
    const double minY = *minYi;
    const double maxY = *maxYi;

    constexpr double epsilon = 1.0e-10;

    const bool outside =
        minX < -epsilon ||
        maxX > aspect + epsilon ||
        minY < -epsilon ||
        maxY > 1.0 + epsilon;

    if (outside) {
        const double spanX = maxX - minX;
        const double spanY = maxY - minY;

        if (std::isfinite(spanX) &&
            std::isfinite(spanY) &&
            spanX > epsilon &&
            spanY > epsilon) {

            constexpr double margin = 0.003;

            const double scale = std::min({
                1.0,
                (aspect - 2.0 * margin) / spanX,
                (1.0 - 2.0 * margin) / spanY
            });

            const double centerX = 0.5 * (minX + maxX);
            const double centerY = 0.5 * (minY + maxY);

            for (std::size_t k = 0; k < X.size(); ++k) {
                X[k] =
                    (X[k] - centerX) * scale +
                    0.5 * aspect;

                Y[k] =
                    (Y[k] - centerY) * scale +
                    0.5;
            }

            std::fprintf(
                stderr,
                "CRT harmonic autofit applied: "
                "scale=%.6f "
                "original_bounds=[%.4f,%.4f]x"
                "[%.4f,%.4f]\\n",
                scale,
                minX, maxX,
                minY, maxY
            );
        }
    }

    return Grid{
        W, H,
        std::move(X),
        std::move(Y),
        aspect
    };
}

} // namespace CrtGeometry
