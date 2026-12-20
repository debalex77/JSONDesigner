#include "reportpdf.h"
#include "reportpreviewwidget.h"

#include <QApplication>
#include <QDir>
#include <algorithm>
#include <optional>

namespace {
QString append(ReportEngine &composer, const ReportDocument &source, const QString &area,
               const ReportEngine::Parameters &supplied = {})
{
    const ReportEngine reader(source);
    auto instance = reader.getArea(area);
    for (const auto &key : reader.parameterNames(instance))
        instance.setParameter(key, QVariant());
    instance.setParameters(supplied);
    return composer.output(source, instance);
}

QString compose(const ReportDocument &title, const ReportDocument &table, int lineCount,
                int filledCount, ReportDocument &result)
{
    ReportEngine composer(title);
    auto error = append(composer, title, QStringLiteral("PageHeader"), {
        {"Number", "EAA1234567"}, {"DeliveryDate", "04.11.2026 / 04.11.2026"},
        {"SupplierInfo", "SRL Exemplu, adr. mun. Chișinău, str. Ștefan cel Mare 1"},
        {"SupplierCodes", "1003600012345 / 0401234"},
        {"CustomerInfo", "SA Cumpărător, adr. mun. Bălți, str. Independenței 5"},
        {"CustomerCodes", "1002600054321 / 0405678"}
    });
    if (!error.isEmpty())
        return error;
    error = append(composer, table, QStringLiteral("TableHeader"));
    if (!error.isEmpty())
        return error;

    for (int line = 0; line < lineCount; ++line) {
        ReportEngine::Parameters values;
        if (line < filledCount) {
            values = {{"Item", "Pere Conference, ladă 10 kg"}, {"Unit", "kg"},
                      {"Quantity", "4,000"}, {"Price", "15,00"}, {"NetAmount", "60,00"},
                      {"VatRate", "20%"}, {"VatAmount", "12,00"}, {"Total", "72,00"}};
        }
        error = append(composer, table, QStringLiteral("Line"), values);
        if (!error.isEmpty())
            return error;
    }
    error = append(composer, table, QStringLiteral("Footer"), {
        {"AllNetAmount", QString::number(60 * filledCount) + QStringLiteral(",00")},
        {"AllVatAmount", QString::number(12 * filledCount) + QStringLiteral(",00")},
        {"AllTotal", QString::number(72 * filledCount) + QStringLiteral(",00")}
    });
    if (error.isEmpty())
        result = composer.result();
    return error;
}

ReportPageSettings pilotSettings(const ReportDocument &document, std::optional<bool> orientation,
                                 bool fitOnePage)
{
    ReportPageSettings settings;
    settings.landscape = orientation.value_or(false);
    settings.size = settings.orientedSize();
    settings.centerHorizontally = true;
    const auto size = ReportRenderer(document).sizeMm();
    double factor = qMin(1.0, settings.printableSize().width() / size.width());
    if (fitOnePage)
        factor = qMin(factor, settings.bodyHeight() / size.height());
    settings.scale = factor * 100;
    return settings;
}

int fail(const QString &message)
{
    qCritical().noquote() << message;
    return 1;
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const auto args = app.arguments();
    const bool showPreview = args.size() == 3 && args.at(2) == QStringLiteral("--preview");
    if (args.size() != 2 && !showPreview)
        return fail(QStringLiteral("Utilizare: cont_invoice_pilot <director-ieșire> [--preview]"));
    const QDir target(args.at(1));
    if (!target.exists())
        return fail(QStringLiteral("Directorul de ieșire nu există."));

    const QDir templates(QCoreApplication::applicationDirPath());
    ReportDocument title, table;
    auto error = ReportSerializer::load(templates.filePath(QStringLiteral("title.json")), title);
    if (error.isEmpty())
        error = ReportSerializer::load(templates.filePath(QStringLiteral("table.json")), table);
    if (!error.isEmpty())
        return fail(error);
    const auto columns = title.sectionSizes(Qt::Horizontal);
    if (columns != table.sectionSizes(Qt::Horizontal))
        return fail(QStringLiteral("Titlul și tabelul trebuie să folosească aceeași grilă."));

    ReportDocument shortInvoice, longInvoice;
    error = compose(title, table, 12, 3, shortInvoice);
    if (error.isEmpty())
        error = compose(title, table, 38, 38, longInvoice);
    if (!error.isEmpty())
        return fail(error);
    if (longInvoice.sectionSizes(Qt::Horizontal) != columns || !ReportEngine::parameterNames(longInvoice).isEmpty()
        || !ReportEngine::parameterNames(shortInvoice).isEmpty())
        return fail(QStringLiteral("Compunerea a schimbat grila sau a lăsat parametri nesubstituiți."));

    const ReportBook shortBook({{shortInvoice, pilotSettings(shortInvoice, {}, false), {}, {}}});
    ReportBook book({
        {longInvoice, pilotSettings(longInvoice, {}, false), {}, {}},
        {longInvoice, pilotSettings(longInvoice, true, true), {}, {}}
    });
    book.setTitle(QStringLiteral("Factura fiscală — pilot"));
    if (!shortBook.error().isEmpty() || !book.error().isEmpty())
        return fail(shortBook.error() + book.error());
    const int landscape = book.firstPageOfSheet(1);
    if (shortBook.pageCount() != 1 || landscape < 2 || landscape != book.pageCount() - 1
        || book.paperSize(0) != QSizeF(210, 297) || book.paperSize(landscape) != QSizeF(297, 210))
        return fail(QStringLiteral("Paginarea nu corespunde scenariilor pilotului."));

    for (int index = 0; index < landscape; ++index) {
        const auto page = book.page(index);
        if (page.fragments.isEmpty())
            return fail(QStringLiteral("Pagina %1 nu conține tabelul.").arg(index + 1));
        const auto &body = page.fragments.constLast();
        if (index > 0 && std::ranges::none_of(page.fragments, &ReportPagination::Fragment::repeated))
            return fail(QStringLiteral("Lipsește antetul repetat al tabelului."));
        for (const auto areas = longInvoice.areas(); const auto &area : areas) {
            if (longInvoice.areaSettings(area.name).keepTogether && area.firstRow <= body.cells.bottom()
                && area.lastRow >= body.cells.top()
                && (area.firstRow < body.cells.top() || area.lastRow > body.cells.bottom()))
                return fail(QStringLiteral("Paginarea a divizat regiunea %1.").arg(area.name));
        }
    }

    ReportPreviewWidget preview;
    preview.setBook(book);
    preview.setPageIndex(landscape);
    if (preview.pageCount() != book.pageCount() || preview.pageIndex() != landscape)
        return fail(QStringLiteral("Previzualizarea nu reflectă registrul paginat."));
    error = ReportPdf::save(target.filePath(QStringLiteral("factura-pilot-scurta.pdf")), shortBook);
    if (error.isEmpty())
        error = ReportPdf::save(target.filePath(QStringLiteral("factura-pilot-paginare.pdf")), book);
    if (!error.isEmpty())
        return fail(error);
    qInfo("Pilot: %d pagini portret + 1 pagină peisaj; exemplarul de comparație: 1 pagină.", landscape);

    if (!showPreview)
        return 0;
    ReportPreviewWidget::showPages(nullptr, book);
    return 0;
}
