#include "reportpagination.h"
#include <QCoreApplication>
#include <QLocale>

namespace {
constexpr double kToleranceMm = 1e-8;

// Blocurile care se intersectează se reunesc, inclusiv prin suprapuneri indirecte.
struct Blocks {
    explicit Blocks(int count) : last(count, -1) {}
    QList<int> last;

    void protect(int first, int end) { last[first] = qMax(last.at(first), end); }

    int endOf(int first) const
    {
        int end = qMax(first, last.at(first));
        for (int i = first + 1; i <= end; ++i)
            end = qMax(end, last.at(i));
        return end;
    }
};

ReportPageBand resolve(ReportPageBand band, const ReportEngine::Parameters &values)
{
    if (!band.enabled)
        return band;

    for (auto *field : {&band.left, &band.center, &band.right}) {
        const ReportCell cell{QJsonObject{{"template", true}, {"text", *field}}};
        *field = ReportEngine::evaluate(cell, values);
    }

    return band;
}
}

ReportPagination::ReportPagination(const ReportDocument &document, const ReportRenderer &renderer,
                                   const ReportEngine::Parameters &parameters,
                                   const QDateTime &timestamp)
    : ReportPagination(document, renderer, parameters, timestamp,
                       ReportPageSettings::fromJson(document.root.value("page").toObject()))
{}

ReportPagination::ReportPagination(const ReportDocument &document, const ReportRenderer &renderer,
                                   const ReportEngine::Parameters &parameters,
                                   const QDateTime &timestamp, const ReportPageSettings &settings)
    : m_settings(settings), m_parameters(parameters)
{
    m_settings.size = m_settings.orientedSize();
    const int rows = document.rows;
    const int columns = document.columns();
    const auto size = renderer.sizeMm();
    const auto printable = m_settings.printableSize();
    if (rows <= 0 || columns <= 0 || size.isEmpty() || printable.isEmpty() ||
        m_settings.bodyHeight() <= 0 || m_settings.scale <= 0 ||
        renderer.cellRectMm(QRect(0, 0, columns, rows)).size() != size) {
        m_error = QCoreApplication::translate("ReportPagination",
                                              "Dimensiuni invalide pentru paginare.");
        return;
    }

    const double widthScale = printable.width() / size.width();
    if (m_settings.fitToPage)
        m_scale = qMin(widthScale, m_settings.bodyHeight() / size.height());
    else
        m_scale = m_settings.fitToWidth ? widthScale : m_settings.scale / 100;

    const auto locale = QLocale();
    m_parameters.insert("Date", locale.toString(timestamp.date(), QLocale::ShortFormat));
    m_parameters.insert("Time", locale.toString(timestamp.time(), QLocale::ShortFormat));

    Blocks across(columns), down(rows), repeated(rows);
    const auto protect = [&across, &down](const QRect &bounds) {
        if (bounds.width() > 1)
            across.protect(bounds.left(), bounds.right());

        if (bounds.height() > 1)
            down.protect(bounds.top(), bounds.bottom());
    };

    for (const auto &item : document.cells)
        protect(ReportCell{item.toObject()}.bounds());

    for (const auto images = document.images(); const auto &image : images)
        protect(image.bounds);

    const auto areas = document.areas();
    for (const auto &area : areas) {
        if (document.areaSettings(area.name).repeatOnEachPage)
            repeated.protect(area.firstRow, area.lastRow);
    }

    // Repetarea nu poate decupa un obiect care continuă pe rândurile vecine.
    int protectedEnd = -1;
    for (int i = 0; i < rows; ++i) {
        if (repeated.last.at(i) < 0) {
            protectedEnd = qMax(protectedEnd, down.last.at(i));
            continue;
        }

        const int end = repeated.endOf(i);
        bool crosses = protectedEnd >= i;
        for (int r = i; r <= end; ++r)
            crosses |= down.last.at(r) > end;

        if (crosses) {
            m_errorCells = QRect(0, i, columns, end - i + 1);
            m_error = QCoreApplication::translate("ReportPagination",
                "O celulă unită sau o imagine traversează limita regiunii repetate [%1–%2].")
                          .arg(i).arg(end);
            return;
        }

        const auto rect = renderer.cellRectMm(QRect(0, i, columns, end - i + 1));
        m_repeated.append({i, end, rect.top(), rect.height()});
        down.protect(i, end);
        i = end;
    }

    for (const auto &area : areas)
        if (document.areaSettings(area.name).keepTogether)
            down.protect(area.firstRow, area.lastRow);

    // Calculăm separat cele două axe. Paginile se compun numai la cerere.
    const auto split = [this, &renderer, rows, columns](const Blocks &blocks, bool vertical,
                                                        double available, QList<Slice> &slices) {
        const int count = vertical
                              ? rows
                              : columns;
        int repeatCount = 0;
        double repeatedHeight = 0;
        int first = 0;

        while (first < count) {
            if (vertical) {
                while (repeatCount < m_repeated.size() && m_repeated.at(repeatCount).last < first)
                    repeatedHeight += m_repeated.at(repeatCount++).length;
            }

            int next = first;
            double start = 0, length = 0;
            while (next < count) {
                const int last = blocks.endOf(next);
                const int span = last - next + 1;
                const auto rect = renderer.cellRectMm(vertical ? QRect(0, next, columns, span)
                                                               : QRect(next, 0, span, rows));
                const double extent = vertical ? rect.height() : rect.width();
                if ((repeatedHeight + length + extent) * m_scale > available + kToleranceMm) {
                    if (next != first)
                        break;

                    m_errorCells = vertical ? QRect(0, first, columns, span)
                                            : QRect(first, 0, span, rows);
                    m_error = vertical
                        ? QCoreApplication::translate("ReportPagination",
                              "Rândurile [%1–%2] nu încap pe o pagină. Verificați regiunile repetate, înălțimile și scara.")
                              .arg(first).arg(last)
                        : QCoreApplication::translate("ReportPagination",
                              "Coloanele [%1–%2] nu încap pe o pagină. Ajustați scara sau activați ajustarea la lățime.")
                              .arg(first).arg(last);
                    return false;
                }

                if (next == first)
                    start = vertical ? rect.top() : rect.left();
                length += extent;
                next = last + 1;
            }

            slices.append({first, next - 1, start, length, repeatCount});
            first = next;
        }

        return true;
    };

    if (split(across, false, printable.width(), m_columns))
        split(down, true, m_settings.bodyHeight(), m_rows);
}

