#include "reportpagesettings.h"
#include "reportdocument.h"
#include "reportunits.h"
#include <QCoreApplication>

ReportDocument ReportDocument::create(int rowCount, int columnCount, double rowHeight, double columnWidth)
{
    if (rowCount < 1 || rowCount > kMaxRows || columnCount < 1 || columnCount > kMaxColumns ||
        !qIsFinite(rowHeight) || !qIsFinite(columnWidth) || rowHeight < 0 ||
        columnWidth < ReportUnits::kPrecision)
        return {};

    ReportDocument doc;
    doc.rows = rowCount;
    QJsonArray rowList, columnList;
    const QJsonObject row{{"height", ReportUnits::rounded(rowHeight)}};
    for (int i = 0; i < rowCount; ++i)
        rowList.append(row);
    for (int i = 0; i < columnCount; ++i)
        columnList.append(ReportUnits::rounded(columnWidth));

    const QJsonObject font{{"family", "Arial"}, {"size", 10}, {"bold", false},
                           {"italic", false}, {"underline", false}};
    doc.root = {{"source", QStringLiteral("JSONDesigner")}, {"rows", rowList},
                {"columns", columnList}, {"areas", QJsonObject{}}, {"page", ReportPageSettings{}.toJson()},
                {"fonts", QJsonArray{font}}, {"images", QJsonArray{}}};
    return doc;
}

QList<double> ReportDocument::sectionSizes(Qt::Orientation axis) const
{
    const bool vertical = axis == Qt::Vertical;
    const auto items = root.value(vertical ? "rows" : "columns").toArray();
    QList<double> sizes(vertical ? rows : items.size(), 0.0);
    for (int i = 0; i < items.size() && i < sizes.size(); ++i) {
        const auto item = items.at(i);
        sizes[i] = vertical ? item.toObject().value("height").toDouble() : item.toDouble();
    }
    return sizes;
}

bool ReportDocument::setSectionSizes(Qt::Orientation axis, const QBitArray &sections,
                                     const QList<double> &sizes)
{
    const bool vertical = axis == Qt::Vertical;
    if (sizes.size() != sections.size() || sizes.size() != (vertical ? rows : columns()))
        return false;
    const auto key = vertical ? QStringLiteral("rows") : QStringLiteral("columns");
    auto items = root.value(key).toArray();
    bool changed = false;
    for (int i = 0; i < sizes.size(); ++i) {
        if (!sections.testBit(i))
            continue;
        const double size = sizes.at(i);
        if (!qIsFinite(size) || size < 0 || (!vertical && size < ReportUnits::kPrecision))
            return false;
        const double mm = ReportUnits::rounded(size);
        if (vertical) {
            while (items.size() <= i) {
                items.append(QJsonObject{{"height", 0}});
                changed = true;
            }
            auto row = items.at(i).toObject();
            if (row.value("height").toDouble() == mm)
                continue;
            row.insert("height", mm);
            items.replace(i, row);
        } else {
            if (items.at(i).toDouble() == mm)
                continue;
            items.replace(i, mm);
        }
        changed = true;
    }
    if (changed)
        root.insert(key, items);
    return changed;
}

QJsonObject ReportDocument::json() const
{
    auto result = root;
    result["cells"] = cells;
    return result;
}

QJsonObject ReportDocument::cell(int row, int col) const
{
    return cells.at(positions.value({row, col}, -1)).toObject();
}

QJsonObject ReportDocument::defaultCell(int row, int col)
{
    return {
        {"row",       row},
        {"col",       col},
        {"rowSpan",   1},
        {"colSpan",   1},
        {"text",      ""},
        {"parameter", ""},
        {"font",      -1},
        {"borders",   QJsonObject{}},
        {"numberFormat", QJsonValue::Null},
        {"wrap",   false},
        {"hAlign", "left"},
        {"vAlign", "bottom"}
    };
}

