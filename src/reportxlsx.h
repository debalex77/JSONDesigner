#pragma once

#include "reportrenderer.h"

namespace ReportXlsx {

[[nodiscard]] QString save(const QString &path, const ReportDocument &document,
                           const ReportEngine::Parameters &parameters = {},
                           const QFont &fallback = QFont(QStringLiteral("Arial"), 10),
                           const ReportRenderer::Images &images = {});

}
