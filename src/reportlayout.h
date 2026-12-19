#pragma once

#include "reportdocument.h"
#include <functional>

namespace ReportLayout {

// Măsurarea textului este furnizată de dispozitivul de desenare. Geometria este în mm.
using Measure = std::function<double(const QRect &, double)>;

[[nodiscard]] QList<double> fit(const ReportDocument &doc,
                                Qt::Orientation axis,
                                const QBitArray &sections,
                                const Measure &measure);

}