QJsonObject ReportDocument::cellOrDefault(int row, int col) const
{
    const auto existing = cell(row, col);
    return existing.isEmpty() ? defaultCell(row, col) : existing;
}

void ReportDocument::setField(int row, int col, const QString &key, QJsonValue value)
{
    auto c = cell(row, col);
    if (c.isEmpty()) {
        positions.insert({row, col}, cells.size());
        c = defaultCell(row, col);
        cells.append(c);
    }
    c.insert(key, value);
    cells.replace(positions.value({row, col}), c);
}

QStringList ReportDocument::warnings() const
{
    auto declared = root["rows"].toArray().size();
    if (rows <= declared)
        return {};
    return {QCoreApplication::translate("ReportDocument",
                                        "Sunt declarate %1 rânduri, dar referințele ajung la "
                                        "indicele %2. Rândurile suplimentare sunt doar vizuale.")
                .arg(declared)
                .arg(rows - 1)};
}

QList<ReportArea> ReportDocument::areas() const
{
    QList<ReportArea> result;
    for (const auto ranges = areas(Qt::Vertical); const auto &area : ranges)
        result.append({area.name, area.first, area.last});
    return result;
}

QString ReportDocument::areaKey(Qt::Orientation axis)
{
    return axis == Qt::Vertical ? QStringLiteral("areas") : QStringLiteral("columnAreas");
}

QList<SectionArea> ReportDocument::areas(Qt::Orientation axis) const
{
    QList<SectionArea> result;
    const auto items = root.value(areaKey(axis)).toObject();
    for (auto it = items.constBegin(); it != items.constEnd(); ++it) {
        auto range = it.value().toArray();
        result.append({it.key(), range.at(0).toInt(), range.at(1).toInt()});
    }
    return result;
}

QList<ReportImage> ReportDocument::images() const
{
    QList<ReportImage> result;
    const auto arr = root["images"].toArray();
    for (auto v : arr) {
        auto obj = v.toObject();
        result.append({obj["name"].toString(), ReportCell{obj}.bounds(), obj});
    }
    return result;
}

void ReportDocument::reindex()
{
    positions.clear();
    for (int i = 0; i < cells.size(); ++i) {
        const auto c = cells.at(i).toObject();
        positions.insert({c.value("row").toInt(), c.value("col").toInt()}, i);
    }
}

bool ReportDocument::changeSection(Qt::Orientation orientation,
                                   int at,
                                   bool insert)
{
    const int count = orientation == Qt::Vertical
                          ? rows
                          : columns();
    if (at < 0 || at >= count)
        return false;
    QBitArray sections(count);
    sections.setBit(at);

    return changeSections(orientation, sections, insert);
}

bool ReportDocument::canChangeSections(Qt::Orientation orientation,
                                       const QBitArray &sections,
                                       bool insert) const
{
    const bool vertical = orientation == Qt::Vertical;
    const int count = vertical
                          ? rows
                          : columns();
    const auto selected = sections.count(true);
    if (sections.size() != count || selected == 0)
        return false;

    const auto declared = vertical
                              ? root.value("rows").toArray().size()
                              : count;
    if (insert) {

        if (count + selected > (vertical ? kMaxRows : kMaxColumns))
            return false;

        // Rândurile doar vizuale nu oferă o înălțime declarată de copiat.
        for (auto i = declared; i < count; ++i)
            if (sections.testBit(i))
                return false;
        return true;
    }

    for (int i = 0; i < declared; ++i)
        if (!sections.testBit(i))
            return true;

    return false;
}

