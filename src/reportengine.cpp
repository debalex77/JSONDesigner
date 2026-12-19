#include "reportstructure_p.h"
#include "reportvalueformatter.h"
#include "reportengine.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <iterator>

namespace {

Q_GLOBAL_STATIC(QRegularExpression, placeholder,
                QStringLiteral(R"(\[([^\[\]\r\n]+)\])"))

}

ReportEngine::Parameters::Parameters(const QHash<QString, QString> &values)
{
    reserve(values.size());
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        insert(it.key(), it.value());
}

ReportEngine::Instance &ReportEngine::Instance::setParameter(const QString &name, const QVariant &value)
{
    values.insert(name, value);
    return *this;
}

ReportEngine::Instance &ReportEngine::Instance::setParameters(const Parameters &parameters)
{
    values.insert(parameters);
    return *this;
}

QStringList ReportEngine::parameterNames(const ReportCell &cell, bool *complete)
{
    if (complete)
        *complete = true;
    if (cell.content() == ReportCell::Content::Parameter) {
        const auto name = cell.fields.value("parameter").toString();
        if (complete)
            *complete = !name.trimmed().isEmpty();
        return {name};
    }

    QStringList names;
    if (cell.content() == ReportCell::Content::Template) {
        const auto text = cell.fields.value("text").toString();
        for (const auto &match : placeholder->globalMatch(text)) {
            const auto name = match.captured(1);
            if (complete && name.trimmed().isEmpty())
                *complete = false;
            names.append(name);
        }
        // Fiecare marcaj recunoscut consumă exact o pereche de paranteze.
        if (complete && (text.count('[') != names.size() || text.count(']') != names.size()))
            *complete = false;
        names.removeDuplicates();
    }
    return names;
}

QStringList ReportEngine::parameterNames(const ReportDocument &document)
{
    QSet<QString> unique;
    for (const auto &value : document.cells) {
        const auto names = parameterNames(ReportCell{value.toObject()});
        for (const auto &name : names)
            unique.insert(name);
    }

    auto names = unique.values();
    names.sort();

    return names;
}

QString ReportEngine::evaluate(const ReportCell &cell, const Parameters &values,
                               const QLocale &documentLocale, QString *warning)
{
    if (warning)
        warning->clear();
    const auto content = cell.content();
    const auto text = cell.fields.value("text").toString();
    // Celulele generate conțin deja rezultatul final, inclusiv marcajele literale.
    if (content == ReportCell::Content::Text)
        return text;

    const auto format = ReportNumberFormat::fromJson(cell.fields.value("numberFormat"), warning);
    if (!format)
        return cell.displayText();
    const auto substitute = [&values, &format, &documentLocale, warning](const QString &name,
                                                                         const QString &marker) {
        const auto it = values.constFind(name);
        if (it == values.cend())
            return marker;
        QString error;
        const auto result = ReportValueFormatter::formatParameter(name, it.value(), *format,
                                                                  documentLocale, &error);
        if (!error.isEmpty()) {
            if (warning && warning->isEmpty())
                *warning = QStringLiteral("[%1] %2").arg(name, error);
            if (result.isEmpty() && !it->canConvert<QString>())
                return marker;
        }
        return result;
    };
    if (content == ReportCell::Content::Parameter)
        return substitute(cell.fields.value("parameter").toString(), cell.displayText());

    // Parcurgem numai șablonul original. Valorile introduse rămân text literal.
    QString result;
    qsizetype offset = 0;
    for (const auto &match : placeholder->globalMatch(text)) {
        result += QStringView(text).sliced(offset, match.capturedStart() - offset);
        result += substitute(match.captured(1), match.captured(0));
        offset = match.capturedEnd();
    }

    result += QStringView(text).sliced(offset);

    return result;
}

ReportEngine::ReportEngine(const ReportDocument &source) : m_source(source)
{
    m_result.root = source.root;
}

QRect ReportEngine::bounds(const Instance &instance) const
{
    return bounds(m_source, instance);
}

