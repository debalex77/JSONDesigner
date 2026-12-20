#pragma once
#include <QString>

class QIODevice;

class ReportRenderer;
class ReportPagination;
class ReportBook;

namespace ReportPdf {

[[nodiscard]] QString save(const QString &path,
                           const ReportRenderer &renderer,
                           const ReportPagination &plan);
[[nodiscard]] QString save(const QString &path, const ReportBook &book);
// Scrie PDF-ul într-un dispozitiv deschis pentru scriere, de exemplu în memorie.
[[nodiscard]] QString write(QIODevice &device, const ReportBook &book);

}
