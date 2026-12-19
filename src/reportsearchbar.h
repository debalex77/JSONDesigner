#pragma once

#include <QWidget>
#include <memory>

class ReportTableView;
namespace Ui {
class ReportSearchBar;
}

class ReportSearchBar final : public QWidget {
    Q_OBJECT

public:
    explicit ReportSearchBar(ReportTableView *view, QWidget *parent);
    ~ReportSearchBar() override;

    void openSearch(bool replace);

protected:
    void changeEvent(QEvent *event) override;

private:
    struct Match {
        int row;
        int column;
        qsizetype offset;
        bool parameter;
    };
    void refresh();
    void collect();
    void showMatch();
    void updateStatus();
    void next();
    void previous();
    void replace(bool all);
    void closeSearch();

    std::unique_ptr<Ui::ReportSearchBar> m_ui;
    ReportTableView *m_view;
    QList<Match> m_matches;
    qsizetype m_current = 0;
    bool m_replacing = false;
};