QRect ReportEngine::bounds(const ReportDocument &source, const Instance &instance)
{
    if (instance.area.isEmpty() && instance.columnArea.isEmpty())
        return {};

    QRect rect(0, 0, source.columns(), source.rows);
    for (const auto axis : {Qt::Vertical, Qt::Horizontal}) {
        const bool vertical = axis == Qt::Vertical;
        const auto &name = vertical ? instance.area : instance.columnArea;
        if (name.isEmpty())
            continue;

        const auto regions = source.root.value(ReportDocument::areaKey(axis)).toObject();
        const auto range = regions.value(name).toArray();
        const int first = range.at(0).toInt(-1);
        const int last = range.at(1).toInt(-1);
        if (range.size() != 2 || first < 0 || first > last ||
            last >= (vertical ? source.rows : source.columns()))
            return {};

        if (vertical) {
            rect.setTop(first);
            rect.setBottom(last);
        } else {
            rect.setLeft(first);
            rect.setRight(last);
        }
    }

    return rect;
}

ReportEngine::Instance ReportEngine::getArea(const QString &name, const QString &columnArea) const
{
    return {name, {}, columnArea};
}

std::optional<ReportEngine::Instance> ReportEngine::area(const QString &name,
                                                       const QString &columnArea) const
{
    const auto instance = getArea(name, columnArea);
    if (!bounds(instance).isValid())
        return std::nullopt;

    return instance;
}

QStringList ReportEngine::parameterNames(const Instance &instance) const
{
    const auto rect = bounds(instance);
    QStringList names;
    for (const auto &item : m_source.cells) {
        const ReportCell cell{item.toObject()};
        if (rect.contains(cell.bounds()))
            names.append(parameterNames(cell));
    }

    names.removeDuplicates();
    return names;
}

QString ReportEngine::output(const Instance &instance)
{
    return output(m_source, instance);
}

QString ReportEngine::appendRight(const Instance &instance)
{
    return appendRight(m_source, instance);
}

QString ReportEngine::output(const ReportDocument &source, const Instance &instance)
{
    return place(source, instance, Placement::Below);
}

QString ReportEngine::appendRight(const ReportDocument &source, const Instance &instance)
{
    return place(source, instance, Placement::Right);
}

namespace {

QString addRange(const QString &name,
                 int first,
                 int last,
                 const QJsonObject &original,
                 const QJsonObject &primary,
                 QJsonObject &result,
                 QHash<QString, int> &counts)
{
    const QJsonArray range{first, last};
    auto &count = counts[name];
    QString key = name;

    if (result.contains(name)) {
        count = qMax(count, 1);
        do {
            key = name + QLatin1Char('_') + QString::number(++count);
        } while (original.contains(key) || primary.contains(key) || result.contains(key));
    }

    result.insert(key, range);
    return key;
}

std::optional<QHash<int, int>> remapFonts(const ReportDocument &document, const QRect &region,
                                         QJsonArray &fonts)
{
    const auto inputFonts = document.root.value("fonts").toArray();
    QHash<int, int> indexes;
    for (const auto &value : document.cells) {
        const ReportCell cell{value.toObject()};
        if (!region.contains(cell.bounds()))
            continue;

        const auto fontValue = cell.fields.value("font");
        if (fontValue.isNull() || fontValue.isUndefined())
            continue;

        const int font = fontValue.toInt(-2);
        if (font < -1 || font >= inputFonts.size())
            return std::nullopt;
        if (font == -1 || indexes.contains(font))
            continue;

        const auto definition = inputFonts.at(font);
        if (!definition.isObject())
            return std::nullopt;

        const auto found = std::find(fonts.cbegin(), fonts.cend(), definition);
        indexes.insert(font, static_cast<int>(std::distance(fonts.cbegin(), found)));
        if (found == fonts.cend())
            fonts.append(definition);
    }
    return indexes;
}
}

QRect ReportStructure::crossingObject(const ReportDocument &document, const QRect &region)
{
    const auto images = document.root.value("images").toArray();
    for (const auto *items : {&document.cells, &images}) {
        for (const auto &value : *items) {
            const auto rect = ReportCell{value.toObject()}.bounds();
            if (region.intersects(rect) && !region.contains(rect))
                return rect;
        }
    }
    return {};
}