bool ReportDocument::changeSections(Qt::Orientation orientation,
                                    const QBitArray &sections,
                                    bool insert)
{
    if (!canChangeSections(orientation, sections, insert))
        return false;

    const bool vertical = orientation == Qt::Vertical;
    const QString listKey = vertical
                                ? QStringLiteral("rows")
                                : QStringLiteral("columns");
    const QString axis = vertical
                             ? QStringLiteral("row")
                             : QStringLiteral("col");
    const QString span = axis + QStringLiteral("Span");
    const auto list = root.value(listKey).toArray();
    QJsonArray updated;
    const int count = vertical
                          ? rows
                          : columns();

    QVector<int> offsets(count + 1);
    int delta = 0;
    for (int i = 0; i < count; ++i) {
        // Inserăm întregul bloc înaintea primului indice din intervalul original.
        if (insert && sections.testBit(i) && (i == 0 || !sections.testBit(i - 1))) {
            for (int j = i; j < count && sections.testBit(j); ++j) {
                if (vertical) {
                    const auto row = list.at(j).toObject();
                    updated.append(QJsonObject{{"height", row.value("height")}});
                } else {
                    updated.append(list.at(j));
                }
                ++delta;
            }
        }
        offsets[i] = delta;
        if (!insert && sections.testBit(i))
            --delta;

        else if (i < list.size())
            updated.append(list.at(i));
    }

    offsets[count] = delta;
    root.insert(listKey, updated);

    // Deplasăm ambele limite o singură dată, inclusiv pentru selecții discontinue.
    const auto adjust = [&offsets, insert](int &start, int &length) {
        const int end = start + length;
        const int newEnd = end + offsets.at(insert ? end - 1 : end);
        start += offsets.at(start);
        length = newEnd - start;
        return length > 0;
    };

    const auto transform = [&axis, &span, &adjust](const QJsonArray &items) {
        QJsonArray result;
        for (auto v : items) {
            auto obj = v.toObject();
            int start = obj.value(axis).toInt(-1), length = obj.value(span).toInt(1);
            if (start >= 0) {
                if (!adjust(start, length))
                    continue;

                obj[axis] = start;
                if (length != 1 || obj.contains(span))
                    obj[span] = length;
            }

            result.append(obj);
        }
        return result;
    };

    cells = transform(cells);
    reindex();
    if (root.value("images").isArray())
        root["images"] = transform(root.value("images").toArray());

    if (vertical)
        rows += delta;

    const auto regionKey = areaKey(orientation);
    if (root.value(regionKey).isObject()) {
        auto areas = root.value(regionKey).toObject();
        const auto names = areas.keys();
        for (const auto &key : names) {
            const auto range = areas.value(key).toArray();
            if (range.size() != 2)
                continue;

            int start = range.at(0).toInt(), length = range.at(1).toInt() - start + 1;
            if (adjust(start, length))
                areas[key] = QJsonArray{start, start + length - 1};
            else
                areas.remove(key);
        }

        root.insert(regionKey, areas);
        if (vertical && root.contains("areaSettings")) {
            auto settings = root.value("areaSettings").toObject();
            for (const auto &name : names)
                if (!areas.contains(name))
                    settings.remove(name);
            root.insert("areaSettings", settings);
        }
    }
    return true;
}

QString ReportDocument::merge(const QRect &rect)
{
    if (!rect.isValid() || !QRect(0, 0, columns(), rows).contains(rect) ||
        rect.size() == QSize(1, 1))
        return QCoreApplication::translate("ReportDocument",
                                           "Selectați un dreptunghi de cel puțin două celule.");
    QJsonArray result;
    for (auto v : std::as_const(cells)) {
        auto c = v.toObject();
        auto occupied = ReportCell{c}.bounds();
        if (!rect.intersects(occupied)) {
            result.append(v);
            continue;
        }

        if (occupied.size() != QSize(1, 1))
            return QCoreApplication::translate("ReportDocument",
                                               "Separați mai întâi celulele deja unite.");

        if (occupied.topLeft() == rect.topLeft()) {
            result.append(v);
            continue;
        }

        if (c != defaultCell(occupied.top(), occupied.left()))
            return QCoreApplication::translate(
                "ReportDocument", "Unirea ar elimina conținut sau proprietăți din alte celule.");

    }

    cells = result;
    reindex();
    setField(rect.top(), rect.left(), "rowSpan", rect.height());
    setField(rect.top(), rect.left(), "colSpan", rect.width());

    return {};
}

