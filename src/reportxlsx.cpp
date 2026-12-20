#include "reportxlsx.h"
#include "reportnumberformat.h"
#include "reportstructure_p.h"
#include "reportunits.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QDataStream>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QXmlStreamWriter>
#include <algorithm>
#include <array>
#include <limits>

namespace {
constexpr auto kSheetNamespace = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
constexpr auto kRelationshipNamespace = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
constexpr auto kPackageRelationshipNamespace = "http://schemas.openxmlformats.org/package/2006/relationships";
constexpr auto kDrawingNamespace = "http://schemas.openxmlformats.org/drawingml/2006/main";
constexpr auto kSpreadsheetDrawingNamespace = "http://schemas.openxmlformats.org/drawingml/2006/spreadsheetDrawing";
constexpr int kMaxCellText = 32767;
constexpr int kMaxStyles = 65490;
constexpr int kMaxFonts = 512;
constexpr int kMaxFills = 256;
constexpr double kMaxRowHeight = 409;
constexpr double kMaxColumnWidth = 255;
constexpr double kExcelDigitPixels = 7; // Calibri 11, la 96 DPI.
constexpr double kExcelDefaultRowPoints = 15;
constexpr int kEmuPerPixel = 9525; // La 96 DPI.

double excelColumnWidth(double mm)
{
    return qMin(ReportUnits::pixels(mm, 96) / kExcelDigitPixels, kMaxColumnWidth);
}

double excelRowHeight(double mm)
{
    return mm > 0 ? qMin(kMaxRowHeight, ReportUnits::pixels(mm, 72)) : kExcelDefaultRowPoints;
}

constexpr auto kCrcTable = [] {
    std::array<quint32, 256> table{};
    for (quint32 i = 0; i < table.size(); ++i) {
        quint32 value = i;
        for (int bit = 0; bit < 8; ++bit)
            value = (value >> 1) ^ ((value & 1) ? 0xedb88320u : 0u);
        table[i] = value;
    }
    return table;
}();

quint32 crc32(QByteArrayView data)
{
    quint32 crc = 0xffffffffu;
    for (const auto byte : data)
        crc = (crc >> 8) ^ kCrcTable[(crc ^ quint8(byte)) & 0xff];
    return crc ^ 0xffffffffu;
}

// XLSX folosește un pachet ZIP. Scriem doar intrări necomprimate, cu nume ASCII.
class XlsxPackage {
public:
    explicit XlsxPackage(QIODevice &device) : m_device(device), m_stream(&device)
    {
        m_stream.setByteOrder(QDataStream::LittleEndian);
    }

    bool add(const QByteArray &name, const QByteArray &data)
    {
        if (m_entries.size() >= std::numeric_limits<quint16>::max() - 1 ||
            m_device.pos() + 30 + name.size() + data.size() >= kZipLimit)
            return false;
        const Entry entry{name, crc32(data), quint32(data.size()), quint32(m_device.pos())};
        m_stream << quint32(0x04034b50);
        writeFileHeader(entry);
        m_stream << quint16(0); // Fără câmpuri suplimentare.
        m_stream.writeRawData(name.constData(), name.size());
        m_stream.writeRawData(data.constData(), data.size());
        m_entries.append(entry);
        return m_stream.status() == QDataStream::Ok;
    }

    bool finish()
    {
        if (m_device.pos() >= kZipLimit)
            return false;
        const auto start = quint32(m_device.pos());
        for (const auto &entry : std::as_const(m_entries)) {
            m_stream << quint32(0x02014b50) << quint16(20);
            writeFileHeader(entry);
            // Lungimi extra/comentariu, disc, atribute interne/externe și poziția fișierului.
            m_stream << quint16(0) << quint16(0) << quint16(0) << quint16(0)
                     << quint32(0) << entry.offset;
            m_stream.writeRawData(entry.name.constData(), entry.name.size());
        }
        if (m_device.pos() + 22 >= kZipLimit)
            return false;
        const auto directorySize = quint32(m_device.pos()) - start;
        const auto count = quint16(m_entries.size());
        m_stream << quint32(0x06054b50) << quint16(0) << quint16(0) << count << count
                 << directorySize << start << quint16(0);
        return m_stream.status() == QDataStream::Ok;
    }

private:
    struct Entry {
        QByteArray name;
        quint32 crc;
        quint32 size;
        quint32 offset;
    };

