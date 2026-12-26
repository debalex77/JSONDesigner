#include "reportnumberformat.h"
#include "reportpagesettings.h"
#include "reportstructure_p.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

namespace {
using ReportStructure::Problem;
using ReportStructure::Kind;

QString invalid(const QString &path)
{
    return QCoreApplication::translate("ReportSerializer",
                                       "Valoare invalidă sau absentă în %1.")
        .arg(path);
}

bool isInteger(QJsonValue value)
{
    return value.isDouble() && value.toDouble() == value.toInt();
}

bool validPosition(const QJsonObject &obj, int columns)
{
    for (auto key : {"row", "col", "rowSpan", "colSpan"})
        if (!isInteger(obj.value(key)))
            return false;

    int h = obj.value("rowSpan").toInt(), w = obj.value("colSpan").toInt();
    int row = obj.value("row").toInt(), col = obj.value("col").toInt();

    return h > 0 &&
           w > 0 &&
           row >= 0 &&
           col >= 0 &&
           row <= ReportDocument::kMaxRows - h &&
           col <= columns - w;
}

QString invalidCellField(const QJsonObject &c, qsizetype fontCount)
{
    QString formatError;
    if (!ReportNumberFormat::fromJson(c.value("numberFormat"), &formatError))
        return formatError;

    if (!isInteger(c.value("font")) ||
        c.value("font").toInt() < -1 ||
        c.value("font").toInt() >= fontCount)
        return QStringLiteral("font");

    for (auto key : {"text", "parameter", "hAlign", "vAlign"})
        if (!c.value(key).isString())
            return key;

    if (!c.value("wrap").isBool() ||
        (c.contains("template") && !c.value("template").isBool()))
        return !c.value("wrap").isBool() ? QStringLiteral("wrap") : QStringLiteral("template");

    static const QRegularExpression colorPattern(QStringLiteral(R"(\A#[0-9A-Fa-f]{6}\z)"));

    for (const auto &key : {QStringLiteral("textColor"), QStringLiteral("backgroundColor")}) {
        const auto color = c.value(key);
        if (!color.isUndefined() && !color.isNull() &&
            (!color.isString() || !colorPattern.match(color.toString()).hasMatch()))
            return key;
    }

    if (!c.value("borders").isObject())
        return QStringLiteral("borders");

    const auto borders = c.value("borders").toObject();
    for (auto side : {"left", "right", "top", "bottom"})
        if (borders.contains(side) && !isInteger(borders.value(side)))
            return QStringLiteral("borders.") + side;

    return {};
}

void validateCells(ReportDocument &d, const QJsonArray &fonts, int columns, QList<Problem> &problems)
{
    for (int i = 0; i < fonts.size(); ++i) {
        const auto f = fonts.at(i).toObject();
        const auto path = QStringLiteral("fonts[%1]").arg(i);
        if (!f.value("family").isString() || f.value("size").toDouble() <= 0)
            problems.append({path, {}, {}});
        for (auto key : {"bold", "italic", "underline"})
            if (!f.value(key).isBool())
                problems.append({path + "." + key, {}, {}});
    }

    QList<QRect> spans;
    QList<QPair<int, QRect>> positions;
    for (int i = 0; i < d.cells.size(); ++i) {
        const auto c = d.cells.at(i).toObject();
        const auto path = QStringLiteral("cells[%1]").arg(i);
        if (!validPosition(c, columns)) {
            problems.append({path, {}, {}});
            continue;
        }
        const auto rect = ReportCell{c}.bounds();
        const auto field = invalidCellField(c, fonts.size());
        if (!field.isEmpty())
            problems.append({path + "." + field, rect, {}});
        const auto key = qMakePair(rect.top(), rect.left());
        if (d.positions.contains(key)) {
            problems.append({path, rect, {}, Kind::Duplicate});
            continue;
        }
        d.positions.insert(key, i);
        d.rows = qMax(d.rows, rect.bottom() + 1);
        positions.append({i, rect});
        if (rect.size() != QSize(1, 1))
            spans.append(rect);
    }
    for (const auto &[index, rect] : std::as_const(positions)) {
        for (const auto &span : std::as_const(spans)) {
            if (rect != span && rect.intersects(span)) {
                problems.append({QStringLiteral("cells[%1]").arg(index), rect, {}, Kind::Overlap});
                break;
            }
        }
    }
}
}

QString ReportStructure::Problem::message() const
{
    if (kind == Kind::Duplicate)
        return QCoreApplication::translate("ReportSerializer", "Poziție duplicată în %1.").arg(path);
    if (kind == Kind::Overlap)
        return QCoreApplication::translate("ReportSerializer", "Suprapunere cu o celulă unită în %1.").arg(path);
    return invalid(path);
}

