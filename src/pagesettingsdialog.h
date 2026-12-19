#pragma once

#include "reportpagesettings.h"
#include <optional>

class QJsonArray;
class QWidget;

namespace PageSettingsDialog {
[[nodiscard]] std::optional<ReportPageSettings> edit(QWidget *parent,
                                                    const ReportPageSettings &page,
                                                    const QJsonArray &fonts,
                                                    double documentWidth);
}