    void writeFileHeader(const Entry &entry)
    {
        constexpr quint16 kDosDate1980 = 33;
        // Versiune, fanioane, metodă Store, oră, dată DOS, CRC și cele două dimensiuni.
        m_stream << quint16(20) << quint16(0) << quint16(0) << quint16(0) << kDosDate1980
                 << entry.crc << entry.size << entry.size << quint16(entry.name.size());
    }

    static constexpr qint64 kZipLimit = std::numeric_limits<quint32>::max();
    QIODevice &m_device;
    QDataStream m_stream;
    QList<Entry> m_entries;
};

class StyleParts {
public:
    int add(const QByteArray &part)
    {
        const auto found = m_ids.constFind(part);
        if (found != m_ids.cend())
            return found.value();
        const auto index = int(m_items.size());
        m_items.append(part);
        m_ids.insert(part, index);
        return index;
    }

    [[nodiscard]] qsizetype count() const { return m_items.size(); }

    void appendTo(QByteArray &xml, QByteArrayView tag) const
    {
        xml += '<';
        xml += tag;
        xml += " count=\"" + QByteArray::number(count()) + "\">";
        for (const auto &item : m_items)
            xml += item;
        xml += "</";
        xml += tag;
        xml += '>';
    }

private:
    QList<QByteArray> m_items;
    QHash<QByteArray, int> m_ids;
};

QLatin1StringView borderName(ReportBorder border)
{
    switch (border) {
    case ReportBorder::None: return {};
    case ReportBorder::Thin: return QLatin1StringView("thin");
    case ReportBorder::Dotted: return QLatin1StringView("dotted");
    case ReportBorder::Medium: return QLatin1StringView("medium");
    case ReportBorder::Thick: return QLatin1StringView("thick");
    case ReportBorder::Double: return QLatin1StringView("double");
    case ReportBorder::Dashed: return QLatin1StringView("dashed");
    }
    return {};
}

QString excelColor(const QColor &color)
{
    return QStringLiteral("FF") + color.name().mid(1).toUpper();
}

class Styles {
public:
    Styles()
    {
        m_fonts.add("<font><sz val=\"11\"/><name val=\"Calibri\"/></font>");
        m_fills.add("<fill><patternFill patternType=\"none\"/></fill>");
        m_fills.add("<fill><patternFill patternType=\"gray125\"/></fill>");
        m_borders.add("<border><left/><right/><top/><bottom/><diagonal/></border>");
        m_cellStyles.add("<xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>");
    }

    int style(const QJsonObject &fields, const QFont &font)
    {
        const auto fontId = m_fonts.add(fontXml(font, QColor::fromString(fields.value("textColor").toString())));
        const auto fillId = fill(fields.value("backgroundColor").toString());
        const auto borderId = border(fields.value("borders").toObject());
        const auto align = ReportRenderer::alignment(fields);

        QByteArray part;
        QXmlStreamWriter xml(&part);
        xml.writeStartElement("xf");
        xml.writeAttribute("numFmtId", "0");
        xml.writeAttribute("fontId", QString::number(fontId));
        xml.writeAttribute("fillId", QString::number(fillId));
        xml.writeAttribute("borderId", QString::number(borderId));
        xml.writeAttribute("xfId", "0");
        xml.writeAttribute("applyFont", "1");
        xml.writeAttribute("applyFill", "1");
        xml.writeAttribute("applyBorder", "1");
        xml.writeAttribute("applyAlignment", "1");
        xml.writeEmptyElement("alignment");
        xml.writeAttribute("horizontal", align.testFlag(Qt::AlignRight) ? "right" :
                                         align.testFlag(Qt::AlignHCenter) ? "center" : "left");
        xml.writeAttribute("vertical", align.testFlag(Qt::AlignTop) ? "top" :
                                       align.testFlag(Qt::AlignVCenter) ? "center" : "bottom");
        if (fields.value("wrap").toBool())
            xml.writeAttribute("wrapText", "1");
        xml.writeEndElement();
        return m_cellStyles.add(part);
    }

