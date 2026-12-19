#include "reportheaderview.h"
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>
#include <algorithm>

ReportHeaderView::ReportHeaderView(Qt::Orientation axis, QWidget *parent) :
    QHeaderView(axis, parent)
{
    setSectionsClickable(true);
    setHighlightSections(true);
    setDefaultAlignment(Qt::AlignCenter);

    // Păstrăm denumirile lizibile și când documentul este micșorat.
    auto labelFont = parent->font();
    if (labelFont.pointSizeF() > 0)
        labelFont.setPointSizeF(labelFont.pointSizeF());
    else
        labelFont.setPixelSize(labelFont.pixelSize());

    setFont(labelFont);
    connect(this, &QHeaderView::sectionResized, this,
            [this] { viewport()->update(); });
}

void ReportHeaderView::setAreas(QList<SectionArea> areas)
{
    std::stable_sort(areas.begin(), areas.end(),
                     [](const auto &a, const auto &b)
    {
        return a.first < b.first;
    });

    m_entries.clear();
    m_active.clear();
    QList<int> ends;
    m_labelWidth = 0;

    // Regiunile suprapuse ocupă benzi distincte în antet.
    for (const auto &area : std::as_const(areas)) {

        int lane = 0;
        while (lane < ends.size() && ends[lane] >= area.first)
            ++lane;

        if (lane == ends.size())
            ends.append(area.last);
        else
            ends[lane] = area.last;

        m_entries.append({area, lane});
        m_labelWidth = qMax(m_labelWidth, fontMetrics().horizontalAdvance(area.name) + 16);
    }

    m_lanes      = int(ends.size());
    m_labelWidth = qMin(m_labelWidth, 200);

    emit geometriesChanged();

    viewport()->update();
}

void ReportHeaderView::setActiveArea(const QString &name)
{
    m_active = name;
    viewport()->update();
}

QSize ReportHeaderView::sizeHint() const
{
    auto size = QHeaderView::sizeHint();
    if (orientation() == Qt::Vertical)
        size.rwidth() += qMin(320, m_lanes * m_labelWidth);
    else
        size.rheight() += m_lanes * (fontMetrics().height() + 6);
    return size;
}

int ReportHeaderView::labelExtent() const
{
    if (!m_lanes)
        return 0;
    if (orientation() == Qt::Horizontal)
        return qMin(m_lanes * (fontMetrics().height() + 6),
                    qMax(0, viewport()->height() - QHeaderView::sizeHint().height()));
    return qMin(qMin(320, m_lanes * m_labelWidth),
                qMax(0, viewport()->width() - QHeaderView::sizeHint().width()));
}

QRect ReportHeaderView::bounds(const Entry &entry) const
{
    const auto &area = entry.area;
    const int top    = sectionViewportPosition(area.first);
    const int bottom = sectionViewportPosition(area.last) + sectionSize(area.last);
    const int width  = labelExtent();

    int left  = width * entry.lane / m_lanes;
    int right = width * (entry.lane + 1) / m_lanes;

    return orientation() == Qt::Vertical ? QRect(left, top, right - left, bottom - top)
                                         : QRect(top, left, bottom - top, right - left);
}

bool ReportHeaderView::inLabels(const QPoint &point) const
{
    return (orientation() == Qt::Vertical ? point.x() : point.y()) < labelExtent();
}

QString ReportHeaderView::areaAt(const QPoint &point) const
{
    for (const auto &entry : m_entries)
        if (bounds(entry).contains(point))
            return entry.area.name;

    return {};
}

void ReportHeaderView::setOverflowColumn(int first)
{
    if (m_overflow == first)
        return;
    m_overflow = first;
    viewport()->update();
}

void ReportHeaderView::paintSection(QPainter *p, const QRect &rect, int section) const
{
    const int extent = labelExtent();
    const auto numbers = orientation() == Qt::Vertical ? rect.adjusted(extent, 0, 0, 0)
                                                        : rect.adjusted(0, extent, 0, 0);
    QHeaderView::paintSection(p, numbers, section);
}

void ReportHeaderView::drawBoundaries(QPainter &p, int left, int right) const
{
    p.setPen(QColor(0xE33434));
    for (const auto &entry : m_entries) {
        const auto box = bounds(entry);
        if (orientation() == Qt::Vertical) {
            p.drawLine(left, box.top(), right, box.top());
            p.drawLine(left, box.bottom() + 1, right, box.bottom() + 1);
        } else {
            p.drawLine(box.left(), left, box.left(), right);
            p.drawLine(box.right() + 1, left, box.right() + 1, right);
        }
    }
}

void ReportHeaderView::paintEvent(QPaintEvent *event)
{
    QHeaderView::paintEvent(event);

    QPainter p(viewport());
    if (m_overflow >= 0 && m_overflow < count()) {
        const int left = sectionViewportPosition(m_overflow);
        const int right = length() - offset();
        const int top = labelExtent();
        const int bottom = viewport()->height();
        p.fillRect(left, top, right - left, bottom - top, QColor::fromRgba(0x38EA8A19));
        p.fillRect(left, bottom - 3, right - left, 3, QColor(0xD57A13));
    }
    if (m_entries.isEmpty())
        return;


    const int width = labelExtent();
    const bool dark = palette().window().color().lightness() < 128;

    const bool vertical = orientation() == Qt::Vertical;
    p.fillRect(0, 0, vertical ? width : viewport()->width(), vertical ? viewport()->height() : width,
               dark ? QColor(0x302F2A) : QColor(0xFCFAED));

    for (const auto &entry : std::as_const(m_entries)) {

        const auto box = bounds(entry);

        if (!box.intersects(viewport()->rect()))
            continue;

        const bool active = entry.area.name == m_active;

        p.fillRect(box, active ? palette().highlight().color()
                        : dark ? QColor(0x423F32)
                               : QColor(0xFFF7D9));

        p.setPen(dark ? QColor(0x938966) : QColor(0xB9AE84));
        p.drawRect(box.adjusted(0, 0, -1, -1));
        p.setPen(active ? palette().highlightedText().color()
                 : dark ? QColor(0xFFF7DC)
                        : QColor(0x443B24));

        auto label = box.intersected(viewport()->rect())
                         .adjusted(6, 0, -4, 0);

        label.setHeight(qMin(label.height(), fontMetrics().height() + 6));

        if (label.height() < fontMetrics().height()) {
            auto small = font();
            small.setPixelSize(qMax(1, label.height() - 2));
            p.setFont(small);
        } else {
            p.setFont(font());
        }

        p.drawText(label, Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(entry.area.name,
                                              Qt::ElideRight,
                                              label.width()));

    }

    drawBoundaries(p, width, (vertical ? viewport()->width() : viewport()->height()) - 1);
}

void ReportHeaderView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && inLabels(event->pos())) {
        auto name = areaAt(event->pos());
        if (!name.isNull())
            emit areaClicked(name);
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton)
        emit dragStarted();
    QHeaderView::mousePressEvent(event);
}

void ReportHeaderView::mouseReleaseEvent(QMouseEvent *event)
{
    QHeaderView::mouseReleaseEvent(event);
    if (event->button() == Qt::LeftButton)
        emit dragFinished();
}

bool ReportHeaderView::viewportEvent(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        auto help = static_cast<QHelpEvent *>(event);
        const auto name = areaAt(help->pos());
        if (!name.isNull()) {
            QToolTip::showText(help->globalPos(), "<qt>" + name.toHtmlEscaped() + "</qt>",
                               viewport());
            return true;
        }
    }
    return QHeaderView::viewportEvent(event);
}
