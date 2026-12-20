#include "reportvalidator.h"
#include "reportvalueformatter.h"
#include "reportprint.h"
#include <QPrinter>
#include <QPrintDialog>
#include "reportpdf.h"
#include "reportbook.h"
#include "reportxlsx.h"
#include <QFileDialog>
#include "reportpagination.h"
#include "reportpreviewwidget.h"
#include "reportpagesettings.h"
#include "pagesettingsdialog.h"
#include "reportunits.h"
#include "jsondesigner.h"
#include "reportheaderview.h"
#include "reporttable.h"
#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDockWidget>
#include <QToolBar>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDataStream>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFontComboBox>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSettings>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStyleOptionComboBox>
#include <QStringEncoder>
#include <QTemporaryDir>
#include <QTabWidget>
#include <QTest>
#include <QTimer>
#include <QTimeZone>
#include <QTreeWidget>
#include <QXmlStreamReader>
#include <limits>
#include <QToolButton>
class ReportTest : public QObject {
    Q_OBJECT
    QString reference;
    static void prepareOutput(ReportDocument &doc, ReportPageSettings &settings) {
        doc = ReportDocument::create(9, 2, 10, 20);
        settings.paperSize = "custom";
        settings.landscape = true;
        settings.size = {120, 70};
        settings.margins = {5, 5, 5, 5};
        settings.header.enabled = settings.footer.enabled = true;
        settings.header.left = "Antet [Page]";
        settings.footer.center = "[Page] / [Pages]";
        doc.root.insert("page", settings.toJson());
        doc.setField(1, 0, "backgroundColor", "#DAF0D4");
        doc.setField(1, 0, "text", "Repetat");
        doc.setField(4, 0, "backgroundColor", "#FFEEDD");
        doc.setField(4, 0, "text", "Detaliu");
        const ReportAreaSettings repeat{true, false};
        QVERIFY(doc.updateArea({}, {"Cap", 1, 1}, Qt::Vertical, repeat).isEmpty());
    }
  private slots:
    void initTestCase() {
        reference = QFINDTESTDATA("../examples/invoice.json");
        QVERIFY(!reference.isEmpty());
    }
    void pdfExport() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ReportDocument doc;
        ReportPageSettings settings;
        prepareOutput(doc, settings);
        const auto original = doc.json();
        const ReportRenderer renderer(doc);
        const ReportPagination plan(doc, renderer);
        QCOMPARE(plan.pageCount(), 3);
        const auto path = dir.filePath("raport.pdf");
        const auto error = ReportPdf::save(path, renderer, plan);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QFile pdf(path);
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        const auto data = pdf.readAll();
        pdf.close();
        QVERIFY(data.startsWith("%PDF-"));
        QVERIFY(data.trimmed().endsWith("%%EOF"));
        QCOMPARE(doc.json(), original);
        QVERIFY(!ReportPdf::save(dir.filePath("absent/test.pdf"), renderer, plan).isEmpty());
        settings.header.height = 80;
        doc.root.insert("page", settings.toJson());
        const ReportPagination invalid(doc, renderer);
        QVERIFY(!invalid.error().isEmpty());
        QCOMPARE(ReportPdf::save(path, renderer, invalid), invalid.error());
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        QCOMPARE(pdf.readAll(), data);
    }

    void xlsxExport_data() {
        QTest::addColumn<bool>("multipleSheets");
        QTest::newRow("document") << false;
        QTest::newRow("workbook") << true;
    }

    void xlsxExport() {
        QFETCH(bool, multipleSheets);
        auto doc = ReportDocument::create(3, 28, 7, 25);
        doc.setField(0, 0, "text", QStringLiteral(" =1+1 • Șablon & <text> _x000A_ "));
        doc.setField(0, 0, "backgroundColor", "#BBDDEE");
        doc.setField(0, 0, "textColor", "#112233");
        doc.setField(0, 0, "wrap", true);
        doc.setField(0, 0, "borders", QJsonObject{{"bottom", int(ReportBorder::Double)}});
        QVERIFY(doc.merge(QRect(0, 0, 2, 1)).isEmpty());
        doc.setField(1, 0, "parameter", "Amount");
        doc.setField(1, 2, "parameter", "LargeId");
        doc.setField(1, 3, "parameter", "Flag");
        doc.setField(1, 26, "text", "Val: [Amount]");
        doc.setField(1, 26, "template", true);
        doc.root.insert("locale", "C");
        QVERIFY(doc.updateImage(0, "Logo", QRect(1, 0, 2, 2)).isEmpty());
        QVERIFY(doc.updateImage(1, "Logo", QRect(1, 2, 2, 1)).isEmpty());
        QImage logo(16, 8, QImage::Format_ARGB32);
        logo.fill(QColor::fromRgba(0x80ff0000));
        ReportPageSettings page;
        page.paperSize = QStringLiteral("Letter");
        page.scale = 87.5;
        page.margins = {25.4, 12.7, 25.4, 12.7};
        doc.root.insert("page", page.toJson());
        const auto original = doc.json();
        const ReportEngine::Parameters parameters{
            {"Amount", 37.5}, {"LargeId", 1234567890123456LL}, {"Flag", true}
        };
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("raport.xlsx");
        const ReportBook::Sheet first{doc, {}, {{"Logo", logo}}, parameters};
        auto second = first;
        second.parameters.insert("Amount", 99);
        page.paperSize = QStringLiteral("A5");
        page.landscape = true;
        page.fitToWidth = true;
        page.centerHorizontally = true;
        page.centerVertically = true;
        second.settings = page;
        second.name = QStringLiteral("Anexă & detalii");
        const auto error = multipleSheets ? ReportXlsx::saveWorkbook(path, {first, second})
                                          : ReportXlsx::save(path, doc, parameters, first.fallback,
                                                             first.images);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto archive = file.readAll();
        file.close();
        QDataStream zip(archive);
        zip.setByteOrder(QDataStream::LittleEndian);
        QHash<QByteArray, QByteArray> parts;
        for (;;) {
            quint32 signature;
            zip >> signature;
            if (signature == 0x02014b50)
                break;
            QCOMPARE(signature, quint32(0x04034b50));
            QCOMPARE(zip.skipRawData(14), 14);
            quint32 size, uncompressedSize;
            quint16 nameLength, extraLength;
            zip >> size >> uncompressedSize >> nameLength >> extraLength;
            QCOMPARE(size, uncompressedSize);
            QVERIFY(size < quint32(archive.size()));
            QByteArray name(nameLength, Qt::Uninitialized);
            QByteArray content(size, Qt::Uninitialized);
            QCOMPARE(zip.readRawData(name.data(), name.size()), name.size());
            QCOMPARE(zip.skipRawData(extraLength), extraLength);
            QCOMPARE(zip.readRawData(content.data(), content.size()), content.size());
            parts.insert(name, content);
            if (name.endsWith(".png"))
                continue;
            QXmlStreamReader xml(content);
            while (!xml.atEnd())
                xml.readNext();
            QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
        }
        QCOMPARE(parts.size(), multipleSheets ? 15 : 10);
        if (multipleSheets) {
            const auto workbook = parts.value("xl/workbook.xml");
            QVERIFY(workbook.contains("name=\"Raport 1\" sheetId=\"1\" r:id=\"rId1\""));
            QVERIFY(workbook.contains(QStringLiteral("name=\"Anexă &amp; detalii\" sheetId=\"2\" r:id=\"rId2\"").toUtf8()));
            QVERIFY(parts.value("xl/_rels/workbook.xml.rels").contains("Target=\"worksheets/sheet2.xml\""));
            QVERIFY(parts.value("xl/worksheets/sheet2.xml").contains(">Val: 99</t>"));
            QVERIFY(parts.value("xl/worksheets/_rels/sheet2.xml.rels").contains("../drawings/drawing2.xml"));
            QVERIFY(parts.value("xl/drawings/_rels/drawing2.xml.rels").contains("../media/image2_1.png"));
            QVERIFY(parts.contains("xl/media/image2_1.png"));
        }
        const auto sheet = parts.value("xl/worksheets/sheet1.xml");
        QVERIFY(sheet.contains("showGridLines=\"1\""));
        QVERIFY(sheet.contains("<pageMargins left=\"1\" right=\"1\" top=\"0.5\" bottom=\"0.5\""));
        QVERIFY(sheet.contains("orientation=\"portrait\" usePrinterDefaults=\"0\" paperSize=\"1\" scale=\"88\""));
        if (multipleSheets) {
            const auto appendix = parts.value("xl/worksheets/sheet2.xml");
            QVERIFY(appendix.contains("<pageSetUpPr fitToPage=\"1\""));
            QVERIFY(appendix.contains("horizontalCentered=\"1\" verticalCentered=\"1\""));
            QVERIFY(appendix.contains("orientation=\"landscape\" usePrinterDefaults=\"0\" paperSize=\"11\""));
            QVERIFY(appendix.contains("fitToWidth=\"1\" fitToHeight=\"0\""));

            auto duplicate = second;
            duplicate.name = second.name.toUpper();
            QVERIFY(!ReportXlsx::saveWorkbook(path, {second, duplicate}).isEmpty());
            second.settings->fitToPage = true;
            second.settings->paperSize = QStringLiteral("custom");
            second.settings->size = QSizeF(210, 150);
            QVERIFY(ReportXlsx::saveWorkbook(dir.filePath("custom.xlsx"), {second}).isEmpty());
            QFile custom(dir.filePath("custom.xlsx"));
            QVERIFY(custom.open(QIODevice::ReadOnly));
            const auto customArchive = custom.readAll();
            QVERIFY(customArchive.contains("paperWidth=\"150.000000mm\" paperHeight=\"210.000000mm\""));
            QVERIFY(customArchive.contains("fitToWidth=\"1\" fitToHeight=\"1\""));
        }
        QVERIFY(sheet.contains("ref=\"A1:B1\""));
        QVERIFY(sheet.contains(QStringLiteral(" =1+1 • Șablon &amp; &lt;text&gt; _x005f_x000A_ ").toUtf8()));
        QVERIFY(sheet.contains("<v>37.5</v>"));
        QVERIFY(sheet.contains("t=\"b\"><v>1</v>"));
        QVERIFY(sheet.contains(">1234567890123456</t>"));
        QVERIFY(sheet.contains("r=\"AA2\""));
        QVERIFY(sheet.contains(">Val: 37.5</t>"));
        QVERIFY(!sheet.contains("<f>"));
        QVERIFY(sheet.contains("r:id=\"rId1\""));
        const auto drawing = parts.value("xl/drawings/drawing1.xml");
        QCOMPARE(drawing.count("<xdr:oneCellAnchor>"), 2);
        QCOMPARE(drawing.count("r:embed=\"rId1\""), 2);
        QVERIFY(drawing.contains("<xdr:col>1</xdr:col>"));
        QVERIFY(drawing.contains("<xdr:row>2</xdr:row>"));
        QVERIFY(parts.value("xl/worksheets/_rels/sheet1.xml.rels").contains("../drawings/drawing1.xml"));
        QVERIFY(parts.value("xl/drawings/_rels/drawing1.xml.rels").contains("../media/image1.png"));
        const auto embedded = QImage::fromData(parts.value("xl/media/image1.png"));
        QCOMPARE(embedded.size(), logo.size());
        QCOMPARE(embedded.pixelColor(0, 0), logo.pixelColor(0, 0));
        const auto styles = parts.value("xl/styles.xml");
        QVERIFY(styles.contains("style=\"double\""));
        QVERIFY(styles.contains("wrapText=\"1\""));
        QVERIFY(styles.contains("rgb=\"FF112233\""));
        QVERIFY(styles.contains("rgb=\"FFBBDDEE\""));
        QCOMPARE(doc.json(), original);

        doc.setField(2, 0, "text", QString(32768, u'x'));
        second.document = doc;
        const auto invalid = multipleSheets ? ReportXlsx::saveWorkbook(path, {first, second})
                                            : ReportXlsx::save(path, doc);
        QVERIFY(invalid.contains("A3"));
        if (multipleSheets)
            QVERIFY(invalid.contains("2:"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), archive);
    }

    void alignedTextOverflow() {
        auto doc = ReportDocument::create(4, 7, 10, 10);
        for (int row = 0; row < 4; ++row) {
            doc.setField(row, 3, "text", QString(24, u'W'));
            doc.setField(row, 3, "hAlign", row == 0 ? "right" : "center");
        }
        doc.setField(2, 2, "backgroundColor", "#FFFFFF");
        doc.setField(2, 4, "borders", QJsonObject{{"right", int(ReportBorder::Thin)}});
        doc.setField(3, 3, "wrap", true);
        QImage image(700, 400, QImage::Format_RGB32);
        image.setDotsPerMeterX(10000);
        image.setDotsPerMeterY(10000);
        QPainter painter(&image);
        ReportRenderer(doc).paint(painter);
        painter.end();
        const auto ink = [&image](int row, int col) {
            for (int y = row * 100 + 5; y < (row + 1) * 100 - 5; ++y)
                for (int x = col * 100 + 5; x < (col + 1) * 100 - 5; ++x)
                    if (image.pixelColor(x, y).lightness() < 128)
                        return true;
            return false;
        };
        QVERIFY(ink(0, 2));
        QVERIFY(!ink(0, 4));
        QVERIFY(ink(1, 2));
        QVERIFY(ink(1, 4));
        QVERIFY(!ink(2, 2));
        QVERIFY(ink(2, 4));
        QVERIFY(!ink(2, 5));
        QVERIFY(!ink(3, 2));
        QVERIFY(!ink(3, 4));
    }

    void printPages() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        ReportDocument doc;
        ReportPageSettings settings;
        prepareOutput(doc, settings);
        const auto original = doc.json();
        const ReportRenderer renderer(doc);
        const ReportPagination plan(doc, renderer);
        QCOMPARE(plan.pageCount(), 3);
        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setResolution(600);
        const auto path = dir.filePath("test.pdf");
        printer.setOutputFileName(path);
        const auto error = ReportPrint::configure(printer, plan);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(printer.pageLayout().orientation(), QPageLayout::Landscape);
        const auto verify = [&printer, &plan, &renderer, &path](int expected, int current = 0) {
            const auto result = ReportPrint::print(printer, renderer, plan, current);
            QVERIFY2(result.isEmpty(), qPrintable(result));
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadOnly));
            const auto data = file.readAll();
            QVERIFY(data.startsWith("%PDF-"));
            QVERIFY(data.trimmed().endsWith("%%EOF"));
            QCOMPARE(data.count("/Type /Page\n"), expected);
        };
        verify(3);
        printer.setPrintRange(QPrinter::CurrentPage);
        verify(1, 2);
        QVERIFY(!ReportPrint::print(printer, renderer, plan, 4).isEmpty());
        printer.setPrintRange(QPrinter::PageRange);
        printer.setFromTo(2, 3);
        printer.setPageOrder(QPrinter::LastPageFirst);
        verify(2);
        QPageRanges separated;
        separated.addPage(1);
        separated.addPage(3);
        printer.setPageRanges(separated);
        verify(2);
        printer.setFromTo(1, 4);
        QVERIFY(!ReportPrint::print(printer, renderer, plan).isEmpty());
        printer.setPrintRange(QPrinter::AllPages);
        printer.setPageSize(QPageSize(QPageSize::A4));
        QVERIFY(!ReportPrint::print(printer, renderer, plan).isEmpty());
        QCOMPARE(doc.json(), original);
    }

    void embeddedPreview() {
        const auto document = ReportDocument::create(4, 2, 100, 20);
        ReportPageSettings portrait;
        auto landscape = portrait;
        landscape.landscape = true;
        QWidget host;
        ReportPreviewWidget preview(&host);
        QCOMPARE(preview.pageCount(), 0);
        preview.setBook(ReportBook({{document, portrait}, {document, landscape}}));
        const int count = preview.pageCount();
        QVERIFY(count > 2);
        QCOMPARE(preview.pageIndex(), 0);
        QCOMPARE(preview.documentSize(), portrait.orientedSize());
        preview.setZoom(15);
        preview.setPageIndex(count);
        QCOMPARE(preview.pageIndex(), count - 1);
        QCOMPARE(preview.documentSize(), landscape.orientedSize());
        preview.setPageIndex(-1);
        QCOMPARE(preview.pageIndex(), 0);
        preview.setPageIndex(count - 1);
        preview.setBook(ReportBook({{document, portrait}}));
        QCOMPARE(preview.pageIndex(), 0);
        QCOMPARE(preview.documentSize(), portrait.orientedSize());
        QCOMPARE(preview.zoom(), 15);
        preview.setBook(ReportBook(QList<ReportBook::Sheet>{}));
        QCOMPARE(preview.pageCount(), 0);
        QCOMPARE(preview.pageIndex(), 0);
        QCOMPARE(preview.documentSize(), QSizeF(0, 0));
    }

    void hostOutputMetadata() {
        const auto document = ReportDocument::create(1, 1, 10, 20);
        ReportBook book({{document}});
        const auto title = QStringLiteral("Factură fiscală");
        const auto creator = QStringLiteral("Aplicație gazdă");
        book.setTitle(title);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto pdfPath = dir.filePath("export.pdf");
        const auto previousName = QCoreApplication::applicationName();
        QCoreApplication::setApplicationName(creator);
        const auto error = ReportPdf::save(pdfPath, book);
        QCoreApplication::setApplicationName(previousName);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QFile pdf(pdfPath);
        QVERIFY(pdf.open(QIODevice::ReadOnly));
        const auto data = pdf.readAll();
        const auto pdfString = [](const QString &value) -> QByteArray {
            QStringEncoder encode(QStringConverter::Utf16BE, QStringConverter::Flag::WriteBom);
            return encode(value);
        };
        QVERIFY(data.contains("/Title (" + pdfString(title) + ')'));
        QVERIFY(data.contains("/Creator (" + pdfString(creator) + ')'));

        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(dir.filePath("tipar.pdf"));
        printer.setDocName(QStringLiteral("Titlu din aplicație"));
        const auto printError = ReportPrint::print(printer, book);
        QVERIFY2(printError.isEmpty(), qPrintable(printError));
        QCOMPARE(printer.docName(), title);

        book.setTitle({});
        const auto customName = QStringLiteral("Alt titlu");
        printer.setDocName(customName);
        QVERIFY(ReportPrint::print(printer, book).isEmpty());
        QCOMPARE(printer.docName(), customName);
    }

    void mixedOrientationsKeepWholePages() {
        // Pagina portret are text până jos, sub înălțimea unei pagini peisaj.
        auto portrait = ReportDocument::create(27, 1, 10, 100);
        for (int row = 0; row < 27; ++row)
            portrait.setField(row, 0, "text", QStringLiteral("Rând"));
        auto landscape = ReportDocument::create(1, 1, 10, 250);
        landscape.setField(0, 0, "text", "Peisaj");
        ReportPageSettings tall;
        ReportPageSettings wide;
        wide.landscape = true;
        wide.size = ReportPageSettings::standardSize(wide.paperSize, true);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto textCount = [](const QString &path) {
            QFile pdf(path);
            if (!pdf.open(QIODevice::ReadOnly))
                return qsizetype(-1);
            const auto data = pdf.readAll();
            qsizetype count = 0;
            for (qsizetype at = data.indexOf("stream\n"); at >= 0; at = data.indexOf("stream\n", at + 1)) {
                const auto start = at + 7;
                const auto end = data.indexOf("endstream", start);
                if (end < 0 || data.at(at - 1) == 'd')
                    continue;
                // qUncompress cere în față dimensiunea estimată, pe patru octeți.
                const auto content = qUncompress(QByteArray("\0\x10\0\0", 4) + data.mid(start, end - start));
                count += content.count(" Tj");
            }
            return count;
        };
        const ReportBook::Sheet tallSheet{portrait, tall, {}, {}};
        const ReportBook::Sheet wideSheet{landscape, wide, {}, {}};
        QList<qsizetype> counts;
        for (const auto &sheets : {QList{tallSheet, wideSheet}, QList{wideSheet, tallSheet}}) {
            const ReportBook book(sheets);
            QVERIFY2(book.error().isEmpty(), qPrintable(book.error()));
            QCOMPARE(book.pageCount(), 2);
            const auto path = dir.filePath("ordine.pdf");
            QVERIFY(ReportPdf::save(path, book).isEmpty());
            counts.append(textCount(path));

            QPrinter printer(QPrinter::HighResolution);
            printer.setOutputFormat(QPrinter::PdfFormat);
            const auto printPath = dir.filePath("ordine_tipar.pdf");
            printer.setOutputFileName(printPath);
            const auto error = ReportPrint::print(printer, book);
            QVERIFY2(error.isEmpty(), qPrintable(error));
            counts.append(textCount(printPath));
        }
        // Ordinea foilor nu are voie să schimbe conținutul.
        QVERIFY(counts.at(0) >= 28);
        QCOMPARE(counts.at(2), counts.at(0));
        QCOMPARE(counts.at(3), counts.at(1));
    }

    void lineBreaksSeparateWords() {
        auto document = ReportDocument::create(1, 1, 0, 30);
        document.setField(0, 0, "wrap", true);
        document.setField(0, 0, "text", "determinat\nconform");
        const auto two = ReportRenderer(document).sizeMm().height();
        document.setField(0, 0, "text", "determinat conform\nsituațiilor financiare");
        const auto four = ReportRenderer(document).sizeMm().height();
        document.setField(0, 0, "text", "determinat\nconform\nsituațiilor\nfinanciare");
        QCOMPARE(four, ReportRenderer(document).sizeMm().height());
        QVERIFY(two < four);
    }

    void bookWithMixedOrientations() {
        auto portrait = ReportDocument::create(4, 2, 100, 20);
        auto landscape = ReportDocument::create(1, 2, 10, 20);
        portrait.setField(0, 0, "text", "Portret");
        landscape.setField(0, 0, "text", "Peisaj");
        const auto portraitBefore = portrait.json();
        const auto landscapeBefore = landscape.json();

        ReportPageSettings first;
        first.footer.enabled = true;
        first.footer.center = "[Page]/[Pages]";
        auto second = first;
        second.landscape = true;
        second.size = ReportPageSettings::standardSize(second.paperSize, second.landscape);
        second.footer.center = "[Sheet]: [Page]/[Pages]";
        const ReportBook book(QList<ReportBook::Sheet>{
            {portrait, first, {}, {}},
            {landscape, second, {}, {{"Sheet", "Peisaj"}}}
        });
        QVERIFY2(book.error().isEmpty(), qPrintable(book.error()));
        QCOMPARE(book.pageCount(), 3);
        QCOMPARE(book.paperSize(0), first.size);
        QCOMPARE(book.paperSize(1), first.size);
        QCOMPARE(book.paperSize(2), second.size);
        QCOMPARE(book.page(0).footer.center, "1/3");
        QCOMPARE(book.page(1).footer.center, "2/3");
        QCOMPARE(book.page(2).footer.center, "Peisaj: 3/3");
        QCOMPARE(book.page(2).fragments.first().cells.top(), 0);
        QCOMPARE(book.page(3).number, 0);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto pdfPath = dir.filePath("raport.pdf");
        const auto checkPaper = [](const QString &path, const QList<QPair<int, int>> &expected) {
            QFile pdf(path);
            QVERIFY(pdf.open(QIODevice::ReadOnly));
            const auto data = pdf.readAll();
            QList<QPair<int, int>> found;
            const QRegularExpression paper(
                QStringLiteral(R"(/MediaBox \[0 0 (\d+)(?:\.\d+)? (\d+)(?:\.\d+)?\])"));
            for (const auto &match : paper.globalMatch(QString::fromLatin1(data)))
                found.append({match.captured(1).toInt(), match.captured(2).toInt()});
            QCOMPARE(found, expected);
        };
        QVERIFY(ReportPdf::save(pdfPath, book).isEmpty());
        checkPaper(pdfPath, {{595, 842}, {595, 842}, {842, 595}});

        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        const auto printPath = dir.filePath("tipar.pdf");
        printer.setOutputFileName(printPath);
        printer.setPrintRange(QPrinter::PageRange);
        QPageRanges selection;
        selection.addPage(1);
        selection.addPage(3);
        printer.setPageRanges(selection);
        printer.setPageOrder(QPrinter::LastPageFirst);
        const auto printError = ReportPrint::print(printer, book);
        QVERIFY2(printError.isEmpty(), qPrintable(printError));
        checkPaper(printPath, {{842, 595}, {595, 842}});

        QWidget host;
        bool visited = false;
        const auto xlsxPath = dir.filePath("copie.xlsx");
        QTimer::singleShot(0, &host, [&visited, first, second, xlsxPath] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(3000, dialog, &QDialog::reject);
            auto *canvas = dialog->findChild<ReportPreviewWidget *>();
            auto *number = dialog->findChild<QSpinBox *>("pageNumber");
            QVERIFY(canvas && number);
            QCOMPARE(number->maximum(), 3);
            QCOMPARE(canvas->documentSize(), first.size);
            number->setValue(3);
            QCOMPARE(canvas->documentSize(), second.size);
            auto *footerHeight = dialog->findChild<QDoubleSpinBox *>("footerHeight");
            QVERIFY(footerHeight && footerHeight->isVisible());
            auto *exportExcel = dialog->findChild<QPushButton *>("exportXlsx");
            QVERIFY(exportExcel && exportExcel->isVisible() && exportExcel->isEnabled());
            auto *layout = dialog->findChild<QPushButton *>("editPageLayout");
            QVERIFY(layout && layout->isVisible() && layout->isEnabled());
            auto *editCopy = dialog->findChild<QPushButton *>("editPrintCopy");
            QVERIFY(editCopy && editCopy->isVisible() && editCopy->isEnabled());
            QTimer::singleShot(0, dialog, [] {
                auto *editor = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(editor);
                QTimer::singleShot(1500, editor, &QDialog::reject);
                auto *grid = editor->findChild<ReportTableView *>("printCopyTable");
                QVERIFY(grid);
                const auto index = grid->table.index(0, 0);
                QCOMPARE(index.data().toString(), QStringLiteral("Peisaj"));
                grid->setCurrentIndex(index);
                QTest::keyClick(grid, Qt::Key_F2);
                auto *text = grid->findChild<QPlainTextEdit *>();
                QVERIFY(text && text->isVisible());
                text->setPlainText(QStringLiteral("Corectat"));
                editor->findChild<QPushButton *>("apply")->click();
            });
            editCopy->click();
            QCOMPARE(number->value(), 3);
            footerHeight->setValue(18);
            QCOMPARE(number->value(), 3);
            number->setValue(1);
            QCOMPARE(canvas->documentSize(), first.size);
            QCOMPARE(footerHeight->value(), first.footer.height);
            QTimer::singleShot(0, dialog, [xlsxPath] {
                auto *chooser = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
                QVERIFY(chooser);
                QTimer::singleShot(1500, chooser, &QDialog::reject);
                chooser->selectFile(xlsxPath);
                static_cast<QDialog *>(chooser)->accept();
            });
            exportExcel->click();
            visited = true;
            dialog->accept();
        });
        const auto changed = ReportPreviewWidget::showPages(&host, book);
        QVERIFY(visited);
        QCOMPARE(changed.size(), 1);
        auto expectedSettings = second;
        expectedSettings.footer.height = 18;
        QVERIFY(changed.value(1) == expectedSettings);
        QCOMPARE(book.sourceSheets().at(1).document.json(), landscapeBefore);
        QFile xlsx(xlsxPath);
        QVERIFY(xlsx.open(QIODevice::ReadOnly));
        const auto archive = xlsx.readAll();
        QVERIFY(archive.contains(">Portret</t>"));
        QVERIFY(archive.contains(">Corectat</t>"));
        QVERIFY(!archive.contains(">Peisaj</t>"));
        QCOMPARE(portrait.json(), portraitBefore);
        QCOMPARE(landscape.json(), landscapeBefore);

        const ReportBook invalid(QList<ReportBook::Sheet>{{portrait, first, {}, {}}, {}});
        QCOMPARE(invalid.pageCount(), 0);
        QVERIFY(!invalid.error().isEmpty());
        QVERIFY(!ReportPdf::save(pdfPath, invalid).isEmpty());
        checkPaper(pdfPath, {{595, 842}, {595, 842}, {842, 595}});
    }

    void recoverInvalidPreviewSheets() {
        auto document = ReportDocument::create(2, 1, 20, 20);
        const ReportAreaSettings keepTogether{false, true};
        QVERIFY(document.updateArea({}, {"Bloc", 0, 1}, Qt::Vertical, keepTogether).isEmpty());
        ReportPageSettings valid;
        valid.paperSize = "custom";
        valid.size = {60, 80};
        valid.margins = {5, 5, 5, 5};
        valid.footer.enabled = true;
        valid.footer.center = "[Date] [Time]";
        valid.footer.height = 10;
        auto second = valid;
        second.footer.height = 40;
        auto third = valid;
        third.footer.height = 45;
        const QDateTime timestamp(QDate(2001, 2, 3), QTime(4, 5));
        const ReportBook book({{document, valid}, {document, second}, {document, third}},
                              timestamp);
        const ReportBook repaired({{document, valid}, {document, valid}, {document, valid}},
                                  timestamp);
        QCOMPARE(book.errorSheetIndex(), 1);
        QCOMPARE(repaired.errorSheetIndex(), -1);
        QCOMPARE(repaired.pageCount(), 3);

        QWidget host;
        QTimer::singleShot(0, &host, [&repaired] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(3000, dialog, &QDialog::reject);
            auto *canvas = dialog->findChild<ReportPreviewWidget *>();
            auto *number = dialog->findChild<QSpinBox *>("pageNumber");
            auto *footer = dialog->findChild<QDoubleSpinBox *>("footerHeight");
            auto *error = dialog->findChild<QLabel *>("pageError");
            auto *print = dialog->findChild<QPushButton *>("printReport");
            QVERIFY(canvas && number && footer && error && print);
            QCOMPARE(canvas->pageCount(), 0);
            QVERIFY(error->isVisible());
            QVERIFY(!number->isEnabled() && !print->isEnabled());
            QVERIFY(footer->isVisible());
            QCOMPARE(footer->value(), 40.0);

            footer->setValue(10);
            QCOMPARE(canvas->pageCount(), 0);
            QCOMPARE(footer->value(), 45.0);
            footer->setValue(10);
            QCOMPARE(canvas->pageCount(), 3);
            QCOMPARE(number->value(), 3);
            QVERIFY(!error->isVisible());
            QVERIFY(number->isEnabled() && print->isEnabled());

            const auto actual = canvas->viewport()->grab().toImage();
            canvas->setBook(repaired);
            canvas->setPageIndex(2);
            QCOMPARE(actual, canvas->viewport()->grab().toImage());
            dialog->accept();
        });
        const auto changes = ReportPreviewWidget::showPages(&host, book);
        QCOMPARE(changes.keys(), (QList<int>{1, 2}));
        QVERIFY(changes.value(1) == valid);
        QVERIFY(changes.value(2) == valid);
    }

    void settingsHandlerReplacesPreviewBook() {
        const auto narrow = ReportDocument::create(2, 1, 20, 20);
        const auto wide = ReportDocument::create(2, 2, 20, 20);
        ReportPageSettings portrait;
        ReportPageSettings landscape;
        landscape.landscape = true;
        landscape.size = landscape.orientedSize();
        const ReportBook book({{narrow, portrait}, {narrow, portrait}});
        const ReportBook replacement({{wide, landscape}, {wide, landscape}});
        QList<int> calls;
        const auto handler = [&](int sheet, const ReportPageSettings &settings)
            -> std::optional<ReportBook> {
            calls.append(sheet);
            if (!settings.landscape)
                return std::nullopt;
            return replacement;
        };
        const auto show = [&](int orientation, double left) {
            QWidget host;
            QTimer::singleShot(0, &host, [&] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QTimer::singleShot(3000, dialog, &QDialog::reject);
                auto *canvas = dialog->findChild<ReportPreviewWidget *>();
                QVERIFY(canvas);
                dialog->findChild<QSpinBox *>("pageNumber")->setValue(2);
                QTimer::singleShot(0, dialog, [orientation, left] {
                    auto *page = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                    QVERIFY(page);
                    QTimer::singleShot(2000, page, &QDialog::reject);
                    page->findChild<QComboBox *>("orientation")->setCurrentIndex(orientation);
                    page->findChild<QDoubleSpinBox *>("left")->setValue(left);
                    page->findChild<QDialogButtonBox *>("buttons")
                        ->button(QDialogButtonBox::Ok)->click();
                });
                dialog->findChild<QPushButton *>("editPageLayout")->click();
                // Registrul nou are toate foile pe peisaj, iar pagina afișată se păstrează.
                QCOMPARE(canvas->pageCount(), 2);
                QCOMPARE(canvas->pageIndex(), 1);
                QCOMPARE(canvas->documentSize(),
                         orientation == 1 ? QSizeF(297, 210) : QSizeF(210, 297));
                dialog->accept();
            });
            return ReportPreviewWidget::showPages(&host, book, {}, handler);
        };
        QVERIFY(show(1, 15).isEmpty());
        QCOMPARE(calls, QList<int>{1});
        // Fără registru nou, setările rămân ale foii și se întorc gazdei.
        const auto changes = show(0, 20);
        QCOMPARE(changes.keys(), QList<int>{1});
        QCOMPARE(changes.value(1).margins.left(), 20.0);
        QCOMPARE(calls, (QList<int>{1, 1}));
    }

    void hostExtendsPdfMenu() {
        const auto doc = ReportDocument::create(2, 1, 20, 20);
        const ReportBook book({{doc, ReportPageSettings()}, {doc, ReportPageSettings()}});
        QByteArray pdf;
        const auto extendMenu = [&pdf](QMenu &menu, const std::function<ReportBook()> &source) {
            auto *action = menu.addAction("Gazdă");
            action->setObjectName("hostPdf");
            connect(action, &QAction::triggered, &menu, [&pdf, source] {
                QBuffer buffer(&pdf);
                QVERIFY(buffer.open(QIODevice::WriteOnly));
                const auto current = source();
                QCOMPARE(current.pageCount(), 2);
                QVERIFY(ReportPdf::write(buffer, current).isEmpty());
            });
        };
        const auto show = [&book](const ReportPdfMenuHandler &handler, auto verify) {
            QWidget host;
            bool verified = false;
            QTimer::singleShot(0, &host, [&verified, verify] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QTimer::singleShot(0, dialog, &QDialog::reject);
                auto *button = dialog->findChild<QPushButton *>("exportPdf");
                QVERIFY(button);
                verify(button);
                verified = true;
            });
            ReportPreviewWidget::showPages(&host, book, {}, {}, handler);
            QVERIFY(verified);
        };
        show(extendMenu, [](QPushButton *button) {
            QVERIFY(button->isEnabled() && button->menu());
            const auto actions = button->menu()->actions();
            QCOMPARE(actions.size(), 2);
            QCOMPARE(actions.at(0)->objectName(), QString("exportPlainPdf"));
            QCOMPARE(actions.at(1)->objectName(), QString("hostPdf"));
            actions.at(1)->trigger();
        });
        QVERIFY(pdf.startsWith("%PDF-"));
        // Fără gazdă, butonul exportă direct, ca înainte.
        show({}, [](QPushButton *button) { QVERIFY(!button->menu()); });
    }

    void renderPage() {
        auto doc = ReportDocument::create(9, 2, 10, 20);
        ReportPageSettings settings;
        settings.paperSize = "custom";
        settings.size = {60, 70};
        settings.margins = {5, 5, 5, 5};
        settings.header.enabled = settings.footer.enabled = true;
        settings.header.left = "[Page]";
        doc.root.insert("page", settings.toJson());
        doc.setField(1, 0, "backgroundColor", "#DAF0D4");
        doc.setField(4, 0, "backgroundColor", "#FFEEDD");
        const ReportAreaSettings repeat{true, false};
        QVERIFY(doc.updateArea({}, {"Cap", 1, 1}, Qt::Vertical, repeat).isEmpty());
        const ReportRenderer renderer(doc);
        const ReportPagination plan(doc, renderer);
        QCOMPARE(plan.pageCount(), 3);
        QImage image(600, 700, QImage::Format_RGB32);
        image.setDotsPerMeterX(10000);
        image.setDotsPerMeterY(10000);
        image.fill(Qt::red);
        QPainter painter(&image);
        renderer.paintPage(painter, plan, 1);
        painter.end();
        QCOMPARE(image.pixelColor(20, 200), QColor(Qt::white));
        QCOMPARE(image.pixelColor(100, 200), QColor(0xDAF0D4));
        QCOMPARE(image.pixelColor(100, 300), QColor(0xFFEEDD));
        for (int top : {50, 550}) {
            bool ink = false;
            for (int y = top; y < top + 100; ++y)
                for (int x = 50; x < 550; ++x)
                    ink |= image.pixelColor(x, y).red() < 100;
            QVERIFY(ink);
        }
    }

    void pagedPreview() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto *view = window.findChild<ReportTableView *>("view");
        ReportPageSettings settings;
        settings.header.enabled = settings.footer.enabled = true;
        settings.header.left = "JSONDesigner";
        view->setPageSettings(settings);
        const auto original = view->table.doc.json();
        const auto history = view->history.index();
        auto *print = window.findChild<QAction *>("printReport");
        QVERIFY(print && print->isEnabled() && !print->icon().isNull());
        QCOMPARE(print->shortcut(), QKeySequence(QKeySequence::Print));
        auto *pdf = window.findChild<QAction *>("exportPdf");
        QVERIFY(pdf && pdf->isEnabled() && !pdf->icon().isNull());
        auto *action = window.findChild<QAction *>("previewPages");
        QVERIFY(action && !action->icon().isNull());
        QCOMPARE(action->shortcut(), QKeySequence(Qt::Key_F8));
        int visits = 0;
        const auto reportTitle = QStringLiteral("Factură fiscală");
        const auto verify = [&visits, reportTitle] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(3000, dialog, &QDialog::reject);
            auto *canvas = dialog->findChild<ReportPreviewWidget *>();
            QVERIFY(canvas);
            QCOMPARE(canvas->documentSize(), QSizeF(210, 297));
            auto *number = dialog->findChild<QSpinBox *>("pageNumber");
            auto *height = dialog->findChild<QDoubleSpinBox *>("headerHeight");
            QVERIFY(number && height && height->isVisible());
            auto *exportButton = dialog->findChild<QPushButton *>("exportPdf");
            QVERIFY(exportButton && exportButton->isVisible());
            auto *printButton = dialog->findChild<QPushButton *>("printReport");
            QVERIFY(printButton && printButton->isVisible());
            height->setValue(300);
            QVERIFY(!printButton->isEnabled());
            QVERIFY(!exportButton->isEnabled());
            QVERIFY(dialog->findChild<QLabel *>("pageError")->isVisible());
            QVERIFY(!number->isEnabled());
            height->setValue(10);
            QVERIFY(number->isEnabled());
            if (!visits) {
                height->setValue(200);
                QVERIFY(number->maximum() > 1);
                dialog->findChild<QToolButton *>("nextPage")->click();
                QCOMPARE(number->value(), 2);
                QTest::keyClick(dialog, Qt::Key_PageUp);
                QCOMPARE(number->value(), 1);
            }
            QVERIFY(printButton->isEnabled());
            QCOMPARE(printButton->shortcut(), QKeySequence(QKeySequence::Print));