    [[nodiscard]] bool withinLimits() const
    {
        return m_cellStyles.count() <= kMaxStyles && m_fonts.count() <= kMaxFonts
            && m_fills.count() <= kMaxFills;
    }

    [[nodiscard]] QByteArray xml() const
    {
        QByteArray data = "<?xml version=\"1.0\" encoding=\"UTF-8\"?><styleSheet xmlns=\"";
        data += kSheetNamespace;
        data += "\">";
        m_fonts.appendTo(data, "fonts");
        m_fills.appendTo(data, "fills");
        m_borders.appendTo(data, "borders");
        data += "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/>"
                "</cellStyleXfs>";
        m_cellStyles.appendTo(data, "cellXfs");
        data += "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles>"
                "</styleSheet>";
        return data;
    }

private:
    static QByteArray fontXml(const QFont &font, const QColor &color)
    {
        QByteArray part;
        QXmlStreamWriter xml(&part);
        xml.writeStartElement("font");
        if (font.bold())
            xml.writeEmptyElement("b");
        if (font.italic())
            xml.writeEmptyElement("i");
        if (font.underline())
            xml.writeEmptyElement("u");
        xml.writeEmptyElement("sz");
        xml.writeAttribute("val", QString::number(font.pointSizeF() > 0 ? font.pointSizeF() : 10));
        if (color.isValid()) {
            xml.writeEmptyElement("color");
            xml.writeAttribute("rgb", excelColor(color));
        }
        xml.writeEmptyElement("name");
        xml.writeAttribute("val", font.family());
        xml.writeEndElement();
        return part;
    }

    int fill(const QString &text)
    {
        const auto color = QColor::fromString(text);
        if (!color.isValid() || color.alpha() == 0)
            return 0;
        const auto rgb = excelColor(color).toLatin1();
        return m_fills.add("<fill><patternFill patternType=\"solid\"><fgColor rgb=\"" + rgb
                           + "\"/></patternFill></fill>");
    }

    int border(const QJsonObject &fields)
    {
        QByteArray part;
        QXmlStreamWriter xml(&part);
        xml.writeStartElement("border");
        for (const auto side : {QLatin1StringView("left"), QLatin1StringView("right"),
                                QLatin1StringView("top"), QLatin1StringView("bottom")}) {
            const auto style = borderName(static_cast<ReportBorder>(fields.value(side).toInt()));
            if (style.isEmpty()) {
                xml.writeEmptyElement(side);
                continue;
            }
            xml.writeStartElement(side);
            xml.writeAttribute("style", style);
            xml.writeEmptyElement("color");
            xml.writeAttribute("auto", "1");
            xml.writeEndElement();
        }
        xml.writeEmptyElement("diagonal");
        xml.writeEndElement();
        return m_borders.add(part);
    }

