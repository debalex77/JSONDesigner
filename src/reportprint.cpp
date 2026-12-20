#include "reportprint.h"
#include "reportbook.h"
#include <QCoreApplication>
#include <QMessageBox>
#include <QPrintDialog>
#include <QPrinter>
#include <algorithm>
#include <utility>

namespace
{
QString validate(const QString &error, int pageCount)
{
    if (!error.isEmpty())
        return error;
    if (!pageCount)
        return QCoreApplication::translate("ReportPrint", "Documentul nu conține pagini.");
    return {};
}

bool paperMatches(const QPrinter &printer, QSizeF expected)
{
    const auto paper = printer.pageLayout().fullRect(QPageLayout::Millimeter).size();
    constexpr double kToleranceMm = 0.5;
    return qAbs(paper.width() - expected.width()) <= kToleranceMm
           && qAbs(paper.height() - expected.height()) <= kToleranceMm;
}

bool setPaper(QPrinter &printer, QSizeF paper)
{
    const auto layout = ReportPageSettings::fullPageLayout(paper);
    return layout.isValid() && printer.setPageLayout(layout) && paperMatches(printer, paper);
}

void setDocumentName(QPrinter &printer, const ReportBook &book)
{
    if (!book.title().isEmpty())
        printer.setDocName(book.title());
    else if (printer.docName().isEmpty())
        printer.setDocName(QCoreApplication::applicationName());
}

QString printBook(QPrinter &printer, const ReportBook &book, int currentPage, bool checkDialogPaper)
{
    if (const auto error = validate(book.error(), book.pageCount()); !error.isEmpty())
        return error;
    if (!printer.isValid())
        return QCoreApplication::translate("ReportPrint", "Imprimanta nu este disponibilă.");
    if (printer.outputFormat() == QPrinter::PdfFormat &&
        !printer.outputFileName().endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive))
        return QCoreApplication::translate("ReportPrint", "Alegeți un fișier cu extensia .pdf.");

    // După schimbarea imprimantei, verificăm formatul ales în dialog.
    printer.setFullPage(true);
    const auto expected = book.paperSize(0);
    if (checkDialogPaper && !paperMatches(printer, expected))
        return QCoreApplication::translate("ReportPrint", "Selectați în dialogul imprimantei "
                                                          "formatul din raport (%1 × %2 mm).")
            .arg(expected.width())
            .arg(expected.height());

    QPageRanges pages;
    switch (printer.printRange()) {
    case QPrinter::AllPages:
        pages.addRange(1, book.pageCount());
        break;
    case QPrinter::CurrentPage:
        if (currentPage > 0)
            pages.addPage(currentPage);
        break;
    case QPrinter::PageRange:
        pages = printer.pageRanges();
        if (pages.isEmpty() && printer.fromPage() > 0 && printer.toPage() >= printer.fromPage())
            pages.addRange(printer.fromPage(), printer.toPage());
        break;
    case QPrinter::Selection:
        return QCoreApplication::translate("ReportPrint", "Tipărirea selecției nu este disponibilă.");
    }
    if (pages.isEmpty() || pages.lastPage() > book.pageCount())
        return QCoreApplication::translate("ReportPrint", "Intervalul de pagini este invalid.");

    // Când driverul gestionează copiile, trimitem fiecare pagină o singură dată.
    const int copies = printer.supportsMultipleCopies() ? 1 : printer.copyCount();
    const int sets = printer.collateCopies() ? copies : 1;
    const int repeats = printer.collateCopies() ? 1 : copies;
    const bool reverse = printer.pageOrder() == QPrinter::LastPageFirst;
    auto paper = book.paperSize((reverse ? pages.lastPage() : pages.firstPage()) - 1);
    if (!checkDialogPaper && !setPaper(printer, paper))
        return QCoreApplication::translate("ReportPrint", "Imprimanta nu acceptă formatul paginii.");

