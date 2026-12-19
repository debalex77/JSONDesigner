#pragma once
#include <QWidget>

class ReportTableView;

class ReportRuler final : public QWidget {
public:
    ReportRuler(Qt::Orientation axis, ReportTableView *view, QWidget *parent);

protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void alignWithView();
    Qt::Orientation m_axis;
    ReportTableView *m_view;
};
