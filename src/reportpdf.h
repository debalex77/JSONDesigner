#pragma once
#include <QString>

class ReportRenderer;
class ReportPagination;
class ReportBook;

namespace ReportPdf {

[[nodiscard]] QString save(const QString &path,
                           const ReportRenderer &renderer,
                           const ReportPagination &plan);
[[nodiscard]] QString save(const QString &path, const ReportBook &book);

}
