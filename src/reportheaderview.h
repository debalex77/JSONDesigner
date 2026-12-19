#pragma once
#include "reporttypes.h"
#include <QHeaderView>

class ReportHeaderView final : public QHeaderView {
    Q_OBJECT

public:
    explicit ReportHeaderView(Qt::Orientation axis, QWidget *parent);

    void setAreas(QList<SectionArea> areas);
    void setOverflowColumn(int first);
    void setActiveArea(const QString &name);
    QSize sizeHint() const override;
    void drawBoundaries(QPainter &painter, int left, int right) const;
    bool inLabels(const QPoint &point) const;
    QString areaAt(const QPoint &point) const;

signals:
    void dragStarted();
    void dragFinished();
    void areaClicked(const QString &name);

protected:
    void paintSection(QPainter *p, const QRect &rect, int section) const override;
    void paintEvent(QPaintEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    bool viewportEvent(QEvent *event) override;

private:
    struct Entry {
        SectionArea area;
        int lane;
    };
    QList<Entry> m_entries;
    QString m_active;
    int m_overflow = -1;
    int m_lanes = 0;
    int m_labelWidth = 0;
    int labelExtent() const;
    QRect bounds(const Entry &entry) const;
};