#ifdef Q_OS_LINUX
            bool opened = false;
            QObject scope;
            QTimer::singleShot(100, &scope, [&opened, number, &visits, reportTitle] {
                auto *chooser = qobject_cast<QPrintDialog *>(QApplication::activeModalWidget());
                QVERIFY(chooser);
                chooser->reject();
                QCOMPARE(chooser->maxPage(), number->maximum());
                QVERIFY(chooser->testOption(QAbstractPrintDialog::PrintCurrentPage));
                if (visits == 2)
                    QCOMPARE(chooser->printer()->docName(), reportTitle);
                opened = true;
            });
            printButton->click();
            QVERIFY(opened);
#endif
            QVERIFY(exportButton->isEnabled());
            QTemporaryDir output;
            QVERIFY(output.isValid());
            const auto path = output.filePath("previzualizare.pdf");
            QTimer::singleShot(100, dialog, [path] {
                auto *chooser = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
                QVERIFY(chooser);
                QTimer::singleShot(1500, chooser, &QDialog::reject);
                auto *name = chooser->findChild<QLineEdit *>("fileNameEdit");
                QVERIFY(name);
                name->setText(path);
                QCOMPARE(chooser->selectedFiles(), QStringList{path});
                static_cast<QDialog *>(chooser)->accept();
            });
            exportButton->click();
            QFile pdfFile(path);
            QVERIFY(pdfFile.open(QIODevice::ReadOnly));
            const auto data = pdfFile.readAll();
            QCOMPARE(data.count("/Type /Page\n"), number->maximum());
            if (visits == 2) {
                QStringEncoder encode(QStringConverter::Utf16BE, QStringConverter::Flag::WriteBom);
                QVERIFY(data.contains("/Title (" + encode(reportTitle) + ')'));
                height->setValue(15);
            }
            ++visits;
            dialog->accept();
        };
        QTimer::singleShot(150, &window, verify);
        QTest::keyClick(&window, Qt::Key_F8);
        QCOMPARE(visits, 1);
        QTimer::singleShot(0, &window, [verify, &visits] {
            auto *generator = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(generator);
            QTimer::singleShot(4000, generator, &QDialog::reject);
            QTRY_VERIFY(generator->isActiveWindow());
            auto *result = generator->findChild<ReportTableView *>("result");
            const auto before = result->table.doc.json();
            QTimer::singleShot(250, generator, verify);
            QTest::keyClick(generator, Qt::Key_F8);
            QTRY_COMPARE_WITH_TIMEOUT(visits, 2, 1500);
            QCOMPARE(result->table.doc.json(), before);
            generator->accept();
        });
        window.findChild<QAction *>("generateReport")->trigger();
        QCOMPARE(visits, 2);

        auto document = view->table.doc;
        document.root.insert("page", QJsonObject{{"paperSize", "A5"}});
        const auto standaloneOriginal = document.json();
        QWidget host;
        QTimer::singleShot(0, &host, verify);
        const auto changed = ReportPreviewWidget::showPages(
            &host, document, settings, {}, {}, QFont(), {}, reportTitle);
        QCOMPARE(visits, 3);
        QVERIFY(changed);
        QCOMPARE(changed->header.height, 15.0);
        QCOMPARE(document.json(), standaloneOriginal);

        QCOMPARE(view->table.doc.json(), original);
        QCOMPARE(view->history.index(), history);
    }

    void pageLayoutFromDocumentView() {
        JSONDesigner window;
        window.open(reference);
        auto *view = window.findChild<ReportTableView *>("view");
        QVERIFY(view);
        const auto original = view->table.doc.json();
        const int history = view->history.index();
        auto *action = window.findChild<QAction *>("viewDocument");
        QVERIFY(action);
        bool verified = false;
        QTimer::singleShot(0, &window, [&verified] {
            auto *documentView = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(documentView);
            QTimer::singleShot(3000, documentView, &QDialog::reject);
            auto *edit = documentView->findChild<QPushButton *>("editPageLayout");
            QVERIFY(edit && edit->isVisible());
            QVERIFY(!documentView->findChild<QSpinBox *>("pageNumber")->isVisible());
            QTimer::singleShot(0, documentView, [documentView, &verified] {
                auto *layout = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(layout && layout != documentView);
                QTimer::singleShot(2000, layout, &QDialog::reject);
                auto *header = layout->findChild<QWidget *>("headerTab");
                auto *footer = layout->findChild<QWidget *>("footerTab");
                QVERIFY(header && footer);
                header->findChild<QCheckBox *>("enabledBox")->setChecked(true);
                header->findChild<QLineEdit *>("leftText")->setText("Antet temporar");
                footer->findChild<QCheckBox *>("enabledBox")->setChecked(true);
                layout->findChild<QCheckBox *>("centerHorizontally")->setChecked(true);
                layout->findChild<QCheckBox *>("centerVertically")->setChecked(true);
                QTimer::singleShot(0, documentView, [documentView, &verified] {
                    auto *pages = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                    QVERIFY(pages && pages != documentView);
                    QTimer::singleShot(1500, pages, &QDialog::reject);
                    QVERIFY(pages->findChild<QSpinBox *>("pageNumber")->isVisible());
                    QVERIFY(pages->findChild<QDoubleSpinBox *>("headerHeight")->isVisible());
                    QVERIFY(pages->findChild<QDoubleSpinBox *>("footerHeight")->isVisible());
                    QVERIFY(pages->findChild<QPushButton *>("exportPdf")->isEnabled());
                    QTimer::singleShot(0, pages, [pages, &verified] {
                        auto *reopened = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                        QVERIFY(reopened && reopened != pages);
                        QTimer::singleShot(1000, reopened, &QDialog::reject);
                        auto *headerTab = reopened->findChild<QWidget *>("headerTab");
                        QVERIFY(headerTab);
                        QCOMPARE(headerTab->findChild<QLineEdit *>("leftText")->text(),
                                 QStringLiteral("Antet temporar"));
                        QVERIFY(reopened->findChild<QCheckBox *>("centerHorizontally")->isChecked());
                        QVERIFY(reopened->findChild<QCheckBox *>("centerVertically")->isChecked());
                        verified = true;
                        reopened->reject();
                    });
                    pages->findChild<QPushButton *>("editPageLayout")->click();
                    pages->accept();
                });
                auto *apply = layout->findChild<QDialogButtonBox *>("buttons")->button(QDialogButtonBox::Ok);
                QVERIFY(apply->isEnabled());
                apply->click();
            });
            edit->click();
            documentView->accept();
        });
        action->trigger();
        QVERIFY(verified);
        QCOMPARE(view->table.doc.json(), original);
        QCOMPARE(view->history.index(), history);
    }

    void previewPermissions() {
        const auto document = ReportDocument::create(2, 2, 10, 20);
        const auto verifyButton = [](QDialog *dialog, const char *name, bool allowed) {
            const auto *button = dialog->findChild<QPushButton *>(name);
            QVERIFY(button);
            QCOMPARE(button->isVisible(), allowed);
            QCOMPARE(button->isEnabled(), allowed);
        };
        const auto verify = [verifyButton](QDialog *dialog, ReportPreviewPermissions permissions) {
            verifyButton(dialog, "editPrintCopy", permissions.editPrintCopy);
            verifyButton(dialog, "exportPdf", permissions.exportPdf);
            verifyButton(dialog, "exportXlsx", permissions.exportXlsx);
            verifyButton(dialog, "printReport", true);
        };
        QWidget host;
        for (const auto permissions : {ReportPreviewPermissions{true, false, false},
                                       ReportPreviewPermissions{false, true, false},
                                       ReportPreviewPermissions{false, false, true}}) {
            bool visited = false;
            QTimer::singleShot(0, &host, [verify, permissions, &visited] {
                auto *preview = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(preview);
                QTimer::singleShot(2000, preview, &QDialog::reject);
                verify(preview, permissions);
                visited = true;
                preview->accept();
            });
            ReportPreviewWidget::showDocument(&host, document, {}, {}, QFont(), permissions);
            QVERIFY(visited);
        }

        const ReportPreviewPermissions denied{false, false, false};
        ReportPageSettings savedSettings;
        savedSettings.centerVertically = true;
        bool visitedPages = false;
        QTimer::singleShot(0, &host, [verify, denied, &visitedPages] {
            auto *preview = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(preview);
            QTimer::singleShot(2500, preview, &QDialog::reject);
            verify(preview, denied);
            QTimer::singleShot(0, preview, [preview, verify, denied, &visitedPages] {
                auto *layout = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(layout && layout != preview);
                QTimer::singleShot(1500, layout, &QDialog::reject);
                QVERIFY(layout->findChild<QCheckBox *>("centerVertically")->isChecked());
                layout->findChild<QCheckBox *>("centerHorizontally")->setChecked(true);
                QTimer::singleShot(0, preview, [preview, verify, denied, &visitedPages] {
                    auto *pages = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                    QVERIFY(pages && pages != preview);
                    QTimer::singleShot(1000, pages, &QDialog::reject);
                    QVERIFY(pages->findChild<QSpinBox *>("pageNumber")->isVisible());
                    verify(pages, denied);
                    visitedPages = true;
                    pages->accept();
                });
                layout->findChild<QDialogButtonBox *>("buttons")->button(QDialogButtonBox::Ok)->click();
            });
            preview->findChild<QPushButton *>("editPageLayout")->click();
            preview->accept();
        });
        const auto changes = ReportPreviewWidget::showDocument(
            &host, document, {}, {}, QFont(), denied, {}, savedSettings);
        QVERIFY(visitedPages);
        QVERIFY(changes);
        QVERIFY(changes->centerHorizontally);
        QVERIFY(changes->centerVertically);
    }

    void paginationRows() {
        auto doc = ReportDocument::create(9, 2, 10, 20);
        ReportPageSettings settings;
        settings.paperSize = "custom";
        settings.size = {60, 70};
        settings.margins = {5, 5, 5, 5};
        settings.header.enabled = true;
        settings.header.left = "[Organization]";
        settings.header.right = "[Date] [Time]";
        settings.footer.enabled = true;
        doc.root.insert("page", settings.toJson());
        const ReportAreaSettings repeat{true, false};
        const ReportAreaSettings together{false, true};
        QVERIFY(doc.updateArea({}, {"Cap", 1, 1}, Qt::Vertical, repeat).isEmpty());
        QVERIFY(doc.updateArea({}, {"Bloc", 3, 4}, Qt::Vertical, together).isEmpty());
        const auto original = doc.json();
        const QDateTime time(QDate(2026, 12, 16), QTime(11, 30));
        const ReportRenderer renderer(doc);
        const ReportPagination plan(doc, renderer, {{"Organization", "ABC [Page]"}}, time);
        QVERIFY2(plan.error().isEmpty(), qPrintable(plan.error()));
        QCOMPARE(plan.pageCount(), 3);
        QCOMPARE(plan.page(-1).number, 0);
        QCOMPARE(plan.page(3).number, 0);
        const auto first = plan.page(0);
        QCOMPARE(first.fragments.size(), 1);
        QCOMPARE(first.fragments.first().cells, QRect(0, 0, 2, 3));
        QCOMPARE(first.headerMm, QRectF(5, 5, 50, 10));
        QCOMPARE(first.footerMm, QRectF(5, 55, 50, 10));
        QCOMPARE(first.header.left, "ABC [Page]");
        QCOMPARE(first.header.right, QLocale().toString(time.date(), QLocale::ShortFormat)
                                    + " " + QLocale().toString(time.time(), QLocale::ShortFormat));
        const auto second = plan.page(1);
        QCOMPARE(second.footer.center, "Pagina 2 din 3");
        QCOMPARE(second.fragments.size(), 2);
        QVERIFY(second.fragments.first().repeated);
        QCOMPARE(second.fragments.first().sourceMm, QRectF(0, 10, 40, 10));
        QCOMPARE(second.fragments.first().targetMm, QRectF(5, 15, 40, 10));
        QCOMPARE(second.fragments.last().cells, QRect(0, 3, 2, 3));
        QCOMPARE(second.fragments.last().targetMm, QRectF(5, 25, 40, 30));
        QCOMPARE(plan.page(2).fragments.last().cells, QRect(0, 6, 2, 3));
        QCOMPARE(doc.json(), original);

        settings.scale = 200;
        doc.root.insert("page", settings.toJson());
        const ReportPagination tooTall(doc, renderer);
        QCOMPARE(tooTall.pageCount(), 0);
        QVERIFY(!tooTall.error().isEmpty());
        settings.scale = 100;
        doc.root.insert("page", settings.toJson());
        QVERIFY(doc.updateArea({}, {"Alt", 1, 2}, Qt::Vertical, repeat).isEmpty());
        const ReportPagination overlap(doc, renderer);
        QVERIFY(overlap.error().isEmpty());
        QCOMPARE(overlap.page(1).fragments.first().cells, QRect(0, 1, 2, 2));
        QCOMPARE(overlap.page(1).fragments.size(), 2);
        doc.setField(0, 0, "rowSpan", 2);
        QVERIFY(!ReportPagination(doc, ReportRenderer(doc)).error().isEmpty());
    }

    void pageFitAndCentering() {
        const auto tall = ReportDocument::create(10, 2, 10, 20);
        const auto wide = ReportDocument::create(4, 5, 10, 20);
        const auto original = tall.json();
        ReportPageSettings settings;
        settings.paperSize = "custom";
        settings.size = {100, 120};
        settings.margins = {10, 10, 10, 10};
        settings.header.enabled = settings.footer.enabled = true;
        settings.fitToWidth = true;
        settings.fitToPage = true;
        settings.centerHorizontally = settings.centerVertically = true;

        const ReportBook book(QList<ReportBook::Sheet>{{tall, settings}, {wide, settings}});
        QVERIFY2(book.error().isEmpty(), qPrintable(book.error()));
        QCOMPARE(book.pageCount(), 2);
        const auto first = book.page(0);
        const auto second = book.page(1);
        QCOMPARE(first.headerMm, QRectF(10, 10, 80, 10));
        QCOMPARE(first.footerMm, QRectF(10, 100, 80, 10));
        QCOMPARE(first.fragments.size(), 1);
        QCOMPARE(first.fragments.constFirst().targetMm, QRectF(34, 20, 32, 80));
        QCOMPARE(second.fragments.size(), 1);
        QCOMPARE(second.fragments.constFirst().targetMm, QRectF(10, 44, 80, 32));
        QCOMPARE(tall.json(), original);
    }

    void paginationGeometry() {
        auto doc = ReportDocument::create(6, 5, 10, 10);
        ReportPageSettings settings;
        settings.paperSize = "custom";
        settings.size = {40, 40};
        settings.margins = {5, 5, 5, 5};
        doc.root.insert("page", settings.toJson());
        doc.setField(2, 2, "rowSpan", 2);
        doc.setField(2, 2, "colSpan", 2);
        QVERIFY(doc.updateImage(0, "Stamp", QRect(0, 4, 2, 2)).isEmpty());
        const ReportRenderer renderer(doc);
        const ReportPagination plan(doc, renderer);
        QVERIFY2(plan.error().isEmpty(), qPrintable(plan.error()));
        QCOMPARE(plan.pageCount(), 6);
        QCOMPARE(plan.page(0).fragments.first().cells, QRect(0, 0, 2, 2));
        QCOMPARE(plan.page(1).fragments.first().cells, QRect(2, 0, 3, 2));
        QCOMPARE(plan.page(3).fragments.first().cells, QRect(2, 2, 3, 2));
        QCOMPARE(plan.page(4).fragments.first().cells, QRect(0, 4, 2, 2));
        settings.fitToWidth = true;
        doc.root.insert("page", settings.toJson());
        const ReportPagination fit(doc, renderer);
        QCOMPARE(fit.scale(), 0.6);
        QCOMPARE(fit.pageCount(), 2);
        QCOMPARE(fit.page(0).fragments.first().targetMm, QRectF(5, 5, 30, 24));
        settings.fitToWidth = false;
        settings.size = {25, 40};
        doc.root.insert("page", settings.toJson());
        const ReportPagination tooWide(doc, renderer);
        QVERIFY(!tooWide.error().isEmpty());
        QCOMPARE(tooWide.pageCount(), 0);

        auto dynamic = ReportDocument::create(2, 1, 0, 30);
        dynamic.setField(0, 0, "parameter", "Item");
        dynamic.setField(0, 0, "wrap", true);
        const ReportRenderer measured(dynamic, {{"Item", "A\nB\nC\nD"}});
        const double height = measured.cellRectMm(QRect(0, 0, 1, 1)).height();
        settings.size = {40, height + 10};
        dynamic.root.insert("page", settings.toJson());
        const ReportPagination automatic(dynamic, measured);
        QCOMPARE(automatic.pageCount(), 2);
        QCOMPARE(automatic.page(0).fragments.first().sourceMm.height(), height);
        QCOMPARE(dynamic.sectionSizes(Qt::Vertical), QList<double>({0, 0}));
    }

    void areaSettingsContract() {
        auto doc = ReportDocument::create(4, 2, 6, 18);
        QVERIFY(doc.updateArea({}, {"Item", 1, 1}, Qt::Vertical, ReportAreaSettings{false, true}).isEmpty());
        QVERIFY(doc.updateArea({}, {"Item", 0, 0}, Qt::Horizontal).isEmpty());
        QVERIFY(doc.updateArea({}, {"Other", 2, 3}, Qt::Vertical, ReportAreaSettings{true, true}).isEmpty());
        auto settings = doc.root.value("areaSettings").toObject();
        auto item = settings.value("Item").toObject();
        item.insert("extra", QJsonValue::Null);
        settings.insert("Item", item);
        doc.root.insert("areaSettings", settings);
        QVERIFY(doc.removeArea("Item", Qt::Horizontal));
        QCOMPARE(doc.root.value("areaSettings").toObject(), settings);
        QVERIFY(doc.updateArea("Item", {"Row", 1, 1}).isEmpty());
        QCOMPARE(doc.root.value("areaSettings").toObject().value("Row").toObject(), item);
        ReportDocument generated;
        QVERIFY(ReportEngine::generate(doc, {{"Row", {}}, {"Row", {}}}, generated).isEmpty());
        const auto result = generated.root.value("areaSettings").toObject();
        QCOMPARE(result.size(), 2);
        QCOMPARE(result.value("Row_2").toObject(), item);
        QVERIFY(doc.changeSection(Qt::Vertical, 1, false));
        QVERIFY(!doc.root.value("areaSettings").toObject().contains("Row"));
        QVERIFY(doc.removeArea("Other"));
        QVERIFY(doc.root.value("areaSettings").toObject().isEmpty());
        QTemporaryDir dir;
        const auto path = dir.filePath("areaSettings.json");
        QVERIFY(ReportSerializer::save(path, generated).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), generated.json());
        for (const auto &bad : {QJsonObject{{"Missing", QJsonObject{}}},
                                QJsonObject{{"Row", 0}},
                                QJsonObject{{"Row", QJsonObject{{"keepTogether", 1}}}},
                                QJsonObject{{"Row", QJsonObject{{"repeatOnEachPage", "yes"}}}}}) {
            loaded.root.insert("areaSettings", bad);
            QVERIFY(ReportSerializer::save(path, loaded).contains("areaSettings"));
        }
    }

    void areaSettingsEditor() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        auto *view = window.findChild<ReportTableView *>("view");
        const auto original = view->table.doc.json();
        auto *areas = window.findChild<QComboBox *>("areas");
        areas->setCurrentIndex(areas->findData("TableHeader"));
        QTimer::singleShot(0, &window, [] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(2000, dialog, &QDialog::reject);
            dialog->findChild<QCheckBox *>("repeatOnEachPage")->setChecked(true);
            dialog->findChild<QCheckBox *>("keepTogether")->setChecked(true);
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
        });
        window.findChild<QPushButton *>("editArea")->click();
        QCOMPARE(view->history.count(), 1);
        QVERIFY(view->table.doc.areaSettings("TableHeader").repeatOnEachPage);
        QVERIFY(view->table.doc.areaSettings("TableHeader").keepTogether);
        view->history.undo();
        QCOMPARE(view->table.doc.json(), original);
        view->history.redo();
        const auto before = view->table.doc.json();
        bool checked = false;
        QTimer::singleShot(0, &window, [&checked] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(2000, dialog, &QDialog::reject);
            auto *result = dialog->findChild<ReportTableView *>("result");
            const auto doc = result->table.doc.json();
            dialog->findChild<QPushButton *>("calculatePages")->click();
            const auto text = dialog->findChild<QLabel *>("message")->text();
            QVERIFY2(text.startsWith("Pagini:"), qPrintable(text));
            QCOMPARE(result->table.doc.json(), doc);
            checked = true;
            dialog->accept();
        });
        window.findChild<QAction *>("generateReport")->trigger();
        QVERIFY(checked);
        QCOMPARE(view->table.doc.json(), before);
    }

    void continuousRenderer() {
        auto doc = ReportDocument::create(3, 3, 10, 20);
        doc.setField(0, 0, "colSpan", 2);
        doc.setField(0, 0, "text", "Total [Amount]");
        doc.setField(0, 0, "template", true);
        doc.setField(0, 0, "font", 0);
        doc.setField(0, 0, "backgroundColor", "#DAF0D4");
        doc.setField(0, 0, "textColor", "#D10000");
        doc.setField(0, 0, "hAlign", "right");
        doc.setField(0, 0, "vAlign", "top");
        doc.setField(0, 0, "borders", QJsonObject{{"bottom", 5}, {"right", 3}});
        doc.setField(1, 0, "parameter", "Name");
        QVERIFY(doc.updateImage(0, "Logo", QRect(2, 1, 1, 2)).isEmpty());
        const auto before = doc.json();
        QImage logo(60, 30, QImage::Format_RGB32);
        logo.fill(QColor(0x2648CA));
        const ReportEngine::Parameters values{{"Amount", "125"}, {"Name", "Caiet"}};
        const ReportRenderer renderer(doc, values, {{"Logo", logo}});
        QCOMPARE(renderer.sizeMm(), QSizeF(60, 30));
        QCOMPARE(renderer.cellRectMm(QRect(0, 0, 2, 1)), QRectF(0, 0, 40, 10));
        const auto render = [](const ReportRenderer &source, int density, double zoom) {
            QImage image(640, 330, QImage::Format_RGB32);
            image.setDotsPerMeterX(density);
            image.setDotsPerMeterY(density);
            image.fill(Qt::magenta);
            QPainter painter(&image);
            source.paint(painter, QPointF(10, 10), zoom);
            painter.end();
            return image;
        };
        const auto image = render(renderer, 10000, 1);
        QCOMPARE(image.pixelColor(2, 2), QColor(Qt::magenta));
        QCOMPARE(image.pixelColor(15, 15), QColor(0xDAF0D4));
        QCOMPARE(image.pixelColor(210, 60), QColor(0xDAF0D4));
        QCOMPARE(image.pixelColor(510, 210), QColor(0x2648CA));
        QCOMPARE(image.pixelColor(510, 120), QColor(Qt::white));
        QCOMPARE(image.pixelColor(210, 210), QColor(Qt::white));
        QCOMPARE(image.pixelColor(610, 210), QColor(Qt::magenta));
        int red = 0;
        for (int y = 10; y < 92; ++y)
            for (int x = 10; x < 400; ++x) {
                const auto color = image.pixelColor(x, y);
                if (color.green() < 60 && color.red() > 150) {
                    ++red;
                    QVERIFY(x > 175 && y < 75);
                }
            }
        QVERIFY(red > 10);
        const auto equivalent = render(renderer, 5000, 2);
        QCOMPARE(equivalent.pixelColor(510, 210), QColor(0x2648CA));
        QCOMPARE(equivalent.pixelColor(15, 15), QColor(0xDAF0D4));
        QCOMPARE(equivalent.pixelColor(610, 210), QColor(Qt::magenta));
        QVERIFY(render(ReportRenderer(doc), 10000, 1) != image);
        QCOMPARE(doc.json(), before);
        auto autoDoc = ReportDocument::create(2, 2, 0, 15);
        autoDoc.setField(0, 0, "parameter", "Text");
        autoDoc.setField(0, 0, "wrap", true);
        autoDoc.setField(0, 0, "rowSpan", 2);
        autoDoc.setField(0, 0, "colSpan", 2);
        const ReportRenderer shortText(autoDoc, {{"Text", "ABC"}});
        const ReportRenderer longText(autoDoc, {{"Text", QString(220, 'W')}});
        QVERIFY(longText.sizeMm().height() > shortText.sizeMm().height());
        QCOMPARE(autoDoc.sectionSizes(Qt::Vertical), QList<double>({0, 0}));

        auto labels = ReportDocument::create(1, 3, 10, 10);
        labels.setField(0, 0, "text", "Furnizor test");
        const auto clear = render(ReportRenderer(labels), 10000, 1);
        labels.setField(0, 0, "borders", QJsonObject{{"right", 1}});
        const auto blocked = render(ReportRenderer(labels), 10000, 1);
        const QRect neighbor(115, 10, 90, 100);
        QVERIFY(clear.copy(neighbor) != blocked.copy(neighbor));
        labels.setField(0, 0, "borders", QJsonObject{});
        labels.setField(0, 1, "backgroundColor", "#FFFFFF");
        QCOMPARE(render(ReportRenderer(labels), 10000, 1).copy(neighbor), blocked.copy(neighbor));
    }

    void continuousPreview() {
        const auto verifyCanvas = [](ReportPreviewWidget *canvas, const ReportRenderer &renderer) {
            const auto actual = canvas->viewport()->grab();
            auto expected = actual.copy();
            QPainter painter(&expected);
            painter.fillRect(canvas->viewport()->rect(), canvas->palette().dark());
            const auto width = ReportUnits::pixels(renderer.sizeMm().width(), canvas->logicalDpiX());
            const double left = qMax(24.0, (canvas->viewport()->width() - width) / 2);
            renderer.paint(painter, QPointF(left, 24));
            painter.end();
            QCOMPARE(actual.toImage(), expected.toImage());
        };
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto *view = window.findChild<ReportTableView *>("view");
        auto *action = window.findChild<QAction *>("viewDocument");
        QVERIFY(action && !action->icon().isNull());
        QCOMPARE(action->shortcut(), QKeySequence(Qt::Key_F7));
        const auto original = view->table.doc.json();
        QTimer::singleShot(0, &window, [] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(2000, dialog, &QDialog::reject);
            auto *list = dialog->findChild<QListWidget *>("names");
            list->setCurrentItem(list->findItems("Number", Qt::MatchExactly).first());
            dialog->findChild<QPlainTextEdit *>("value")->setPlainText("01234");
            dialog->accept();
        });
        window.findChild<QAction *>("previewParameters")->trigger();
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        bool visited = false;
        QTimer::singleShot(0, &window, [&visited, view, verifyCanvas] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(3000, dialog, &QDialog::reject);
            auto *canvas = dialog->findChild<ReportPreviewWidget *>();
            auto *zoom = dialog->findChild<QSpinBox *>("previewZoom");
            QVERIFY(canvas && zoom);
            QVERIFY(!dialog->findChild<QTableView *>());
            for (const auto *name : {"zoomOut", "zoomIn", "actualSize", "fitWidth", "printReport",
                                     "exportPdf", "exportXlsx", "closePreview", "editPageLayout",
                                     "editPrintCopy"}) {
                const auto *button = dialog->findChild<QAbstractButton *>(name);
                QVERIFY2(button && button->isVisible() && !button->icon().pixmap(16, 16).isNull(), name);
            }
            QCOMPARE(canvas->documentSize().width(), 180.0);
            QCOMPARE(canvas->zoom(), 100);
            verifyCanvas(canvas, ReportRenderer(view->table.doc, {{"Number", "01234"}},
                                                view->imagePreviews(), view->baseFont()));
            auto *editCopy = dialog->findChild<QPushButton *>("editPrintCopy");
            QVERIFY(editCopy && editCopy->isVisible());
            const QString correction = QStringLiteral("Copie [Number]");
            const auto editCell = [&correction](bool apply) {
                auto *editor = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(editor);
                QTimer::singleShot(1500, editor, &QDialog::reject);
                auto *grid = editor->findChild<ReportTableView *>("printCopyTable");
                QVERIFY(grid);
                const auto index = grid->table.index(5, 7);
                grid->setCurrentIndex(index);
                QTest::keyClick(grid, Qt::Key_F2);
                auto *text = grid->findChild<QPlainTextEdit *>();
                QVERIFY(text && text->isVisible());
                QVERIFY(text->toPlainText().contains(QStringLiteral("01234")));
                text->setPlainText(correction);
                QTest::mouseClick(editor->findChild<QPushButton *>(apply ? "apply" : "cancel"),
                                  Qt::LeftButton);
            };
            QTimer::singleShot(0, dialog, [&editCell] { editCell(false); });
            editCopy->click();
            verifyCanvas(canvas, ReportRenderer(view->table.doc, {{"Number", "01234"}},
                                                view->imagePreviews(), view->baseFont()));
            QTimer::singleShot(0, dialog, [&editCell] { editCell(true); });
            editCopy->click();
            auto editedDocument = view->table.doc;
            editedDocument.setField(5, 7, "text", correction);
            editedDocument.setField(5, 7, "template", false);
            verifyCanvas(canvas, ReportRenderer(editedDocument, {{"Number", "01234"}},
                                                view->imagePreviews(), view->baseFont()));
            zoom->setValue(25);
            QCOMPARE(canvas->zoom(), 25);
            zoom->setValue(400);
            QCOMPARE(canvas->zoom(), 400);
            QVERIFY(canvas->verticalScrollBar()->maximum() > 0);
            canvas->verticalScrollBar()->setValue(canvas->verticalScrollBar()->maximum());
            dialog->findChild<QPushButton *>("actualSize")->click();
            QCOMPARE(canvas->zoom(), 100);
            dialog->findChild<QPushButton *>("fitWidth")->click();
            QVERIFY(canvas->zoom() >= 25 && canvas->zoom() <= 400);
            QCOMPARE(view->zoom(), 100);
            auto *exportButton = dialog->findChild<QPushButton *>("exportPdf");
            QVERIFY(exportButton && exportButton->isVisible() && exportButton->isEnabled());
            QTemporaryDir output;
            QVERIFY(output.isValid());
            const auto path = output.filePath("document.pdf");
            QTimer::singleShot(0, dialog, [path] {
                auto *chooser = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
                QVERIFY(chooser);
                QTimer::singleShot(1500, chooser, &QDialog::reject);
                auto *name = chooser->findChild<QLineEdit *>("fileNameEdit");
                QVERIFY(name);
                name->setText(path);
                static_cast<QDialog *>(chooser)->accept();
            });
            exportButton->click();
            QFile pdf(path);
            QVERIFY(pdf.open(QIODevice::ReadOnly));
            QVERIFY(pdf.read(5) == "%PDF-");
            visited = true;
            QTest::keyClick(dialog, Qt::Key_Escape);
        });
        QTest::keyClick(&window, Qt::Key_F7);
        QVERIFY(visited);
        visited = false;
        QTimer::singleShot(0, &window, [&visited, verifyCanvas] {
            auto *generator = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(generator);
            QTimer::singleShot(5000, generator, &QDialog::reject);
            QTRY_VERIFY(generator->isActiveWindow());
            auto *result = generator->findChild<ReportTableView *>("result");
            auto *list = generator->findChild<QListWidget *>("instances");
            list->setCurrentRow(2);
            generator->findChild<QPushButton *>("duplicate")->click();
            generator->findChild<QComboBox *>("parameterName")->setCurrentText("Item");
            generator->findChild<QPlainTextEdit *>("parameterValue")->setPlainText("Produs F7");
            const auto before = result->table.doc.json();
            const ReportRenderer renderer(result->table.doc, {}, {}, result->baseFont());
            QTimer::singleShot(250, generator, [generator, &visited, renderer, verifyCanvas] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog && dialog != generator);
                QTimer::singleShot(2000, dialog, &QDialog::reject);
                auto *canvas = dialog->findChild<ReportPreviewWidget *>();
                QVERIFY(canvas);
                QCOMPARE(canvas->documentSize(), renderer.sizeMm());
                verifyCanvas(canvas, renderer);
                visited = true;
                dialog->findChild<QPushButton *>("closePreview")->click();
            });
            QTest::keyClick(generator, Qt::Key_F7);
            QTRY_VERIFY_WITH_TIMEOUT(visited, 1500);
            QCOMPARE(result->table.doc.json(), before);
            generator->accept();
        });
        window.findChild<QAction *>("generateReport")->trigger();
        QVERIFY(visited);
        QCOMPARE(view->table.doc.json(), original);
        QVERIFY(view->history.isClean());
    }

    void pageBandContract() {
        auto doc = ReportDocument::create(3, 4, 6, 18);
        auto page = doc.root.value("page").toObject();
        page.insert("header", QJsonObject{{"custom", QJsonValue::Null}});
        auto settings = ReportPageSettings::fromJson(page);
        QCOMPARE(settings.bodyHeight(), 277.0);
        settings.header.enabled = true;
        settings.header.height = 12.25;
        settings.header.left = "[Organization]";
        settings.footer.enabled = true;
        settings.footer.right = "[Time]";
        QCOMPARE(settings.bodyHeight(), 254.75);
        page = settings.toJson(page);
        QVERIFY(page.value("header").toObject().value("custom").isNull());
        doc.root.insert("page", page);
        QTemporaryDir dir;
        const auto path = dir.filePath("bands.json");
        QVERIFY(ReportSerializer::save(path, doc).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), doc.json());
        const auto restored = ReportPageSettings::fromJson(loaded.root.value("page").toObject());
        QCOMPARE(restored.footer.center, "Pagina [Page] din [Pages]");
        QCOMPARE(restored.header.left, "[Organization]");
        for (const auto &bad : {QJsonObject{{"height", 0}}, QJsonObject{{"height", "10"}},
                                QJsonObject{{"enabled", 1}}, QJsonObject{{"font", -1}},
                                QJsonObject{{"font", 1}}, QJsonObject{{"font", 0.5}},
                                QJsonObject{{"left", 2}}, QJsonObject{{"center", false}},
                                QJsonObject{{"right", QJsonArray{}}},
                                QJsonObject{{"enabled", true}, {"height", 267}}}) {
            auto invalid = page;
            invalid.insert("header", bad);
            doc.root.insert("page", invalid);
            QVERIFY(ReportSerializer::save(path, doc).contains("page.header"));
        }
        page.insert("footer", "bad");
        doc.root.insert("page", page);
        QVERIFY(ReportSerializer::save(path, doc).contains("page.footer"));
    }

    void pageBandDialog() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        auto *view = window.findChild<ReportTableView *>("view");
        auto *action = window.findChild<QAction *>("pageSettings");
        const auto original = view->table.doc.json();
        const auto edit = [&window, action](bool accept) {
            QTimer::singleShot(0, &window, [accept] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QTimer::singleShot(3000, dialog, &QDialog::reject);
                auto *tabs = dialog->findChild<QTabWidget *>("pageTabs");
                QCOMPARE(tabs->count(), 3);
                auto *apply = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
                tabs->setCurrentIndex(1);
                auto *header = tabs->currentWidget();
                auto *enabled = header->findChild<QCheckBox *>("enabledBox");
                auto *preview = header->findChild<QWidget *>("bandPreview");
                auto *height = header->findChild<QDoubleSpinBox *>("bandHeight");
                auto *font = header->findChild<QComboBox *>("bandFont");
                QVERIFY(enabled && preview && height && font);
                QVERIFY(!enabled->isChecked());
                enabled->setChecked(true);
                const auto blank = preview->grab().toImage();
                header->findChild<QLineEdit *>("leftText")->setText("[Organization]");
                header->findChild<QLineEdit *>("centerText")->setText("[DocumentName]");
                header->findChild<QLineEdit *>("rightText")->setText("[Date]");
                const auto withText = preview->grab().toImage();
                QVERIFY(blank != withText);
                font->setCurrentIndex(2);
                QVERIFY(withText != preview->grab().toImage());
                height->setValue(12.5);
                tabs->setCurrentIndex(2);
                auto *footer = tabs->currentWidget();
                footer->findChild<QCheckBox *>("enabledBox")->setChecked(true);
                auto *footerHeight = footer->findChild<QDoubleSpinBox *>("bandHeight");
                footerHeight->setValue(265);
                QVERIFY(!apply->isEnabled());
                footerHeight->setValue(10);
                QVERIFY(apply->isEnabled());
                footer->findChild<QLineEdit *>("leftText")->setText("[User]");
                footer->findChild<QLineEdit *>("rightText")->setText("[Time]");
                if (accept)
                    apply->click();
                else
                    dialog->reject();
            });
            action->trigger();
        };
        edit(false);
        QCOMPARE(view->table.doc.json(), original);
        QCOMPARE(view->history.count(), 0);
        edit(true);
        QCOMPARE(view->history.count(), 1);
        const auto changed = view->table.doc.json();
        const auto page = changed.value("page").toObject();
        QCOMPARE(page.value("header").toObject().value("font").toInt(), 2);
        QCOMPARE(page.value("header").toObject().value("height").toDouble(), 12.5);
        QCOMPARE(page.value("footer").toObject().value("center").toString(), "Pagina [Page] din [Pages]");
        QCOMPARE(changed.value("areas"), original.value("areas"));
        QCOMPARE(changed.value("cells"), original.value("cells"));
        QTimer::singleShot(0, &window, [] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(2000, dialog, &QDialog::reject);
            auto *header = dialog->findChild<QWidget *>("headerTab");
            auto *footer = dialog->findChild<QWidget *>("footerTab");
            QCOMPARE(header->findChild<QComboBox *>("bandFont")->currentIndex(), 2);
            QCOMPARE(footer->findChild<QLineEdit *>("rightText")->text(), "[Time]");
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        action->trigger();
        QCOMPARE(view->history.count(), 1);
        QCOMPARE(view->table.doc.json(), changed);
        view->history.undo();
        QCOMPARE(view->table.doc.json(), original);
        view->history.redo();
        QCOMPARE(view->table.doc.json(), changed);
        ReportDocument generated;
        QVERIFY(ReportEngine::generate(view->table.doc, {{"Header", {}}}, generated).isEmpty());
        QCOMPARE(generated.root.value("page").toObject(), page);
        auto disabled = ReportPageSettings::fromJson(page);
        disabled.header.enabled = false;
        view->setPageSettings(disabled);
        const auto saved = view->table.doc.root.value("page").toObject();
        QCOMPARE(saved.value("header").toObject().value("left").toString(), "[Organization]");
        QCOMPARE(ReportPageSettings::fromJson(saved).bodyHeight(), 267.0);

        auto empty = ReportDocument::create(1, 1, 6, 18);
        empty.root.insert("fonts", QJsonArray{});
        view->display(empty);
        QTimer::singleShot(0, &window, [] {
            auto *dialog = QApplication::activeModalWidget();
            auto *header = dialog->findChild<QWidget *>("headerTab");
            header->findChild<QCheckBox *>("enabledBox")->setChecked(true);
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        action->trigger();
        const auto header = view->table.doc.root.value("page").toObject().value("header").toObject();
        QVERIFY(header.value("enabled").toBool());
        QVERIFY(!header.contains("font"));
        QVERIFY(view->table.doc.root.value("fonts").toArray().isEmpty());
    }

    void pageContract() {
        ReportDocument doc;
        QVERIFY(ReportSerializer::load(reference, doc).isEmpty());
        QCOMPARE(doc.root.value("page"), QJsonValue(QJsonObject{}));
        const auto defaults = ReportPageSettings::fromJson({});
        QCOMPARE(defaults.printableSize(), QSizeF(180, 277));
        QCOMPARE(ReportPageSettings::standardSize("A3", true), QSizeF(420, 297));
        QCOMPARE(ReportPageSettings::standardSize("A5", false), QSizeF(148, 210));
        QCOMPARE(ReportPageSettings::standardSize("A6", true), QSizeF(148, 105));
        QCOMPARE(ReportPageSettings::standardSize("Letter", false), QSizeF(215.9, 279.4));
        QCOMPARE(ReportDocument::create(1, 1, 6, 18).root.value("page").toObject(), defaults.toJson());
        QTemporaryDir dir;
        const auto path = dir.filePath("page.json");
        QVERIFY(ReportSerializer::save(path, doc).isEmpty());
        const auto original = doc.json();
        for (const auto &bad : {QJsonObject{{"orientation", "sideways"}},
                                QJsonObject{{"width", 297}}, QJsonObject{{"scale", 0}},
                                QJsonObject{{"paperSize", "custom"}}, QJsonObject{{"fitToWidth", 1}},
                                QJsonObject{{"fitToPage", 1}}, QJsonObject{{"centerHorizontally", "yes"}},
                                QJsonObject{{"centerVertically", 0}},
                                QJsonObject{{"margins", QJsonObject{{"left", -2}}}},
                                QJsonObject{{"margins", QJsonObject{{"top", 287}}}}}) {
            auto invalid = doc;
            invalid.root.insert("page", bad);
            QVERIFY(ReportSerializer::save(path, invalid).contains("page"));
        }
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), original);
        auto page = defaults;
        page.landscape = true;
        const auto oriented = page.toJson();
        QCOMPARE(ReportPageSettings::fromJson(oriented).size, QSizeF(297, 210));
        QVERIFY(ReportPageSettings::invalidField(oriented).isEmpty());
        const ReportBook book(QList<ReportBook::Sheet>{{doc, page}});
        QVERIFY2(book.error().isEmpty(), qPrintable(book.error()));
        QCOMPARE(book.paperSize(0), QSizeF(297, 210));

        page = defaults;
        page.paperSize = "custom";
        page.size = QSizeF(110.75, 210);
        page.scale = 125;
        page.margins.setLeft(5.75);
        QCOMPARE(page.widthLimit(180), 72.0);
        page.fitToWidth = true;
        QCOMPARE(page.widthLimit(180), 180.0);
        page.fitToWidth = false;
        page.fitToPage = true;
        page.centerHorizontally = true;
        page.centerVertically = true;
        QCOMPARE(page.widthLimit(180), 180.0);
        doc.root.insert("page", page.toJson({{"note", QJsonValue::Null},
                                            {"margins", QJsonObject{{"extra", 42}}}}));
        QVERIFY(ReportSerializer::save(path, doc).isEmpty());
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), doc.json());
        const auto saved = loaded.root.value("page").toObject();
        QVERIFY(saved.value("note").isNull());
        const auto restored = ReportPageSettings::fromJson(saved);
        QVERIFY(restored.fitToPage && restored.centerHorizontally && restored.centerVertically);
        QCOMPARE(saved.value("margins").toObject().value("extra").toInt(), 42);
        ReportDocument result;
        QVERIFY(ReportEngine::generate(loaded, {{"Header", {}}}, result).isEmpty());
        QCOMPARE(result.root.value("page"), loaded.root.value("page"));
    }

    void orientationKeepsDocumentWithinWidth_data() {
        QTest::addColumn<double>("documentWidth");
        QTest::addColumn<bool>("fitToPage");
        QTest::addColumn<bool>("expectedFit");
        QTest::newRow("no longer fits") << 277.0 << false << true;
        QTest::newRow("still fits") << 190.0 << false << false;
        QTest::newRow("already split") << 400.0 << false << false;
        QTest::newRow("fit to page") << 277.0 << true << false;
    }

    void orientationKeepsDocumentWithinWidth() {
        QFETCH(double, documentWidth);
        QFETCH(bool, fitToPage);
        QFETCH(bool, expectedFit);
        ReportPageSettings page;
        page.landscape = true;
        page.size = {297, 210};
        page.margins = {10, 10, 10, 10};
        page.fitToPage = fitToPage;
        QTimer::singleShot(0, qApp, [] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(2000, dialog, &QDialog::reject);
            dialog->findChild<QComboBox *>("orientation")->setCurrentIndex(0);
            dialog->findChild<QDialogButtonBox *>("buttons")->button(QDialogButtonBox::Ok)->click();
        });
        const auto edited = PageSettingsDialog::edit(nullptr, page, {}, documentWidth);
        QVERIFY(edited);
        QVERIFY(!edited->landscape);
        QCOMPARE(edited->fitToWidth, expectedFit);
        QCOMPARE(edited->fitToPage, fitToPage);
    }

    void pageSettingsDialog() {
        JSONDesigner window;
        window.open(reference);
        window.resize(1400, 920);
        window.show();
        QCoreApplication::processEvents();
        auto *view = window.findChild<ReportTableView *>("view");
        auto *action = window.findChild<QAction *>("pageSettings");
        auto *horizontal = window.findChild<QWidget *>("horizontalRuler");
        auto *vertical = window.findChild<QWidget *>("verticalRuler");
        QVERIFY(action && !action->icon().isNull() && horizontal && vertical);
        QVERIFY(horizontal->isVisible() && vertical->isVisible());
        QCOMPARE(horizontal->width(), view->viewport()->width());
        QCOMPARE(vertical->height(), view->viewport()->height());
        QCOMPARE(view->documentWidth(), 180.0);
        QCOMPARE(view->printableLimit(), 180.0);
        const auto original = view->table.doc.json();
        const auto configure = [&window, action](bool accept) {
            QTimer::singleShot(0, &window, [accept] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QTimer::singleShot(2000, dialog, &QDialog::reject);
                auto *paper = dialog->findChild<QComboBox *>("paperSize");
                auto *orientation = dialog->findChild<QComboBox *>("orientation");
                auto *width = dialog->findChild<QDoubleSpinBox *>("paperWidth");
                auto *height = dialog->findChild<QDoubleSpinBox *>("paperHeight");
                auto *scale = dialog->findChild<QDoubleSpinBox *>("scale");
                auto *fit = dialog->findChild<QCheckBox *>("fitToWidth");
                auto *fitPage = dialog->findChild<QCheckBox *>("fitToPage");
                auto *centerX = dialog->findChild<QCheckBox *>("centerHorizontally");
                auto *centerY = dialog->findChild<QCheckBox *>("centerVertically");
                QVERIFY(fitPage && centerX && centerY);
                auto *ok = dialog->findChild<QDialogButtonBox *>("buttons")->button(QDialogButtonBox::Ok);
                QCOMPARE(paper->currentText(), "A4");
                QVERIFY(!width->isEnabled());
                orientation->setCurrentIndex(1);
                QCOMPARE(width->value(), 297.0);
                QCOMPARE(height->value(), 210.0);
                paper->setCurrentIndex(paper->count() - 1);
                QVERIFY(width->isEnabled());
                width->setValue(30);
                QVERIFY(!ok->isEnabled());
                width->setValue(230);
                QVERIFY(ok->isEnabled());
                scale->setValue(200);
                fit->setChecked(true);
                QVERIFY(!scale->isEnabled());
                fitPage->setChecked(true);
                QVERIFY(!fit->isEnabled() && fit->isChecked());
                QVERIFY(!scale->isEnabled());
                fitPage->setChecked(false);
                QVERIFY(fit->isEnabled() && fit->isChecked());
                fit->setChecked(false);
                QVERIFY(scale->isEnabled());
                centerX->setChecked(true);
                centerY->setChecked(true);
                if (accept)
                    ok->click();
                else
                    dialog->reject();
            });
            action->trigger();
        };
        configure(false);
        QCOMPARE(view->table.doc.json(), original);
        QCOMPARE(view->history.count(), 0);
        configure(true);
        QCOMPARE(view->history.count(), 1);
        QCOMPARE(view->printableLimit(), 100.0);
        const auto changed = view->table.doc.json();
        const auto page = changed.value("page").toObject();
        QCOMPARE(page.value("paperSize").toString(), "custom");
        QCOMPARE(page.value("orientation").toString(), "landscape");
        QCOMPARE(page.value("scale").toDouble(), 200.0);
        QVERIFY(page.value("centerHorizontally").toBool());
        QVERIFY(page.value("centerVertically").toBool());
        QCOMPARE(view->table.doc.cells, original.value("cells").toArray());
        QCoreApplication::processEvents();
        auto *header = view->horizontalHeader();
        const auto marks = header->viewport()->grab().toImage();
        const int bottom = marks.height() - 2;
        QCOMPARE(marks.pixelColor(header->sectionViewportPosition(7) + 5, bottom), QColor(0xD57A13));
        QVERIFY(marks.pixelColor(5, bottom) != QColor(0xD57A13));
        const int line = view->rulerPosition(Qt::Horizontal, 100);
        const auto image = view->viewport()->grab().toImage();
        QVERIFY(line > 0 && line < image.width());
        bool marked = false;
        for (int y = 0; y < 40; ++y)
            marked |= image.pixelColor(line, y) == QColor(0x1677BF);
        QVERIFY(marked);
        view->setZoom(200);
        view->horizontalScrollBar()->setValue(105);
        view->verticalScrollBar()->setValue(63);
        QCoreApplication::processEvents();
        QCOMPARE(view->rulerPosition(Qt::Horizontal, view->sectionStart(Qt::Horizontal, 4)),
                 view->columnViewportPosition(4));
        QCOMPARE(view->rulerPosition(Qt::Vertical, view->sectionStart(Qt::Vertical, 12)),
                 view->rowViewportPosition(12));
        QCOMPARE(view->table.doc.json(), changed);
        QCOMPARE(view->history.count(), 1);
        view->history.undo();
        QCOMPARE(view->printableLimit(), 180.0);
        QCOMPARE(view->table.doc.json(), original);
        QVERIFY(!window.isWindowModified());
        view->history.redo();
        QCOMPARE(view->table.doc.json(), changed);
        auto fit = ReportPageSettings::fromJson(page);
        fit.fitToWidth = true;
        view->setPageSettings(fit);
        QCOMPARE(view->printableLimit(), view->documentWidth());
        const auto fittedHeader = header->viewport()->grab().toImage();
        QVERIFY(fittedHeader.pixelColor(5, fittedHeader.height() - 2) != QColor(0xD57A13));
        view->setColumnWidth(2, 120);
        QCOMPARE(view->printableLimit(), view->documentWidth());
    }

    void automaticHeight() {
        QCOMPARE(ReportUnits::millimeters(96, 96), 25.4);
        QCOMPARE(ReportUnits::pointsToMillimeters(72), 25.4);
        auto doc = ReportDocument::create(4, 2, 0, 14.25);
        auto rows = doc.root.value("rows").toArray();
        rows.replace(1, QJsonObject{{"height", 5.25}, {"extra", QJsonValue::Null}});
        doc.root.insert("rows", rows);
        doc.setField(0, 0, "wrap", true);
        doc.setField(0, 0, "font", 0);
        doc.setField(1, 0, "rowSpan", 2);
        doc.setField(1, 0, "colSpan", 2);
        doc.setField(1, 0, "text", "A\nB\nC\nD\nE");
        ReportTableView view;
        view.display(doc);
        const int empty = view.rowHeight(3);
        const int fixed = view.rowHeight(1);
        QVERIFY(view.rowHeight(2) > empty);
        QVERIFY(view.table.setData(view.table.index(0, 0), "Text pe mai multe linii pentru probă"));
        const int wrapped = view.rowHeight(0);
        QVERIFY(wrapped > empty);
        QCOMPARE(view.table.doc.root.value("rows"), rows);
        view.setColumnWidth(0, 500);
        QVERIFY(view.rowHeight(0) < wrapped);
        QCOMPARE(view.rowHeight(1), fixed);
        view.history.undo();
        QCOMPARE(view.rowHeight(0), wrapped);
        view.history.undo();
        QCOMPARE(view.table.doc.json(), doc.json());
        QCOMPARE(view.rowHeight(0), empty);
        view.setRowHeight(1, 43);
        QVERIFY(view.table.doc.root.value("rows").toArray().at(1).toObject().value("extra").isNull());
        view.history.undo();
        QCOMPARE(view.table.doc.json(), doc.json());
    }

    void resizeSelectedSections() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto *view = window.findChild<ReportTableView *>("view");
        const auto original = view->table.doc.json();
        const auto resizeDialog = [](QHeaderView *header, const QPoint &pos, double size) {
            auto *target = header->viewport();
            QTimer::singleShot(0, target, [target, size] {
                auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                QVERIFY(menu);
                const auto actions = menu->actions();
                if (actions.size() != 5) {
                    menu->close();
                    QFAIL("Lipsește comanda de redimensionare");
                }
                QTimer::singleShot(0, target, [size] {
                    auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
                    QVERIFY(dialog);
                    dialog->setDoubleValue(qAbs(size));
                    if (size > 0)
                        dialog->accept();
                    else
                        dialog->reject();
                });
                menu->setActiveAction(actions.at(2));
                QTest::keyClick(menu, Qt::Key_Return);
            });
            QContextMenuEvent event(QContextMenuEvent::Mouse, pos, target->mapToGlobal(pos));
            QApplication::sendEvent(target, &event);
        };
        auto *rows = view->verticalHeader();
        auto *columns = view->horizontalHeader();
        auto *selection = view->selectionModel();
        const int height = qRound(ReportUnits::pixels(8.25, view->logicalDpiY()));
        const int width = qRound(ReportUnits::pixels(21.75, view->logicalDpiX()));
        const int untouchedHeight = view->rowHeight(2);
        const int untouchedWidth = view->columnWidth(2);
        selection->select(view->table.index(1, 0), QItemSelectionModel::ClearAndSelect |
                                                       QItemSelectionModel::Rows);
        selection->select(view->table.index(3, 0), QItemSelectionModel::Select |
                                                       QItemSelectionModel::Rows);
        const QPoint edge(rows->viewport()->width() - 6, rows->sectionViewportPosition(2) - 1);
        QTest::mousePress(rows->viewport(), Qt::LeftButton, Qt::NoModifier, edge);
        QTest::mouseMove(rows->viewport(), edge + QPoint(0, 11));
        QTest::mouseRelease(rows->viewport(), Qt::LeftButton, Qt::NoModifier, edge + QPoint(0, 11));
        QCOMPARE(view->history.count(), 1);
        QVERIFY(view->rowHeight(1) > untouchedHeight);
        QCOMPARE(view->rowHeight(3), view->rowHeight(1));
        QCOMPARE(view->rowHeight(2), untouchedHeight);
        const QPoint rowPoint(edge.x(), rows->sectionViewportPosition(1) + 4);
        resizeDialog(rows, rowPoint, 8.25);
        QCOMPARE(view->rowHeight(1), height);
        QCOMPARE(view->rowHeight(3), height);
        resizeDialog(rows, rowPoint, -60);
        QCOMPARE(view->rowHeight(1), height);
        selection->select(QItemSelection(view->table.index(0, 0), view->table.index(0, 1)),
                          QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Columns);
        view->setZoom(150);
        QCOMPARE(view->rowHeight(3), qRound(ReportUnits::pixels(8.25, view->logicalDpiY()) * 1.5));
        resizeDialog(columns, QPoint(5, 5), 21.75);
        QCOMPARE(view->columnWidth(0), qRound(ReportUnits::pixels(21.75, view->logicalDpiX()) * 1.5));
        QCOMPARE(view->columnWidth(1), qRound(ReportUnits::pixels(21.75, view->logicalDpiX()) * 1.5));
        view->setZoom(100);
        QCOMPARE(view->columnWidth(0), width);
        QCOMPARE(view->columnWidth(1), width);
        QCOMPARE(view->columnWidth(2), untouchedWidth);
        QCOMPARE(view->rowHeight(3), height);
        QCOMPARE(view->history.count(), 3);
        QCOMPARE(view->table.doc.sectionSizes(Qt::Horizontal).at(1), 21.75);
        QCOMPARE(view->table.doc.sectionSizes(Qt::Vertical).at(3), 8.25);
        const auto resized = view->table.doc.json();
        view->history.setIndex(0);
        QCOMPARE(view->table.doc.json(), original);
        view->history.setIndex(3);
        QCOMPARE(view->table.doc.json(), resized);
        view->history.setIndex(0);
        QVERIFY(!window.isWindowModified());
    }
    void findAndReplace() {
        JSONDesigner window;
        window.open(reference);
        auto *view = window.findChild<ReportTableView *>("view");
        auto &model = view->table;
        auto doc = model.doc;
        doc.cells = {};
        doc.positions.clear();
        doc.setField(43, 0, "text", "Total [Sum] și [Sum]");
        doc.setField(43, 0, "template", true);
        doc.setField(43, 0, "backgroundColor", "#FFEEDD");
        doc.setField(1, 2, "parameter", "Sum");
        doc.setField(1, 2, "text", "Sum ascuns");
        doc.setField(1, 2, "colSpan", 3);
        doc.setField(0, 0, "text", "SUM sum");
        view->display(doc);
        window.show();
        view->setFocus();
        QCoreApplication::processEvents();
        auto *query = window.findChild<QLineEdit *>("searchText");
        auto *replacement = window.findChild<QLineEdit *>("replacementText");
        auto *scope = window.findChild<QComboBox *>("searchScope");
        auto *matchCase = window.findChild<QCheckBox *>("matchCase");
        auto *one = window.findChild<QPushButton *>("replaceOne");
        auto *all = window.findChild<QPushButton *>("replaceAll");
        auto *status = window.findChild<QLabel *>("searchStatus");
        QVERIFY(query && replacement && scope && matchCase && one && all && status);
        QTest::keyClick(view, Qt::Key_F, Qt::ControlModifier);
        QTest::keyRelease(view, Qt::Key_Control, Qt::NoModifier);
        QVERIFY(query->isVisible() && !replacement->isVisible());
        QTest::keyClicks(query, "Sum");
        QVERIFY(status->text().contains("1 din 5"));
        QCOMPARE(view->currentIndex(), model.index(0, 0));
        QTest::keyClick(query, Qt::Key_F3);
        QVERIFY(status->text().contains("2 din 5"));
        QTest::keyClick(query, Qt::Key_Return);
        QCOMPARE(view->currentIndex(), model.index(1, 2));
        QTest::keyClick(query, Qt::Key_F3, Qt::ShiftModifier);
        QCOMPARE(view->currentIndex(), model.index(0, 0));
        matchCase->setChecked(true);
        QVERIFY(status->text().contains("1 din 3"));
        QCOMPARE(view->currentIndex(), model.index(1, 2));
        QCOMPARE(view->history.count(), 0);
        QTest::keyClick(query, Qt::Key_F3, Qt::ShiftModifier);
        QVERIFY(status->text().contains("3 din 3"));
        QTest::keyClick(query, Qt::Key_H, Qt::ControlModifier);
        QTest::keyRelease(query, Qt::Key_Control, Qt::NoModifier);
        QVERIFY(replacement->isVisible() && replacement->hasFocus());
        QCOMPARE(view->currentIndex(), model.index(43, 0));
        QVERIFY(status->text().contains("3 din 3"));
        scope->setCurrentIndex(2);
        replacement->setText("Amount");
        one->click();
        QCOMPARE(model.doc.cell(1, 2).value("parameter").toString(), "Amount");
        QCOMPARE(model.doc.cell(1, 2).value("text").toString(), "Sum ascuns");
        QVERIFY(!one->isEnabled());
        view->history.undo();
        QCOMPARE(model.doc.json(), doc.json());
        scope->setCurrentIndex(3);
        replacement->setText("SumNew");
        one->click();
        QCOMPARE(model.doc.cell(43, 0).value("text").toString(), "Total [SumNew] și [Sum]");
        QVERIFY(status->text().contains("2 din 2"));
        one->click();
        QCOMPARE(model.doc.cell(43, 0).value("text").toString(), "Total [SumNew] și [SumNew]");
        view->history.undo();
        view->history.undo();
        scope->setCurrentIndex(0);
        matchCase->setChecked(false);
        replacement->setText("Valoare");
        QSignalSpy changes(&model, &QAbstractItemModel::dataChanged);
        all->click();
        QCOMPARE(changes.count(), 1);
        QCOMPARE(view->history.count(), 1);
        auto expected = doc;
        expected.setField(0, 0, "text", "Valoare Valoare");
        expected.setField(1, 2, "parameter", "Valoare");
        expected.setField(43, 0, "text", "Total [Valoare] și [Valoare]");
        QCOMPARE(model.doc.json(), expected.json());
        QCOMPARE(view->columnSpan(1, 2), 3);
        view->history.undo();
        QCOMPARE(model.doc.json(), doc.json());
        view->history.redo();
        QCOMPARE(model.doc.json(), expected.json());
        query->clear();
        QVERIFY(!all->isEnabled());
        QTest::keyClick(query, Qt::Key_Escape);
        QVERIFY(!query->isVisible());
        view->history.undo();
    }
    void clearCellSelection() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        auto *view = window.findChild<ReportTableView *>("view");
        auto *contents = window.findChild<QAction *>("clearContents");
        auto *all = window.findChild<QAction *>("clearAll");
        QVERIFY(contents && all);
        for (auto *action : {contents, all}) {
            QVERIFY(view->actions().contains(action));
            QVERIFY(window.findChild<QMenu *>("editMenu")->actions().contains(action));
        }
        auto &model = view->table;
        auto doc = model.doc;
        doc.setField(43, 0, "text", "Total [Sum]");
        doc.setField(43, 0, "template", true);
        doc.setField(43, 0, "textColor", "#112233");
        doc.setField(43, 0, "unknown", QJsonValue::Null);
        doc.setField(43, 0, "numberFormat", "custom");
        doc.setField(43, 0, "borders", QJsonObject{{"left", 4}, {"extra", 7}});
        view->display(doc);
        view->setFocus();
        QCoreApplication::processEvents();
        const auto target = model.index(43, 0);
        view->setCurrentIndex(target);
        view->edit(target);
        auto *editor = view->viewport()->findChild<QPlainTextEdit *>();
        QVERIFY(editor);
        QTest::keyClick(editor, Qt::Key_Home);
        QTest::keyClick(editor, Qt::Key_Delete);
        QCOMPARE(editor->toPlainText(), "otal [Sum]");
        QTest::keyClick(editor, Qt::Key_Escape);
        QCOMPARE(model.doc.json(), doc.json());

        const auto merged = model.index(1, 2);
        QItemSelection selection(merged, model.index(1, 6));
        selection.select(target, model.index(44, 1));
        view->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
        view->setFocus();
        QTest::keyClick(view, Qt::Key_Delete);
        QCOMPARE(view->history.count(), 1);
        auto expected = doc;
        expected.setField(1, 2, "parameter", "");
        expected.setField(43, 0, "text", "");
        expected.setField(43, 0, "template", QJsonValue::Undefined);
        QCOMPARE(model.doc.json(), expected.json());
        contents->trigger();
        QCOMPARE(view->history.count(), 1);
        view->history.undo();
        QCOMPARE(model.doc.json(), doc.json());
        all->trigger();
        QCOMPARE(view->history.count(), 1);
        const auto cleared = model.doc.cell(43, 0);
        QVERIFY(cleared.value("text").toString().isEmpty());
        QVERIFY(!cleared.contains("template") && !cleared.contains("textColor"));
        QVERIFY(cleared.value("unknown").isNull());
        QCOMPARE(cleared.value("numberFormat").toString(), "custom");
        const QJsonObject borders{{"extra", 7}};
        QCOMPARE(cleared.value("borders").toObject(), borders);
        QCOMPARE(view->columnSpan(1, 2), 5);
        QCOMPARE(model.doc.cells.size(), doc.cells.size());
        QCOMPARE(model.doc.root, doc.root);
        const auto after = model.doc.json();
        view->history.undo();
        QCOMPARE(model.doc.json(), doc.json());
        view->history.redo();
        QCOMPARE(model.doc.json(), after);
        view->history.undo();
        model.setPreview({});
        view->clearCells(ReportTableView::PasteMode::All);
        QCOMPARE(model.doc.json(), doc.json());
    }
    void clearFormatting() {
        JSONDesigner window;
        auto *view = window.findChild<ReportTableView *>("view");
        auto *clear = window.findChild<QAction *>("clearFormatting");
        QVERIFY(clear && !clear->isEnabled());
        QVERIFY(view->actions().contains(clear));
        QVERIFY(window.findChild<QMenu *>("editMenu")->actions().contains(clear));
        ReportDocument doc;
        QVERIFY(ReportSerializer::load(reference, doc).isEmpty());
        doc.setField(1, 2, "textColor", "#123456");
        doc.setField(1, 2, "backgroundColor", "#FFF3CD");
        doc.setField(1, 2, "borders", QJsonObject{{"left", 2}, {"custom", 7}});
        doc.setField(1, 2, "numberFormat", "custom");
        doc.setField(43, 0, "text", "Total [Suma]");
        doc.setField(43, 0, "template", true);
        doc.setField(43, 0, "wrap", true);
        doc.setField(43, 0, "textColor", QJsonValue::Null);
        view->display(doc);
        const auto &model = view->table;
        const auto index = model.index(1, 2);
        view->setCurrentIndex(index);
        QItemSelection selection(index, model.index(1, 6));
        selection.select(model.index(43, 0), model.index(44, 1));
        view->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
        QVERIFY(clear->isEnabled());
        QVERIFY(!clear->icon().pixmap(20).isNull());
        auto *brush = window.findChild<QAction *>("formatPainter");
        brush->trigger();
        clear->trigger();
        QVERIFY(!brush->isChecked());
        QCOMPARE(view->history.count(), 1);
        QCOMPARE(model.doc.cells.size(), doc.cells.size());
        const auto merged = model.doc.cell(1, 2);
        QCOMPARE(merged.value("parameter").toString(), "Organization");
        QCOMPARE(merged.value("colSpan").toInt(), 5);
        QCOMPARE(merged.value("numberFormat").toString(), "custom");
        QVERIFY(!merged.contains("textColor") && !merged.contains("backgroundColor"));
        const QJsonObject remaining{{"custom", 7}};
        QCOMPARE(merged.value("borders").toObject(), remaining);
        const auto defaults = ReportDocument::defaultCell(1, 2);
        for (const auto *key : {"font", "wrap", "hAlign", "vAlign"})
            QCOMPARE(merged.value(key), defaults.value(key));
        const auto other = model.doc.cell(43, 0);
        QVERIFY(other.value("template").toBool() && !other.value("wrap").toBool());
        QVERIFY(other.value("textColor").isNull());
        QCOMPARE(other.value("text").toString(), "Total [Suma]");
        const auto after = model.doc.json();
        clear->trigger();
        QCOMPARE(view->history.count(), 1);
        view->history.undo();
        QCOMPARE(model.doc.json(), doc.json());
        view->history.redo();
        QCOMPARE(model.doc.json(), after);
    }
    void formatPainter() {
        JSONDesigner window;
        auto *view = window.findChild<ReportTableView *>("view");
        auto *action = window.findChild<QAction *>("formatPainter");
        QVERIFY(action && !action->isEnabled());
        ReportDocument doc;
        QVERIFY(ReportSerializer::load(reference, doc).isEmpty());
        doc.cells = {};
        doc.positions.clear();
        doc.setField(0, 0, "text", "Sursă");
        doc.setField(0, 0, "font", 1);
        doc.setField(0, 0, "hAlign", "right");
        doc.setField(0, 0, "vAlign", "top");
        doc.setField(0, 0, "wrap", true);
        doc.setField(0, 0, "textColor", "#112233");
        doc.setField(0, 0, "backgroundColor", "#FFCCDD");
        doc.setField(0, 0, "borders", QJsonObject{{"top", 4}, {"extra", 7}});
        doc.setField(1, 1, "colSpan", 2);
        doc.setField(1, 1, "parameter", "Number");
        const QJsonObject numberFormat{{"type", "number"}, {"decimals", 0}, {"extra", "custom"}};
        doc.setField(1, 1, "numberFormat", numberFormat);
        doc.setField(1, 1, "borders", QJsonObject{{"left", 2}, {"extra", 9}});
        doc.setField(1, 1, "unknown", QJsonValue::Null);
        view->display(doc);
        window.show();
        QCoreApplication::processEvents();
        QVERIFY(action->isEnabled());
        QVERIFY(!action->icon().pixmap(20).isNull());
        QToolButton *button = nullptr;
        const auto buttons = window.findChildren<QToolButton *>();
        for (auto *candidate : buttons)
            if (candidate->defaultAction() == action)
                button = candidate;
        QVERIFY(button && button->isVisible());
        const auto point = [view](int row, int col) {
            return view->visualRect(view->table.index(row, col)).center();
        };
        const auto &result = view->table.doc;
        view->setCurrentIndex(view->table.index(0, 0));
        QTest::mouseClick(button, Qt::LeftButton);
        QVERIFY(action->isChecked());
        QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point(1, 1));
        QVERIFY(!action->isChecked());
        QCOMPARE(view->history.count(), 1);
        const auto target = result.cell(1, 1);
        const auto source = doc.cell(0, 0);
        for (const auto *key : {"font", "hAlign", "vAlign", "wrap", "textColor", "backgroundColor"})
            QCOMPARE(target.value(key), source.value(key));
        QCOMPARE(target.value("parameter").toString(), "Number");
        QCOMPARE(target.value("numberFormat").toObject(), numberFormat);
        QVERIFY(target.value("unknown").isNull());
        QCOMPARE(target.value("colSpan").toInt(), 2);
        QVERIFY(result.cell(1, 2).isEmpty());
        const QJsonObject borders{{"top", 4}, {"extra", 9}};
        QCOMPARE(target.value("borders").toObject(), borders);
        view->history.undo();
        QCOMPARE(result.json(), doc.json());
        view->history.redo();
        QCOMPARE(result.cell(1, 1), target);
        view->setCurrentIndex(view->table.index(0, 0));
        QTest::mouseClick(button, Qt::LeftButton);
        QTest::mouseDClick(button, Qt::LeftButton);
        QTest::mouseRelease(button, Qt::LeftButton);
        QVERIFY(action->isChecked());
        QTest::mousePress(view->viewport(), Qt::LeftButton, Qt::NoModifier, point(2, 0));
        QTest::mouseMove(view->viewport(), point(3, 2));
        QTest::mouseRelease(view->viewport(), Qt::LeftButton, Qt::NoModifier, point(3, 2));
        QVERIFY(action->isChecked());
        QCOMPARE(view->history.count(), 2);
        for (int row = 2; row <= 3; ++row)
            for (int col = 0; col <= 2; ++col)
                QCOMPARE(result.cell(row, col).value("font").toInt(), 1);
        view->setCurrentIndex(view->table.index(4, 0));
        QTest::keyClick(view, Qt::Key_Return);
        QCOMPARE(result.cell(4, 0).value("textColor").toString(), "#112233");
        QTest::keyClick(view, Qt::Key_Escape);
        QVERIFY(!action->isChecked());
        view->setCurrentIndex(view->table.index(5, 0));
        action->trigger();
        view->setCurrentIndex(view->table.index(4, 0));
        QTest::keyClick(view, Qt::Key_Return);
        QVERIFY(!result.cell(4, 0).contains("textColor"));
        QVERIFY(result.cell(5, 0).isEmpty());
        QTemporaryDir dir;
        const auto file = dir.filePath("format.json");
        QVERIFY(ReportSerializer::save(file, result).isEmpty());
        action->trigger();
        window.open(file);
        QVERIFY(!action->isChecked());
        QCOMPARE(view->table.doc.cell(1, 1).value("numberFormat").toObject(), numberFormat);
    }
    void cellColors() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto *view = window.findChild<ReportTableView *>("view");
        auto *text = window.findChild<QToolButton *>("textColor");
        auto *background = window.findChild<QToolButton *>("backgroundColor");
        QVERIFY(text && background && text->menu() && background->menu());
        auto &model = view->table;
        const auto original = model.doc.json();
        const auto parameter = model.index(1, 2);
        const auto empty = model.index(43, 0);
        view->setCurrentIndex(parameter);
        QItemSelection selection(parameter, model.index(1, 6));
        selection.select(empty, empty);
        view->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
        const auto choose = [](QToolButton *button, QColor color) {
            QTimer::singleShot(0, button, [color] {
                auto *dialog = qobject_cast<QColorDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                if (!color.isValid()) {
                    dialog->reject();
                    return;
                }
                dialog->setCurrentColor(color);
                dialog->accept();
            });
            button->click();
        };
        choose(text, {});
        background->menu()->actions().first()->trigger();
        QCOMPARE(model.doc.json(), original);
        QCOMPARE(view->history.count(), 0);
        const auto preset = [](QToolButton *button, const QString &code) -> QAction * {
            const auto actions = button->menu()->actions();
            for (auto *action : actions)
                if (action->toolTip() == code && !action->icon().pixmap(16).isNull())
                    return action;
            return nullptr;
        };
        auto *blue = preset(text, "#1565C0");
        auto *yellow = preset(background, "#FFF3CD");
        QVERIFY(blue && yellow);
        blue->trigger();
        yellow->trigger();
        QCOMPARE(view->history.count(), 2);
        const auto paletteResult = model.doc.json();
        view->history.undo();
        view->history.undo();
        QCOMPARE(model.doc.json(), original);
        choose(text, QColor(0x1565C0));
        QCOMPARE(view->history.count(), 1);
        choose(background, QColor(0xFFF3CD));
        QCOMPARE(view->history.count(), 2);
        for (const auto &index : {parameter, empty}) {
            QCOMPARE(index.data(Qt::ForegroundRole).value<QColor>(), QColor(0x1565C0));
            QCOMPARE(index.data(Qt::BackgroundRole).value<QColor>(), QColor(0xFFF3CD));
            const auto cell = index.data(Qt::UserRole).toJsonObject();
            QCOMPARE(cell.value("textColor").toString(), "#1565C0");
            QCOMPARE(cell.value("backgroundColor").toString(), "#FFF3CD");
        }
        QVERIFY(model.doc.cell(1, 3).isEmpty());
        QImage rendered(340, 50, QImage::Format_RGB32);
        rendered.fill(Qt::white);
        QStyleOptionViewItem option;
        option.initFrom(view);
        option.widget = view;
        option.rect = rendered.rect();
        option.state |= QStyle::State_Selected;
        QPainter painter(&rendered);
        view->itemDelegateForIndex(parameter)->paint(&painter, option, parameter);
        painter.end();
        QCOMPARE(rendered.pixelColor(300, 25), QColor(0xFFF3CD));
        bool foundText = false;
        for (int y = 5; y < rendered.height() - 5 && !foundText; ++y) {
            for (int x = 5; x < rendered.width() - 5; ++x) {
                const auto pixel = rendered.pixelColor(x, y);
                if (pixel.red() < 60 && pixel.green() < 135 && pixel.blue() > 170) {
                    foundText = true;
                    break;
                }
            }
        }
        QVERIFY(foundText);
        const auto colored = model.doc.json();
        QCOMPARE(colored, paletteResult);
        QTemporaryDir dir;
        const auto file = dir.filePath("colors.json");
        QVERIFY(ReportSerializer::save(file, model.doc).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(file, loaded).isEmpty());
        QCOMPARE(loaded.json(), colored);
        ReportTableModel preview;
        preview.replace(loaded);
        preview.setPreview({});
        QCOMPARE(preview.index(1, 2).data(Qt::ForegroundRole).value<QColor>(), QColor(0x1565C0));
        text->menu()->actions().first()->trigger();
        QCOMPARE(parameter.data(Qt::ForegroundRole).value<QColor>(), QColor(0x156EB3));
        QVERIFY(!model.doc.cell(1, 2).contains("textColor"));
        QCOMPARE(parameter.data(Qt::BackgroundRole).value<QColor>(), QColor(0xFFF3CD));
        background->menu()->actions().first()->trigger();
        QVERIFY(!model.doc.cell(1, 2).contains("backgroundColor"));
        for (int i = 0; i < 4; ++i)
            view->history.undo();
        QCOMPARE(model.doc.json(), original);
        QVERIFY(!window.isWindowModified());
        view->history.redo();
        view->history.redo();
        QCOMPARE(model.doc.json(), colored);
        loaded.setField(1, 2, "textColor", QJsonValue::Null);
        loaded.setField(1, 2, "backgroundColor", "#abcdef");
        QVERIFY(ReportSerializer::save(file, loaded).isEmpty());
        ReportDocument checked;
        QVERIFY(ReportSerializer::load(file, checked).isEmpty());
        QCOMPARE(checked.json(), loaded.json());
        for (const auto &bad : QJsonArray{"red", "#FFF", "#AA123456", "#12345G", 123}) {
            loaded.setField(1, 2, "textColor", bad);
            QVERIFY(ReportSerializer::save(file, loaded).contains("textColor"));
        }
    }
    void fitWholeReport() {
        JSONDesigner window;
        auto *action = window.findChild<QAction *>("fitReport");
        QVERIFY(action && !action->isEnabled());
        QVERIFY(window.findChild<QMenu *>("viewMenu")->actions().contains(action));
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        QVERIFY(action->isEnabled());
        auto *view = window.findChild<ReportTableView *>("view");
        const auto original = view->table.doc.json();
        view->setZoom(125);
        view->setColumnWidth(2, 4);
        view->setRowHeight(1, 4);
        view->selectRow(6);
        const auto selection = view->selectionModel()->selection();
        const int before = view->history.index();
        action->trigger();
        QVERIFY(view->columnWidth(2) > 4);
        QVERIFY(view->rowHeight(1) > 4);
        QCOMPARE(view->selectionModel()->selection(), selection);
        QCOMPARE(view->zoom(), 125);
        QCOMPARE(view->history.index(), before + 1);
        const auto fitted = view->table.doc.json();
        view->history.setIndex(0);
        QCOMPARE(view->table.doc.json(), original);
        view->setZoom(75);
        action->trigger();
        QCOMPARE(view->table.doc.json(), fitted);
        view->history.undo();
        QVERIFY(!window.isWindowModified());
    }
    void fitSectionContents() {
        ReportDocument doc;
        QVERIFY(ReportSerializer::load(reference, doc).isEmpty());
        doc.cells = {};
        doc.positions.clear();
        doc.setField(0, 0, "text", "Total");
        doc.setField(1, 2, "text", "Organizația și adresa de livrare pentru factura curentă");
        doc.setField(1, 2, "wrap", true);
        doc.setField(2, 1, "text", "A\nB\nC");
        doc.setField(3, 3, "text", "Text suficient de lung pentru două coloane unite");
        doc.setField(3, 3, "colSpan", 2);
        ReportTableView view;
        view.resize(900, 500);
        view.display(doc);
        view.show();
        QCoreApplication::processEvents();
        auto *rows = view.verticalHeader();
        auto *columns = view.horizontalHeader();
        const auto edge = [](QHeaderView *header, int index) {
            const int pos = header->sectionViewportPosition(index) + header->sectionSize(index) - 1;
            const auto point = header->orientation() == Qt::Vertical
                                   ? QPoint(header->viewport()->width() - 6, pos)
                                   : QPoint(pos, header->viewport()->height() / 2);
            QTest::mouseDClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        };
        const int h = view.rowHeight(1);
        const int otherWidth = view.columnWidth(4);
        const int w = view.columnWidth(1);
        view.setColumnWidth(2, 75);
        view.selectRow(1);
        edge(rows, 1);
        QVERIFY(view.rowHeight(1) > h);
        const int wrapped = view.rowHeight(1);
        edge(rows, 2);
        QVERIFY(view.rowHeight(2) >= 3 * view.fontMetrics().height());
        QCOMPARE(view.rowHeight(1), wrapped);
        view.selectColumn(0);
        view.selectionModel()->select(view.table.index(0, 2),
                                      QItemSelectionModel::Select | QItemSelectionModel::Columns);
        edge(columns, 0);
        QVERIFY(view.columnWidth(0) < w);
        QVERIFY(view.columnWidth(2) > w);
        QCOMPARE(view.columnWidth(1), w);
        edge(rows, 1);
        QVERIFY(view.rowHeight(1) < wrapped);
        view.clearSelection();
        edge(columns, 3);
        QVERIFY(view.columnWidth(3) > w);
        QCOMPARE(view.columnWidth(4), otherWidth);
        const int fitted = view.columnWidth(3);
        view.setZoom(150);
        view.setZoom(100);
        QCOMPARE(view.columnWidth(3), fitted);
        QVERIFY(view.history.canUndo());
        view.history.setIndex(0);
        QCOMPARE(view.table.doc.json(), doc.json());
    }
    void headerMenus() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto *view = window.findChild<ReportTableView *>("view");
        auto *rows = view->verticalHeader();
        auto *columns = view->horizontalHeader();
        const auto &doc = view->table.doc;
        const auto original = doc.json();
        const auto point = [](QHeaderView *header, int i) {
            const int mid = header->sectionViewportPosition(i) + header->sectionSize(i) / 2;
            return header->orientation() == Qt::Vertical
                       ? QPoint(header->viewport()->width() - 5, mid)
                       : QPoint(mid, header->viewport()->height() / 2);
        };
        const auto invoke = [&point](QHeaderView *header, int i, int action, int count) {
            const auto pos = point(header, i);
            auto *target = header->viewport();
            QTimer::singleShot(0, target, [action, count] {
                auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                QVERIFY(menu);
                const auto actions = menu->actions();
                if (actions.size() != 5) {
                    menu->close();
                    QFAIL("Meniu de antet incorect");
                }
                auto *item = actions.at(action);
                if (!item->isEnabled() || !item->text().contains(QString::number(count))) {
                    menu->close();
                    QFAIL("Selecție incorectă în meniu");
                }
                menu->setActiveAction(item);
                QTest::keyClick(menu, Qt::Key_Return);
            });
            QContextMenuEvent event(QContextMenuEvent::Mouse, pos, target->mapToGlobal(pos));
            QApplication::sendEvent(target, &event);
        };
        QTest::mouseClick(rows->viewport(), Qt::LeftButton, Qt::NoModifier, point(rows, 2));
        QTest::mouseClick(rows->viewport(), Qt::LeftButton, Qt::ShiftModifier, point(rows, 3));
        QTest::mouseClick(rows->viewport(), Qt::LeftButton, Qt::ControlModifier, point(rows, 6));
        const int defaultHeight = rows->defaultSectionSize();
        view->setRowHeight(2, defaultHeight + 10);
        view->setRowHeight(5, defaultHeight + 7);
        view->setZoom(150);
        invoke(rows, 2, 4, 3);
        QVERIFY(view->rowHeight(2) != qRound((defaultHeight + 10) * 1.5));
        invoke(rows, 2, 3, 3);
        for (int index : {2, 3, 6})
            QCOMPARE(view->rowHeight(index), rows->defaultSectionSize());
        view->setZoom(100);
        QCOMPARE(view->rowHeight(6), defaultHeight);
        QCOMPARE(view->rowHeight(5), defaultHeight + 7);
        QVERIFY(view->history.canUndo());
        view->history.setIndex(0);
        QCOMPARE(doc.json(), original);
        QSignalSpy resets(&view->table, &QAbstractItemModel::modelReset);
        invoke(rows, 2, 0, 3);
        QCOMPARE(doc.rows, 48);
        QCOMPARE(resets.count(), 1);
        QCOMPARE(view->history.count(), 1);
        QCOMPARE(doc.root.value("areas").toObject().value("Row").toArray().first().toInt(), 20);
        QCOMPARE(doc.images().first().bounds.height(), 6);
        const auto inserted = doc.json();
        view->history.undo();
        QCOMPARE(doc.json(), original);
        view->history.redo();
        QCOMPARE(doc.json(), inserted);
        view->history.undo();

        auto *selection = view->selectionModel();
        const auto select = [view, selection](int row, int column, QItemSelectionModel::SelectionFlags flags) {
            selection->select(view->table.index(row, column), flags);
        };
        select(2, 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        select(17, 0, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        invoke(rows, 2, 1, 2);
        QCOMPARE(doc.rows, 43);
        QVERIFY(!doc.root.value("areas").toObject().contains("Row"));
        QCOMPARE(doc.images().first().bounds.height(), 3);
        view->history.undo();
        QCOMPARE(doc.json(), original);

        const auto selectColumns = [&select] {
            select(0, 3, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Columns);
            select(0, 4, QItemSelectionModel::Select | QItemSelectionModel::Columns);
            select(0, 8, QItemSelectionModel::Select | QItemSelectionModel::Columns);
        };
        selectColumns();
        const int defaultWidth = columns->defaultSectionSize();
        view->setColumnWidth(3, defaultWidth + 15);
        invoke(columns, 3, 4, 3);
        QVERIFY(view->columnWidth(3) != defaultWidth + 15);
        invoke(columns, 3, 3, 3);
        for (int index : {3, 4, 8})
            QCOMPARE(view->columnWidth(index), defaultWidth);
        view->history.setIndex(0);
        QCOMPARE(doc.json(), original);
        QVERIFY(view->history.isClean());
        invoke(columns, 3, 0, 3);
        QCOMPARE(doc.columns(), 14);
        QCOMPARE(view->columnSpan(1, 2), 7);
        QCOMPARE(doc.images().first().bounds, QRect(9, 1, 5, 4));
        view->history.undo();
        selectColumns();
        invoke(columns, 3, 1, 3);
        QCOMPARE(doc.columns(), 8);
        QCOMPARE(view->columnSpan(1, 2), 3);
        QCOMPARE(doc.images().first().bounds, QRect(5, 1, 3, 4));
        QTemporaryDir dir;
        const auto file = dir.filePath("sections.json");
        QVERIFY(ReportSerializer::save(file, doc).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(file, loaded).isEmpty());
        QCOMPARE(loaded.json(), doc.json());
        view->history.undo();
        QCOMPARE(doc.json(), original);

        selectColumns();
        invoke(columns, 0, 1, 1);
        QCOMPARE(doc.columns(), 10);
        QCOMPARE(doc.root.value("columns").toArray().first(), original.value("columns").toArray().at(1));
        view->history.undo();
        QVERIFY(view->history.isClean());
        auto copy = doc;
        QVERIFY(!copy.changeSections(Qt::Horizontal, QBitArray(doc.columns(), true), false));
        QBitArray allDeclared(doc.rows);
        allDeclared.fill(true, 0, 43);
        QVERIFY(!copy.changeSections(Qt::Vertical, allDeclared, false));
        allDeclared.setBit(44);
        QVERIFY(!copy.changeSections(Qt::Vertical, allDeclared, true));
        QCOMPARE(copy.json(), original);
    }
    void templateFormatDialog() {
        using Type = ReportNumberFormat::Type;
        JSONDesigner window;
        window.open(reference);
        auto *view = window.findChild<ReportTableView *>("view");
        auto doc = ReportDocument::create(1, 1, 12, 160);
        doc.root.insert("locale", "ro_MD");
        doc.setField(0, 0, "template", true);
        doc.setField(0, 0, "text", "Factura nr. [Number] din [Date], suma [Total]");
        view->display(doc);
        window.show();
        view->setFocus();
        QCoreApplication::processEvents();
        view->setCurrentIndex(view->table.index(0, 0));
        const auto original = doc.json();
        const auto expected = QStringLiteral("Factura nr. 000125 din 16 decembrie 2026, suma 12 345,50 MDL");
        int visits = 0;
        for (int step = 0; step < 4; ++step) {
            QTimer::singleShot(0, &window, [step, &visits, expected] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QTimer::singleShot(3000, dialog, &QDialog::reject);
                auto *target = dialog->findChild<QComboBox *>("formatParameter");
                auto *type = dialog->findChild<QComboBox *>("formatType");
                auto *locale = dialog->findChild<QComboBox *>("templateLocale");
                auto *example = dialog->findChild<QLabel *>("templateExample");
                auto *sample = dialog->findChild<ReportTableView *>("sample");
                auto *ok = dialog->findChild<QDialogButtonBox *>("buttons")->button(QDialogButtonBox::Ok);
                QVERIFY(target && type && locale && example && sample && ok);
                QCOMPARE(target->count(), 3);
                QCOMPARE(target->currentData().toString(), "Number");
                QCOMPARE(type->findData(int(Type::Template)), -1);
                const auto choose = [type](Type t) { type->setCurrentIndex(type->findData(int(t))); };
                if (step < 2) {
                    choose(Type::Number);
                    dialog->findChild<QSpinBox *>("decimals")->setValue(0);
                    dialog->findChild<QSpinBox *>("minimumIntegerDigits")->setValue(6);
                    dialog->findChild<QCheckBox *>("grouping")->setChecked(false);
                    QCOMPARE(example->text(), "Factura nr. 000125 din [Date], suma [Total]");
                    target->setCurrentIndex(1);
                    choose(Type::Date);
                    dialog->findChild<QComboBox *>("pattern")->setCurrentText("d MMMM yyyy");
                    locale->setCurrentText("en_US");
                    QVERIFY(example->text().contains("16 December 2026"));
                    locale->setCurrentText("ro_MD");
                    target->setCurrentIndex(2);
                    choose(Type::Currency);
                    auto *currency = dialog->findChild<QComboBox *>("currency");
                    currency->setCurrentText("");
                    QVERIFY(!ok->isEnabled() && !target->isEnabled());
                    currency->setCurrentText("MDL");
                    QVERIFY(ok->isEnabled() && target->isEnabled());
                    auto *group = dialog->findChild<QComboBox *>("groupSeparator");
                    group->setCurrentIndex(group->findData(QStringLiteral(" ")));
                    target->setCurrentIndex(0);
                }
                QCOMPARE(type->currentData().toInt(), int(Type::Number));
                QCOMPARE(dialog->findChild<QSpinBox *>("minimumIntegerDigits")->value(), 6);
                QCOMPARE(example->text(), expected);
                QCOMPARE(sample->table.index(0, 0).data().toString(), expected);
                if (step == 3) {
                    choose(Type::Automatic);
                    QVERIFY(example->text().startsWith("Factura nr. [Number]"));
                }
                ++visits;
                if (step == 0)
                    dialog->reject();
                else
                    ok->click();
            });
            if (!step) {
                QTest::keyClick(view, Qt::Key_1, Qt::ControlModifier);
                QTest::keyRelease(view, Qt::Key_Control, Qt::NoModifier);
            } else {
                window.findChild<QAction *>("formatCells")->trigger();
            }
            QCOMPARE(visits, step + 1);
            if (step == 0) {
                QCOMPARE(view->table.doc.json(), original);
                QCOMPARE(view->history.count(), 0);
            } else if (step < 3) {
                QCOMPARE(view->history.count(), 1);
                const auto saved = view->table.doc.json();
                const auto cell = view->table.doc.cell(0, 0);
                const auto format = cell.value("numberFormat").toObject();
                QCOMPARE(format.value("type").toString(), "template");
                QCOMPARE(format.value("locale").toString(), "ro_MD");
                QCOMPARE(format.value("parameters").toObject().size(), 3);
                QCOMPARE(cell.value("text"), doc.cell(0, 0).value("text"));
                view->history.undo();
                QCOMPARE(view->table.doc.json(), original);
                view->history.redo();
                QCOMPARE(view->table.doc.json(), saved);
                view->setCurrentIndex(view->table.index(0, 0));
            } else {
                const auto format = view->table.doc.cell(0, 0).value("numberFormat").toObject();
                const auto children = format.value("parameters").toObject();
                QVERIFY(children.value("Number").isNull());
                QCOMPARE(children.value("Date").toObject().value("pattern").toString(), "d MMMM yyyy");
                QCOMPARE(children.value("Total").toObject().value("currency").toString(), "MDL");
            }
        }
    }

    void mixedTemplateFormats() {
        JSONDesigner window;
        window.open(reference);
        auto *view = window.findChild<ReportTableView *>("view");
        auto doc = ReportDocument::create(4, 1, 12, 160);
        doc.root.insert("locale", "ro_MD");
        for (int row = 0; row < 3; ++row) {
            doc.setField(row, 0, "template", true);
            doc.setField(row, 0, "text", row == 2 ? "[Different]" : "[A] [B] [A]");
        }
        const QJsonObject oldA{{"type", "number"}, {"extra", QJsonValue::Null}};
        const QJsonObject oldB{{"type", "date"}, {"pattern", "yyyy"}};
        const QJsonObject fields{{"A", oldA}, {"B", oldB}, {"Legacy", QJsonValue::Null}};
        doc.setField(0, 0, "numberFormat", QJsonObject{{"type", "template"}, {"keep", 5}, {"parameters", fields}});
        doc.setField(1, 0, "numberFormat", QJsonObject{{"type", "number"}, {"decimals", 3}});
        doc.setField(3, 0, "parameter", "A");
        view->display(doc);
        window.show();
        QCoreApplication::processEvents();
        QTimer::singleShot(0, &window, [] {
            auto *preview = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(preview);
            QTimer::singleShot(3000, preview, &QDialog::reject);
            auto *names = preview->findChild<QListWidget *>("names");
            QCOMPARE(names->currentItem()->text(), "A");
            auto *type = preview->findChild<QComboBox *>("parameterType");
            type->setCurrentIndex(type->findData(int(QMetaType::Double)));
            preview->findChild<QPlainTextEdit *>("value")->setPlainText("42,75");
            preview->accept();
        });
        window.findChild<QAction *>("previewParameters")->trigger();
        auto &model = view->table;
        view->setCurrentIndex(model.index(0, 0));
        const QItemSelection selection(model.index(0, 0), model.index(3, 0));
        view->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
        QTimer::singleShot(0, &window, [] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(3000, dialog, &QDialog::reject);
            auto *target = dialog->findChild<QComboBox *>("formatParameter");
            auto *type = dialog->findChild<QComboBox *>("formatType");
            QCOMPARE(target->count(), 2);
            QCOMPARE(type->currentData().toInt(), -1);
            type->setCurrentIndex(type->findData(int(ReportNumberFormat::Type::Currency)));
            auto *example = dialog->findChild<QLabel *>("templateExample");
            QCOMPARE(example->text(), "42,75 MDL 2026 42,75 MDL");
            target->setCurrentIndex(1);
            QCOMPARE(type->currentData().toInt(), -1);
            target->setCurrentIndex(0);
            QCOMPARE(type->currentData().toInt(), int(ReportNumberFormat::Type::Currency));
            QCOMPARE(example->text(), "42,75 MDL 2026 42,75 MDL");
            dialog->accept();
        });
        window.findChild<QAction *>("formatCells")->trigger();
        QCOMPARE(view->history.count(), 1);
        const auto first = model.doc.cell(0, 0).value("numberFormat").toObject();
        const auto children = first.value("parameters").toObject();
        QCOMPARE(first.value("keep").toInt(), 5);
        QVERIFY(children.value("A").toObject().value("extra").isNull());
        QCOMPARE(children.value("B").toObject(), oldB);
        QVERIFY(children.value("Legacy").isNull());
        const auto second = model.doc.cell(1, 0).value("numberFormat").toObject();
        const auto other = second.value("parameters").toObject();
        QCOMPARE(other.value("A").toObject().value("type").toString(), "currency");
        QCOMPARE(other.value("B").toObject().value("decimals").toInt(), 3);
        QCOMPARE(model.doc.cell(2, 0), doc.cell(2, 0));
        QCOMPARE(model.doc.cell(3, 0), doc.cell(3, 0));
        QTemporaryDir dir;
        const auto file = dir.filePath("templates.json");
        QVERIFY(ReportSerializer::save(file, model.doc).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(file, loaded).isEmpty());
        QCOMPARE(loaded.json(), model.doc.json());
        view->history.undo();
        QCOMPARE(model.doc.json(), doc.json());
    }

    void numberFormatDialog() {
        using Type = ReportNumberFormat::Type;
        JSONDesigner window;
        window.open(reference);
        auto *view = window.findChild<ReportTableView *>("view");
        auto doc = ReportDocument::create(2, 2, 10, 45);
        doc.root.insert("locale", "ro_MD");
        doc.setField(0, 0, "parameter", "Sum");
        doc.setField(0, 0, "numberFormat", QJsonObject{{"type", "number"}, {"extra", 17}});
        doc.setField(1, 1, "numberFormat", QJsonObject{{"type", "date"}, {"keep", QJsonValue::Null}});
        view->display(doc);
        window.show();
        view->setFocus();
        QCoreApplication::processEvents();
        auto &model = view->table;
        const auto first = model.index(0, 0);
        const auto last = model.index(1, 1);
        view->setCurrentIndex(first);
        view->selectionModel()->select(last, QItemSelectionModel::Select);
        const auto original = doc.json();
        int visits = 0;
        for (int step = 0; step < 5; ++step) {
            QTimer::singleShot(0, &window, [step, &visits] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QTimer::singleShot(3000, dialog, &QDialog::reject);
                auto *tabs = dialog->findChild<QTabWidget *>("formatTabs");
                auto *type = dialog->findChild<QComboBox *>("formatType");
                auto *locale = dialog->findChild<QComboBox *>("formatLocale");
                auto *example = dialog->findChild<QLabel *>("formatExample");
                auto *decimals = dialog->findChild<QSpinBox *>("decimals");
                auto *ok = dialog->findChild<QDialogButtonBox *>("buttons")->button(QDialogButtonBox::Ok);
                QVERIFY(type && locale && example && decimals && ok);
                QCOMPARE(tabs->currentWidget()->objectName(), "numberFormatTab");
                const auto choose = [type](Type value) { type->setCurrentIndex(type->findData(int(value))); };
                if (step < 3) {
                    QCOMPARE(type->currentData().toInt(), -1);
                    if (step != 0) {
                        choose(Type::Date);
                        auto *pattern = dialog->findChild<QComboBox *>("pattern");
                        pattern->setCurrentText("d MMMM yyyy");
                        QCOMPARE(example->text(), "16 decembrie 2026");
                        locale->setCurrentText("en_US");
                        QCOMPARE(example->text(), "16 December 2026");
                        choose(Type::Time);
                        QCOMPARE(example->text(), "14:35:20");
                        choose(Type::DateTime);
                        QCOMPARE(example->text(), "16.12.2026 14:35:20");
                        choose(Type::Boolean);
                        dialog->findChild<QLineEdit *>("trueText")->setText("Da");
                        QVERIFY(example->text().contains("Da"));
                        choose(Type::Percent);
                        QVERIFY(example->text().contains("20.00 %"));
                        choose(Type::Currency);
                        locale->setCurrentText("bad");
                        QVERIFY(!ok->isEnabled());
                        locale->setCurrentText("ro_MD");
                        decimals->setValue(3);
                        dialog->findChild<QComboBox *>("decimalSeparator")->setCurrentText(",");
                        auto *group = dialog->findChild<QComboBox *>("groupSeparator");
                        group->setCurrentText(",");
                        QVERIFY(!ok->isEnabled());
                        group->setCurrentIndex(group->findData(QStringLiteral(" ")));
                        dialog->findChild<QComboBox *>("negativeStyle")->setCurrentIndex(1);
                        dialog->findChild<QCheckBox *>("replaceZero")->setChecked(true);
                        dialog->findChild<QLineEdit *>("zeroText")->setText("—");
                        QVERIFY(ok->isEnabled());
                        QVERIFY(example->text().contains("(12 345,500 MDL)"));
                        QVERIFY(example->text().endsWith("—"));
                        auto *sample = dialog->findChild<ReportTableView *>("sample");
                        QCOMPARE(sample->table.index(0, 0).data().toString(), "12 345,500 MDL");
                        auto *position = dialog->findChild<QComboBox *>("currencyPosition");
                        QCoreApplication::processEvents();
                        QStyleOptionComboBox option;
                        option.initFrom(position);
                        const auto area = position->style()->subControlRect(
                            QStyle::CC_ComboBox, &option, QStyle::SC_ComboBoxEditField, position);
                        QVERIFY(area.width() >= position->fontMetrics().horizontalAdvance(position->currentText()));
                    }
                } else {
                    QCOMPARE(type->currentData().toInt(), int(Type::Currency));
                    QCOMPARE(decimals->value(), 3);
                    if (step == 4)
                        choose(Type::Automatic);
                }
                ++visits;
                if (step == 1)
                    dialog->reject();
                else
                    ok->click();
            });
            window.findChild<QAction *>("formatCells")->trigger();
            QCOMPARE(visits, step + 1);
            if (step < 2) {
                QCOMPARE(view->history.count(), 0);
                QCOMPARE(model.doc.json(), original);
            } else if (step == 2) {
                QCOMPARE(view->history.count(), 1);
                const auto a = model.doc.cell(0, 0).value("numberFormat").toObject();
                const auto b = model.doc.cell(1, 1).value("numberFormat").toObject();
                QCOMPARE(a.value("extra").toInt(), 17);
                QVERIFY(b.value("keep").isNull());
                QVERIFY(!b.contains("extra") && !a.contains("keep"));
                QCOMPARE(b.value("type").toString(), "currency");
                QVERIFY(model.doc.cell(0, 1).isEmpty());
                const auto after = model.doc.json();
                QTemporaryDir dir;
                const auto file = dir.filePath("selection.json");
                QVERIFY(ReportSerializer::save(file, model.doc).isEmpty());
                ReportDocument restored;
                QVERIFY(ReportSerializer::load(file, restored).isEmpty());
                QCOMPARE(restored.json(), after);
                view->history.undo();
                QCOMPARE(model.doc.json(), original);
                view->history.redo();
                QCOMPARE(model.doc.json(), after);
                view->setCurrentIndex(first);
                view->selectionModel()->select(first, QItemSelectionModel::ClearAndSelect);
            } else if (step == 3) {
                QCOMPARE(view->history.count(), 1);
            } else {
                QCOMPARE(view->history.count(), 2);
                QVERIFY(model.doc.cell(0, 0).value("numberFormat").isNull());
                QCOMPARE(model.doc.cell(0, 0).value("parameter").toString(), "Sum");
            }
        }
    }

    void cellFormatDialog() {
        JSONDesigner window;
        window.open(reference);
        auto *view = window.findChild<ReportTableView *>("view");
        auto *action = window.findChild<QAction *>("formatCells");
        QVERIFY(action && view->actions().contains(action));
        QVERIFY(window.findChild<QMenu *>("editMenu")->actions().contains(action));
        auto &model = view->table;
        auto doc = model.doc;
        doc.setField(43, 0, "font", 1);
        doc.setField(43, 0, "parameter", "Sum");
        doc.setField(43, 0, "colSpan", 2);
        doc.setField(43, 0, "textColor", "#112233");
        doc.setField(43, 0, "borders", QJsonObject{{"top", 97}, {"extra", 1}});
        doc.setField(44, 2, "font", 2);
        doc.setField(44, 2, "text", "Total");
        doc.setField(44, 2, "hAlign", "right");
        doc.setField(44, 2, "borders", QJsonObject{{"top", 97}, {"bottom", 4}});
        view->display(doc);
        window.show();
        view->setFocus();
        QCoreApplication::processEvents();
        const auto first = model.index(43, 0);
        const auto second = model.index(44, 2);
        view->setCurrentIndex(first);
        QItemSelection selection(first, model.index(43, 1));
        selection.select(second, second);
        view->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
        const auto operate = [&window, &model, &doc](bool accept) {
            QTimer::singleShot(0, &window, [&model, &doc, accept] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QTimer::singleShot(2000, dialog, &QDialog::reject);
                auto *sample = dialog->findChild<ReportTableView *>("sample");
                auto *size = dialog->findChild<QDoubleSpinBox *>("points");
                auto *bold = dialog->findChild<QCheckBox *>("bold");
                auto *align = dialog->findChild<QComboBox *>("horizontal");
                auto *top = dialog->findChild<QComboBox *>("topBorder");
                auto *bottom = dialog->findChild<QComboBox *>("bottomBorder");
                auto *left = dialog->findChild<QComboBox *>("leftBorder");
                auto *tabs = dialog->findChild<QTabWidget *>("formatTabs");
                QVERIFY(sample && size && bold && align && top && bottom && left && tabs);
                QSignalSpy resets(&sample->table, &QAbstractItemModel::modelReset);
                QCOMPARE(tabs->count(), 5);
                QCOMPARE(size->text(), "Mixt");
                QCOMPARE(bold->checkState(), Qt::PartiallyChecked);
                QCOMPARE(align->currentIndex(), -1);
                QCOMPARE(top->currentData().toInt(), 97);
                QCOMPARE(bottom->currentIndex(), -1);
                size->setValue(12.75);
                align->setCurrentIndex(align->findData("center"));
                left->setCurrentIndex(left->findData(5));
                tabs->setCurrentWidget(dialog->findChild<QWidget *>("colorsTab"));
                dialog->findChild<QPushButton *>("foregroundReset")->click();
                QTimer::singleShot(0, dialog, [] {
                    auto *picker = qobject_cast<QColorDialog *>(QApplication::activeModalWidget());
                    QVERIFY(picker);
                    picker->setCurrentColor(QColor(0xABCDEF));
                    picker->accept();
                });
                dialog->findChild<QPushButton *>("background")->click();
                QCOMPARE(resets.count(), 0);
                const auto cell = sample->table.doc.cell(0, 0);
                QCOMPARE(cell.value("hAlign").toString(), "center");
                QCOMPARE(cell.value("borders").toObject().value("left").toInt(), 5);
                QVERIFY(!cell.contains("textColor"));
                QCOMPARE(cell.value("backgroundColor").toString(), "#ABCDEF");
                QCOMPARE(sample->table.index(0, 0).data(Qt::FontRole).value<QFont>().pointSizeF(), 12.75);
                QCOMPARE(sample->history.count(), 0);
                QCOMPARE(model.doc.json(), doc.json());
                dialog->findChild<QDialogButtonBox *>("buttons")
                    ->button(accept ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel)->click();
            });
        };
        operate(false);
        QTest::keyClick(view, Qt::Key_1, Qt::ControlModifier);
        QTest::keyRelease(view, Qt::Key_Control, Qt::NoModifier);
        QCOMPARE(view->history.count(), 0);
        QCOMPARE(model.doc.json(), doc.json());
        QSignalSpy changes(&model, &QAbstractItemModel::dataChanged);
        operate(true);
        action->trigger();
        QCOMPARE(changes.count(), 1);
        QCOMPARE(view->history.count(), 1);
        QCOMPARE(first.data(Qt::FontRole).value<QFont>().pointSizeF(), 12.75);
        QVERIFY(!first.data(Qt::FontRole).value<QFont>().bold());
        QVERIFY(second.data(Qt::FontRole).value<QFont>().bold());
        QCOMPARE(model.doc.cell(43, 0).value("parameter").toString(), "Sum");
        QCOMPARE(view->columnSpan(43, 0), 2);
        QVERIFY(model.doc.cell(43, 1).isEmpty());
        QVERIFY(!model.doc.cell(43, 0).contains("textColor"));
        const QJsonObject edges{{"top", 97}, {"left", 5}, {"extra", 1}};
        QCOMPARE(model.doc.cell(43, 0).value("borders").toObject(), edges);
        QCOMPARE(model.doc.cell(44, 2).value("borders").toObject().value("bottom").toInt(), 4);
        QCOMPARE(model.doc.cell(44, 2).value("hAlign").toString(), "center");
        QCOMPARE(second.data(Qt::BackgroundRole).value<QColor>(), QColor(0xABCDEF));
        const auto applied = model.doc.json();
        view->history.undo();
        QCOMPARE(model.doc.json(), doc.json());
        view->history.redo();
        QCOMPARE(model.doc.json(), applied);
        view->history.undo();
    }
    void mixedSelectionFormatting() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        auto *view = window.findChild<ReportTableView *>("view");
        auto *text = window.findChild<QToolButton *>("textColor");
        auto *fill = window.findChild<QToolButton *>("backgroundColor");
        auto *codes = window.findChild<QComboBox *>("borderCodes");
        auto *info = window.findChild<QLabel *>("borderInfo");
        const auto button = [&window](const QString &name) -> QToolButton * {
            const auto buttons = window.findChildren<QToolButton *>();
            for (auto *item : buttons)
                if (item->defaultAction() && item->defaultAction()->objectName() == name)
                    return item;
            return nullptr;
        };
        auto *left = button("align_left");
        auto *right = button("align_right");
        auto *top = button("align_vertical_top");
        auto *bottom = button("align_vertical_bottom");
        auto *edge = button("border_right");
        QVERIFY(text && fill && codes && info && left && right && top && bottom && edge);
        auto &model = view->table;
        auto doc = model.doc;
        doc.setField(43, 0, "colSpan", 2);
        doc.setField(43, 0, "hAlign", "right");
        doc.setField(43, 0, "vAlign", "top");
        doc.setField(43, 0, "textColor", "#234ABC");
        doc.setField(43, 0, "backgroundColor", "#EEFFEE");
        doc.setField(43, 0, "borders", QJsonObject{{"right", 0}, {"left", 2}});
        doc.setField(44, 2, "vAlign", "top");
        doc.setField(44, 2, "textColor", "#234abc");
        doc.setField(44, 2, "borders", QJsonObject{{"left", 2}});
        view->display(doc);
        const auto first = model.index(43, 0);
        view->setCurrentIndex(first);
        codes->setCurrentIndex(codes->findData(4));
        auto *selection = view->selectionModel();
        selection->select(QItemSelection(first, model.index(43, 1)), QItemSelectionModel::ClearAndSelect);
        QVERIFY(right->isChecked() && !fill->property("mixed").toBool());
        selection->select(model.index(44, 2), QItemSelectionModel::Select);
        QVERIFY(!left->isChecked() && !right->isChecked());
        QVERIFY(left->property("mixed").toBool() && right->property("mixed").toBool());
        QVERIFY(top->isChecked() && !top->property("mixed").toBool());
        QVERIFY(!text->property("mixed").toBool() && fill->property("mixed").toBool());
        QVERIFY(edge->property("mixed").toBool());
        QVERIFY(info->text().contains("Mixt"));
        QCOMPARE(codes->currentData().toInt(), 4);
        selection->select(model.index(44, 4), QItemSelectionModel::Select);
        QVERIFY(text->property("mixed").toBool());
        QVERIFY(top->property("mixed").toBool() && bottom->property("mixed").toBool());
        QCOMPARE(model.doc.json(), doc.json());
        QCOMPARE(view->history.count(), 0);
        left->click();
        QVERIFY(left->isChecked() && !left->property("mixed").toBool());
        edge->click();
        QVERIFY(!edge->property("mixed").toBool());
        QCOMPARE(codes->currentData().toInt(), 4);
        view->formatSelection("backgroundColor", "#ABCDEF");
        QVERIFY(!fill->property("mixed").toBool());
        view->history.setIndex(0);
        QCOMPARE(model.doc.json(), doc.json());
        QVERIFY(fill->property("mixed").toBool() && edge->property("mixed").toBool());
        QVERIFY(left->property("mixed").toBool());
    }
    void fontControls() {
        JSONDesigner window;
        window.open(reference);
        auto *view = window.findChild<ReportTableView *>("view");
        auto &model = view->table;
        auto doc = model.doc;
        doc.setField(43, 0, "font", 1);
        doc.setField(43, 0, "text", "Exemplu");
        doc.setField(43, 1, "font", 2);
        doc.setField(43, 2, "font", 1);
        view->display(doc);
        window.show();
        QCoreApplication::processEvents();
        auto *family = window.findChild<QFontComboBox *>("fontFamily");
        auto *size = window.findChild<QDoubleSpinBox *>("fontSize");
        auto *increase = window.findChild<QToolButton *>("increaseFont");
        auto *decrease = window.findChild<QToolButton *>("decreaseFont");
        QVERIFY(family && size && increase && decrease);
        QVERIFY(family->isVisible() && size->isVisible() && increase->isVisible());
        const auto first = model.index(43, 0);
        const auto second = model.index(43, 1);
        view->setCurrentIndex(first);
        QCOMPARE(family->currentText(), "Arial");
        QCOMPARE(size->value(), 8.3);
        QCOMPARE(first.data(Qt::FontRole).value<QFont>().pointSizeF(), 8.3);
        QStyleOptionViewItem option;
        option.initFrom(view);
        option.widget = view;
        auto *delegate = view->itemDelegateForIndex(first);
        const auto normal = delegate->sizeHint(option, first);
        view->setZoom(200);
        QVERIFY(delegate->sizeHint(option, first).height() > normal.height());
        QCOMPARE(size->value(), 8.3);
        QCOMPARE(model.doc.json(), doc.json());
        view->selectionModel()->select(QItemSelection(first, second),
                                       QItemSelectionModel::ClearAndSelect);
        QCOMPARE(family->currentText(), "Arial");
        QCOMPARE(size->text(), "Mixt");
        auto *bold = window.findChild<QAction *>("font_bold");
        QVERIFY(bold && !bold->isChecked());
        QVERIFY(view->history.isClean());
        bold->trigger();
        QVERIFY(bold->isChecked());
        QVERIFY(first.data(Qt::FontRole).value<QFont>().bold());
        view->history.undo();
        QVERIFY(!bold->isChecked());
        increase->click();
        QCOMPARE(view->history.count(), 1);
        QCOMPARE(size->text(), "Mixt");
        QCOMPARE(first.data(Qt::FontRole).value<QFont>().pointSizeF(), 9.3);
        QCOMPARE(second.data(Qt::FontRole).value<QFont>().pointSizeF(), 12.3);
        QCOMPARE(model.doc.cell(43, 2).value("font").toInt(), 1);
        decrease->click();
        QCOMPARE(model.doc.cell(43, 0).value("font").toInt(), 1);
        QCOMPARE(model.doc.cell(43, 1).value("font").toInt(), 2);
        size->setValue(10.75);
        QCOMPARE(size->value(), 10.75);
        QCOMPARE(first.data(Qt::FontRole).value<QFont>().pointSizeF(), 10.75);
        QCOMPARE(second.data(Qt::FontRole).value<QFont>().pointSizeF(), 10.75);
        QVERIFY(second.data(Qt::FontRole).value<QFont>().bold());
        QVERIFY(!first.data(Qt::FontRole).value<QFont>().bold());
        QVERIFY(family->count() > 0);
        const auto name = family->itemText(0);
        family->textActivated(name);
        QCOMPARE(second.data(Qt::FontRole).value<QFont>().family(), name);
        QCOMPARE(first.data(Qt::FontRole).value<QFont>().family(), name);
        QCOMPARE(model.doc.cell(43, 2).value("font").toInt(), 1);
        view->selectionModel()->select(model.index(44, 0), QItemSelectionModel::Select);
        QVERIFY(family->currentText().isEmpty());
        QCOMPARE(family->lineEdit()->placeholderText(), "Mixt");
        QCOMPARE(size->text(), "Mixt");
        view->selectionModel()->select(model.index(44, 0), QItemSelectionModel::Deselect);
        QCOMPARE(family->currentText(), name);
        QCOMPARE(size->value(), 10.75);
        QTemporaryDir dir;
        const auto file = dir.filePath("sizes.json");
        QVERIFY(ReportSerializer::save(file, model.doc).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(file, loaded).isEmpty());
        QCOMPARE(loaded.json(), model.doc.json());
        view->history.setIndex(0);
        QCOMPARE(model.doc.json(), doc.json());
        view->setCurrentIndex(model.index(44, 0));
        QVERIFY(!view->setFontSize(0));
        QVERIFY(view->setFontSize(12.5));
        QCOMPARE(view->currentIndex().data(Qt::FontRole).value<QFont>().pointSizeF(), 12.5);
        view->history.undo();
        QCOMPARE(model.doc.json(), doc.json());
    }
    void fontStyles() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto view = window.findChild<ReportTableView *>("view");
        auto &model = view->table;
        auto fonts = window.findChild<QComboBox *>("fonts");
        auto original = model.doc.json();
        auto first = model.index(43, 0), second = model.index(43, 1);
        view->setCurrentIndex(first);
        QVERIFY(!view->setFontStyle("bold", true));
        QCOMPARE(model.doc.json(), original);
        view->selectionModel()->select(QItemSelection(first, second),
                                       QItemSelectionModel::ClearAndSelect);
        view->formatSelection("font", 1);
        const auto before = model.doc.json();
        const auto selected = view->selectionModel()->selection();
        QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
        auto bold = window.findChild<QAction *>("font_bold");
        auto italic = window.findChild<QAction *>("font_italic");
        auto underline = window.findChild<QAction *>("font_underline");
        QVERIFY(bold && italic && underline);
        QVERIFY(!bold->icon().pixmap(20).isNull());
        view->setFocus();
        QTest::keyClick(view, Qt::Key_B, Qt::ControlModifier);
        QTest::keyRelease(view, Qt::Key_Control, Qt::NoModifier);
        QVERIFY(bold->isChecked());
        QCOMPARE(model.doc.cell(43, 0)["font"].toInt(), 3);
        QCOMPARE(model.doc.root["fonts"], original["fonts"]);
        italic->trigger();
        underline->trigger();
        QCOMPARE(model.doc.cell(43, 0)["font"], model.doc.cell(43, 1)["font"]);
        const auto list = model.doc.root["fonts"].toArray();
        QCOMPARE(list.size(), 7);
        QCOMPARE(fonts->count(), 8);
        QCOMPARE(list.last().toObject()["size"].toDouble(), 8.3);
        QVERIFY(second.data(Qt::FontRole).value<QFont>().underline());
        QVERIFY(first.data(Qt::FontRole).value<QFont>().italic());
        QCOMPARE(view->history.count(), 4);
        QTemporaryDir dir;
        auto path = dir.filePath("font.json");
        QVERIFY(ReportSerializer::save(path, model.doc).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), model.doc.json());
        for (int i = 0; i < 3; ++i)
            view->history.undo();
        QCOMPARE(model.doc.json(), before);
        QCOMPARE(fonts->count(), 6);
        QCOMPARE(view->selectionModel()->selection(), selected);
        view->history.undo();
        QCOMPARE(model.doc.json(), original);
        for (int i = 0; i < 4; ++i)
            view->history.redo();
        QCOMPARE(model.doc.json(), loaded.json());
        QCOMPARE(resets.count(), 0);
    }
    void innerBorders() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        auto view = window.findChild<ReportTableView *>("view");
        auto styles = window.findChild<QComboBox *>("borderCodes");
        auto menu = window.findChild<QMenu *>("borderMenu");
        QVERIFY(view && styles && menu);
        QVERIFY(view->actions().contains(menu->menuAction()));
        auto &model = view->table;
        auto d = model.doc;
        d.setField(43, 0, "borders",
                   QJsonObject{{"top", 3}, {"left", 4}, {"extra", QJsonValue::Null}});
        view->display(d);
        auto select = [&](int width) {
            view->selectionModel()->select(
                QItemSelection(model.index(43, 0), model.index(44, width - 1)),
                QItemSelectionModel::ClearAndSelect);
        };
        auto action = [&](const char *name) {
            auto a = window.findChild<QAction *>(name);
            QVERIFY(a && menu->actions().contains(a));
            QVERIFY(!a->icon().pixmap(24).isNull());
            a->trigger();
        };
        auto edges = [&](int r, int c) { return model.doc.cell(r, c).value("borders").toObject(); };
        select(3);
        styles->setCurrentIndex(styles->findData(5));
        action("border_horizontal");
        QCOMPARE(view->history.count(), 1);
        QCOMPARE(edges(43, 0).value("top").toInt(), 3);
        QCOMPARE(edges(43, 0).value("left").toInt(), 4);
        QCOMPARE(edges(43, 0).value("bottom").toInt(), 5);
        QCOMPARE(edges(44, 2), QJsonObject({{"top", 5}}));
        styles->setCurrentIndex(styles->findData(6));
        action("border_vertical");
        QCOMPARE(view->history.count(), 2);
        QCOMPARE(edges(43, 0).value("right").toInt(), 6);
        QCOMPARE(edges(43, 1), QJsonObject({{"bottom", 5}, {"left", 6}, {"right", 6}}));
        QVERIFY(!edges(44, 2).contains("right"));
        auto saved = model.doc.json();
        action("border_none");
        QCOMPARE(edges(43, 0), QJsonObject({{"extra", QJsonValue::Null}}));
        QVERIFY(edges(44, 2).isEmpty());
        QCOMPARE(view->history.count(), 3);
        view->history.undo();
        QCOMPARE(model.doc.json(), saved);
        view->history.undo();
        view->history.undo();
        QCOMPARE(model.doc.json(), d.json());
        QVERIFY(d.merge(QRect(0, 43, 2, 1)).isEmpty());
        view->display(d);
        select(3);
        action("border_vertical");
        QVERIFY(model.doc.cell(43, 1).isEmpty());
        QCOMPARE(edges(43, 0).value("right").toInt(), 6);
        QCOMPARE(edges(43, 0).value("left").toInt(), 4);
        select(1);
        const auto before = model.doc.json();
        QVERIFY(
            !view->applyBorder(ReportTableView::BorderTarget::InsideHorizontal, ReportBorder::Thin)
                 .isEmpty());
        QCOMPARE(model.doc.json(), before);
    }
    void individualBorders() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto view = window.findChild<ReportTableView *>("view");
        auto styles = window.findChild<QComboBox *>("borderCodes");
        auto &model = view->table;
        auto edges = [&](int r, int c) { return model.doc.cell(r, c).value("borders").toObject(); };
        auto apply = [&](const char *name, int code) {
            auto action = window.findChild<QAction *>(name);
            QVERIFY(action);
            QVERIFY(!action->icon().pixmap(20).isNull());
            styles->setCurrentIndex(styles->findData(code));
            action->trigger();
        };
        auto d = model.doc;
        d.setField(43, 0, "borders", QJsonObject{{"right", 91}, {"meta", QJsonValue::Null}});
        view->display(d);
        view->setCurrentIndex(model.index(43, 0));
        styles->setCurrentIndex(styles->findData(5));
        QCOMPARE(view->history.count(), 0);
        apply("border_bottom", 5);
        QCOMPARE(edges(43, 0).value("right").toInt(), 91);
        QCOMPARE(edges(43, 0).value("bottom").toInt(), 5);
        QVERIFY(edges(43, 0).value("meta").isNull());
        apply("border_left", 6);
        apply("border_top", 2);
        apply("border_right", 3);
        apply("border_left", 0);
        QCOMPARE(edges(43, 0).value("left").toInt(-1), 0);
        QCOMPARE(edges(43, 0).value("bottom").toInt(), 5);
        QCOMPARE(edges(43, 0).value("right").toInt(), 3);
        QCOMPARE(edges(43, 0).value("top").toInt(), 2);
        const auto before = model.doc.json();
        auto select = [&](int col) {
            view->selectionModel()->select(QItemSelection(model.index(43, 0), model.index(44, col)),
                                           QItemSelectionModel::ClearAndSelect);
        };
        select(2);
        apply("border_outline", 4);
        QCOMPARE(view->history.count(), 6);
        QCOMPARE(edges(43, 0).value("right").toInt(), 3);
        QCOMPARE(edges(43, 0).value("bottom").toInt(), 5);
        QCOMPARE(edges(43, 1), QJsonObject({{"top", 4}}));
        QCOMPARE(edges(44, 2), QJsonObject({{"right", 4}, {"bottom", 4}}));
        view->history.undo();
        QCOMPARE(model.doc.json(), before);
        view->history.redo();
        apply("border_all", 1);
        QCOMPARE(edges(44, 1).size(), 4);
        QVERIFY(edges(43, 0).value("meta").isNull());
        QVERIFY(d.merge(QRect(0, 43, 2, 1)).isEmpty());
        view->display(d);
        select(2);
        apply("border_outline", 6);
        QVERIFY(model.doc.cell(43, 1).isEmpty());
        QCOMPARE(edges(43, 0).value("top").toInt(), 6);
        QCOMPARE(edges(43, 0).value("right").toInt(), 91);
        QTemporaryDir dir;
        const auto file = dir.filePath("outline.json");
        QVERIFY(ReportSerializer::save(file, model.doc).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(file, loaded).isEmpty());
        QCOMPARE(loaded.json(), model.doc.json());
        select(0);
        QVERIFY(!view->applyBorder(ReportTableView::BorderTarget::Outline, ReportBorder::Thin)
                     .isEmpty());
        QCOMPARE(model.doc.json(), loaded.json());
        QItemSelection separate(model.index(44, 3), model.index(44, 3));
        separate.select(model.index(44, 5), model.index(44, 5));
        view->selectionModel()->select(separate, QItemSelectionModel::ClearAndSelect);
        apply("border_outline", 2);
        QCOMPARE(edges(44, 3).size(), 4);
        QCOMPARE(edges(44, 5).size(), 4);
        QVERIFY(model.doc.cell(44, 4).isEmpty());
        view->history.undo();
        QCOMPARE(model.doc.json(), loaded.json());
    }
    void borderStyles() {
        JSONDesigner window;
        window.open(reference);
        auto view = window.findChild<ReportTableView *>("view");
        auto styles = window.findChild<QComboBox *>("borderCodes");
        QVERIFY(styles && view);
        QCOMPARE(styles->count(), 7);
        QTemporaryDir dir;
        const auto path = dir.filePath("border.json");
        auto &model = view->table;
        const auto original = model.doc.json();
        auto index = model.index(43, 0);
        view->setCurrentIndex(index);
        QList<QImage> samples;
        for (int code = 0; code <= 6; ++code) {
            const int option = styles->findData(code);
            QVERIFY(option >= 0);
            QVERIFY(!styles->itemIcon(option).pixmap(24).isNull());
            styles->setCurrentIndex(option);
            window.findChild<QAction *>("border_all")->trigger();
            QCOMPARE(styles->currentData().toInt(), code);
            auto borders = model.doc.cell(43, 0)["borders"].toObject();
            for (auto side : {"left", "right", "top", "bottom"})
                QCOMPARE(borders.value(side).toInt(-1), code);
            QVERIFY(ReportSerializer::save(path, model.doc).isEmpty());
            ReportDocument loaded;
            QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
            QCOMPARE(loaded.json(), model.doc.json());
            QImage image(96, 36, QImage::Format_RGB32);
            image.fill(Qt::white);
            QStyleOptionViewItem optionView;
            optionView.rect = image.rect();
            optionView.state = QStyle::State_Enabled;
            QPainter painter(&image);
            view->itemDelegate()->paint(&painter, optionView, index);
            painter.end();
            samples.append(image);
        }
        for (int code = 0; code <= 6; ++code) {
            const auto &img = samples.at(code);
            for (int i = 0; i < code; ++i)
                QVERIFY(samples.at(i) != img);
            if (code == 2 || code == 6) {
                int ink = 0;
                for (int x = 0; x < img.width(); ++x)
                    if (img.pixelColor(x, 0) == Qt::black)
                        ++ink;
                QVERIFY(ink > 0 && ink < img.width());
                continue;
            }
            const int widths[] = {0, 1, 0, 2, 3, 1, 0};
            for (int d = 0; d < 5; ++d) {
                const QColor expected =
                    (d < widths[code] || (code == 5 && d == 2)) ? Qt::black : Qt::white;
                QCOMPARE(img.pixelColor(48, d), expected);
                QCOMPARE(img.pixelColor(48, 35 - d), expected);
                QCOMPARE(img.pixelColor(d, 18), expected);
                QCOMPARE(img.pixelColor(95 - d, 18), expected);
            }
        }
        while (view->history.canUndo())
            view->history.undo();
        QCOMPARE(model.doc.json(), original);
    }
    void toolbarIcons() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        JSONDesigner window;
        window.enablePreferences(settings);
        window.open(reference);
        window.show();
        auto view = window.findChild<ReportTableView *>("view");
        auto action = [&](const char *name) { return window.findChild<QAction *>(name); };
        action("lightTheme")->trigger();
        QCoreApplication::processEvents();
        for (auto name : {"openFile", "saveFile", "saveAs", "previewParameters", "generateReport",
                          "undo", "redo", "merge_cells", "split_cells", "zoom_in", "zoom_out",
                          "align_center", "align_vertical_middle"}) {
            QVERIFY(action(name));
            QVERIFY2(!action(name)->icon().pixmap(24).isNull(), name);
        }
        for (const auto *name : {"areaDock", "imageDock"}) {
            auto *dock = window.findChild<QDockWidget *>(name);
            QVERIFY(dock && dock->isVisible());
            QCOMPARE(window.dockWidgetArea(dock), Qt::RightDockWidgetArea);
            QVERIFY(window.findChild<QMenu *>("viewMenu")->actions().contains(dock->toggleViewAction()));
        }
        for (const auto *name : {"newArea", "editArea", "removeArea", "newImage", "editImage",
                                 "previewImage", "removeImage"}) {
            auto *button = window.findChild<QPushButton *>(name);
            QVERIFY(button && !button->toolTip().isEmpty());
            QVERIFY2(!button->icon().pixmap(20).isNull(), name);
        }
        auto *zoom = window.findChild<QWidget *>("zoomControls");
        QVERIFY(zoom && zoom->isVisible());
        auto *bar = qobject_cast<QToolBar *>(zoom->parentWidget());
        QVERIFY(bar);
        auto *wrap = bar->widgetForAction(action("wrapAction"));
        QVERIFY(wrap && wrap->isVisible() && zoom->geometry().right() < wrap->x());
        auto light = action("openFile")->icon().pixmap(24).toImage();
        auto styles = window.findChild<QComboBox *>("borderCodes");
        styles->showPopup();
        QCoreApplication::processEvents();
        styles->hidePopup();
        QCoreApplication::processEvents();
        for (int i = 0; i < 7; ++i)
            QVERIFY(!styles->itemIcon(i).pixmap(24).isNull());
        view->setCurrentIndex(view->table.index(0, 0));
        action("align_center")->trigger();
        QVERIFY(action("align_center")->isChecked());
        QCOMPARE(view->table.doc.cell(0, 0)["hAlign"].toString(), "center");
        action("undo")->trigger();
        QVERIFY(action("align_left")->isChecked());
        QVERIFY(!window.isWindowModified());
        action("darkTheme")->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(view->viewport()->palette().base().color(), QColor(Qt::white));
        QTRY_VERIFY(window.findChild<QToolButton *>("zoomInButton")
                        ->palette()
                        .buttonText()
                        .color()
                        .lightness() > 128);
        auto dark = action("openFile")->icon().pixmap(24).toImage();
        QVERIFY(!dark.isNull() && dark != light);
        action("systemTheme")->trigger();
    }
    void preferences() {
        QTemporaryDir dir;
        QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);
        const auto initial = qApp->palette();
        {
            JSONDesigner window;
            window.enablePreferences(settings);
            window.open(reference);
            window.show();
            QCoreApplication::processEvents();
            auto menu = window.findChild<QMenu *>("settingsMenu");
            QVERIFY(menu && menu->menuAction()->isVisible());
            QCOMPARE(menu->title(), "Setări");
            auto table = window.findChild<ReportTableView *>("view");
            QVERIFY(table);
            table->table.setData(table->table.index(43, 0), "Test");
            const auto doc = table->table.doc.json();
            const auto count = table->history.count();
            auto change = [&](const char *name) {
                auto action = window.findChild<QAction *>(name);
                QVERIFY(action);
                action->trigger();
                QCoreApplication::processEvents();
                QVERIFY(action->isChecked());
            };
            change("langRu");
            QTRY_COMPARE(menu->title(), "Настройки");
            QCOMPARE(window.findChild<QAction *>("openFile")->text(), "Открыть…");
            QCOMPARE(window.findChild<QMenu *>("editMenu")->actions().first()->text(), "Отменить");
            change("darkTheme");
            QVERIFY(qApp->palette().window().color().lightness() < 128);
            QCOMPARE(table->viewport()->palette().base().color(), QColor(Qt::white));
            change("systemTheme");
            QCoreApplication::processEvents();
            QCOMPARE(qApp->palette().window().color(), initial.window().color());
            change("darkTheme");
            change("langEn");
            QTRY_COMPARE(menu->title(), "Settings");
            QCOMPARE(window.findChild<QAction *>("openFile")->text(), "Open…");
            QCOMPARE(table->table.doc.json(), doc);
            QCOMPARE(table->history.count(), count);
            QVERIFY(window.isWindowModified());
            settings.sync();
        }
        QCoreApplication::processEvents();
        QSettings saved(settings.fileName(), QSettings::IniFormat);
        QCOMPARE(saved.value("interface/language").toString(), "en");
        QCOMPARE(saved.value("interface/theme").toString(), "dark");
        JSONDesigner window;
        window.enablePreferences(saved);
        window.open(reference);
        window.show();
        auto menu = window.findChild<QMenu *>("settingsMenu");
        QTRY_COMPARE(menu->title(), "Settings");
        QVERIFY(window.findChild<QAction *>("darkTheme")->isChecked());
        window.findChild<QAction *>("lightTheme")->trigger();
        QVERIFY(qApp->palette().window().color().lightness() > 128);
        window.findChild<QAction *>("langRo")->trigger();
        QTRY_COMPARE(menu->title(), "Setări");
        window.findChild<QAction *>("systemTheme")->trigger();
        QCoreApplication::processEvents();
        QCOMPARE(qApp->palette().window().color(), initial.window().color());
    }
    void window() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto warning = window.findChild<QLabel *>("warning");
        QVERIFY(warning && warning->isVisible() && warning->text().contains("43"));
        auto table = window.findChild<QTableView *>("view");
        QVERIFY(table);
        auto index = table->model()->index(1, 2);
        QCOMPARE(index.data().toString(), "<Organization>");
        QCOMPARE(table->columnSpan(1, 2), 5);
        QVERIFY(table->model()->setData(index, "Test", Qt::UserRole));
        QVERIFY(window.isWindowModified());
        QCOMPARE(index.data().toString(), "<Test>");
        table->setFocus();
        auto destination = table->model()->index(43, 0);
        table->setCurrentIndex(destination);
        QCoreApplication::processEvents();
        QApplication::clipboard()->setText("Valoare");
        QTest::keyClick(table, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(destination.data().toString(), "Valoare");
        QApplication::clipboard()->clear();
        QTest::keyClick(table, Qt::Key_C, Qt::ControlModifier);
        QTest::keyRelease(table, Qt::Key_Control, Qt::NoModifier);
        QCOMPARE(QApplication::clipboard()->text(), "Valoare");
    }
    void compatibility() {
        QTemporaryDir dir;
        auto path = dir.filePath("extra.json");
        ReportDocument doc;
        QVERIFY(ReportSerializer::load(reference, doc).isEmpty());
        QCOMPARE(doc.images().size(), 4);
        QCOMPARE(doc.areas().size(), 6);
        QVERIFY(!doc.warnings().isEmpty());
        doc.root["extra"] = QJsonObject{{"note", QJsonValue::Null}};
        doc.setField(1, 2, "custom", QJsonArray{1, "Șț", QJsonValue::Null});
        doc.setField(1, 2, "borders", QJsonObject{{"right", 91}, {"future", QJsonValue::Null}});
        auto expected = doc.json();
        QVERIFY(ReportSerializer::save(path, doc).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), expected);
        auto invalid = loaded;
        invalid.setField(1, 2, "font", 999);
        QVERIFY(!ReportSerializer::save(path, invalid).isEmpty());
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), expected);
        auto extra = loaded;
        extra.setField(43, 1, "extra", QJsonValue::Null);
        auto original = extra.json();
        QVERIFY(!extra.merge(QRect(0, 43, 2, 1)).isEmpty());
        QCOMPARE(extra.json(), original);
        loaded.setField(1, 2, "parameter", "Companie");
        QCOMPARE(loaded.cell(1, 2)["custom"], doc.cell(1, 2)["custom"]);
        QCOMPARE(loaded.cell(1, 2)["borders"], doc.cell(1, 2)["borders"]);
    }
    void validatorStructure() {
        using V = ReportValidator;
        QVERIFY(V::validateJson("{").hasErrors());
        auto doc = ReportDocument::create(2, 3, 10, 25);
        doc.setField(0, 0, "colSpan", 2);
        doc.setField(0, 1, "text", "X");
        doc.setField(1, 0, "font", 999);
        doc.cells.append(doc.cells.first());
        doc.root.insert("images", QJsonArray{QJsonObject{{"row", -1}}});
        const auto before = doc.json();
        const auto positions = doc.positions;
        const auto result = V::validate(doc);
        QVERIFY(result.hasErrors());
        QCOMPARE(result.pageCount, 0);
        QSet<V::Code> codes;
        QStringList paths;
        for (const auto &issue : result.issues) {
            codes.insert(issue.code);
            paths.append(issue.path);
            QVERIFY(!issue.message.isEmpty());
        }
        QVERIFY(codes.contains(V::Code::OverlappingCells));
        QVERIFY(codes.contains(V::Code::DuplicateCell));
        QVERIFY(paths.contains("cells[2].font") && paths.contains("images[0]"));
        QCOMPARE(doc.json(), before);
        QCOMPARE(doc.positions, positions);
    }

    void validatorParameters() {
        using V = ReportValidator;
        ReportDocument invoice;
        QVERIFY(ReportSerializer::load(reference, invoice).isEmpty());
        const auto original = invoice.json();
        const auto report = V::validateJson(QJsonDocument(original).toJson());
        QVERIFY(!report.hasErrors());
        QVERIFY(report.pageCount > 0);
        QCOMPARE(invoice.json(), original);
        auto doc = ReportDocument::create(2, 2, 10, 30);
        doc.setField(0, 0, "template", true);
        doc.setField(0, 0, "text", "[Sum] [Unknown] [Unknown] [Broken");
        doc.setField(0, 0, "numberFormat", QJsonObject{{"type", "template"}, {"parameters",
            QJsonObject{{"Sum", QJsonObject{{"type", "number"}}}, {"Old", QJsonValue::Null}}}});
        ReportPageSettings page;
        page.footer.enabled = true;
        page.footer.center = "[Page] [Pages] [Date] [Time] [User]";
        doc.root.insert("page", page.toJson());
        V::Context context;
        context.parameters.insert("Sum", "000125");
        const auto result = V::validate(doc, context);
        QVERIFY(!result.hasErrors());
        QList<V::Code> codes;
        QStringList missing;
        for (const auto &issue : result.issues) {
            codes.append(issue.code);
            if (issue.code == V::Code::MissingParameter)
                missing.append(issue.parameter);
            if (issue.code == V::Code::IncompatibleFormat)
                QCOMPARE(issue.cells, QRect(0, 0, 1, 1));
        }
        QCOMPARE(missing, QStringList({"Unknown", "User"}));
        QVERIFY(codes.contains(V::Code::InvalidTemplate));
        QVERIFY(codes.contains(V::Code::UnusedFormat));
        QVERIFY(codes.contains(V::Code::IncompatibleFormat));
        context.parameters.insert("Sum", 12.5);
        context.parameters.insert("Unknown", QVariant());
        context.parameters.insert("User", "Test");
        const auto supplied = V::validate(doc, context);
        for (const auto &issue : supplied.issues) {
            QVERIFY(issue.code != V::Code::IncompatibleFormat);
            QVERIFY(issue.code != V::Code::MissingParameter);
        }
    }

    void validatorLayout() {
        using V = ReportValidator;
        auto doc = ReportDocument::create(3, 3, 10, 70);
        QVERIFY(doc.updateArea({}, {"A", 0, 1}, Qt::Horizontal).isEmpty());
        QVERIFY(doc.updateArea({}, {"B", 1, 2}, Qt::Horizontal).isEmpty());
        const auto wide = V::validate(doc);
        QVERIFY(!wide.hasErrors());
        QCOMPARE(wide.pageCount, 2);
        QCOMPARE(wide.issues.constFirst().code, V::Code::PrintableWidth);
        ReportPageSettings page;
        page.fitToWidth = true;
        doc.root.insert("page", page.toJson());
        QCOMPARE(V::validate(doc).pageCount, 1);
        doc.setField(0, 0, "colSpan", 2);
        const auto crossing = V::validate(doc);
        QVERIFY(crossing.hasErrors());
        QCOMPARE(crossing.issues.constFirst().area, "B");
        QCOMPARE(crossing.issues.constFirst().code, V::Code::AreaBoundary);
        auto tall = ReportDocument::create(2, 1, 150, 30);
        QVERIFY(tall.updateArea({}, {"Block", 0, 1}, Qt::Vertical, ReportAreaSettings{false, true}).isEmpty());
        const auto blocked = V::validate(tall);
        QVERIFY(blocked.hasErrors());
        const auto &problem = blocked.issues.constFirst();
        QCOMPARE(problem.code, V::Code::Pagination);
        QCOMPARE(problem.area, "Block");
        QCOMPARE(problem.cells, QRect(0, 0, 1, 2));
        QCOMPARE(problem.message, ReportPagination(tall, ReportRenderer(tall)).error());
    }

    void validatorDialog() {
        JSONDesigner window;
        auto *action = window.findChild<QAction *>("validateReport");
        auto *view = window.findChild<ReportTableView *>("view");
        QVERIFY(action && view);
        QVERIFY(!action->isEnabled());

        auto doc = ReportDocument::create(4, 3, 10, 25);
        doc.setField(2, 1, "parameter", "Amount");
        doc.setField(2, 1, "colSpan", 2);
        QVERIFY(doc.updateImage(0, "Logo", QRect(0, 0, 1, 1)).isEmpty());
        const auto original = doc.json();
        view->display(std::move(doc));
        view->setImagePreview("Logo", QImage(10, 10, QImage::Format_RGB32));
        window.show();
        QVERIFY(action->isEnabled());

        bool checked = false;
        QTimer::singleShot(0, &window, [&checked] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(2000, dialog, &QDialog::reject);
            auto *issues = dialog->findChild<QTreeWidget *>("issues");
            auto *goTo = dialog->findChild<QPushButton *>("goToIssue");
            auto *summary = dialog->findChild<QLabel *>("summary");
            QVERIFY(issues && goTo && summary);
            QVERIFY(summary->text().contains("Pagini: 1"));
            QCOMPARE(issues->topLevelItemCount(), 2);
            auto *warning = issues->topLevelItem(0);
            QVERIFY(warning->text(2).contains("Amount"));
            issues->setCurrentItem(issues->topLevelItem(1));
            QVERIFY(!goTo->isEnabled());
            issues->setCurrentItem(warning);
            QVERIFY(goTo->isEnabled());
            checked = true;
            goTo->click();
        });
        action->trigger();
        QVERIFY(checked);
        QCOMPARE(view->currentIndex(), view->table.index(2, 1));
        QVERIFY(view->selectionModel()->isSelected(view->table.index(2, 2)));
        QCOMPARE(view->table.doc.json(), original);
        QVERIFY(view->history.isClean());
    }

    void invalid() {
        QTemporaryDir dir;
        auto path = dir.filePath("invalid.json");
        ReportDocument doc;
        QVERIFY(ReportSerializer::load(reference, doc).isEmpty());
        auto expected = doc.json();
        auto reject = [&](QJsonObject obj) {
            QFile f(path);
            QVERIFY(f.open(QFile::WriteOnly));
            f.write(QJsonDocument(obj).toJson());
            f.close();
            QVERIFY(!ReportSerializer::load(path, doc).isEmpty());
            QCOMPARE(doc.json(), expected);
        };
        for (auto key : {"font", "row", "col", "rowSpan", "colSpan", "wrap", "text", "borders"}) {
            auto bad = doc;
            bad.setField(1, 2, key, -2);
            reject(bad.json());
        }
        auto duplicate = doc;
        duplicate.cells.append(doc.cells.first());
        reject(duplicate.json());
        auto overlap = doc;
        overlap.setField(1, 3, "colSpan", 2);
        reject(overlap.json());
        auto area = expected;
        area["areas"] = QJsonObject{{"Bad", QJsonArray{4, 2}}};
        reject(area);
        for (const auto &range : {QJsonArray{1}, QJsonArray{1, 2, 3}, QJsonArray{-1, 1},
                                  QJsonArray{2, 1}, QJsonArray{0, doc.columns()},
                                  QJsonArray{0.5, 1}, QJsonArray{"0", 1}}) {
            auto bad = expected;
            bad.insert("columnAreas", QJsonObject{{"X", range}});
            reject(bad);
        }
        auto badColumns = expected;
        badColumns.insert("columnAreas", QJsonArray{});
        reject(badColumns);
        auto image = expected;
        image["images"] = QJsonArray{QJsonObject{{"row", -1}}};
        reject(image);
    }
    void zoomAndProperties() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto view = static_cast<ReportTableView *>(window.findChild<QTableView *>("view"));
        auto zoom = window.findChild<QSpinBox *>("zoom");
        auto text = window.findChild<QPlainTextEdit *>("cellText");
        auto parameter = window.findChild<QLineEdit *>("parameter");
        auto isTemplate = window.findChild<QCheckBox *>("isTemplate");
        auto wrap = window.findChild<QCheckBox *>("wrapText");
        QVERIFY(view && zoom && text && parameter && isTemplate && wrap);
        auto &doc = view->table.doc;
        view->setColumnWidth(0, 131);
        view->history.clear();
        auto original = doc.json();
        const int height = view->rowHeight(1);
        auto initialFont = view->font().pointSizeF();
        zoom->setValue(200);
        QCOMPARE(view->columnWidth(0), 262);
        QVERIFY(qAbs(view->rowHeight(1) - height * 2) <= 1);
        QCOMPARE(view->font().pointSizeF(), initialFont * 2);
        zoom->setValue(75);
        window.findChild<QPushButton *>("resetZoom")->click();
        QCOMPARE(view->columnWidth(0), 131);
        QCOMPARE(view->rowHeight(1), height);
        QCOMPARE(doc.json(), original);
        QCOMPARE(view->history.count(), 0);
        QVERIFY(!window.isWindowModified());
        view->setCurrentIndex(view->table.index(1, 2));
        QCOMPARE(parameter->text(), "Organization");
        view->setCurrentIndex(view->table.index(43, 0));
        text->setFocus();
        QTest::keyClicks(text, "Factura [Number]");
        parameter->setFocus();
        QCOMPARE(doc.cell(43, 0)["text"].toString(), "Factura [Number]");
        QCOMPARE(view->history.count(), 1);
        isTemplate->click();
        wrap->click();
        QVERIFY(doc.cell(43, 0)["template"].toBool());
        QVERIFY(doc.cell(43, 0)["wrap"].toBool());
        view->history.undo();
        QVERIFY(!wrap->isChecked());
        view->history.redo();
        QVERIFY(wrap->isChecked());
        QTemporaryDir dir;
        const auto file = dir.filePath("panel.json");
        QVERIFY(ReportSerializer::save(file, doc).isEmpty());
        window.open(file);
        view->setCurrentIndex(view->table.index(43, 0));
        QCOMPARE(text->toPlainText(), "Factura [Number]");
        QVERIFY(isTemplate->isChecked() && wrap->isChecked());
        QCOMPARE(doc.root["columns"], original["columns"]);
        QCOMPARE(doc.root["rows"], original["rows"]);
    }
    void generateFromUndeclaredRows() {
        auto doc = ReportDocument::create(1, 1, 6, 25);
        doc.root.insert("areas", QJsonObject{{"Extra", QJsonArray{1, 1}}});
        auto cell = ReportDocument::defaultCell(1, 0);
        cell.insert("text", "Conținut");
        doc.cells.append(cell);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto sourcePath = dir.filePath("source.json");
        QVERIFY(ReportSerializer::save(sourcePath, doc).isEmpty());
        ReportDocument source;
        QVERIFY(ReportSerializer::load(sourcePath, source).isEmpty());
        const auto original = source.json();
        ReportEngine engine(source);
        const auto region = engine.getArea("Extra");
        QVERIFY(engine.output(region).isEmpty());
        ReportDocument generated;
        QVERIFY(ReportEngine::generate(source, {region}, generated).isEmpty());
        QCOMPARE(generated.json(), engine.result().json());
        QCOMPARE(generated.rows, 1);
        QCOMPARE(generated.cell(0, 0).value("text").toString(), "Conținut");
        const auto path = dir.filePath("result.json");
        QVERIFY(ReportSerializer::save(path, generated).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), generated.json());
        QCOMPARE(source.json(), original);
    }

    void composeRegions() {
        auto doc = ReportDocument::create(3, 4, 6, 12.5);
        QVERIFY(doc.updateArea({}, {"Line", 0, 0}).isEmpty());
        QVERIFY(doc.updateArea({}, {"Block", 1, 2}).isEmpty());
        QVERIFY(doc.updateArea({}, {"Left", 0, 0}, Qt::Horizontal).isEmpty());
        QVERIFY(doc.updateArea({}, {"Data", 1, 2}, Qt::Horizontal).isEmpty());
        QVERIFY(doc.updateArea({}, {"Half", 2, 2}, Qt::Horizontal).isEmpty());
        doc.setField(0, 0, "parameter", "Code");
        doc.setField(1, 1, "text", "Nr. [N]");
        doc.setField(1, 1, "template", true);
        doc.setField(1, 1, "colSpan", 2);
        doc.setField(1, 1, "font", 0);
        doc.setField(1, 1, "extra", QJsonValue::Null);
        doc.setField(2, 1, "parameter", "Product");
        QVERIFY(doc.updateImage(0, "Logo", QRect(1, 2, 2, 1)).isEmpty());
        const auto original = doc.json();
        ReportEngine engine(doc);
        QVERIFY(!engine.area("Missing"));
        QVERIFY(!engine.area("Line", "Missing"));
        auto line = engine.area("Line", "Left");
        auto data = engine.area("Block", "Data");
        QVERIFY(line && data);
        QCOMPARE(engine.parameterNames(*data), QStringList({"N", "Product"}));
        QVERIFY(!engine.appendRight(*data).isEmpty());
        line->setParameter("Code", "A");
        QVERIFY(engine.output(*line).isEmpty());
        data->setParameter("N", "1");
        data->setParameter("Product", "Caiet");
        QVERIFY(engine.appendRight(*data).isEmpty());
        const auto first = engine.result().json();
        QVERIFY(!engine.appendRight({"Block", {}, "Half"}).isEmpty());
        QVERIFY(!engine.appendRight({"Line", {}, "Missing"}).isEmpty());
        QCOMPARE(engine.result().json(), first);
        data->setParameter("N", "2");
        data->setParameter("Product", "Creion");
        QVERIFY(engine.appendRight(*data).isEmpty());
        line->setParameter("Code", "B");
        QVERIFY(engine.output(*line).isEmpty());
        const auto result = engine.result();
        QCOMPARE(result.rows, 3);
        QCOMPARE(result.columns(), 5);
        QCOMPARE(result.cell(0, 0).value("text").toString(), "A");
        QCOMPARE(result.cell(0, 1).value("text").toString(), "Nr. 1");
        QCOMPARE(result.cell(0, 3).value("text").toString(), "Nr. 2");
        QCOMPARE(result.cell(0, 3).value("colSpan").toInt(), 2);
        QVERIFY(result.cell(0, 3).value("extra").isNull());
        QCOMPARE(result.cell(1, 1).value("text").toString(), "Caiet");
        QCOMPARE(result.cell(1, 3).value("text").toString(), "Creion");
        QCOMPARE(result.cell(2, 0).value("text").toString(), "B");
        QCOMPARE(result.images().at(1).bounds, QRect(3, 1, 2, 1));
        QCOMPARE(result.root.value("columnAreas").toObject().value("Data_2").toArray(),
                 QJsonArray({3, 4}));
        QCOMPARE(result.root.value("columns").toArray().at(4).toDouble(), 12.5);
        QCOMPARE(doc.json(), original);
        QTemporaryDir dir;
        const auto file = dir.filePath("composed.json");
        QVERIFY(ReportSerializer::save(file, result).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(file, loaded).isEmpty());
        QCOMPARE(loaded.json(), result.json());

        ReportEngine columns(doc);
        const auto whole = columns.area({}, "Data");
        QVERIFY(whole);
        QVERIFY(columns.output(*whole).isEmpty());
        QCOMPARE(columns.result().rows, 3);
        QCOMPARE(columns.result().columns(), 2);
        QCOMPARE(columns.result().root.value("areas"), doc.root.value("areas"));
        QCOMPARE(columns.result().images().first().bounds, QRect(0, 2, 2, 1));
        QVERIFY(!columns.output({"Block", {}, "Half"}).isEmpty());
    }

    void composeFromMultipleTemplates() {
        auto title = ReportDocument::create(1, 2, 10, 20);
        auto table = ReportDocument::create(2, 3, 10, 15);
        ReportPageSettings settings;
        settings.paperSize = "custom";
        settings.size = {120, 70};
        settings.margins = {5, 5, 5, 5};
        title.root.insert("page", settings.toJson());

        QVERIFY(title.updateArea({}, {"Cap", 0, 0}).isEmpty());
        QVERIFY(title.updateArea({}, {"Date", 0, 1}, Qt::Horizontal).isEmpty());
        QVERIFY(table.updateArea({}, {"Cap", 0, 0}, Qt::Vertical,
                                 ReportAreaSettings{true, false}).isEmpty());
        QVERIFY(table.updateArea({}, {"Detaliu", 1, 1}).isEmpty());
        QVERIFY(table.updateArea({}, {"Date", 0, 2}, Qt::Horizontal).isEmpty());
        QVERIFY(table.updateImage(0, "Logo", QRect(2, 0, 1, 1)).isEmpty());

        const auto baseFont = title.root.value("fonts").toArray().at(0);
        auto tableFont = baseFont.toObject();
        tableFont.insert("bold", true);
        tableFont.insert("extra", QJsonValue::Null);
        table.root.insert("fonts", QJsonArray{tableFont, baseFont});
        title.setField(0, 0, "text", "Factură");
        title.setField(0, 0, "font", 0);
        table.setField(0, 0, "text", "Produs");
        table.setField(0, 0, "font", 0);
        table.setField(1, 0, "parameter", "Produs");
        table.setField(1, 0, "font", 1);
        table.setField(1, 1, "text", "buc.");
        const auto titleBefore = title.json();
        const auto tableBefore = table.json();

        ReportEngine engine(title);
        QVERIFY(engine.output({"Cap", {}}).isEmpty());
        QVERIFY(engine.output(table, {"Cap", {}}).isEmpty());
        for (int i = 1; i <= 7; ++i)
            QVERIFY(engine.output(table, {"Detaliu", {{"Produs", QString::number(i)}}}).isEmpty());

        const auto result = engine.result();
        QCOMPARE(result.rows, 9);
        QCOMPARE(result.root.value("columns").toArray(), QJsonArray({20, 20, 15}));
        QCOMPARE(result.root.value("fonts").toArray(), QJsonArray({baseFont, tableFont}));
        QCOMPARE(result.root.value("page"), title.root.value("page"));
        QCOMPARE(result.cell(0, 0).value("text").toString(), "Factură");
        QCOMPARE(result.cell(0, 0).value("font").toInt(), 0);
        QCOMPARE(result.cell(1, 0).value("font").toInt(), 1);
        QCOMPARE(result.cell(2, 0).value("text").toString(), "1");
        QCOMPARE(result.cell(8, 0).value("text").toString(), "7");
        QCOMPARE(result.cell(8, 0).value("font").toInt(), 0);
        QCOMPARE(result.cell(8, 1).value("font").toInt(), -1);
        QCOMPARE(result.root.value("columnAreas").toObject().value("Date_2").toArray(),
                 QJsonArray({0, 2}));
        QCOMPARE(result.root.value("columnAreas").toObject().size(), 2);
        QVERIFY(result.areaSettings("Cap_2").repeatOnEachPage);
        QCOMPARE(result.images().first().bounds, QRect(2, 1, 1, 1));
        QCOMPARE(title.json(), titleBefore);
        QCOMPARE(table.json(), tableBefore);

        auto invalid = table;
        invalid.setField(1, 1, "font", 15);
        QVERIFY(!engine.output(invalid, {"Detaliu", {}}).isEmpty());
        QCOMPARE(engine.result().json(), result.json());

        const ReportRenderer renderer(result);
        const ReportPagination plan(result, renderer);
        QVERIFY2(plan.error().isEmpty(), qPrintable(plan.error()));
        QCOMPARE(plan.pageCount(), 2);
        const auto repeated = plan.page(1).fragments.first();
        QVERIFY(repeated.repeated);
        QCOMPARE(repeated.cells, QRect(0, 1, 3, 1));
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(ReportPdf::save(dir.filePath("factura.pdf"), renderer, plan).isEmpty());

        ReportEngine across(title);
        QVERIFY(across.output({"Cap", {}}).isEmpty());
        QVERIFY(across.appendRight(table, {"Cap", {}}).isEmpty());
        const auto sideBySide = across.result();
        QCOMPARE(sideBySide.columns(), 5);
        QCOMPARE(sideBySide.cell(0, 2).value("text").toString(), "Produs");
        QVERIFY(!sideBySide.areaSettings("Cap").repeatOnEachPage);
        QVERIFY(sideBySide.areaSettings("Cap_2").repeatOnEachPage);
    }

    void horizontalGenerationDialog() {
        auto doc = ReportDocument::create(1, 2, 6, 18);
        QVERIFY(doc.updateArea({}, {"Line", 0, 0}).isEmpty());
        QVERIFY(doc.updateArea({}, {"Price", 1, 1}, Qt::Horizontal).isEmpty());
        doc.setField(0, 0, "parameter", "Code");
        doc.setField(0, 1, "parameter", "Amount");
        JSONDesigner window;
        auto *view = window.findChild<ReportTableView *>("view");
        view->display(doc);
        window.show();
        bool visited = false;
        QTimer::singleShot(0, &window, [&visited] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(2500, dialog, &QDialog::reject);
            auto *columns = dialog->findChild<QComboBox *>("availableColumns");
            auto *names = dialog->findChild<QComboBox *>("parameterName");
            auto *value = dialog->findChild<QPlainTextEdit *>("parameterValue");
            auto *result = dialog->findChild<ReportTableView *>("result");
            auto *right = dialog->findChild<QPushButton *>("appendRight");
            QVERIFY(columns && names && value && result && right);
            columns->setCurrentIndex(columns->findData("Price"));
            right->click();
            QCOMPARE(names->count(), 1);
            QCOMPARE(names->currentText(), "Amount");
            value->setPlainText("125");
            dialog->findChild<QPushButton *>("duplicate")->click();
            value->setPlainText("250");
            QCOMPARE(result->table.columnCount(), 4);
            QCOMPARE(result->table.rowCount(), 1);
            QCOMPARE(result->table.index(0, 1).data().toString(), "<Amount>");
            QCOMPARE(result->table.index(0, 2).data().toString(), "125");
            QCOMPARE(result->table.index(0, 3).data().toString(), "250");
            dialog->findChild<QPushButton *>("insertArea")->click();
            QCOMPARE(result->table.rowCount(), 2);
            value->setPlainText("375");
            QCOMPARE(result->table.index(1, 0).data().toString(), "375");
            visited = true;
            dialog->accept();
        });
        window.findChild<QAction *>("generateReport")->trigger();
        QVERIFY(visited);
        QCOMPARE(view->table.doc.json(), doc.json());
        QVERIFY(view->history.isClean());
    }

    void generate() {
        ReportDocument source, out;
        QVERIFY(ReportSerializer::load(reference, source).isEmpty());
        source.setField(17, 1, "extra", QJsonValue::Null);
        const auto before = source.json();
        QList<ReportEngine::Instance> plan{
            {"Header", {{"Number", "001"}}},
            {"TableHeader", {}},
            {"Row", {{"Item", "Creion"}, {"Quantity", "2"}, {"Total", "10"}}},
            {"Row", {{"Item", "Caiet"}, {"Quantity", "3"}, {"Total", "15"}}},
            {"TableTotal", {{"Total", "25"}}},
            {"FacsimileFooter", {}}};
        QVERIFY(ReportEngine::generate(source, plan, out).isEmpty());
        QCOMPARE(source.json(), before);
        QCOMPARE(out.rows, 31);
        QCOMPARE(out.cell(5, 7)["text"].toString(), "FACTURA nr. 001\nСЧЕТ-ФАКТУРА");
        QCOMPARE(out.cell(17, 1)["text"].toString(), "Creion");
        QCOMPARE(out.cell(18, 1)["text"].toString(), "Caiet");
        QCOMPARE(out.cell(18, 6)["text"].toString(), "3");
        QCOMPARE(out.cell(18, 1)["colSpan"].toInt(), 4);
        QVERIFY(out.cell(18, 1).value("extra").isNull());
        QCOMPARE(out.cell(19, 10)["text"].toString(), "25");
        QCOMPARE(out.root["areas"].toObject()["Row_2"].toArray(), QJsonArray({18, 18}));
        QCOMPARE(out.images().at(2).bounds, QRect(3, 21, 3, 10));
        QCOMPARE(out.root["fonts"], source.root["fonts"]);
        QVERIFY(ReportEngine::parameterNames(out).isEmpty());
        QTemporaryDir dir;
        auto path = dir.filePath("result.json");
        QVERIFY(ReportSerializer::save(path, out).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), out.json());
        const auto previous = out.json();
        QVERIFY(!ReportEngine::generate(source, {}, out).isEmpty());
        QVERIFY(!ReportEngine::generate(source, {{"Unknown", {}}}, out).isEmpty());
        QVERIFY(!ReportEngine::generate(source, plan, source).isEmpty());
        QVERIFY(source.updateArea({}, {"Fragment", 5, 5}).isEmpty());
        QVERIFY(!ReportEngine::generate(source, {{"Fragment", {}}}, out).isEmpty());
        QCOMPARE(out.json(), previous);
        QVERIFY(source.updateArea("Row", {"Produs", 17, 17}).isEmpty());
        QVERIFY(source.updateArea({}, {"Produs_2", 17, 17}).isEmpty());
        QVERIFY(ReportEngine::generate(source, {{"Produs", {}}, {"Produs", {}}}, out).isEmpty());
        QVERIFY(out.root["areas"].toObject().contains("Produs_3"));
    }
    void instanceTable() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        const auto view = static_cast<ReportTableView *>(window.findChild<QTableView *>("view"));
        const auto original = view->table.doc.json();
        bool visited = false;
        QTimer::singleShot(0, &window, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(3000, dialog, &QDialog::reject);
            auto list = dialog->findChild<QListWidget *>("instances");
            auto button = dialog->findChild<QPushButton *>("editRows");
            auto result = static_cast<ReportTableView *>(dialog->findChild<QTableView *>("result"));
            list->setCurrentRow(2);
            QVERIFY(button->isEnabled());
            QTimer::singleShot(0, dialog, [] {
                auto editor = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(editor);
                QTimer::singleShot(1500, editor, &QDialog::reject);
                auto grid = editor->findChild<QTableView *>("grid");
                QVERIFY(grid);
                auto model = grid->model();
                QCOMPARE(model->rowCount(), 1);
                QCOMPARE(model->headerData(1, Qt::Horizontal).toString(), "Item");
                grid->setCurrentIndex(model->index(0, 1));
                grid->setFocus();
                QCoreApplication::processEvents();
                QApplication::clipboard()->setText(
                    "Creion\tbuc\t002\t1,50\r\nCaiet\tbuc\t3\t9,00\r\n");
                QTest::keyClick(grid, Qt::Key_V, Qt::ControlModifier);
                QCOMPARE(model->rowCount(), 2);
                QCOMPARE(model->index(1, 1).data().toString(), "Caiet");
                QApplication::clipboard()->setText("X\tY\nZ");
                editor->findChild<QPushButton *>("paste")->click();
                QCOMPARE(model->index(0, 1).data().toString(), "Creion");
                model->setData(model->index(1, 0), "02");
                editor->findChild<QPushButton *>("apply")->click();
            });
            button->click();
            QCOMPARE(list->count(), 7);
            QCOMPARE(result->table.index(17, 1).data().toString(), "Creion");
            QCOMPARE(result->table.index(17, 6).data().toString(), "002");
            QCOMPARE(result->table.index(17, 7).data().toString(), "1,50");
            QCOMPARE(result->table.index(18, 0).data().toString(), "02");
            QCOMPARE(result->table.index(18, 1).data().toString(), "Caiet");
            QCOMPARE(result->table.index(18, 7).data().toString(), "9,00");
            QTimer::singleShot(0, dialog, [] {
                auto editor = QApplication::activeModalWidget();
                editor->findChild<QPushButton *>("addRow")->click();
                editor->findChild<QPushButton *>("removeRow")->click();
                editor->findChild<QPushButton *>("removeRow")->click();
                editor->findChild<QPushButton *>("cancel")->click();
            });
            button->click();
            QCOMPARE(list->count(), 7);
            QCOMPARE(result->table.index(18, 1).data().toString(), "Caiet");
            visited = true;
            dialog->accept();
        });
        QTest::keyClick(&window, Qt::Key_F6);
        QVERIFY(visited);
        QCOMPARE(view->table.doc.json(), original);
        QVERIFY(!window.isWindowModified());
    }
    void generationDialog() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto view = static_cast<ReportTableView *>(window.findChild<QTableView *>("view"));
        auto before = view->table.doc.json();
        bool visited = false;
        QTimer::singleShot(0, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(0, dialog, &QDialog::reject);
            auto list = dialog->findChild<QListWidget *>("instances");
            auto names = dialog->findChild<QComboBox *>("parameterName");
            auto value = dialog->findChild<QPlainTextEdit *>("parameterValue");
            auto result = static_cast<ReportTableView *>(dialog->findChild<QTableView *>("result"));
            QVERIFY(list && names && value && result);
            QSignalSpy resets(&result->table, &QAbstractItemModel::modelReset);
            QCOMPARE(list->count(), 6);
            list->setCurrentRow(2);
            names->setCurrentText("Item");
            value->setPlainText("Creion");
            QCOMPARE(resets.count(), 0);
            dialog->findChild<QPushButton *>("duplicate")->click();
            names->setCurrentText("Item");
            QCOMPARE(value->toPlainText(), "Creion");
            value->setPlainText("Caiet");
            QCOMPARE(result->table.index(17, 1).data().toString(), "Creion");
            QCOMPARE(result->table.index(18, 1).data().toString(), "Caiet");
            dialog->findChild<QPushButton *>("up")->click();
            QCOMPARE(result->table.index(17, 1).data().toString(), "Caiet");
            names->setCurrentText("Item");
            visited = true;
        });
        QTest::keyClick(&window, Qt::Key_F6);
        QVERIFY(visited);
        window.activateWindow();
        QTRY_VERIFY(window.isActiveWindow());
        visited = false;
        QTimer::singleShot(0, &window, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(2000, dialog, &QDialog::reject);
            auto list = dialog->findChild<QListWidget *>("instances");
            auto result = static_cast<ReportTableView *>(dialog->findChild<QTableView *>("result"));
            QCOMPARE(list->count(), 7);
            QCOMPARE(list->currentRow(), 2);
            QCOMPARE(dialog->findChild<QComboBox *>("parameterName")->currentText(), "Item");
            QCOMPARE(dialog->findChild<QPlainTextEdit *>("parameterValue")->toPlainText(), "Caiet");
            QCOMPARE(result->table.index(18, 1).data().toString(), "Creion");
            dialog->findChild<QPushButton *>("remove")->click();
            QCOMPARE(result->table.index(17, 1).data().toString(), "Creion");
            QTimer::singleShot(0, [] {
                auto question = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(question);
                question->button(QMessageBox::Yes)->click();
            });
            dialog->findChild<QPushButton *>("resetPlan")->click();
            QCOMPARE(result->table.index(17, 1).data().toString(), "<Item>");
            QVERIFY(result->table.isPreview());
            dialog->reject();
            visited = true;
        });
        QTest::keyClick(&window, Qt::Key_F6);
        QVERIFY(visited);
        QCOMPARE(view->table.doc.json(), before);
        QCOMPARE(view->history.count(), 0);
        QVERIFY(!window.isWindowModified());
    }
    void numericFormats() {
        using ReportValueFormatter::format;
        using F = ReportNumberFormat;
        const QLocale locale("en_US");
        F f;
        QCOMPARE(format("000125", f, locale), "000125");
        f.type = F::Type::Number;
        f.decimals = 3;
        f.groupSeparator = " ";
        f.decimalSeparator = ",";
        f.trimTrailingZeros = true;
        QCOMPARE(format(1250.1258, f, locale), "1 250,126");
        QCOMPARE(format(-1250.5, f, locale), "-1 250,5");
        QCOMPARE(format(1250, f, locale), "1 250");
        QCOMPARE(format(0, f, locale), "0");
        f.zeroText = QStringLiteral("");
        QCOMPARE(format(0, f, locale), "");
        f.zeroText = QStringLiteral("—");
        QCOMPARE(format(0.0, f, locale), "—");
        f.decimals = 0;
        f.grouping = false;
        f.minimumIntegerDigits = 6;
        QCOMPARE(format(125, f, locale), "000125");
        QCOMPARE(format(std::numeric_limits<qlonglong>::min(), f, locale), "-9223372036854775808");
        QCOMPARE(format(std::numeric_limits<qulonglong>::max(), f, locale), "18446744073709551615");
        f.minimumIntegerDigits = 1;
        f.type = F::Type::Currency;
        f.currency = "MDL";
        f.negativeStyle = F::NegativeStyle::Parentheses;
        f.grouping = true;
        f.decimals = 2;
        f.trimTrailingZeros = false;
        QCOMPARE(format(-12500.5, f, locale), "(12 500,50 MDL)");
        f.currencyPosition = F::CurrencyPosition::Before;
        f.currencySpacing = false;
        f.negativeStyle = F::NegativeStyle::TrailingMinus;
        QCOMPARE(format(-5, f, locale), "MDL5,00-");
        f.type = F::Type::Percent;
        QCOMPARE(format(0.2, f, locale), "20,00 %");
        QCOMPARE(format(20, f, locale), "2 000,00 %");
        f.multiplyBy100 = false;
        QCOMPARE(format(20, f, locale), "20,00 %");
        QString error;
        QCOMPARE(format("000125", f, locale, &error), "000125");
        QVERIFY(!error.isEmpty());
        QCOMPARE(format(QVariant(), f, locale, &error), "");
        QVERIFY(error.isEmpty());
        f.type = F::Type::Number;
        f.prefix = "≈ ";
        f.suffix = " kg";
        QCOMPARE(format(12, f, locale), "≈ 12,00 kg");
    }

    void templateFormats() {
        using ReportValueFormatter::formatParameter;
        const QLocale locale("en_US");
        const QDate date(2026, 12, 16);
        const QTime time(14, 35, 20);
        const QDateTime stamp(date, time, QTimeZone::UTC);
        const QJsonObject formats{
            {"Number", QJsonObject{{"type", "number"}, {"decimals", 0}, {"grouping", false},
                                   {"minimumIntegerDigits", 6}}},
            {"Date", QJsonObject{{"type", "date"}, {"pattern", "d MMMM yyyy"}}},
            {"Time", QJsonObject{{"type", "time"}}},
            {"Stamp", QJsonObject{{"type", "datetime"}, {"pattern", "dd.MM.yyyy HH:mm"}}},
            {"Total", QJsonObject{{"type", "currency"}, {"currency", "MDL"}, {"locale", "en_US"},
                                  {"zeroText", QJsonValue::Null}, {"extra", QJsonValue::Null}}},
            {"Paid", QJsonObject{{"type", "boolean"}, {"trueText", "Da"}, {"falseText", "Nu"}}},
            {"Auto", QJsonValue::Null}};
        const QJsonObject obj{{"type", "template"}, {"parameters", formats}, {"locale", "ro_MD"},
                              {"extension", QJsonObject{{"note", 5}}}};
        const auto f = ReportNumberFormat::fromJson(obj);
        QVERIFY(f);
        QCOMPARE(f->toJson().toObject(), obj);
        QCOMPARE(formatParameter("Number", 125, *f, locale), "000125");
        QCOMPARE(formatParameter("Date", date, *f, locale), "16 decembrie 2026");
        QCOMPARE(formatParameter("Time", time, *f, locale), "14:35:20");
        QCOMPARE(formatParameter("Stamp", stamp, *f, locale), "16.12.2026 14:35");
        QCOMPARE(formatParameter("Total", 12500.50, *f, locale), "12,500.50 MDL");
        QCOMPARE(formatParameter("Paid", true, *f, locale), "Da");
        QCOMPARE(formatParameter("Paid", false, *f, locale), "Nu");
        QCOMPARE(formatParameter("Other", "0005", *f, locale), "0005");
        QCOMPARE(formatParameter("Auto", 47, *f, locale), "47");
        auto edited = *f;
        edited.locale.clear();
        QCOMPARE(formatParameter("Date", date, edited, locale), "16 December 2026");
        edited.parameters["Total"].decimals = 3;
        auto expected = obj;
        expected.remove("locale");
        auto children = formats;
        auto total = children.value("Total").toObject();
        total.insert("decimals", 3);
        children.insert("Total", total);
        expected.insert("parameters", children);
        QCOMPARE(edited.toJson().toObject(), expected);
    }

    void numberFormatValidation() {
        using F = ReportNumberFormat;
        const auto automatic = F::fromJson(QJsonValue::Null);
        QVERIFY(automatic && automatic->toJson().isNull());
        const QJsonObject defaults{{"type", "number"}};
        const auto plain = F::fromJson(defaults);
        QVERIFY(plain);
        QCOMPARE(plain->toJson().toObject(), defaults);
        QVERIFY(F::validLocale("ro_MD"));
        QVERIFY(F::validLocale("ru_RU"));
        QVERIFY(!F::validLocale("ro_XX"));
        QVERIFY(!F::validLocale(3));
        const QList<QJsonValue> invalid{
            42, "number", QJsonObject{}, QJsonObject{{"type", "unknown"}},
            QJsonObject{{"type", "number"}, {"decimals", 2.5}},
            QJsonObject{{"type", "number"}, {"decimals", 16}},
            QJsonObject{{"type", "number"}, {"grouping", 0}},
            QJsonObject{{"type", "number"}, {"groupSeparator", "."}, {"decimalSeparator", "."}},
            QJsonObject{{"type", "number"}, {"minimumIntegerDigits", 0}},
            QJsonObject{{"type", "currency"}}, QJsonObject{{"type", "boolean"}, {"falseText", false}},
            QJsonObject{{"type", "date"}, {"pattern", ""}},
            QJsonObject{{"type", "time"}, {"decimals", 1}},
            QJsonObject{{"type", "template"}, {"parameters", QJsonArray{}}},
            QJsonObject{{"type", "template"}, {"parameters", QJsonObject{
                {"Child", QJsonObject{{"type", "template"}, {"parameters", QJsonObject{}}}}}}}};
        for (const auto &value : invalid) {
            QString error;
            QVERIFY(!F::fromJson(value, &error));
            QVERIFY(error.startsWith("numberFormat"));
        }
        const QJsonObject number{{"type", "number"}, {"zeroText", ""}, {"extra", QJsonValue::Null}};
        auto doc = ReportDocument::create(1, 1, 10, 30);
        doc.root.insert("locale", "ro_MD");
        doc.setField(0, 0, "numberFormat", number);
        QTemporaryDir dir;
        const auto path = dir.filePath("format.json");
        QVERIFY(ReportSerializer::save(path, doc).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), doc.json());
        const auto before = loaded.json();
        const auto documentLocale = F::documentLocale(loaded.root, QLocale("en_US"));
        QCOMPARE(documentLocale.name(), "ro_MD");
        QCOMPARE(ReportValueFormatter::format(12.5, *plain, documentLocale), "12,50");
        QCOMPARE(F::documentLocale({}, QLocale("en_US")).name(), "en_US");
        doc.root.insert("locale", "invalid");
        QVERIFY(ReportSerializer::save(path, doc).contains("locale"));
        doc.root.insert("locale", "ro_MD");
        const QJsonObject bad{{"type", "number"}, {"decimals", -1}};
        doc.setField(0, 0, "numberFormat", QJsonObject{
            {"type", "template"}, {"parameters", QJsonObject{{"Price", bad}}}});
        const auto field = QStringLiteral("cells[0].numberFormat.parameters.Price.decimals");
        QVERIFY(ReportSerializer::save(path, doc).contains(field));
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), before);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(doc.json()).toJson());
        file.close();
        QVERIFY(ReportSerializer::load(path, loaded).contains(field));
        QCOMPARE(loaded.json(), before);
    }

    void formattedGeneration() {
        auto doc = ReportDocument::create(2, 1, 10, 145);
        doc.root.insert("locale", "ro_MD");
        QVERIFY(doc.updateArea({}, {"Block", 0, 1}, Qt::Vertical).isEmpty());
        const QJsonObject currency{{"type", "currency"}, {"currency", "MDL"}, {"groupSeparator", " "}};
        doc.setField(0, 0, "parameter", "Sum");
        doc.setField(0, 0, "numberFormat", currency);
        doc.setField(1, 0, "template", true);
        doc.setField(1, 0, "text", "[Date] | [Sum] | [Paid] | [Code] | [Other]");
        const QJsonObject formats{
            {"Date", QJsonObject{{"type", "date"}, {"pattern", "d MMMM yyyy"}}},
            {"Sum", QJsonObject{{"type", "number"}, {"locale", "en_US"}, {"decimals", 1}}},
            {"Paid", QJsonObject{{"type", "boolean"}, {"trueText", "Da"}}}};
        doc.setField(1, 0, "numberFormat", QJsonObject{{"type", "template"}, {"parameters", formats}});
        const auto original = doc.json();
        const ReportEngine::Parameters values{
            {"Sum", 12500.5}, {"Date", QDate(2026, 12, 16)}, {"Paid", true}, {"Code", "[Sum]"}};
        const auto sum = QStringLiteral("12 500,50 MDL");
        const auto line = QStringLiteral("16 decembrie 2026 | 12,500.5 | Da | [Sum] | [Other]");
        ReportTableModel model;
        model.replace(doc);
        QCOMPARE(model.index(0, 0).data().toString(), "<Sum>");
        model.setPreview(values);
        QCOMPARE(model.index(0, 0).data().toString(), sum);
        QCOMPARE(model.index(1, 0).data().toString(), line);
        ReportEngine engine(doc);
        auto block = engine.getArea("Block");
        block.setParameters(values);
        QVERIFY(engine.output(block).isEmpty());
        const auto generated = engine.result();
        QCOMPARE(generated.cell(0, 0).value("text").toString(), sum);
        QCOMPARE(generated.cell(1, 0).value("text").toString(), line);
        QCOMPARE(ReportEngine::evaluate(ReportCell{generated.cell(1, 0)}, values), line);
        QCOMPARE(block.parameter("Sum").typeId(), QMetaType::Double);
        block.setParameter("Sum", 2);
        QVERIFY(engine.appendRight(block).isEmpty());
        QCOMPARE(engine.result().cell(0, 1).value("text").toString(), "2,00 MDL");

        const ReportRenderer source(doc, values);
        const ReportRenderer result(generated, values);
        QVERIFY(source.formatWarning().isEmpty());
        const ReportPagination plan(doc, source, values);
        const ReportPagination output(generated, result, values);
        QCOMPARE(plan.pageCount(), 1);
        QCOMPARE(output.pageCount(), 1);
        const auto paint = [](const ReportRenderer &renderer, const ReportPagination *pages) {
            QImage image(850, 1200, QImage::Format_RGB32);
            image.fill(Qt::white);
            QPainter painter(&image);
            if (pages)
                renderer.paintPage(painter, *pages, 0);
            else
                renderer.paint(painter);
            painter.end();
            return image;
        };
        QCOMPARE(paint(source, nullptr), paint(result, nullptr));
        QCOMPARE(paint(source, &plan), paint(result, &output));
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto pdf = dir.filePath("output.pdf");
        const auto printed = dir.filePath("printer.pdf");
        QVERIFY(ReportPdf::save(pdf, source, plan).isEmpty());
        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(printed);
        QVERIFY(ReportPrint::configure(printer, output).isEmpty());
        QVERIFY(ReportPrint::print(printer, result, output).isEmpty());
        QVERIFY(QFileInfo(pdf).size() > 0 && QFileInfo(printed).size() > 0);

        ReportDocument fallback;
        QString warning;
        block.setParameter("Sum", "000125");
        QVERIFY(ReportEngine::generate(doc, {block}, fallback, nullptr, &warning).isEmpty());
        QVERIFY(warning.contains("[Sum]"));
        QCOMPARE(fallback.cell(0, 0).value("text").toString(), "000125");
        model.setPreview({{"Sum", "000125"}});
        QCOMPARE(model.index(0, 0).data().toString(), "000125");
        QVERIFY(model.index(0, 0).data(Qt::ToolTipRole).toString().contains("[Sum]"));
        QVERIFY(!ReportRenderer(doc, {{"Sum", "000125"}}).formatWarning().isEmpty());
        QCOMPARE(doc.json(), original);
    }

    void formattedDialogs() {
        auto doc = ReportDocument::create(1, 1, 10, 80);
        doc.root.insert("locale", "ro_MD");
        QVERIFY(doc.updateArea({}, {"Row", 0, 0}, Qt::Vertical).isEmpty());
        doc.setField(0, 0, "parameter", "Amount");
        doc.setField(0, 0, "numberFormat", QJsonObject{{"type", "currency"}, {"currency", "MDL"}});
        QTemporaryDir dir;
        const auto path = dir.filePath("input.json");
        QVERIFY(ReportSerializer::save(path, doc).isEmpty());
        JSONDesigner window;
        window.open(path);
        window.show();
        QCoreApplication::processEvents();
        int visits = 0;
        for (bool generation : {false, true}) {
            QTimer::singleShot(0, &window, [generation, &visits] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                QTimer::singleShot(2000, dialog, &QDialog::reject);
                auto *type = dialog->findChild<QComboBox *>("parameterType");
                auto *value = dialog->findChild<QPlainTextEdit *>(generation ? "parameterValue" : "value");
                auto *view = dialog->findChild<ReportTableView *>(generation ? "result" : "previewTable");
                QVERIFY(type && value && view);
                const auto index = view->table.index(0, 0);
                if (!generation) {
                    type->setCurrentIndex(type->findData(int(QMetaType::Double)));
                    QCOMPARE(index.data().toString(), "<Amount>");
                    type->setCurrentIndex(0);
                    value->setPlainText("000125");
                    QCOMPARE(index.data().toString(), "000125");
                    type->setCurrentIndex(type->findData(int(QMetaType::Double)));
                    value->setPlainText("12,5");
                }
                QCOMPARE(index.data().toString(), "12,50 MDL");
                if (generation) {
                    QSignalSpy resets(&view->table, &QAbstractItemModel::modelReset);
                    value->setPlainText("21.75");
                    QCOMPARE(index.data().toString(), "21,75 MDL");
                    QCOMPARE(resets.count(), 0);
                    dialog->findChild<QPushButton *>("duplicate")->click();
                    QCOMPARE(view->table.index(1, 0).data().toString(), "21,75 MDL");
                }
                ++visits;
                dialog->accept();
            });
            window.findChild<QAction *>(generation ? "generateReport" : "previewParameters")->trigger();
        }
        QCOMPARE(visits, 2);
        auto *view = window.findChild<ReportTableView *>("view");
        QCOMPARE(view->table.doc.json(), doc.json());
        QVERIFY(view->history.isClean());
    }

    void typedParameters() {
        const QDate date(2026, 12, 16);
        const QTime time(9, 5, 3, 42);
        const QDateTime timestamp(date, time, QTimeZone::UTC);
        const ReportEngine::Parameters values{
            {"Id", qlonglong(9007199254740993LL)}, {"Price", 12.75}, {"Active", false},
            {"Day", date}, {"Hour", time}, {"Stamp", timestamp}, {"Empty", QVariant()},
            {"Label", "Șir [Price]"}};
        const ReportCell parameter{QJsonObject{{"parameter", "Id"}}};
        QCOMPARE(ReportEngine::evaluate(parameter, values), "9007199254740993");
        const ReportCell line{QJsonObject{{"template", true},
            {"text", "[Price]|[Active]|[Day]|[Hour]|[Stamp]|[Empty]|[Missing]|[Label]"}}};
        QCOMPARE(ReportEngine::evaluate(line, values),
                 QStringLiteral("12.75|false|2026-12-16|09:05:03.042|2026-12-16T09:05:03.042Z||[Missing]|Șir [Price]"));
        const QHash<QString, QString> legacy{{"Id", "00017"}};
        QCOMPARE(ReportEngine::evaluate(parameter, legacy), "00017");
        const QVariantHash typed{{"Id", 0}};
        QCOMPARE(ReportEngine::evaluate(parameter, typed), "0");

        auto doc = ReportDocument::create(1, 2, 10, 30);
        doc.setField(0, 0, "parameter", "Id");
        doc.setField(0, 1, "text", "[Day] [Price]");
        doc.setField(0, 1, "template", true);
        QVERIFY(doc.updateArea({}, {"Line", 0, 0}, Qt::Vertical).isEmpty());
        ReportPageSettings settings;
        settings.header.enabled = true;
        settings.header.left = "[Day] [Price] [Page]";
        doc.root.insert("page", settings.toJson());
        const auto original = doc.json();
        ReportEngine engine(doc);
        auto row = engine.getArea("Line");
        row.setParameters(values).setParameter("Id", 7);
        QCOMPARE(row.parameter("Id").typeId(), QMetaType::Int);
        QCOMPARE(row.parameter("Day").toDate(), date);
        QCOMPARE(row.parameter("Price").typeId(), QMetaType::Double);
        QVERIFY(row.hasParameter("Empty"));
        QVERIFY(row.removeParameter("Empty"));
        QVERIFY(!row.hasParameter("Empty"));
        QVERIFY(engine.output(row).isEmpty());
        auto copy = row;
        copy.setParameters({{"Id", 8}, {"Price", 0}});
        QVERIFY(engine.output(copy).isEmpty());
        QCOMPARE(row.parameter("Id").toInt(), 7);
        const auto generated = engine.result();
        QCOMPARE(generated.cell(0, 0).value("text").toString(), "7");
        QCOMPARE(generated.cell(0, 1).value("text").toString(), "2026-12-16 12.75");
        QCOMPARE(generated.cell(1, 0).value("text").toString(), "8");
        QCOMPARE(generated.cell(1, 1).value("text").toString(), "2026-12-16 0");
        ReportDocument output;
        QVERIFY(ReportEngine::generate(doc, {row, copy}, output).isEmpty());
        QCOMPARE(output.json(), generated.json());
        QVERIFY(!engine.output(engine.getArea("Missing")).isEmpty());
        copy.setParameter("Id", QVariantMap{{"x", 1}});
        QVERIFY(!engine.output(copy).isEmpty());
        QVERIFY(!ReportEngine::generate(doc, {row, copy}, output).isEmpty());
        QCOMPARE(output.json(), generated.json());
        QCOMPARE(engine.result().json(), generated.json());
        const ReportRenderer renderer(doc, values);
        const ReportPagination plan(doc, renderer, values);
        QCOMPARE(plan.page(0).header.left, "2026-12-16 12.75 1");
        QCOMPARE(doc.json(), original);
    }

    void substitution() {
        const ReportEngine::Parameters values{
            {"A", "[B]"}, {"B", "Chișinău\nСтрока"}, {"Zero", ""}};
        ReportCell cell{QJsonObject{{"text", "[A] [B] [A] [Missing] [Zero]"}}};
        QCOMPARE(ReportEngine::evaluate(cell, values), cell.displayText());
        QVERIFY(ReportEngine::parameterNames(cell).isEmpty());
        cell.fields["parameter"] = "B";
        QCOMPARE(ReportEngine::evaluate(cell, values), "Chișinău\nСтрока");
        QCOMPARE(ReportEngine::evaluate(cell, {}), "<B>");
        cell.fields["template"] = true;
        const auto original = cell.fields;
        QCOMPARE(ReportEngine::evaluate(cell, values), "[B] Chișinău\nСтрока [B] [Missing] ");
        QCOMPARE(ReportEngine::parameterNames(cell), QStringList({"A", "B", "Missing", "Zero"}));
        QCOMPARE(cell.fields, original);
        ReportDocument doc;
        QVERIFY(ReportSerializer::load(reference, doc).isEmpty());
        const auto names = ReportEngine::parameterNames(doc);
        QCOMPARE(names.count("Total"), 1);
        QVERIFY(names.contains("Number") && names.contains("Organization"));
        const ReportCell bank{doc.cell(5, 2)};
        QCOMPARE(
            ReportEngine::evaluate(bank, {{"BankAccountNumber", "123"}, {"BankName", "Banca"}}),
            "123 la Banca");
    }
    void preview() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto view = static_cast<ReportTableView *>(window.findChild<QTableView *>("view"));
        QVERIFY(view);
        const auto original = view->table.doc.json();
        bool visited = false;
        QTimer::singleShot(0, [&] {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(0, dialog, &QDialog::reject);
            auto list = dialog->findChild<QListWidget *>("names");
            auto value = dialog->findChild<QPlainTextEdit *>("value");
            auto table =
                static_cast<ReportTableView *>(dialog->findChild<QTableView *>("previewTable"));
            QVERIFY(list && value && table);
            auto &model = table->table;
            auto number = model.index(5, 7);
            QVERIFY(!(model.flags(number) & Qt::ItemIsEditable));
            QVERIFY(!model.setData(number, "Modificat"));
            const auto matches = list->findItems("Number", Qt::MatchExactly);
            QCOMPARE(matches.size(), 1);
            list->setCurrentItem(matches.first());
            value->setPlainText("007");
            QCOMPARE(number.data().toString(), "FACTURA nr. 007\nСЧЕТ-ФАКТУРА");
            QCOMPARE(number.data(Qt::EditRole).toString(), "FACTURA nr. [Number]\nСЧЕТ-ФАКТУРА");
            dialog->findChild<QPushButton *>("resetValue")->click();
            QCOMPARE(number.data(), number.data(Qt::EditRole));
            list->setCurrentItem(list->findItems("Organization", Qt::MatchExactly).first());
            value->setPlainText("Întreprindere [Number]");
            QCOMPARE(model.index(1, 2).data().toString(), "Întreprindere [Number]");
            QCOMPARE(model.doc.json(), original);
            QCOMPARE(table->history.count(), 0);
            visited = true;
        });
        QTest::keyClick(&window, Qt::Key_F5);
        QVERIFY(visited);
        QCOMPARE(view->table.doc.json(), original);
        QCOMPARE(view->history.count(), 0);
        QVERIFY(!window.isWindowModified());
        QTemporaryDir dir;
        const auto file = dir.filePath("preview.json");
        QVERIFY(ReportSerializer::save(file, view->table.doc).isEmpty());
        ReportDocument saved;
        QVERIFY(ReportSerializer::load(file, saved).isEmpty());
        QCOMPARE(saved.json(), original);
    }
    void imageEditor() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto view = static_cast<ReportTableView *>(window.findChild<QTableView *>("view"));
        auto box = window.findChild<QComboBox *>("images");
        auto edit = window.findChild<QPushButton *>("editImage");
        auto add = window.findChild<QPushButton *>("newImage");
        auto remove = window.findChild<QPushButton *>("removeImage");
        QVERIFY(view && box && edit && add && remove);
        auto &doc = view->table.doc;
        auto original = doc.json();
        QCOMPARE(box->count(), 5);
        box->setCurrentIndex(1);
        QCOMPARE(box->currentData().toString(), "Logo");
        QImage preview(24, 24, QImage::Format_RGB32);
        preview.fill(Qt::magenta);
        view->setImagePreview("Logo", preview);
        view->setZoom(75);
        auto center = QPoint(view->columnViewportPosition(7) + view->columnWidth(7) * 2,
                             view->rowViewportPosition(1) + view->rowHeight(1) * 2);
        auto shot = view->viewport()->grab().toImage();
        QVERIFY(shot.rect().contains(center));
        QCOMPARE(shot.pixelColor(center), QColor(Qt::magenta));
        view->setImagesVisible(false);
        QVERIFY(view->viewport()->grab().toImage().pixelColor(center) != QColor(Qt::magenta));
        view->setImagesVisible(true);
        QCOMPARE(doc.json(), original);
        QCOMPARE(view->history.count(), 0);
        auto fill = [](QString name) {
            QTimer::singleShot(0, [name] {
                auto dialog = QApplication::activeModalWidget();
                QVERIFY(dialog);
                dialog->findChild<QLineEdit *>("imageName")->setText(name);
                dialog->findChild<QSpinBox *>("row")->setValue(2);
                dialog->findChild<QSpinBox *>("column")->setValue(3);
                dialog->findChild<QSpinBox *>("rowSpan")->setValue(3);
                dialog->findChild<QSpinBox *>("colSpan")->setValue(2);
                dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
                if (dialog->isVisible())
                    dialog->close();
            });
        };
        fill("Siglă");
        edit->click();
        QCOMPARE(doc.images().first().name, "Siglă");
        QCOMPARE(doc.images().first().bounds, QRect(3, 2, 2, 3));
        view->setCurrentIndex(view->table.index(2, 3));
        fill("Suprapunere");
        add->click();
        QCOMPARE(doc.images().size(), 5);
        QCOMPARE(doc.images().last().bounds, doc.images().first().bounds);
        QVERIFY(!view->updateImage(0, "", QRect(1, 1, 1, 1)).isEmpty());
        QVERIFY(!view->updateImage(0, "X", QRect(10, 44, 2, 1)).isEmpty());
        QCOMPARE(view->history.count(), 2);
        remove->click();
        QCOMPARE(doc.images().size(), 4);
        view->history.undo();
        QCOMPARE(doc.images().size(), 5);
        view->history.undo();
        view->history.undo();
        QCOMPARE(doc.json(), original);
        view->history.redo();
        auto saved = doc;
        auto items = saved.root["images"].toArray();
        auto item = items.first().toObject();
        item["extra"] = QJsonValue::Null;
        items.replace(0, item);
        saved.root["images"] = items;
        QVERIFY(saved.updateImage(0, "Altă siglă", QRect(0, 0, 1, 1)).isEmpty());
        QVERIFY(saved.images().first().properties.value("extra").isNull());
        QTemporaryDir dir;
        auto path = dir.filePath("images.json");
        QVERIFY(ReportSerializer::save(path, saved).isEmpty());
        window.open(path);
        QCOMPARE(doc.json(), saved.json());
    }
    void workspace() {
        JSONDesigner window;
        window.resize(1390, 890);
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto view = window.findChild<ReportTableView *>("view");
        auto workspace = window.findChild<QWidget *>("workspace");
        QVERIFY(view && workspace);
        const auto original = view->table.doc.json();
        QVERIFY(view->x() >= 64 && view->y() >= 46);
        QCOMPARE(workspace->grab().toImage().pixelColor(5, 5), QColor("#a1a1a5"));
        view->setZoom(65);
        QCoreApplication::processEvents();
        QTRY_COMPARE(view->viewport()->width(), view->horizontalHeader()->length());
        view->setZoom(25);
        QTRY_COMPARE(view->viewport()->height(), view->verticalHeader()->length());
        view->setZoom(150);
        QTRY_VERIFY(view->horizontalScrollBar()->maximum() > 0);
        QTRY_VERIFY(view->verticalScrollBar()->maximum() > 0);
        QCOMPARE(view->table.doc.json(), original);
        QCOMPARE(view->history.count(), 0);
    }
    void newReport() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        auto *view = window.findChild<ReportTableView *>("view");
        auto *create = window.findChild<QAction *>("newReport");
        auto *remove = window.findChild<QAction *>("removeReport");
        QVERIFY(view && create && remove);
        QVERIFY(!create->icon().isNull() && !remove->icon().isNull());
        QCOMPARE(create->shortcut(), QKeySequence(QKeySequence::New));
        const auto original = view->table.doc.json();
        QTimer::singleShot(0, &window, [] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            dialog->reject();
        });
        create->trigger();
        QCOMPARE(view->table.doc.json(), original);
        QTimer::singleShot(0, &window, [] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            dialog->findChild<QSpinBox *>("rowCount")->setValue(12);
            dialog->findChild<QSpinBox *>("columnCount")->setValue(7);
            dialog->findChild<QDoubleSpinBox *>("rowHeight")->setValue(7.35);
            dialog->findChild<QDoubleSpinBox *>("columnWidth")->setValue(21.45);
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        create->trigger();
        const auto &doc = view->table.doc;
        QCOMPARE(doc.rows, 12);
        QCOMPARE(doc.columns(), 7);
        QVERIFY(doc.cells.isEmpty());
        QVERIFY(doc.areas().isEmpty());
        QVERIFY(doc.images().isEmpty());
        QVERIFY(window.isWindowModified());
        QCOMPARE(view->rowHeight(11), qRound(ReportUnits::pixels(7.35, view->logicalDpiY())));
        QCOMPARE(view->columnWidth(6), qRound(ReportUnits::pixels(21.45, view->logicalDpiX())));
        const auto json = doc.json();
        QCOMPARE(json.value("rows").toArray().at(11).toObject().value("height").toDouble(), 7.35);
        QCOMPARE(json.value("columns").toArray().at(6).toDouble(), 21.45);
        view->setZoom(200);
        QCOMPARE(view->rowHeight(0), qRound(ReportUnits::pixels(14.7, view->logicalDpiY())));
        QCOMPARE(view->columnWidth(0), qRound(ReportUnits::pixels(42.9, view->logicalDpiX())));
        QCOMPARE(doc.json(), json);
        QVERIFY(view->table.setData(view->table.index(11, 6), "Test"));
        view->history.undo();
        QVERIFY(window.isWindowModified());
        view->history.redo();
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("new.json");
        QVERIFY(ReportSerializer::save(path, doc).isEmpty());
        view->setZoom(100);
        window.open(path);
        QCOMPARE(view->rowHeight(11), qRound(ReportUnits::pixels(7.35, view->logicalDpiY())));
        QCOMPARE(view->columnWidth(6), qRound(ReportUnits::pixels(21.45, view->logicalDpiX())));
        QCOMPARE(view->table.index(11, 6).data().toString(), "Test");
        QVERIFY(!window.isWindowModified());
    }

    void removeReport() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto path = dir.filePath("temporary.json");
        QVERIFY(QFile::copy(reference, path));
        JSONDesigner window;
        window.open(path);
        window.show();
        auto *view = window.findChild<ReportTableView *>("view");
        auto *remove = window.findChild<QAction *>("removeReport");
        QVERIFY(view && remove);
        QVERIFY(view->table.setData(view->table.index(0, 0), "Test"));
        const auto before = view->table.doc.json();
        const auto answer = [&window, remove, path](bool accept) {
            QTimer::singleShot(0, &window, [accept, path] {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                if (!box->informativeText().contains(path) ||
                    box->defaultButton() != box->button(QMessageBox::Cancel)) {
                    box->reject();
                    QFAIL("Confirmare incorectă");
                }
                if (accept) {
                    const auto buttons = box->buttons();
                    for (auto *button : buttons) {
                        if (box->buttonRole(button) == QMessageBox::DestructiveRole) {
                            button->click();
                            return;
                        }
                    }
                }
                box->reject();
            });
            remove->trigger();
        };
        answer(false);
        QVERIFY(QFile::exists(path));
        QCOMPARE(view->table.doc.json(), before);
        QVERIFY(window.isWindowModified());
        answer(true);
        QVERIFY(!QFile::exists(path));
        QVERIFY(QFile::exists(reference));
        QCOMPARE(view->table.rowCount(), 0);
        QCOMPARE(view->table.columnCount(), 0);
        QVERIFY(!window.isWindowModified());
        QVERIFY(!view->history.canUndo());
        QVERIFY(!remove->isEnabled());
        QVERIFY(!window.findChild<QAction *>("saveFile")->isEnabled());
        QVERIFY(window.findChild<QAction *>("newReport")->isEnabled());
        window.open(reference);
        QVERIFY(remove->isEnabled());
        QVERIFY(view->table.rowCount() > 0);
    }

    void columnAreaRanges() {
        ReportDocument doc;
        QVERIFY(ReportSerializer::load(reference, doc).isEmpty());
        QVERIFY(!doc.root.contains("columnAreas"));
        QVERIFY(doc.changeSection(Qt::Horizontal, 0, true));
        QVERIFY(!doc.root.contains("columnAreas"));
        const auto rows = doc.root.value("areas");
        doc.root.insert("cellAreas", QJsonObject{{"unknown", QJsonValue::Null}});
        QVERIFY(doc.updateArea({}, {"Row", 2, 6}, Qt::Horizontal).isEmpty());
        QVERIFY(doc.updateArea({}, {"Single", 4, 4}, Qt::Horizontal).isEmpty());
        QVERIFY(!doc.updateArea({}, {"Row", 1, 2}, Qt::Horizontal).isEmpty());
        QVERIFY(!doc.updateArea({}, {"Bad", 0, doc.columns()}, Qt::Horizontal).isEmpty());
        const auto original = doc.json();
        const auto range = [&doc](const QString &name) {
            return doc.root.value("columnAreas").toObject().value(name).toArray();
        };
        QBitArray sections(doc.columns());
        sections.setBit(2);
        sections.setBit(4);
        QVERIFY(doc.changeSections(Qt::Horizontal, sections, true));
        QCOMPARE(range("Row"), QJsonArray({3, 8}));
        QCOMPARE(range("Single"), QJsonArray({6, 6}));
        QCOMPARE(doc.root.value("areas"), rows);
        QTemporaryDir dir;
        const auto path = dir.filePath("columns.json");
        QVERIFY(ReportSerializer::save(path, doc).isEmpty());
        ReportDocument copy;
        QVERIFY(ReportSerializer::load(path, copy).isEmpty());
        QCOMPARE(copy.json(), doc.json());
        QCOMPARE(copy.root.value("cellAreas"), original.value("cellAreas"));
        QVERIFY(doc.changeSection(Qt::Vertical, 0, true));
        QCOMPARE(doc.root.value("columnAreas"), copy.root.value("columnAreas"));
        sections = QBitArray(doc.columns());
        sections.setBit(3);
        sections.setBit(6);
        sections.setBit(8);
        QVERIFY(doc.changeSections(Qt::Horizontal, sections, false));
        QCOMPARE(range("Row"), QJsonArray({3, 5}));
        QVERIFY(!doc.root.value("columnAreas").toObject().contains("Single"));
    }

    void columnAreaEditor() {
        JSONDesigner window;
        window.open(reference);
        window.resize(1300, 850);
        window.show();
        QCoreApplication::processEvents();
        auto *view = window.findChild<ReportTableView *>("view");
        auto *axis = window.findChild<QComboBox *>("areaAxis");
        auto *areas = window.findChild<QComboBox *>("areas");
        auto *header = qobject_cast<ReportHeaderView *>(view->horizontalHeader());
        QVERIFY(axis && areas && header);
        const int base = header->height();
        const auto original = view->table.doc.json();
        axis->setCurrentIndex(1);
        const QItemSelection selection(view->table.index(5, 1), view->table.index(6, 3));
        view->selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
        const auto fill = [&window](const QString &name) {
            QTimer::singleShot(0, &window, [name] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto *first = dialog->findChild<QSpinBox *>("firstRow");
                auto *last = dialog->findChild<QSpinBox *>("lastRow");
                if (first->value() != 1 || last->value() != 3) {
                    dialog->reject();
                    QFAIL("Interval de coloane incorect");
                }
                dialog->findChild<QLineEdit *>("areaName")->setText(name);
                dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
                if (dialog->isVisible())
                    dialog->reject();
            });
        };
        fill("Row");
        window.findChild<QPushButton *>("newArea")->click();
        QTRY_VERIFY(header->height() > base);
        const int oneLane = header->height();
        const QPoint point(header->sectionViewportPosition(1) + 4, 4);
        QCOMPARE(header->areaAt(point), "Row");
        axis->setCurrentIndex(0);
        QTest::mouseClick(header->viewport(), Qt::LeftButton, {}, point);
        QCOMPARE(axis->currentIndex(), 1);
        QCOMPARE(areas->currentData().toString(), "Row");
        QCOMPARE(view->selectionModel()->selection(), selection);
        QCOMPARE(view->history.count(), 1);
        fill("Zile");
        window.findChild<QPushButton *>("editArea")->click();
        QCOMPARE(header->areaAt(point), "Zile");
        QCOMPARE(view->table.doc.root.value("areas"), original.value("areas"));
        window.findChild<QPushButton *>("removeArea")->click();
        QTRY_COMPARE(header->height(), base);
        QCOMPARE(view->table.doc.root.value("columnAreas"), QJsonValue(QJsonObject{}));
        view->history.undo();
        QTRY_COMPARE(header->height(), oneLane);
        QCOMPARE(header->areaAt(point), "Zile");
        view->history.undo();
        view->history.undo();
        QCOMPARE(view->table.doc.json(), original);
        view->history.redo();
        QVERIFY(view->updateArea({}, {"Total", 2, 4}, Qt::Horizontal).isEmpty());
        QTRY_VERIFY(header->height() > oneLane);
        view->setZoom(75);
        view->setColumnWidth(1, 110);
        const int x = header->sectionViewportPosition(2) + 5;
        QCOMPARE(header->areaAt({x, 4}), "Row");
        QCOMPARE(header->areaAt({x, oneLane - base + 4}), "Total");
    }

    void areaHeader() {
        JSONDesigner window;
        window.open(reference);
        window.resize(1470, 960);
        window.show();
        QCoreApplication::processEvents();
        auto view = window.findChild<ReportTableView *>("view");
        auto header = qobject_cast<ReportHeaderView *>(view->verticalHeader());
        QVERIFY(header);
        const auto source = view->table.doc.json();
        QCOMPARE(header->areaAt({5, 5}), "Header");
        view->setZoom(75);
        QCoreApplication::processEvents();
        auto rowY = [&](int row) {
            return view->rowViewportPosition(row) + view->rowHeight(row) / 2;
        };
        QCOMPARE(header->areaAt({5, rowY(16)}), "TableHeader");
        QCOMPARE(header->areaAt({5, rowY(17)}), "Row");
        QVERIFY(header->areaAt({5, rowY(18)}).isEmpty());
        view->setRowHeight(2, 40);
        QCOMPARE(header->areaAt({5, rowY(16)}), "TableHeader");
        const auto pixels = view->viewport()->grab().toImage();
        QCOMPARE(pixels.pixelColor(20, view->rowViewportPosition(16)), QColor("#e33434"));
        auto selection = view->selectionModel()->selection();
        QTest::mouseClick(header->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(6, rowY(17)));
        QCOMPARE(window.findChild<QComboBox *>("areas")->currentData().toString(), "Row");
        QCOMPARE(view->selectionModel()->selection(), selection);
        view->setZoom(125);
        view->scrollToBottom();
        QCoreApplication::processEvents();
        QCOMPARE(header->areaAt({6, rowY(44)}), "FacsimileFooter");
        QCOMPARE(view->history.count(), 1);
        view->history.undo();
        QCOMPARE(view->table.doc.json(), source);
        QVERIFY(view->updateArea({}, {"Extra", 35, 37}).isEmpty());
        QCoreApplication::processEvents();
        QCOMPARE(header->areaAt({header->width() / 2, rowY(36)}), "Extra");
        view->history.undo();
        QCOMPARE(view->table.doc.json(), source);
    }
    void namedAreas() {
        JSONDesigner window;
        window.open(reference);
        window.show();
        QCoreApplication::processEvents();
        auto view = static_cast<ReportTableView *>(window.findChild<QTableView *>("view"));
        auto combo = window.findChild<QComboBox *>("areas");
        auto add = window.findChild<QPushButton *>("newArea");
        auto edit = window.findChild<QPushButton *>("editArea");
        QVERIFY(view && combo && add && edit);
        auto &model = view->table;
        const auto original = model.doc.json();
        auto selected = QItemSelection(model.index(18, 0), model.index(20, 1));
        view->selectionModel()->select(selected, QItemSelectionModel::ClearAndSelect);
        combo->setCurrentIndex(combo->findData("Header"));
        view->viewport()->repaint();
        QCOMPARE(view->selectionModel()->selection(), selected);
        QCOMPARE(view->history.count(), 0);
        auto fillDialog = [](QString name, int first, int last) {
            QTimer::singleShot(0, [=] {
                auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                auto start = dialog->findChild<QSpinBox *>("firstRow");
                auto end = dialog->findChild<QSpinBox *>("lastRow");
                if (!start || !end || start->value() != 18 || end->value() != 20) {
                    dialog->reject();
                    QFAIL("Interval inițial incorect");
                }
                dialog->findChild<QLineEdit *>("areaName")->setText(name);
                start->setValue(first);
                end->setValue(last);
                dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
                if (dialog->isVisible())
                    dialog->reject();
            });
        };
        fillDialog("Secțiune", 18, 20);
        add->click();
        QCOMPARE(combo->currentData().toString(), "Secțiune");
        QVERIFY(edit->isEnabled());
        fillDialog("Rând final", 44, 44);
        edit->click();
        QCOMPARE(combo->currentData().toString(), "Rând final");
        QCOMPARE(view->history.count(), 2);
        auto expected = original;
        auto areas = original.value("areas").toObject();
        areas["Rând final"] = QJsonArray{44, 44};
        expected["areas"] = areas;
        QCOMPARE(model.doc.json(), expected);
        QVERIFY(!view->updateArea({}, {"Header", 1, 3}).isEmpty());
        QVERIFY(!view->updateArea("Header", {"Footer", 1, 3}).isEmpty());
        QVERIFY(!view->updateArea({}, {"  ", 1, 3}).isEmpty());
        QVERIFY(!view->updateArea({}, {"X", 4, 2}).isEmpty());
        QVERIFY(!view->updateArea({}, {"X", 0, 45}).isEmpty());
        QCOMPARE(view->history.count(), 2);
        view->history.undo();
        QVERIFY(combo->findData("Secțiune") > 0);
        view->history.undo();
        QCOMPARE(model.doc.json(), original);
        QVERIFY(!window.isWindowModified());
        view->history.redo();
        view->history.redo();
        QTemporaryDir dir;
        auto file = dir.filePath("areas.json");
        QVERIFY(ReportSerializer::save(file, model.doc).isEmpty());
        window.open(file);
        QCOMPARE(model.doc.json(), expected);
        const int index = combo->findData("Rând final");
        QVERIFY(index > 0);
        auto *remove = window.findChild<QPushButton *>("removeArea");
        QVERIFY(remove && !remove->isEnabled());
        QVERIFY(!view->removeArea("Absent"));
        QCOMPARE(view->history.count(), 0);
        combo->setCurrentIndex(index);
        QVERIFY(remove->isEnabled());
        remove->click();
        QCOMPARE(combo->findData("Rând final"), -1);
        QVERIFY(!remove->isEnabled());
        QCOMPARE(model.doc.json(), original);
        QCOMPARE(view->history.count(), 1);
        view->history.undo();
        QCOMPARE(model.doc.json(), expected);
        QVERIFY(combo->findData("Rând final") > 0);
        QVERIFY(!window.isWindowModified());
        view->history.redo();
        QCOMPARE(model.doc.json(), original);
        QVERIFY(ReportSerializer::save(file, model.doc).isEmpty());
        ReportDocument saved;
        QVERIFY(ReportSerializer::load(file, saved).isEmpty());
        QCOMPARE(saved.json(), original);
    }
    void cutAndPasteSpecial() {
        using Mode = ReportTableView::PasteMode;
        ReportDocument doc;
        QVERIFY(ReportSerializer::load(reference, doc).isEmpty());
        doc.setField(43, 0, "text", "Total [Sum]");
        doc.setField(43, 0, "template", true);
        doc.setField(43, 0, "font", 1);
        doc.setField(43, 0, "textColor", "#112233");
        doc.setField(43, 0, "borders", QJsonObject{{"top", 4}});
        doc.setField(43, 0, "extra", QJsonValue::Null);
        doc.setField(43, 2, "backgroundColor", "#ABCDEF");
        doc.setField(43, 3, "parameter", "Price");
        JSONDesigner window;
        auto *view = window.findChild<ReportTableView *>("view");
        auto *menu = window.findChild<QMenu *>("pasteSpecialMenu");
        QVERIFY(menu && view->actions().contains(menu->menuAction()));
        QCOMPARE(menu->actions().size(), 3);
        view->display(doc);
        window.show();
        view->setFocus();
        auto &model = view->table;
        view->setCurrentIndex(model.index(43, 0));
        QCoreApplication::processEvents();
        QTest::keyClick(view, Qt::Key_X, Qt::ControlModifier);
        QTest::keyRelease(view, Qt::Key_Control, Qt::NoModifier);
        QCOMPARE(view->history.count(), 1);
        const auto cleared = model.doc.cell(43, 0);
        QVERIFY(cleared.value("text").toString().isEmpty());
        QVERIFY(!cleared.contains("template") && !cleared.contains("textColor"));
        QVERIFY(cleared.value("extra").isNull());
        QCOMPARE(QApplication::clipboard()->text(), "Total [Sum]");
        const auto afterCut = model.doc.json();
        view->setCurrentIndex(model.index(43, 3));
        QVERIFY(!view->pasteSelection().isEmpty());
        QCOMPARE(model.doc.json(), afterCut);
        view->history.undo();
        QCOMPARE(model.doc.json(), doc.json());
        view->history.redo();
        view->setCurrentIndex(model.index(43, 2));
        QTest::keyClick(view, Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(menu->isVisible());
        menu->hide();
        QTest::keyRelease(view, Qt::Key_Shift, Qt::NoModifier);
        QTest::keyRelease(view, Qt::Key_Control, Qt::NoModifier);
        menu->actions().at(1)->trigger();
        const auto content = model.doc.cell(43, 2);
        QCOMPARE(content.value("text").toString(), "Total [Sum]");
        QVERIFY(content.value("template").toBool());
        QCOMPARE(content.value("backgroundColor").toString(), "#ABCDEF");
        QCOMPARE(content.value("font").toInt(), -1);
        QVERIFY(!content.contains("textColor"));
        view->setCurrentIndex(model.index(43, 3));
        menu->actions().at(2)->trigger();
        const auto formatted = model.doc.cell(43, 3);
        QCOMPARE(formatted.value("parameter").toString(), "Price");
        QVERIFY(!formatted.contains("template"));
        QCOMPARE(formatted.value("font").toInt(), 1);
        QCOMPARE(formatted.value("textColor").toString(), "#112233");
        QCOMPARE(formatted.value("borders").toObject().value("top").toInt(), 4);
        QCOMPARE(view->history.count(), 3);
        QApplication::clipboard()->setText("TSV");
        QVERIFY(!view->pasteSpecial(Mode::Formatting).isEmpty());
        QCOMPARE(view->history.count(), 3);
        view->display(doc);
        view->selectionModel()->select(QItemSelection(model.index(1, 2), model.index(1, 3)),
                                       QItemSelectionModel::ClearAndSelect);
        QVERIFY(!view->cutSelection().isEmpty());
        QCOMPARE(QApplication::clipboard()->text(), "TSV");
        QCOMPARE(model.doc.json(), doc.json());
        view->setCurrentIndex(model.index(1, 2));
        QVERIFY(view->cutSelection().isEmpty());
        QCOMPARE(view->columnSpan(1, 2), 1);
        view->setCurrentIndex(model.index(44, 0));
        QVERIFY(!view->pasteSpecial(Mode::Formatting).isEmpty());
        QVERIFY(view->pasteSelection().isEmpty());
        QCOMPARE(view->columnSpan(44, 0), 5);
        QCOMPARE(model.doc.cell(44, 0).value("parameter").toString(), "Organization");
        view->history.undo();
        view->history.undo();
        QCOMPARE(model.doc.json(), doc.json());
        model.setPreview({});
        QVERIFY(!view->cutSelection().isEmpty());
        QCOMPARE(model.doc.json(), doc.json());
    }
    void formattedClipboard() {
        ReportDocument source;
        QVERIFY(ReportSerializer::load(reference, source).isEmpty());
        source.cells = {};
        source.positions.clear();
        source.setField(0, 0, "text", "Total [Price]");
        source.setField(0, 0, "template", true);
        source.setField(0, 0, "font", 1);
        source.setField(0, 0, "wrap", true);
        source.setField(0, 0, "hAlign", "right");
        source.setField(0, 0, "vAlign", "top");
        source.setField(0, 0, "textColor", "#123456");
        source.setField(0, 0, "backgroundColor", "#FFEEDD");
        source.setField(0, 0, "borders", QJsonObject{{"top", 4}, {"left", 2}});
        source.setField(0, 1, "parameter", "Quantity");
        source.setField(0, 1, "font", 1);
        source.setField(1, 1, "textColor", "#112233");
        source.setField(1, 1, "backgroundColor", QJsonValue::Null);
        ReportTableView from;
        from.display(source);
        from.selectionModel()->select(QItemSelection(from.table.index(0, 0), from.table.index(1, 1)),
                                      QItemSelectionModel::ClearAndSelect);
        QVERIFY(from.copySelection().isEmpty());
        const auto *clipboard = QApplication::clipboard();
        QCOMPARE(clipboard->text(), "Total [Price]\t<Quantity>\n\t");
        const QString mime = QStringLiteral("application/x-jsondesigner-cells-v1+json");
        QVERIFY(clipboard->mimeData()->hasFormat(mime));
        const auto bytes = clipboard->mimeData()->data(mime);
        auto dest = source;
        const auto fonts = source.root.value("fonts").toArray();
        dest.root.insert("fonts", QJsonArray{fonts.at(0)});
        dest.cells = {};
        dest.positions.clear();
        dest.setField(2, 2, "borders", QJsonObject{{"right", 3}, {"extra", 8}});
        dest.setField(2, 2, "numberFormat", "custom");
        dest.setField(2, 2, "unknown", QJsonValue::Null);
        dest.setField(3, 2, "text", "Old");
        dest.setField(3, 2, "backgroundColor", "#FFFFFF");
        ReportTableView to;
        to.display(dest);
        to.setCurrentIndex(to.table.index(2, 2));
        QVERIFY(to.pasteSelection().isEmpty());
        const auto &result = to.table.doc;
        const auto pasted = result.cell(2, 2);
        const auto original = source.cell(0, 0);
        for (const auto *key : {"text", "template", "wrap", "hAlign", "vAlign",
                                "textColor", "backgroundColor"})
            QCOMPARE(pasted.value(key), original.value(key));
        const QJsonObject borders{{"top", 4}, {"left", 2}, {"extra", 8}};
        QCOMPARE(pasted.value("borders").toObject(), borders);
        QVERIFY(pasted.value("unknown").isNull());
        QCOMPARE(pasted.value("numberFormat").toString(), "custom");
        QCOMPARE(result.cell(2, 3).value("parameter").toString(), "Quantity");
        QCOMPARE(result.cell(3, 3).value("textColor").toString(), "#112233");
        QVERIFY(result.cell(3, 3).value("backgroundColor").isNull());
        QVERIFY(!result.cell(3, 2).contains("backgroundColor"));
        QVERIFY(result.cell(3, 2).value("text").toString().isEmpty());
        QCOMPARE(result.root.value("fonts").toArray(), QJsonArray({fonts.at(0), fonts.at(1)}));
        QCOMPARE(to.history.count(), 1);
        const auto snapshot = result.json();
        QVERIFY(to.pasteSelection().isEmpty());
        QCOMPARE(to.history.count(), 1);
        to.history.undo();
        QCOMPARE(result.json(), dest.json());
        to.history.redo();
        QCOMPARE(result.json(), snapshot);
        to.setCurrentIndex(to.table.index(4, 2));
        QVERIFY(to.pasteSelection().isEmpty());
        QCOMPARE(result.root.value("fonts").toArray().size(), 2);
        const auto before = result.json();
        auto data = QJsonDocument::fromJson(bytes).object();
        data.insert("fonts", QJsonArray{});
        auto *bad = new QMimeData;
        bad->setData(mime, QJsonDocument(data).toJson());
        bad->setText("X");
        QApplication::clipboard()->setMimeData(bad);
        QVERIFY(!to.pasteSelection().isEmpty());
        QCOMPARE(result.json(), before);
        QApplication::clipboard()->setText("Text");
        QVERIFY(to.pasteSelection().isEmpty());
        QCOMPARE(result.cell(4, 2).value("textColor").toString(), "#123456");
        QCOMPARE(from.table.doc.json(), source.json());
    }

    void mergedClipboard() {
        ReportDocument doc;
        QVERIFY(ReportSerializer::load(reference, doc).isEmpty());
        doc.setField(1, 2, "backgroundColor", "#123456");
        ReportTableView view;
        view.display(doc);
        view.setCurrentIndex(view.table.index(1, 2));
        QVERIFY(view.copySelection().isEmpty());
        view.setCurrentIndex(view.table.index(43, 0));
        QVERIFY(view.pasteSelection().isEmpty());
        QCOMPARE(view.columnSpan(43, 0), 5);
        const auto copied = view.table.doc.cell(43, 0);
        QCOMPARE(copied.value("parameter").toString(), "Organization");
        QCOMPARE(copied.value("backgroundColor").toString(), "#123456");
        QCOMPARE(view.history.count(), 1);
        view.history.undo();
        QCOMPARE(view.columnSpan(43, 0), 1);
        QCOMPARE(view.table.doc.json(), doc.json());
        view.history.redo();
        QCOMPARE(view.columnSpan(43, 0), 5);
        QTemporaryDir dir;
        const auto path = dir.filePath("copied.json");
        QVERIFY(ReportSerializer::save(path, view.table.doc).isEmpty());
        ReportDocument loaded;
        QVERIFY(ReportSerializer::load(path, loaded).isEmpty());
        QCOMPARE(loaded.json(), view.table.doc.json());
        doc.setField(43, 2, "text", "Păstrat");
        view.display(doc);
        view.setCurrentIndex(view.table.index(43, 0));
        QVERIFY(!view.pasteSelection().isEmpty());
        QCOMPARE(view.table.doc.json(), doc.json());
        QCOMPARE(view.history.count(), 0);
        view.selectionModel()->select(QItemSelection(view.table.index(1, 2), view.table.index(1, 3)),
                                      QItemSelectionModel::ClearAndSelect);
        QVERIFY(!view.copySelection().isEmpty());
        QVERIFY(QApplication::clipboard()->text().contains("Organization"));
        QVERIFY(!QApplication::clipboard()->mimeData()->hasFormat(
            QStringLiteral("application/x-jsondesigner-cells-v1+json")));
    }
    void clipboard() {
        ReportDocument doc;
        QVERIFY(ReportSerializer::load(reference, doc).isEmpty());
        ReportTableView view;
        view.display(doc);
        view.show();
        auto &model = view.table;
        auto source = model.index(43, 0);
        view.setCurrentIndex(source);
        QApplication::clipboard()->setText("\"Șț\nA\"\t\"a\"\"b\"\r\n\tZ\r\n");
        QVERIFY(view.pasteSelection().isEmpty());
        QCOMPARE(view.history.count(), 1);
        QCOMPARE(source.data().toString(), "Șț\nA");
        QCOMPARE(model.index(43, 1).data().toString(), "a\"b");
        QVERIFY(model.doc.cell(44, 0).isEmpty());
        view.selectionModel()->select(QItemSelection(source, model.index(44, 1)),
                                      QItemSelectionModel::ClearAndSelect);
        QVERIFY(view.copySelection().isEmpty());
        view.setCurrentIndex(model.index(43, 2));
        QVERIFY(view.pasteSelection().isEmpty());
        QCOMPARE(model.index(44, 3).data().toString(), "Z");
        QCOMPARE(model.index(43, 2).data().toString(), source.data().toString());
        view.history.undo();
        QVERIFY(model.doc.cell(44, 3).isEmpty());
        view.history.redo();
        QCOMPARE(model.index(44, 3).data().toString(), "Z");
        const auto before = model.doc.json();
        view.setCurrentIndex(model.index(44, 10));
        QVERIFY(!view.pasteSelection().isEmpty());
        view.setCurrentIndex(model.index(1, 2));
        QApplication::clipboard()->setText("X");
        QVERIFY(!view.pasteSelection().isEmpty());
        view.setCurrentIndex(model.index(43, 0));
        QApplication::clipboard()->setText("a\tb\nc");
        QVERIFY(!view.pasteSelection().isEmpty());
        QCOMPARE(model.doc.json(), before);
        QCOMPARE(view.history.count(), 2);
    }
    void invoice() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        auto file = dir.filePath("saved.json");
        ReportDocument d;
        QVERIFY(ReportSerializer::load(reference, d).isEmpty());
        QFile original(reference);
        QVERIFY(original.open(QFile::ReadOnly));
        auto source = QJsonDocument::fromJson(original.readAll()).object();
        QVERIFY(d.json() == source);
        ReportTableView view;
        view.display(d);
        view.show();
        QCoreApplication::processEvents();
        QVERIFY(view.table.rowCount() == 45 && view.table.columnCount() == 11);
        for (auto v : d.cells) {
            auto c = v.toObject();
            QVERIFY(view.columnSpan(c["row"].toInt(), c["col"].toInt()) == c["colSpan"].toInt());
        }
        QVERIFY(ReportSerializer::save(file, view.table.doc).isEmpty());
        QVERIFY(ReportSerializer::load(file, d).isEmpty() && d.json() == source);
        QVERIFY(view.table.index(0, 7).data(Qt::ToolTipRole).toString().contains("left = 1"));
        view.setCurrentIndex(view.table.index(1, 2));
        auto before = view.table.doc.cells.size();
        view.formatSelection("wrap", true);
        view.formatSelection("hAlign", "right");
        view.formatSelection("borders", QJsonObject{{"top", 4}});
        view.formatSelection("font", 2);
        QVERIFY(view.table.doc.cells.size() == before);
        view.setColumnWidth(2, 180);
        view.setRowHeight(44, 39);
        const auto resized = view.table.doc.json();
        QVERIFY(ReportSerializer::save(file, view.table.doc).isEmpty());
        QVERIFY(ReportSerializer::load(file, d).isEmpty());
        QVERIFY(d.cell(1, 2)["wrap"].toBool() && d.cell(1, 2)["hAlign"] == "right");
        QVERIFY(d.cell(1, 2)["borders"].toObject()["top"] == 4);
        QVERIFY(d.root["fonts"].toArray().size() == source["fonts"].toArray().size());
        view.display(d);
        QCOMPARE(d.root.value("rows"), resized.value("rows"));
        QCOMPARE(d.root.value("columns"), resized.value("columns"));
        QCOMPARE(view.rowHeight(44), 39);
        QCOMPARE(view.columnWidth(2), 180);
        QVERIFY(view.table.index(1, 2).data(Qt::FontRole).value<QFont>().bold());
        QVERIFY(view.table.index(1, 2).data(Qt::TextAlignmentRole).toInt() & Qt::AlignRight);
        QVERIFY(view.table.doc.json() == d.json());
        QVERIFY(view.table.setData(view.table.index(1, 2), "Firma", Qt::UserRole));
        QVERIFY(view.table.setData(view.table.index(44, 10), "Test\nȘț"));
        QVERIFY(ReportSerializer::save(file, view.table.doc).isEmpty());
        QVERIFY(ReportSerializer::load(file, d).isEmpty());
        QVERIFY(d.cell(1, 2)["parameter"] == "Firma" && d.cell(44, 10)["text"] == "Test\nȘț");
        QVERIFY(d.root["images"] == source["images"] && d.root["rows"].toArray().size() == 45);
        view.display(d);
        auto baseline = d.json();
        view.setCurrentIndex(view.table.index(1, 2));
        view.changeSection(Qt::Vertical, true);
        QVERIFY(view.table.doc.rows == 46);
        QVERIFY(view.table.doc.root["areas"].toObject()["Row"].toArray().at(0) == 18);
        QVERIFY(view.table.doc.root["images"].toArray().first().toObject()["row"] == 2);
        QVERIFY(view.table.doc.cell(2, 2)["parameter"] == "Firma");
        view.history.undo();
        QVERIFY(view.table.doc.json() == baseline && view.history.isClean());
        view.history.redo();
        QVERIFY(view.table.doc.rows == 46);
        view.changeSection(Qt::Vertical, false);
        QVERIFY(view.table.doc.json() == baseline);
        view.setCurrentIndex(view.table.index(1, 3));
        view.changeSection(Qt::Horizontal, true);
        QVERIFY(view.table.doc.cell(1, 2)["colSpan"] == 6);
        QVERIFY(view.table.doc.root["images"].toArray().first().toObject()["col"] == 8);
        view.history.undo();
        QVERIFY(view.table.doc.json() == baseline);
        view.display(d);
        view.setCurrentIndex(view.table.index(43, 0));
        view.selectionModel()->select(
            QItemSelection(view.table.index(43, 0), view.table.index(44, 1)),
            QItemSelectionModel::ClearAndSelect);
        QVERIFY(view.mergeSelection().isEmpty());
        QVERIFY(view.rowSpan(43, 0) == 2 && view.columnSpan(43, 0) == 2);
        view.splitCell();
        QVERIFY(view.rowSpan(43, 0) == 1);
        view.history.undo();
        QVERIFY(view.rowSpan(43, 0) == 2);
        view.history.undo();
        QVERIFY(view.table.doc.json() == baseline);
        view.table.setData(view.table.index(43, 1), "Text");
        QVERIFY(!view.history.canRedo());
        QVERIFY(!view.table.doc.merge(QRect(0, 43, 2, 1)).isEmpty());
        view.history.undo();
        QVERIFY(view.table.doc.json() == baseline);
        QFile bad(file);
        QVERIFY(bad.open(QFile::WriteOnly));
        bad.write("{}");
        bad.close();
        QVERIFY(!ReportSerializer::load(file, d).isEmpty() && d.cell(1, 2)["parameter"] == "Firma");
    }
};
QTEST_MAIN(ReportTest)
#include "report_test.moc"