QString ReportEngine::place(const ReportDocument &document, const Instance &instance,
                            Placement placement)
{
    const auto source = bounds(document, instance);
    const auto label = instance.columnArea.isEmpty()
                           ? instance.area
                           : instance.area + QStringLiteral(" × ") + instance.columnArea;

    if (!source.isValid())
        return QCoreApplication::translate("ReportEngine", "Regiune inexistentă: %1").arg(label);

    if (placement == Placement::Right && !m_last.isValid())
        return QCoreApplication::translate("ReportEngine", "Adăugați mai întâi o regiune verticală.");

    // Păstrăm valorile tipizate. Același parametru poate avea formate diferite în celule diferite.
    for (auto it = instance.values.cbegin(); it != instance.values.cend(); ++it) {
        if (it->isNull() || it->typeId() == QMetaType::QString)
            continue;
        auto converted = it.value();
        if (!converted.convert(QMetaType::fromType<QString>()))
            return QCoreApplication::translate("ReportEngine",
                                               "Parametrul %1 nu poate fi convertit în text.")
                .arg(it.key());
    }

    const QPoint start = placement == Placement::Below
                             ? QPoint(0, m_result.rows)
                             : QPoint(m_last.right() + 1, m_last.top());

    const QRect target(start, source.size());
    if (target.bottom() >= ReportDocument::kMaxRows || target.right() >= ReportDocument::kMaxColumns)
        return QCoreApplication::translate("ReportEngine",
                                           "Interval invalid sau prea mare pentru regiunea %1.")
            .arg(label);

    const auto inputRows    = document.root.value("rows").toArray();
    const auto inputColumns = document.root.value("columns").toArray();
    const auto images       = document.root.value("images").toArray();
    if (ReportStructure::crossingObject(document, source).isValid())
        return QCoreApplication::translate(
                   "ReportEngine",
                   "O celulă unită sau o imagine traversează limita regiunii %1.")
            .arg(label);

    QHash<int, int> fontIndexes;
    if (&document != &m_source) {
        auto fonts = m_result.root.value("fonts").toArray();
        const auto originalCount = fonts.size();
        auto mapped = remapFonts(document, source, fonts);
        if (!mapped) {
            return QCoreApplication::translate("ReportEngine",
                                               "Referință de font invalidă în regiunea %1.")
                .arg(label);
        }
        fontIndexes = std::move(*mapped);
        if (fonts.size() != originalCount)
            m_result.root.insert("fonts", fonts);
    }

    const QPoint delta = start - source.topLeft();

    // O grilă are o singură lățime pe coloană și o singură înălțime pe rând.
    for (int c = source.left(); c <= source.right(); ++c) {
        const int dest = c + delta.x();
        const auto width = inputColumns.at(c);
        if (dest == m_columns.size())
            m_columns.append(width);
        else if (width.toDouble() > m_columns.at(dest).toDouble())
            m_columns.replace(dest, width);
    }

    for (int r = source.top(); r <= source.bottom() && r < inputRows.size(); ++r) {
        const int dest = r + delta.y();
        const auto row = inputRows.at(r).toObject();
        while (m_rows.size() < dest)
            m_rows.append(QJsonObject{{"height", 0}});
        if (dest == m_rows.size()) {
            m_rows.append(row);
            continue;
        }

        auto shared = m_rows.at(dest).toObject();
        const double height = shared.value("height").toDouble();
        const double other = row.value("height").toDouble();
        if (height > 0 && (other == 0 || other > height)) {
            shared.insert("height", other);
            m_rows.replace(dest, shared);
        }
    }

    m_result.rows = qMax(m_result.rows, target.bottom() + 1);
    const auto original = document.root.value("areas").toObject();
    const auto primary = m_source.root.value("areas").toObject();
    const auto settings = document.root.value("areaSettings").toObject();
    const auto addRows = [this, &original, &primary, &settings](const QString &name, int first, int last) {
        const AreaKey range{name, first, last, settings.value(name)};
        if (m_rowRanges.contains(range))
            return;

        m_rowRanges.insert(range);
        const auto key = addRange(name, first, last, original, primary, m_areas, m_rowCounts);
        if (!range.settings.isUndefined())
            m_areaSettings.insert(key, range.settings);
    };

    if (!instance.area.isEmpty()) {
        addRows(instance.area, target.top(), target.bottom());
    } else {
        for (auto it = original.constBegin(); it != original.constEnd(); ++it) {
            const auto range = it.value().toArray();
            addRows(it.key(), range.at(0).toInt() + delta.y(), range.at(1).toInt() + delta.y());
        }
    }

    const auto columnAreas = document.root.value("columnAreas").toObject();
    const auto primaryColumns = m_source.root.value("columnAreas").toObject();
    for (auto it = columnAreas.constBegin(); it != columnAreas.constEnd(); ++it) {
        const auto inputRange = it.value().toArray();
        const int first = inputRange.at(0).toInt(), last = inputRange.at(1).toInt();
        const AreaKey range{it.key(), first + delta.x(), last + delta.x()};
        if (first >= source.left() && last <= source.right() && !m_columnRanges.contains(range)) {
            m_columnRanges.insert(range);
            addRange(range.name, range.first, range.last, columnAreas, primaryColumns,
                     m_columnAreas, m_columnCounts);
        }
    }

    const auto locale = ReportNumberFormat::documentLocale(document.root);
    const auto append = [this, source, delta, &instance, &locale, &fontIndexes](const QJsonArray &items,
                                                                             bool isCell) {
        for (const auto &value : items) {
            auto obj = value.toObject();
            const ReportCell cell{obj};
            if (!source.contains(cell.bounds()))
                continue;

            const auto pos = cell.bounds().topLeft() + delta;
            obj.insert("row", pos.y());
            obj.insert("col", pos.x());
            if (!isCell) {
                m_images.append(obj);
                continue;
            }

            const auto font = fontIndexes.constFind(obj.value("font").toInt(-1));
            if (font != fontIndexes.cend())
                obj.insert("font", *font);

            if (cell.content() != ReportCell::Content::Text) {
                auto *warning = m_formatWarning.isEmpty() ? &m_formatWarning : nullptr;
                obj.insert("text", evaluate(cell, instance.values, locale, warning));
                obj.insert("parameter", QString());
                if (obj.contains("template"))
                    obj.insert("template", false);
            }

            m_result.positions.insert({pos.y(), pos.x()}, int(m_result.cells.size()));
            m_result.cells.append(obj);
        }
    };

    append(document.cells, true);
    append(images, false);
    m_last = target;

    return {};
}

