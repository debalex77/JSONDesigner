#include "reportbook.h"
#include <QCoreApplication>
#include <algorithm>
#include <iterator>
#include <limits>
#include <utility>

ReportBook::ReportBook(const QList<Sheet> &sheets, const QDateTime &timestamp)
    : m_sourceSheets(sheets),
      m_timestamp(timestamp)
{
    m_sheets.reserve(sheets.size());
    for (const auto &sheet : sheets) {
        const auto &document = sheet.document;
        const auto settings = sheet.settings.value_or(
            ReportPageSettings::fromJson(document.root.value("page").toObject()));
        ReportRenderer renderer(document, sheet.parameters, sheet.images, sheet.fallback);
        ReportPagination plan(document, renderer, sheet.parameters, m_timestamp, settings);
        const int count = plan.pageCount();
        if (!plan.error().isEmpty()) {
            m_errorSheetIndex = int(m_sheets.size());
            m_error = QCoreApplication::translate("ReportBook", "Foaia %1: %2")
                          .arg(m_errorSheetIndex + 1)
                          .arg(plan.error());
            return;
        }
        if (count > std::numeric_limits<int>::max() - m_pageCount) {
            m_error = QCoreApplication::translate("ReportBook", "Raportul conține prea multe pagini.");
            return;
        }
        if (m_formatWarning.isEmpty())
            m_formatWarning = renderer.formatWarning();
        m_sheets.append({m_pageCount, std::move(renderer), std::move(plan)});
        m_pageCount += count;
    }
    if (!m_pageCount)
        m_error = QCoreApplication::translate("ReportBook", "Documentul nu conține pagini.");
}

ReportBook::ReportBook(const ReportRenderer &renderer, const ReportPagination &plan)
    : m_sheets{{0, renderer, plan}},
      m_pageCount(plan.pageCount()),
      m_errorSheetIndex(plan.error().isEmpty() ? -1 : 0),
      m_error(plan.error()),
      m_formatWarning(renderer.formatWarning())
{}

const ReportBook::PlannedSheet *ReportBook::sheetAt(int index) const
{
    if (index < 0 || index >= pageCount())
        return nullptr;

    const auto next = std::upper_bound(m_sheets.cbegin(), m_sheets.cend(), index,
                                       [](int page, const PlannedSheet &sheet) {
                                           return page < sheet.first;
                                       });
    return &*std::prev(next);
}

int ReportBook::sheetIndexForPage(int index) const
{
    const auto *sheet = sheetAt(index);
    return sheet ? int(sheet - m_sheets.constData()) : -1;
}

int ReportBook::firstPageOfSheet(int index) const
{
    return index >= 0 && index < m_sheets.size() ? m_sheets.at(index).first : -1;
}

QSizeF ReportBook::paperSize(int index) const
{
    const auto *sheet = sheetAt(index);
    return sheet ? sheet->plan.paperSize() : QSizeF(0, 0);
}

ReportPagination::Page ReportBook::page(int index) const
{
    const auto *sheet = sheetAt(index);
    return sheet ? sheet->plan.page(index - sheet->first, sheet->first, m_pageCount)
                 : ReportPagination::Page{};
}

void ReportBook::syncWithPage(QPainter &painter)
{
    const QRect page(0, 0, painter.device()->width(), painter.device()->height());
    painter.setWindow(page);
    painter.setViewport(page);
}

void ReportBook::paintPage(QPainter &painter, int index, QPointF origin, double zoom) const
{
    if (const auto *sheet = sheetAt(index))
        sheet->renderer.paintPage(painter, sheet->plan, index - sheet->first,
                                  sheet->first, m_pageCount, origin, zoom);
}