    StyleParts m_fonts;
    StyleParts m_fills;
    StyleParts m_borders;
    StyleParts m_cellStyles;
};

QString cellAddress(int row, int column)
{
    QString reference;
    for (int index = column + 1; index > 0; index = (index - 1) / 26)
        reference.prepend(QChar(u'A' + (index - 1) % 26));
    return reference + QString::number(row + 1);
}

QString escapedText(const QString &text, const QRegularExpression &special)
{
    QString result;
    qsizetype offset = 0;
    for (const auto &match : special.globalMatch(text)) {
        const auto start = match.capturedStart();
        result += QStringView(text).sliced(offset, start - offset);
        result += QStringLiteral("_x%1_").arg(unsigned(text.at(start).unicode()), 4, 16, QLatin1Char('0'));
        offset = start + 1;
    }
    return result + QStringView(text).sliced(offset);
}

// Numerele automate și valorile logice rămân utilizabile în formule.
// Formatele explicite și șabloanele păstrează afișarea, nu sunt reinterpretate.
bool writeNativeValue(QXmlStreamWriter &xml, const ReportCell &cell,
                      const ReportEngine::Parameters &parameters)
{
    const auto format = cell.fields.value("numberFormat");
    if (cell.content() != ReportCell::Content::Parameter || (!format.isNull() && !format.isUndefined()))
        return false;
    const auto value = parameters.value(cell.fields.value("parameter").toString());
    if (value.isNull())
        return false;
    switch (value.typeId()) {
    case QMetaType::Bool:
        xml.writeAttribute("t", "b");
        xml.writeTextElement("v", value.toBool() ? "1" : "0");
        return true;
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Double:
    case QMetaType::Float: {
        const double number = value.toDouble();
        const bool integer = value.typeId() != QMetaType::Double && value.typeId() != QMetaType::Float;
        if (!qIsFinite(number) || (integer && qAbs(number) >= 1e15))
            return false;
        xml.writeTextElement("v", QString::number(number, 'g', std::numeric_limits<double>::max_digits10));
        return true;
    }
    default:
        return false;
    }
}

void writePageSetup(QXmlStreamWriter &xml, const ReportPageSettings &settings)
{
    xml.writeEmptyElement("printOptions");
    xml.writeAttribute("horizontalCentered", settings.centerHorizontally ? "1" : "0");
    xml.writeAttribute("verticalCentered", settings.centerVertically ? "1" : "0");
    xml.writeEmptyElement("pageMargins");
    const auto inches = [](double mm) {
        return QString::number(mm / ReportUnits::kMillimetersPerInch, 'g', 16);
    };
    xml.writeAttribute("left", inches(settings.margins.left()));
    xml.writeAttribute("right", inches(settings.margins.right()));
    xml.writeAttribute("top", inches(settings.margins.top()));
    xml.writeAttribute("bottom", inches(settings.margins.bottom()));
    xml.writeAttribute("header", "0");
    xml.writeAttribute("footer", "0");
    xml.writeEmptyElement("pageSetup");
    xml.writeAttribute("orientation", settings.landscape ? "landscape" : "portrait");
    xml.writeAttribute("usePrinterDefaults", "0");

    constexpr std::array papers{
        std::pair{QLatin1StringView("Letter"), 1}, std::pair{QLatin1StringView("A3"), 8},
        std::pair{QLatin1StringView("A4"), 9}, std::pair{QLatin1StringView("A5"), 11},
        std::pair{QLatin1StringView("A6"), 70}
    };
    const auto paper = std::ranges::find_if(papers, [&settings](const auto &entry) {
        return entry.first == settings.paperSize;
    });
    if (paper != papers.end()) {
        xml.writeAttribute("paperSize", QString::number(paper->second));
    } else {
        const auto portrait = settings.landscape ? settings.size.transposed() : settings.size;
        xml.writeAttribute("paperWidth", QString::number(portrait.width(), 'f', 6) + QLatin1StringView("mm"));
        xml.writeAttribute("paperHeight", QString::number(portrait.height(), 'f', 6) + QLatin1StringView("mm"));
    }
    if (settings.fitToPage || settings.fitToWidth) {
        xml.writeAttribute("fitToWidth", "1");
        xml.writeAttribute("fitToHeight", settings.fitToPage ? "1" : "0");
    } else {
        // Excel acceptă doar procente întregi între 10 și 400.
        xml.writeAttribute("scale", QString::number(qRound(qBound(10.0, settings.scale, 400.0))));
    }
}

QString writeSheet(QByteArray &data, Styles &styles, const ReportDocument &document,
                   const ReportPageSettings &settings,
                   const ReportEngine::Parameters &parameters, const QFont &fallback, bool hasDrawing)
{
    QList<QFont> fonts;
    for (const auto items = document.root.value("fonts").toArray(); const auto &item : items)
        fonts.append(ReportRenderer::fontFromJson(item.toObject()));

    QList<ReportCell> cells;
    cells.reserve(document.cells.size());
    for (const auto &entry : document.cells)
        cells.append(ReportCell{entry.toObject()});
    const auto position = [](const ReportCell &cell) {
        const auto bounds = cell.bounds();
        return QPair(bounds.top(), bounds.left());
    };
    std::sort(cells.begin(), cells.end(), [position](const auto &a, const auto &b) {
        return position(a) < position(b);
    });

    QXmlStreamWriter xml(&data);
    xml.writeStartDocument();
    xml.writeStartElement("worksheet");
    xml.writeDefaultNamespace(QString::fromLatin1(kSheetNamespace));
    if (settings.fitToPage || settings.fitToWidth) {
        xml.writeStartElement("sheetPr");
        xml.writeEmptyElement("pageSetUpPr");
        xml.writeAttribute("fitToPage", "1");
        xml.writeEndElement();
    }
    xml.writeStartElement("sheetViews");
    xml.writeEmptyElement("sheetView");
    xml.writeAttribute("workbookViewId", "0");
    xml.writeAttribute("showGridLines", "1");
    xml.writeEndElement();
    xml.writeStartElement("cols");
    int column = 0;
    for (const auto widths = document.sectionSizes(Qt::Horizontal); const auto mm : widths) {
        const auto index = QString::number(++column);
        const auto width = excelColumnWidth(mm);
        xml.writeEmptyElement("col");
        xml.writeAttribute("min", index);
        xml.writeAttribute("max", index);
        xml.writeAttribute("width", QString::number(width));
        xml.writeAttribute("customWidth", "1");
    }
    xml.writeEndElement();

    const auto heights = document.sectionSizes(Qt::Vertical);
    const auto locale = ReportNumberFormat::documentLocale(document.root);
    const QRegularExpression special(QStringLiteral(
        R"([\x{0000}-\x{0008}\x{000B}-\x{001F}\x{FFFE}\x{FFFF}]|_(?=[xX][0-9a-fA-F]{4}_))"));
    QList<QRect> merges;
    auto current = cells.cbegin();
    xml.writeStartElement("sheetData");
    for (int row = 0; row < heights.size(); ++row) {
        xml.writeStartElement("row");
        xml.writeAttribute("r", QString::number(row + 1));
        if (const auto height = heights.at(row); height > 0) {
            xml.writeAttribute("ht", QString::number(excelRowHeight(height)));
            xml.writeAttribute("customHeight", "1");
        }
        while (current != cells.cend() && current->bounds().top() == row) {
            const auto &cell = *current++;
            const auto bounds = cell.bounds();
            const auto address = cellAddress(row, bounds.left());
            const int fontId = cell.fields.value("font").toInt(-1);
            const auto &font = fontId < 0 ? fallback : fonts.at(fontId);
            xml.writeStartElement("c");
            xml.writeAttribute("r", address);
            xml.writeAttribute("s", QString::number(styles.style(cell.fields, font)));
            if (!writeNativeValue(xml, cell, parameters)) {
                const auto text = ReportEngine::evaluate(cell, parameters, locale);
                if (text.size() > kMaxCellText)
                    return QCoreApplication::translate("ReportXlsx", "Textul din celula %1 depășește limita Excel de 32.767 de caractere.").arg(address);
                if (!text.isEmpty()) {
                    xml.writeAttribute("t", "inlineStr");
                    xml.writeStartElement("is");
                    xml.writeStartElement("t");
                    xml.writeAttribute("xml:space", "preserve");
                    xml.writeCharacters(escapedText(text, special));
                    xml.writeEndElement();
                    xml.writeEndElement();
                }
            }
            xml.writeEndElement();
            if (bounds.size() != QSize(1, 1))
                merges.append(bounds);
        }
        xml.writeEndElement();
    }
    xml.writeEndElement();
    if (!merges.isEmpty()) {
        xml.writeStartElement("mergeCells");
        for (const auto &range : std::as_const(merges)) {
            xml.writeEmptyElement("mergeCell");
            xml.writeAttribute("ref", cellAddress(range.top(), range.left()) + u':'
                                        + cellAddress(range.bottom(), range.right()));
        }
        xml.writeEndElement();
    }
    writePageSetup(xml, settings);
    if (hasDrawing) {
        xml.writeEmptyElement("drawing");
        xml.writeNamespace(QString::fromLatin1(kRelationshipNamespace), "r");
        xml.writeAttribute("r:id", "rId1");
    }
    xml.writeEndDocument();
    return xml.hasError() ? QCoreApplication::translate("ReportXlsx", "Nu s-a putut scrie foaia Excel.")
                          : QString();
}

QByteArray relationships(const QList<QPair<QByteArray, QByteArray>> &links)
{
    QByteArray data;
    QXmlStreamWriter xml(&data);
    xml.writeStartDocument();
    xml.writeStartElement("Relationships");
    xml.writeDefaultNamespace(QString::fromLatin1(kPackageRelationshipNamespace));
    int index = 1;
    for (const auto &[type, target] : links) {
        xml.writeEmptyElement("Relationship");
        xml.writeAttribute("Id", QStringLiteral("rId%1").arg(index++));
        xml.writeAttribute("Type", QString::fromLatin1(kRelationshipNamespace) + u'/' + QLatin1StringView(type));
        xml.writeAttribute("Target", QLatin1StringView(target));
    }
    xml.writeEndDocument();
    return data;
}

void writePicture(QXmlStreamWriter &xml, QPoint cell, const QRectF &target,
                  int pictureId, const QString &relationshipId)
{
    const auto emus = [](double pixels) { return QString::number(qRound64(pixels * kEmuPerPixel)); };
    xml.writeStartElement("xdr:oneCellAnchor");
    xml.writeStartElement("xdr:from");
    xml.writeTextElement("xdr:col", QString::number(cell.x()));
    xml.writeTextElement("xdr:colOff", emus(target.left()));
    xml.writeTextElement("xdr:row", QString::number(cell.y()));
    xml.writeTextElement("xdr:rowOff", emus(target.top()));
    xml.writeEndElement(); // from
    xml.writeEmptyElement("xdr:ext");
    xml.writeAttribute("cx", emus(target.width()));
    xml.writeAttribute("cy", emus(target.height()));
    xml.writeStartElement("xdr:pic");
    xml.writeStartElement("xdr:nvPicPr");
    xml.writeEmptyElement("xdr:cNvPr");
    xml.writeAttribute("id", QString::number(pictureId));
    xml.writeAttribute("name", QStringLiteral("Image %1").arg(pictureId));
    xml.writeEmptyElement("xdr:cNvPicPr");
    xml.writeEndElement(); // nvPicPr
    xml.writeStartElement("xdr:blipFill");
    xml.writeEmptyElement("a:blip");
    xml.writeAttribute("r:embed", relationshipId);
    xml.writeStartElement("a:stretch");
    xml.writeEmptyElement("a:fillRect");
    xml.writeEndElement(); // stretch
    xml.writeEndElement(); // blipFill
    xml.writeStartElement("xdr:spPr");
    xml.writeStartElement("a:prstGeom");
    xml.writeAttribute("prst", "rect");
    xml.writeEmptyElement("a:avLst");
    xml.writeEndElement(); // prstGeom
    xml.writeEndElement(); // spPr
    xml.writeEndElement(); // pic
    xml.writeEmptyElement("xdr:clientData");
    xml.writeEndElement(); // oneCellAnchor
}

bool addDrawing(XlsxPackage &package, const ReportDocument &document,
                const QList<ReportImage> &placements, const ReportRenderer::Images &images,
                const QByteArray &sheetNumber)
{
    const auto sheetName = "sheet" + sheetNumber + ".xml";
    const auto drawingName = "drawing" + sheetNumber + ".xml";
    QByteArray drawing;
    QXmlStreamWriter xml(&drawing);
    xml.writeStartDocument();
    xml.writeStartElement("xdr:wsDr");
    xml.writeNamespace(QString::fromLatin1(kSpreadsheetDrawingNamespace), "xdr");
    xml.writeNamespace(QString::fromLatin1(kDrawingNamespace), "a");
    xml.writeNamespace(QString::fromLatin1(kRelationshipNamespace), "r");

    auto widths = document.sectionSizes(Qt::Horizontal);
    for (auto &width : widths)
        width = qFloor(excelColumnWidth(width) * kExcelDigitPixels + 0.5);
    auto heights = document.sectionSizes(Qt::Vertical);
    for (auto &height : heights)
        height = excelRowHeight(height) * 96 / 72;

    QList<QPair<QByteArray, QByteArray>> links;
    QHash<QString, QString> relationshipIds;
    int pictureId = 0;
    for (const auto &placement : placements) {
        const auto &image = *images.constFind(placement.name);
        const auto &bounds = placement.bounds;
        QSizeF size(0, 0);
        for (int col = bounds.left(); col <= bounds.right(); ++col)
            size.rwidth() += widths.at(col);
        for (int row = bounds.top(); row <= bounds.bottom(); ++row)
            size.rheight() += heights.at(row);
        if (size.isEmpty())
            continue;

        auto &relationshipId = relationshipIds[placement.name];
        if (relationshipId.isEmpty()) {
            QBuffer png;
            if (!png.open(QIODevice::WriteOnly) || !image.save(&png, "PNG"))
                return false;
            const auto number = QByteArray::number(links.size() + 1);
            const auto name = sheetNumber == "1" ? "image" + number + ".png"
                                                 : "image" + sheetNumber + '_' + number + ".png";
            if (!package.add("xl/media/" + name, png.data()))
                return false;
            links.append({"image", "../media/" + name});
            relationshipId = QStringLiteral("rId") + QString::fromLatin1(number);
        }

        const auto fitted = QSizeF(image.size()).scaled(size, Qt::KeepAspectRatio);
        QPoint cell = bounds.topLeft();
        QPointF offset((size.width() - fitted.width()) / 2, (size.height() - fitted.height()) / 2);
        while (cell.x() < bounds.right() && offset.x() >= widths.at(cell.x())) {
            offset.rx() -= widths.at(cell.x());
            ++cell.rx();
        }
        while (cell.y() < bounds.bottom() && offset.y() >= heights.at(cell.y())) {
            offset.ry() -= heights.at(cell.y());
            ++cell.ry();
        }
        writePicture(xml, cell, QRectF(offset, fitted), ++pictureId, relationshipId);
    }
    xml.writeEndDocument();
    return !xml.hasError() &&
           package.add("xl/worksheets/_rels/" + sheetName + ".rels",
                       relationships({{"drawing", "../drawings/" + drawingName}})) &&
           package.add("xl/drawings/" + drawingName, drawing) &&
           package.add("xl/drawings/_rels/" + drawingName + ".rels", relationships(links));
}
}

