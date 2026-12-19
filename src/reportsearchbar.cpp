#include "reportsearchbar.h"
#include "reporttable.h"
#include "ui_reportsearchbar.h"

#include <QEvent>
#include <QScopedValueRollback>
#include <QShortcut>
#include <algorithm>
#include <tuple>

ReportSearchBar::ReportSearchBar(ReportTableView *view, QWidget *parent)
    : QWidget(parent), m_ui(std::make_unique<Ui::ReportSearchBar>()), m_view(view)
{
    m_ui->setupUi(this);

    hide();
    connect(m_ui->searchText, &QLineEdit::textChanged, this, &ReportSearchBar::refresh);
    connect(m_ui->searchScope, &QComboBox::currentIndexChanged, this, &ReportSearchBar::refresh);
    connect(m_ui->matchCase, &QCheckBox::toggled, this, &ReportSearchBar::refresh);
    connect(m_ui->findPrevious, &QToolButton::clicked, this, &ReportSearchBar::previous);
    connect(m_ui->findNext, &QToolButton::clicked, this, &ReportSearchBar::next);
    connect(m_ui->searchText, &QLineEdit::returnPressed, this, &ReportSearchBar::next);
    connect(m_ui->closeSearch, &QToolButton::clicked, this, &ReportSearchBar::closeSearch);
    connect(m_ui->replaceOne, &QPushButton::clicked, this, [this] { replace(false); });
    connect(m_ui->replacementText, &QLineEdit::returnPressed, this, [this] { replace(false); });
    connect(m_ui->replaceAll, &QPushButton::clicked, this, [this] { replace(true); });
    connect(&view->table, &QAbstractItemModel::modelAboutToBeReset, this, &QWidget::hide);
    connect(&view->table, &QAbstractItemModel::dataChanged, this, [this] {
        if (isVisible() && !m_replacing) {
            collect();
            updateStatus();
        }
    });
    new QShortcut(QKeySequence(Qt::Key_F3), this, this, &ReportSearchBar::next);
    new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_F3), this, this, &ReportSearchBar::previous);
    new QShortcut(QKeySequence(Qt::Key_Escape), this, this, &ReportSearchBar::closeSearch);
}

ReportSearchBar::~ReportSearchBar() = default;

void ReportSearchBar::openSearch(bool replace)
{
    const bool alreadyOpen = isVisible();

    m_ui->replaceRow->setVisible(replace);
    show();

    if (alreadyOpen && replace && !m_ui->searchText->text().isEmpty()) {
        m_ui->replacementText->setFocus();
        m_ui->replacementText->selectAll();
    } else {
        m_ui->searchText->setFocus();
        m_ui->searchText->selectAll();
    }

    if (alreadyOpen)
        showMatch();
    else
        refresh();
}

void ReportSearchBar::closeSearch()
{
    hide();
    m_view->setFocus();
}

void ReportSearchBar::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        m_ui->retranslateUi(this);
        updateStatus();
    }
}

void ReportSearchBar::collect()
{
    m_matches.clear();
    m_current = 0;

    const auto query = m_ui->searchText->text();
    if (query.isEmpty())
        return;

    const auto sensitivity = m_ui->matchCase->isChecked()
                                 ? Qt::CaseSensitive
                                 : Qt::CaseInsensitive;

    const int scope = m_ui->searchScope->currentIndex();
    using Content = ReportCell::Content;
    const auto &cells = m_view->table.doc.cells;

    for (const auto &value : cells) {

        const ReportCell cell{value.toObject()};
        const auto type = cell.content();

        if ((scope == 1 && type != Content::Text) ||
            (scope == 2 && type != Content::Parameter) ||
            (scope == 3 && type != Content::Template))
            continue;

        const bool parameter = type == Content::Parameter;
        const auto text = cell.fields.value(parameter
                                                ? "parameter"
                                                : "text").toString();
        const auto bounds = cell.bounds();

        qsizetype offset = 0;
        while ((offset = text.indexOf(query, offset, sensitivity)) >= 0) {
            m_matches.append({bounds.top(), bounds.left(), offset, parameter});
            offset += query.size();
        }

    }

    std::sort(m_matches.begin(), m_matches.end(), [](const Match &a, const Match &b) {
        return std::tie(a.row, a.column, a.offset) < std::tie(b.row, b.column, b.offset);
    });
}

