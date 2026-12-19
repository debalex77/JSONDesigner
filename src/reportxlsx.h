#pragma once

#include "reportbook.h"

namespace ReportXlsx {

[[nodiscard]] QString save(const QString &path, const ReportDocument &document,
                           const ReportEngine::Parameters &parameters = {},
                           const QFont &fallback = QFont(QStringLiteral("Arial"), 10),
                           const ReportRenderer::Images &images = {});

[[nodiscard]] QString saveWorkbook(const QString &path, const QList<ReportBook::Sheet> &sheets);

}
