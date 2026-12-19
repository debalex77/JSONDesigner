#pragma once
#include <QString>

class QPrinter;
class QWidget;
class ReportRenderer;
class ReportPagination;
class ReportBook;

namespace ReportPrint
{
[[nodiscard]] QString configure(QPrinter &printer, const ReportPagination &plan);
// Pagina curentă este numerotată de la 1. Zero indică lipsa unei pagini active.
[[nodiscard]] QString print(QPrinter &printer, const ReportRenderer &renderer, const ReportPagination &plan,
                            int currentPage = 0);
[[nodiscard]] QString print(QPrinter &printer, const ReportBook &book, int currentPage = 0);
void showDialog(QWidget *parent, const ReportRenderer &renderer, const ReportPagination &plan,
                int currentPage = 0);
void showDialog(QWidget *parent, const ReportBook &book, int currentPage = 0);
} // namespace ReportPrint