int ReportPagination::pageCount() const
{
    return m_error.isEmpty()
               ? int(m_rows.size() * m_columns.size())
               : 0;
}

ReportPagination::Page ReportPagination::page(int index) const
{
    return page(index, 0, pageCount());
}

ReportPagination::Page ReportPagination::page(int index, int pageOffset, int totalPages) const
{
    Page result;
    if (index < 0 || index >= pageCount())
        return result;

    result.number = pageOffset + index + 1;
    result.paperMm = m_settings.size;
    auto values = m_parameters;
    values.insert("Page", QString::number(result.number));
    values.insert("Pages", QString::number(totalPages));
    result.header = resolve(m_settings.header, values);
    result.footer = resolve(m_settings.footer, values);

    const auto &column = m_columns.at(index % m_columns.size());
    const auto &row = m_rows.at(index / m_columns.size());
    const auto printable = m_settings.printableSize();
    const double pageLeft = m_settings.margins.left();
    double y = m_settings.margins.top();

    if (result.header.enabled) {
        result.headerMm = {pageLeft, y, printable.width(), result.header.height};
        y += result.header.height;
    }

    if (result.footer.enabled) {
        const double top = result.paperMm.height() - m_settings.margins.bottom() - result.footer.height;
        result.footerMm = {pageLeft, top, printable.width(), result.footer.height};
    }

    double left = pageLeft;
    if (m_settings.centerHorizontally)
        left += qMax(0.0, printable.width() - column.length * m_scale) / 2;
    if (m_settings.centerVertically) {
        double contentHeight = row.length;
        for (int i = 0; i < row.repeatedCount; ++i)
            contentHeight += m_repeated.at(i).length;
        y += qMax(0.0, m_settings.bodyHeight() - contentHeight * m_scale) / 2;
    }

    const auto append = [this, &result, &column, left, &y](const Slice &part, bool repeated) {
        const QRect cells(QPoint(column.first, part.first), QPoint(column.last, part.last));
        const QRectF source(column.start, part.start, column.length, part.length);
        const QRectF target(QPointF(left, y), source.size() * m_scale);
        result.fragments.append({cells, source, target, repeated});
        y = target.bottom();
    };

    for (int i = 0; i < row.repeatedCount; ++i)
        append(m_repeated.at(i), true);

    append(row, false);

    return result;
}