QList<ReportStructure::Problem> ReportStructure::check(ReportDocument &d)
{
    QList<Problem> problems;
    d.positions.clear();
    const auto &root = std::as_const(d.root);
    const auto rows = root.value("rows").toArray();
    const auto columns = root.value("columns").toArray();
    const auto fonts = root.value("fonts").toArray();
    if (!root.value("source").isString())
        problems.append({"source", {}, {}});
    if (root.contains("locale") && !ReportNumberFormat::validLocale(root.value("locale")))
        problems.append({"locale", {}, {}});
    const auto page = root.value("page");
    const auto pageError = page.isObject() ? ReportPageSettings::invalidField(page.toObject(), fonts.size())
                                           : QStringLiteral("page");
    if (!pageError.isEmpty())
        problems.append({pageError, {}, {}});
    for (auto key : {"fonts", "images"})
        if (!root.value(key).isArray())
            problems.append({key, {}, {}});
    if (rows.isEmpty() || rows.size() > ReportDocument::kMaxRows)
        problems.append({"rows", {}, {}});
    if (columns.isEmpty() || columns.size() > ReportDocument::kMaxColumns)
        problems.append({"columns", {}, {}});
    if (rows.size() > ReportDocument::kMaxRows || columns.isEmpty() ||
        columns.size() > ReportDocument::kMaxColumns)
        return problems;

    d.rows = int(rows.size());
    for (int i = 0; i < rows.size(); ++i)
        if (rows.at(i).toObject().value("height").toDouble(-1) < 0)
            problems.append({QStringLiteral("rows[%1].height").arg(i), {}, {}});
    for (int i = 0; i < columns.size(); ++i)
        if (columns.at(i).toDouble(-1) < 0)
            problems.append({QStringLiteral("columns[%1]").arg(i), {}, {}});

    for (const auto axis : {Qt::Vertical, Qt::Horizontal}) {
        const auto key = ReportDocument::areaKey(axis);
        const auto value = root.value(key);
        if (value.isUndefined() && axis == Qt::Horizontal)
            continue;
        if (!value.isObject()) {
            problems.append({key, {}, {}});
            continue;
        }

        const auto areas = value.toObject();
        const int limit = axis == Qt::Vertical ? ReportDocument::kMaxRows : d.columns();
        for (auto it = areas.constBegin(); it != areas.constEnd(); ++it) {
            const auto range = it.value().toArray();
            if ((axis == Qt::Horizontal && it.key().trimmed().isEmpty()) ||
                range.size() != 2 || !isInteger(range.at(0)) || !isInteger(range.at(1)) ||
                range.at(0).toInt() < 0 || range.at(1).toInt() < range.at(0).toInt() ||
                range.at(1).toInt() >= limit) {
                problems.append({key + "." + it.key(), {}, it.key()});
                continue;
            }
            if (axis == Qt::Vertical)
                d.rows = qMax(d.rows, range.at(1).toInt() + 1);
        }
    }

    const auto properties = root.value("areaSettings");
    if (!properties.isUndefined() && !properties.isObject())
        problems.append({"areaSettings", {}, {}});
    const auto settings = properties.toObject();
    const auto areas = root.value("areas").toObject();
    for (auto it = settings.constBegin(); it != settings.constEnd(); ++it) {
        const auto path = QStringLiteral("areaSettings.") + it.key();
        if (!areas.contains(it.key()) || !it.value().isObject())
            problems.append({path, {}, it.key()});
        const auto item = it.value().toObject();
        for (const auto key : {"repeatOnEachPage", "keepTogether"})
            if (item.contains(key) && !item.value(key).isBool())
                problems.append({path + "." + key, {}, it.key()});
    }

    const auto images = root.value("images").toArray();
    for (int i = 0; i < images.size(); ++i) {
        const auto image = images.at(i).toObject();
        if (!image.value("name").isString() || !validPosition(image, d.columns())) {
            problems.append({QStringLiteral("images[%1]").arg(i), {}, {}});
            continue;
        }
        d.rows = qMax(d.rows, image.value("row").toInt() + image.value("rowSpan").toInt());
    }

    validateCells(d, fonts, d.columns(), problems);
    return problems;
}

QString ReportSerializer::validateCellBlock(const QJsonArray &cells,
                                            const QJsonArray &fonts,
                                            QSize size)
{
    ReportDocument block;
    block.cells = cells;
    QList<Problem> problems;
    validateCells(block, fonts, size.width(), problems);
    if (!problems.isEmpty())
        return problems.constFirst().message();

    return block.rows > size.height()
               ? invalid(QStringLiteral("rowSpan"))
               : QString();
}

QString ReportStructure::decode(const QByteArray &data, ReportDocument &d)
{
    QJsonParseError error;
    d.root = QJsonDocument::fromJson(data, &error).object();
    if (error.error)
        return error.errorString();
    if (!d.root.value("cells").isArray())
        return invalid("cells");
    d.cells = d.root.take("cells").toArray();
    return {};
}

QString ReportSerializer::load(const QString &path, ReportDocument &out)
{
    QFile f(path);
    if (!f.open(QFile::ReadOnly))
        return f.errorString();

    return fromJson(f.readAll(), out);
}

QString ReportSerializer::fromJson(const QByteArray &json, ReportDocument &out)
{
    ReportDocument d;
    if (const auto error = ReportStructure::decode(json, d); !error.isEmpty())
        return error;
    const auto problems = ReportStructure::check(d);
    if (!problems.isEmpty())
        return problems.constFirst().message();
    out = std::move(d);

    return {};
}

QString ReportSerializer::toJson(const ReportDocument &doc, QByteArray &json)
{
    ReportDocument checked;
    checked.root = doc.root;
    checked.cells = doc.cells;

    const auto problems = ReportStructure::check(checked);
    if (!problems.isEmpty())
        return problems.constFirst().message();

    json = QJsonDocument(doc.json()).toJson();
    return {};
}

QString ReportSerializer::save(const QString &path, const ReportDocument &doc)
{
    QByteArray bytes;
    if (const auto error = toJson(doc, bytes); !error.isEmpty())
        return error;

    QSaveFile f(path);
    if (!f.open(QFile::WriteOnly))
        return f.errorString();

    if (f.write(bytes) != bytes.size() || !f.commit())
        return f.errorString();

    return {};
}