    setDocumentName(printer, book);
    QPainter painter;
    if (!painter.begin(&printer))
        return QCoreApplication::translate("ReportPrint", "Nu se poate începe tipărirea.");
    auto ranges = pages.toRangeList();
    if (reverse)
        std::reverse(ranges.begin(), ranges.end());
    bool first = true;
    const auto sendPage = [&printer, &book, &painter, &first, &paper](int number) {
        const auto nextPaper = book.paperSize(number - 1);
        if (nextPaper != paper) {
            // Qt aplică noul format paginii care urmează să fie deschisă.
            if (!setPaper(printer, nextPaper))
                return false;
            paper = nextPaper;
        }
        if (!first && !printer.newPage())
            return false;
        first = false;
        ReportBook::syncWithPage(painter);
        book.paintPage(painter, number - 1);
        return printer.printerState() != QPrinter::Error && printer.printerState() != QPrinter::Aborted;
    };
    for (int set = 0; set < sets; ++set) {
        for (const auto &range : std::as_const(ranges)) {
            for (int offset = 0; offset <= range.to - range.from; ++offset) {
                const int page = reverse ? range.to - offset : range.from + offset;
                for (int copy = 0; copy < repeats; ++copy) {
                    if (!sendPage(page)) {
                        printer.abort();
                        return QCoreApplication::translate("ReportPrint", "Nu se poate tipări pagina %1.")
                            .arg(page);
                    }
                }
            }
        }
    }
    if (!painter.end() || printer.printerState() == QPrinter::Error)
        return QCoreApplication::translate("ReportPrint", "Nu se poate finaliza tipărirea.");
    return {};
}

void showBookDialog(QWidget *parent, const ReportBook &book, int currentPage, bool checkDialogPaper)
{
    QPrinter printer(QPrinter::HighResolution);
    const auto title = QCoreApplication::translate("ReportPrint", "Tipărire");
    if (const auto error = validate(book.error(), book.pageCount()); !error.isEmpty()) {
        QMessageBox::warning(parent, title, error);
        return;
    }
    if (!setPaper(printer, book.paperSize(0))) {
        QMessageBox::warning(parent, title,
                             QCoreApplication::translate("ReportPrint", "Imprimanta nu acceptă formatul paginii."));
        return;
    }
    setDocumentName(printer, book);
    QPrintDialog dialog(&printer, parent);
    dialog.setWindowTitle(title);
    dialog.setMinMax(1, book.pageCount());
    dialog.setOption(QAbstractPrintDialog::PrintPageRange);
    dialog.setOption(QAbstractPrintDialog::PrintCurrentPage, currentPage > 0);
    dialog.setOption(QAbstractPrintDialog::PrintSelection, false);
    if (dialog.exec() != QDialog::Accepted)
        return;
    if (const auto error = printBook(printer, book, currentPage, checkDialogPaper); !error.isEmpty())
        QMessageBox::warning(parent, title, error);
}
} // namespace

QString ReportPrint::configure(QPrinter &printer, const ReportPagination &plan)
{
    if (const auto error = validate(plan.error(), plan.pageCount()); !error.isEmpty())
        return error;
    if (!setPaper(printer, plan.paperSize()))
        return QCoreApplication::translate("ReportPrint", "Imprimanta nu acceptă formatul paginii.");
    return {};
}

QString ReportPrint::print(QPrinter &printer, const ReportRenderer &renderer,
                          const ReportPagination &plan, int currentPage)
{
    return printBook(printer, ReportBook(renderer, plan), currentPage, true);
}

QString ReportPrint::print(QPrinter &printer, const ReportBook &book, int currentPage)
{
    return printBook(printer, book, currentPage, false);
}

void ReportPrint::showDialog(QWidget *parent, const ReportRenderer &renderer,
                             const ReportPagination &plan, int currentPage)
{
    showBookDialog(parent, ReportBook(renderer, plan), currentPage, true);
}

void ReportPrint::showDialog(QWidget *parent, const ReportBook &book, int currentPage)
{
    showBookDialog(parent, book, currentPage, book.hasSingleSheet());
}
