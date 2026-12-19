#include "reportruler.h"
#include "reporttable.h"
#include "reportunits.h"
#include <QEvent>
#include <QHeaderView>
#include <QPainter>
#include <QScrollBar>

ReportRuler::ReportRuler(Qt::Orientation axis, ReportTableView *view, QWidget *parent)
    : QWidget(parent), m_axis(axis), m_view(view)
{
    const bool horizontal = axis == Qt::Horizontal;
    setObjectName(horizontal ? QStringLiteral("horizontalRuler") : QStringLiteral("verticalRuler"));
    setAttribute(Qt::WA_TransparentForMouseEvents);
    view->installEventFilter(this);
    view->viewport()->installEventFilter(this);
    auto *bar = horizontal ? view->horizontalScrollBar() : view->verticalScrollBar();
    connect(bar, &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
    connect(view, &ReportTableView::guidesChanged, this, &ReportRuler::alignWithView);
    hide();
}

bool ReportRuler::eventFilter(QObject *object, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Show:
    case QEvent::Move:
    case QEvent::Resize:
        alignWithView();
        break;
    case QEvent::Hide:
        hide();
        break;
    default:
        break;
    }
    return QWidget::eventFilter(object, event);
}

void ReportRuler::alignWithView()
{
    const auto *viewport = m_view->viewport();
    if (!viewport->isVisible() || !m_view->table.rowCount()) {
        hide();
        return;
    }
    const auto origin = viewport->mapTo(parentWidget(), QPoint());
    const int thickness = fontMetrics().height() + 12;
    constexpr int kGap = 5;
    if (m_axis == Qt::Horizontal)
        setGeometry(origin.x(), m_view->y() - thickness - kGap, viewport->width(), thickness);
    else
        setGeometry(m_view->x() - thickness - kGap, origin.y(), thickness, viewport->height());
    show();
    update();
}

void ReportRuler::paintEvent(QPaintEvent *)
{
    const bool horizontal = m_axis == Qt::Horizontal;
    const auto *header = horizontal ? m_view->horizontalHeader() : m_view->verticalHeader();
    const int first = header->logicalIndexAt(0);
    if (first < 0)
        return;
    const int length = horizontal ? width() : height();
    const int thickness = horizontal ? height() : width();
    const int end = header->logicalIndexAt(length - 1);
    const double startMm = m_view->sectionStart(m_axis, first);
    const double endMm = m_view->sectionStart(m_axis, end < 0 ? header->count() : end + 1);
    const double pixels = ReportUnits::pixels(1, horizontal ? logicalDpiX() : logicalDpiY())
                          * m_view->zoom() / 100.0;
    QPainter painter(this);
    painter.fillRect(rect(), palette().window());
    painter.setPen(palette().windowText().color());
    auto labelFont = font();
    labelFont.setPixelSize(qMax(9, thickness - 17));
    painter.setFont(labelFont);
    const int labelWidth = painter.fontMetrics().horizontalAdvance(QStringLiteral("0000")) + 6;
    const int major = pixels * 10 >= labelWidth ? 10 : pixels * 20 >= labelWidth ? 20 : 50;
    const int step = pixels >= 3 ? 1 : pixels >= 1.5 ? 2 : 5;
    int previousEnd = -4;
    const int lastTick = qFloor(qMin(endMm, startMm + length / pixels + 2 * major) + 1e-8);
    for (int mm = qFloor(startMm / step) * step; mm <= lastTick; mm += step) {
        const int pos = m_view->rulerPosition(m_axis, mm);
        const bool labeled = mm % major == 0;
        const int tick = labeled ? 9 : (mm % 5 == 0 ? 6 : 3);
        if (horizontal)
            painter.drawLine(pos, thickness - tick, pos, thickness - 1);
        else
            painter.drawLine(thickness - tick, pos, thickness - 1, pos);
        if (!labeled)
            continue;
        const auto label = mm == 0 ? QStringLiteral("0 mm") : QString::number(mm);
        const int textWidth = painter.fontMetrics().horizontalAdvance(label) + 2;
        int start = mm ? pos - textWidth / 2 : 2;
        if (pos == header->length() - header->offset())
            start = pos - textWidth - 1;
        if (start < previousEnd + 3 || start + textWidth > length || pos < 0)
            continue;
        previousEnd = start + textWidth;
        painter.save();
        if (!horizontal) {
            painter.translate(0, height());
            painter.rotate(-90);
            start = height() - start - textWidth;
        }
        painter.drawText(QRect(start, 0, textWidth, thickness - 8), Qt::AlignCenter, label);
        painter.restore();
    }
    if (horizontal && m_view->printableLimit() <= m_view->documentWidth() + 1e-8) {
        const int x = m_view->rulerPosition(m_axis, m_view->printableLimit());
        painter.setBrush(QColor(0x1677BF));
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygon{{x - 5, thickness - 8}, {x + 5, thickness - 8}, {x, thickness}});
    }
}
