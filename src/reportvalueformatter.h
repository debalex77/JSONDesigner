#pragma once
#include "reportnumberformat.h"
#include <QVariant>

namespace ReportValueFormatter
{
// La incompatibilitate se păstrează textul valorii și se completează eroarea.
[[nodiscard]] QString format(const QVariant &value, const ReportNumberFormat &format,
                             const QLocale &documentLocale = QLocale(), QString *error = nullptr);
[[nodiscard]] QString formatParameter(const QString &name, const QVariant &value,
                                      const ReportNumberFormat &format,
                                      const QLocale &documentLocale = QLocale(), QString *error = nullptr);
}
