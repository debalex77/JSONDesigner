#include "reportbook.h"
#include "reportpdf.h"
#include "reportprint.h"
#include "reportxlsx.h"

#include <QApplication>
#include <QDir>
#include <QPrinter>
#include <memory>
#include <zint.h>

namespace {
constexpr QLatin1StringView kBarcodeName("InvoiceBarcode");
constexpr QLatin1StringView kInvoiceNumber("AB00001234");
constexpr int kImageScale = 4;

QImage code128(QByteArrayView number)
{
    const std::unique_ptr<zint_symbol, decltype(&ZBarcode_Delete)> symbol(
        ZBarcode_Create(), ZBarcode_Delete);
    if (!symbol)
        return {};
    symbol->symbology = BARCODE_CODE128;
    symbol->output_options = BARCODE_QUIET_ZONES;
    symbol->show_hrt = 0;
    symbol->scale = kImageScale;
    if (ZBarcode_Encode_and_Buffer(symbol.get(),
            reinterpret_cast<const unsigned char *>(number.data()), int(number.size()), 0) != 0) {
        qCritical("%s", symbol->errtxt);
        return {};
    }
    const QImage raster(symbol->bitmap, symbol->bitmap_width, symbol->bitmap_height,
                        qsizetype(symbol->bitmap_width) * 3, QImage::Format_RGB888);
    return raster.copy();
}

int fail(const QString &message)
{
    qCritical().noquote() << message;
    return 1;
}
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    if (app.arguments().size() != 3)
        return fail(QStringLiteral("Argumente: calea către examples/invoice.json și directorul de ieșire."));

    ReportDocument source;
    if (const auto error = ReportSerializer::load(app.arguments().at(1), source); !error.isEmpty())
        return fail(error);
    const QString number(kInvoiceNumber);
    ReportEngine::Parameters values{
        {"Number", number}, {"Organization", "Exemplu SRL"}, {"Item", "Produs de probă"},
        {"LineNumber", 1}, {"Unit", "buc."}, {"Quantity", 1}, {"Price", 100},
        {"NetAmount", 100}, {"VatAmount", 20}, {"Total", 120}
    };
    for (const auto keys = ReportEngine::parameterNames(source); const auto &key : keys) {
        if (!values.contains(key))
            values.insert(key, QVariant());
    }
    ReportEngine composer(source);
    for (const auto *name : {"Header", "TableHeader", "Row", "TableTotal", "Footer"}) {
        auto instance = composer.getArea(QString::fromLatin1(name));
        instance.setParameters(values);
        if (const auto error = composer.output(instance); !error.isEmpty())
            return fail(error);
    }
    auto strip = ReportDocument::create(1, source.columns(), 24.0, 10.0);
    strip.root.insert("columns", source.root.value("columns"));
    const QRect position(4, 0, 7, 1);
    if (const auto error = strip.updateImage(0, QString(kBarcodeName), position); !error.isEmpty())
        return fail(error);
    strip.setField(0, 0, "text", number);
    if (const auto error = strip.updateArea({}, {QString(kBarcodeName), 0, 0}, Qt::Vertical);
        !error.isEmpty())
        return fail(error);
    if (const auto error = composer.output(strip, ReportEngine(strip).getArea(QString(kBarcodeName)));
        !error.isEmpty())
        return fail(error);
    const auto document = composer.result();

    const auto barcode = code128(number.toLatin1());
    if (barcode.isNull())
        return fail(QStringLiteral("Nu s-a putut genera Code 128."));

    const QDir output(app.arguments().at(2));
    if (!barcode.save(output.filePath("code128.png")))
        return fail(QStringLiteral("Nu s-a putut scrie imaginea PNG."));

    const QList<ReportBook::Sheet> sheets{{document, {}, {{QString(kBarcodeName), barcode}}, {}}};
    ReportBook book(sheets);
    book.setTitle(QStringLiteral("Pilot Code 128 - factură de probă"));
    if (const auto error = ReportPdf::save(output.filePath("factura-code128.pdf"), book); !error.isEmpty())
        return fail(error);
    if (const auto error = ReportXlsx::saveWorkbook(output.filePath("factura-code128.xlsx"), sheets);
        !error.isEmpty())
        return fail(error);

    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(output.filePath("factura-code128-tipar.pdf"));
    if (const auto error = ReportPrint::print(printer, book); !error.isEmpty())
        return fail(error);
    return 0;
}
