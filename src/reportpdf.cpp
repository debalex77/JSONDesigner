#include "reportpdf.h"
#include "reportbook.h"
#include <QCoreApplication>
#include <QPdfWriter>
#include <QSaveFile>

QString ReportPdf::save(const QString &path,
                        const ReportRenderer &renderer,
                        const ReportPagination &plan)
{
    return save(path, ReportBook(renderer, plan));
}

QString ReportPdf::write(QIODevice &device, const ReportBook &book)
{
    if (!book.error().isEmpty())
        return book.error();

    if (!book.pageCount())
        return QCoreApplication::translate("ReportPdf", "Documentul nu conține pagini.");

    // Numai fișierele își raportează erorile de scriere.
    const auto *file = qobject_cast<const QFileDevice *>(&device);
    QPdfWriter writer(&device);
    writer.setCreator(QCoreApplication::applicationName());
    writer.setTitle(book.title());
    writer.setResolution(600);

    // Marginile machetei sunt desenate de paintPage.
    auto previousPaper = book.paperSize(0);
    const auto layout = ReportPageSettings::fullPageLayout(previousPaper);
    if (!layout.isValid() || !writer.setPageLayout(layout))
        return QCoreApplication::translate("ReportPdf", "Dimensiunea paginii PDF este invalidă.");

    QPainter painter;
    if (!painter.begin(&writer))
        return QCoreApplication::translate("ReportPdf", "Nu se poate inițializa documentul PDF.");

    for (int index = 0; index < book.pageCount(); ++index) {
        if (index) {
            const auto paper = book.paperSize(index);
            if (paper != previousPaper) {
                const auto nextLayout = ReportPageSettings::fullPageLayout(paper);
                if (!nextLayout.isValid() || !writer.setPageLayout(nextLayout))
                    return QCoreApplication::translate("ReportPdf", "Dimensiunea paginii PDF este invalidă.");
                previousPaper = paper;
            }
            if (!writer.newPage())
                return QCoreApplication::translate("ReportPdf", "Nu se poate crea pagina %1.").arg(index + 1);
            ReportBook::syncWithPage(painter);
        }
        book.paintPage(painter, index);

        if (file && file->error() != QFileDevice::NoError)
            return file->errorString();
    }

    if (!painter.end())
        return QCoreApplication::translate("ReportPdf", "Nu se poate finaliza documentul PDF.");

    return {};
}

QString ReportPdf::save(const QString &path, const ReportBook &book)
{
    // Fără pagini, fișierul de destinație nu se deschide.
    if (!book.error().isEmpty())
        return book.error();

    if (!book.pageCount())
        return QCoreApplication::translate("ReportPdf", "Documentul nu conține pagini.");

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    if (const auto error = write(file, book); !error.isEmpty())
        return error;
    if (file.error() != QFileDevice::NoError || !file.commit())
        return file.errorString();

    return {};
}