ReportAreaSettings ReportDocument::areaSettings(const QString &name) const
{
    const auto settings = root.value("areaSettings").toObject().value(name).toObject();
    return {settings.value("repeatOnEachPage").toBool(), settings.value("keepTogether").toBool()};
}

bool ReportDocument::removeArea(const QString &name, Qt::Orientation axis)
{
    auto areas = root.value(areaKey(axis)).toObject();
    if (!areas.contains(name))
        return false;

    areas.remove(name);
    root.insert(areaKey(axis), areas);
    if (axis == Qt::Vertical && root.contains("areaSettings")) {
        auto settings = root.value("areaSettings").toObject();
        settings.remove(name);
        root.insert("areaSettings", settings);
    }

    return true;
}

QString ReportDocument::updateArea(const QString &original, const ReportArea &area)
{
    return updateArea(original, {area.name, area.firstRow, area.lastRow}, Qt::Vertical);
}

QString ReportDocument::updateArea(const QString &original, const SectionArea &area,
                                   Qt::Orientation axis, std::optional<ReportAreaSettings> settings)
{
    auto items = root.value(areaKey(axis)).toObject();
    if (area.name.trimmed().isEmpty())
        return QCoreApplication::translate("ReportDocument", "Introduceți denumirea regiunii.");

    if (!original.isNull() && !items.contains(original))
        return QCoreApplication::translate("ReportDocument", "Regiunea selectată nu mai există.");

    if ((original.isNull() || original != area.name) && items.contains(area.name))
        return QCoreApplication::translate("ReportDocument",
                                           "Există deja o regiune cu acest nume.");

    if (area.first < 0 || area.last < area.first || area.last >= (axis == Qt::Vertical ? rows : columns())) {
        if (axis == Qt::Horizontal)
            return QCoreApplication::translate("ReportDocument", "Verificați intervalul de coloane.");
        return QCoreApplication::translate("ReportDocument", "Verificați intervalul de rânduri.");
    }

    if (!original.isNull())
        items.remove(original);

    items.insert(area.name, QJsonArray{area.first, area.last});
    root.insert(areaKey(axis), items);
    if (axis == Qt::Vertical) {
        auto all = root.value("areaSettings").toObject();
        auto properties = all.value(original).toObject();
        if (settings && *settings != areaSettings(original)) {
            properties.insert("repeatOnEachPage", settings->repeatOnEachPage);
            properties.insert("keepTogether", settings->keepTogether);
        }
        if (!properties.isEmpty() || all.contains(original)) {
            all.remove(original);
            all.insert(area.name, properties);
            root.insert("areaSettings", all);
        }
    }

    return {};
}

QString ReportDocument::updateImage(int index, const QString &name, const QRect &bounds)
{
    auto items = root.value("images").toArray();
    if (index < 0 || index > items.size() || name.trimmed().isEmpty())
        return QCoreApplication::translate("ReportDocument",
                                           "Verificați identificatorul imaginii.");

    if (!bounds.isValid() || !QRect(0, 0, columns(), rows).contains(bounds))
        return QCoreApplication::translate("ReportDocument",
                                           "Imaginea depășește limitele tabelului.");

    auto image = items.at(index).toObject();
    image["name"]    = name;
    image["row"]     = bounds.top();
    image["col"]     = bounds.left();
    image["rowSpan"] = bounds.height();
    image["colSpan"] = bounds.width();
    if (index == items.size())
        items.append(image);
    else
        items.replace(index, image);

    root["images"] = items;

    return {};
}
bool ReportDocument::removeImage(int index)
{
    auto items = root.value("images").toArray();
    if (index < 0 || index >= items.size())
        return false;

    items.removeAt(index);
    root["images"] = items;

    return true;
}