ReportDocument ReportEngine::result() const
{
    auto document = m_result;
    auto rows = m_rows;
    // O regiune poate proveni integral din rânduri fără proprietăți explicite.
    if (rows.isEmpty()) {
        const QJsonObject automaticRow{{"height", 0}};
        for (int row = 0; row < document.rows; ++row)
            rows.append(automaticRow);
    }
    document.root.insert("rows",    rows);
    document.root.insert("columns", m_columns);
    document.root.insert("images",  m_images);
    document.root.insert("areas",   m_areas);
    if (m_source.root.contains("areaSettings") || !m_areaSettings.isEmpty())
        document.root.insert("areaSettings", m_areaSettings);

    document.root.insert("columnAreas", m_columnAreas);

    return document;
}

QString ReportEngine::generate(const ReportDocument &source,
                               const QList<Instance> &instances,
                               ReportDocument &output,
                               QList<QRect> *placements,
                               QString *formatWarning)
{
    if (formatWarning)
        formatWarning->clear();
    if (&source == &output)
        return QCoreApplication::translate("ReportEngine",
                                           "Rezultatul trebuie să fie separat de machetă.");
    if (instances.isEmpty())
        return QCoreApplication::translate("ReportEngine",
                                           "Adăugați cel puțin o regiune.");

    ReportEngine engine(source);
    QList<QRect> locations;
    for (const auto &instance : instances) {
        const auto error = engine.place(engine.m_source, instance, instance.placement);
        if (!error.isEmpty())
            return error;
        if (placements)
            locations.append(engine.m_last);
    }

    output = engine.result();
    if (formatWarning)
        *formatWarning = engine.formatWarning();
    if (placements)
        *placements = std::move(locations);

    return {};
}
