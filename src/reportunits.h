#pragma once

#include <QtMath>

namespace ReportUnits {
constexpr double kMillimetersPerInch = 25.4;
constexpr double kRowHeight = 6.0;
constexpr double kColumnWidth = 18.0;
// Limită pentru secțiunile introduse în editor, inclusiv la zoom 400%.
constexpr double kMaxSize = 1000.0;
constexpr double kPrecision = 0.01;

constexpr double pixels(double mm, double dpi)
{
    return mm * dpi / kMillimetersPerInch;
}

constexpr double millimeters(double pixels, double dpi)
{
    return pixels * kMillimetersPerInch / dpi;
}

constexpr double pointsToMillimeters(double points)
{
    return points * kMillimetersPerInch / 72.0;
}

inline double rounded(double mm)
{
    return qRound64(mm * 100.0) / 100.0;
}
}