QString ReportXlsx::save(const QString &path, const ReportDocument &document,
                         const ReportEngine::Parameters &parameters, const QFont &fallback,
                         const ReportRenderer::Images &images)
{
    return saveWorkbook(path, {{document, {}, images, parameters, fallback}});
}

QString ReportXlsx::saveWorkbook(const QString &path, const QList<ReportBook::Sheet> &sheets)
{
    if (sheets.isEmpty())
        return QCoreApplication::translate("ReportXlsx", "Registrul Excel nu conține foi.");

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    XlsxPackage package(file);
    const auto packageError = [&file] {
        return file.error() != QFileDevice::NoError ? file.errorString()
            : QCoreApplication::translate("ReportXlsx", "Nu s-a putut finaliza arhiva Excel.");
    };

    QByteArray contentTypes = R"(<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
<Default Extension="xml" ContentType="application/xml"/>
<Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>
<Override PartName="/xl/styles.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/>
)";
    QByteArray workbook;
    QXmlStreamWriter workbookXml(&workbook);
    workbookXml.writeStartDocument();
    workbookXml.writeStartElement("workbook");
    workbookXml.writeDefaultNamespace(QString::fromLatin1(kSheetNamespace));
    workbookXml.writeNamespace(QString::fromLatin1(kRelationshipNamespace), "r");
    workbookXml.writeStartElement("bookViews");
    workbookXml.writeEmptyElement("workbookView");
    workbookXml.writeEndElement();
    workbookXml.writeStartElement("sheets");
    QList<QPair<QByteArray, QByteArray>> workbookLinks;
    Styles styles;
    bool anyDrawing = false;
    qsizetype sheetIndex = 0;
    QSet<QString> names;
    const QRegularExpression forbiddenName(QStringLiteral(R"([:\\/\?\*\[\]\x{0000}-\x{001F}\x{FFFE}\x{FFFF}])"));
    for (const auto &sheet : sheets) {
        ++sheetIndex;
        const auto number = QByteArray::number(sheetIndex);
        const auto sheetPart = "worksheets/sheet" + number + ".xml";
        const auto sheetError = [sheetIndex, &sheets](const QString &error) {
            return sheets.size() == 1 ? error
                : QCoreApplication::translate("ReportXlsx", "Foaia %1: %2").arg(sheetIndex).arg(error);
        };
        ReportDocument checked;
        checked.root = sheet.document.root;
        checked.cells = sheet.document.cells;
        const auto problems = ReportStructure::check(checked);
        if (!problems.isEmpty())
            return sheetError(problems.constFirst().message());

        const auto name = !sheet.name.isEmpty() ? sheet.name
            : sheets.size() == 1 ? QStringLiteral("Raport") : QStringLiteral("Raport %1").arg(sheetIndex);
        const auto key = name.toCaseFolded();
        if (name.size() > 31 || name.trimmed().isEmpty() || name.startsWith(u'\'') || name.endsWith(u'\'')
            || key == QLatin1StringView("history") || names.contains(key) || forbiddenName.match(name).hasMatch())
            return sheetError(QCoreApplication::translate("ReportXlsx", "Nume de foaie Excel nevalid sau duplicat: %1.").arg(name));
        names.insert(key);

        const auto settings = sheet.settings.value_or(ReportPageSettings::fromJson(checked.root.value("page").toObject()));
        const auto invalid = ReportPageSettings::invalidField(settings.toJson());
        if (!invalid.isEmpty())
            return sheetError(QCoreApplication::translate("ReportXlsx", "Setare de pagină Excel nevalidă: %1.").arg(invalid));

        auto placements = checked.images();
        placements.removeIf([&images = sheet.images](const ReportImage &placement) {
            const auto image = images.constFind(placement.name);
            return image == images.cend() || image->isNull();
        });
        const bool hasDrawing = !placements.isEmpty();
        QByteArray data;
        const auto error = writeSheet(data, styles, checked, settings, sheet.parameters, sheet.fallback, hasDrawing);
        if (!error.isEmpty())
            return sheetError(error);
        if (!styles.withinLimits())
            return QCoreApplication::translate("ReportXlsx", "Macheta depășește limita de formatare Excel.");
        if (!package.add("xl/" + sheetPart, data) ||
            (hasDrawing && !addDrawing(package, checked, placements, sheet.images, number)))
            return packageError();

        workbookLinks.append({"worksheet", sheetPart});
        workbookXml.writeEmptyElement("sheet");
        workbookXml.writeAttribute("name", name);
        workbookXml.writeAttribute("sheetId", QString::number(sheetIndex));
        workbookXml.writeAttribute("r:id", QStringLiteral("rId") + QString::number(sheetIndex));
        contentTypes += "<Override PartName=\"/xl/" + sheetPart +
                        "\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>\n";
        if (hasDrawing) {
            anyDrawing = true;
            contentTypes += "<Override PartName=\"/xl/drawings/drawing" + number +
                            ".xml\" ContentType=\"application/vnd.openxmlformats-officedocument.drawing+xml\"/>\n";
        }
    }
    if (anyDrawing)
        contentTypes += R"(<Default Extension="png" ContentType="image/png"/>)";
    contentTypes += "</Types>";
    workbookXml.writeEndDocument();
    workbookLinks.emplaceBack("styles", "styles.xml");
    if (!package.add("[Content_Types].xml", contentTypes) ||
        !package.add("_rels/.rels", relationships({{"officeDocument", "xl/workbook.xml"}})) ||
        workbookXml.hasError() || !package.add("xl/workbook.xml", workbook) ||
        !package.add("xl/_rels/workbook.xml.rels", relationships(workbookLinks)) ||
        !package.add("xl/styles.xml", styles.xml()) || !package.finish())
        return packageError();

    if (!file.commit())
        return file.errorString();
    return {};
}