void ReportSearchBar::refresh()
{
    collect();
    showMatch();
}

void ReportSearchBar::updateStatus()
{
    const bool found = !m_matches.isEmpty();

    m_ui->findNext->setEnabled(found);
    m_ui->findPrevious->setEnabled(found);
    m_ui->replaceOne->setEnabled(found && !m_view->table.isPreview());
    m_ui->replaceAll->setEnabled(found && !m_view->table.isPreview());

    if (!found) {
        m_ui->searchStatus->setText(m_ui->searchText->text().isEmpty() ? QString()
                                                                       : tr("Niciun rezultat"));
        return;
    }

    const auto &hit   = m_matches.at(m_current);
    const auto cell   = m_view->table.doc.cell(hit.row, hit.column);
    const auto text   = cell.value(hit.parameter ? "parameter" : "text").toString();
    const auto length = m_ui->searchText->text().size();
    const auto before = text.left(hit.offset).right(30).toHtmlEscaped();
    const auto match  = text.mid(hit.offset, length).toHtmlEscaped();
    const auto after  = text.mid(hit.offset + length, 30).toHtmlEscaped();
    const auto position = tr("%1 din %2 · Rând %3, coloană %4")
                              .arg(m_current + 1).arg(m_matches.size()).arg(hit.row).arg(hit.column);
    m_ui->searchStatus->setText(position + " · " + before + "<b><u>" + match + "</u></b>" + after);
}

void ReportSearchBar::showMatch()
{
    updateStatus();
    if (m_matches.isEmpty())
        return;

    const auto &hit = m_matches.at(m_current);
    const auto index = m_view->table.index(hit.row, hit.column);

    m_view->setCurrentIndex(index);
    m_view->scrollTo(index, QAbstractItemView::EnsureVisible);
}

void ReportSearchBar::next()
{
    if (!m_matches.isEmpty()) {
        m_current = (m_current + 1) % m_matches.size();
        showMatch();
    }
}

void ReportSearchBar::previous()
{
    if (!m_matches.isEmpty()) {
        m_current = m_current == 0
                        ? m_matches.size() - 1
                        : m_current - 1;
        showMatch();
    }
}

void ReportSearchBar::replace(bool all)
{
    auto &model = m_view->table;
    if (model.isPreview() || m_matches.isEmpty())
        return;

    const auto replacement = m_ui->replacementText->text();
    const auto length      = m_ui->searchText->text().size();
    const auto current     = m_matches.at(m_current);
    const qsizetype first  = all ? 0 : m_current;

    qsizetype end = all ? m_matches.size() : m_current + 1;
    qsizetype count = 0;
    QRect changed;

    // Parcurgem aparițiile invers pentru a păstra pozițiile din textul original.
    while (end > first) {

        const auto &hit = m_matches.at(end - 1);
        const QString field = hit.parameter ? QStringLiteral("parameter") : QStringLiteral("text");
        const auto original = model.doc.cell(hit.row, hit.column).value(field).toString();
        auto text = original;

        do {
            const auto offset = m_matches.at(--end).offset;
            if (text.mid(offset, length) != replacement) {
                text.replace(offset, length, replacement);
                ++count;
            }
        } while (end > first && m_matches.at(end - 1).row == hit.row &&
                 m_matches.at(end - 1).column == hit.column);
        if (text != original) {
            model.doc.setField(hit.row, hit.column, field, text);
            changed |= QRect(hit.column, hit.row, 1, 1);
        }
    }

    if (changed.isValid()) {
        QScopedValueRollback<bool> guard(m_replacing, true);
        emit model.dataChanged(model.index(changed.top(), changed.left()),
                               model.index(changed.bottom(), changed.right()));
    }

    collect();

    if (all) {
        updateStatus();
        m_ui->searchStatus->setText(tr("Înlocuiri efectuate: %1").arg(count));
        return;
    }

    const auto resume = current.offset + replacement.size();
    for (qsizetype i = 0; i < m_matches.size(); ++i) {
        const auto &hit = m_matches.at(i);
        if (std::tie(hit.row, hit.column, hit.offset) >= std::tie(current.row, current.column, resume)) {
            m_current = i;
            break;
        }
    }

    showMatch();
}
