#include "instancetable.h"
#include "tsv.h"
#include "ui_instancetable.h"
#include <QClipboard>
#include <QHeaderView>
#include <QMimeData>
#include <QStandardItemModel>

bool InstanceTable::edit(QWidget *parent,
                         const QStringList &columns,
                         QList<ReportEngine::Instance> &plan,
                         int &selected,
                         int extraRows)
{
    if (selected < 0 ||
        selected >= plan.size() ||
        columns.isEmpty())
        return false;

    const auto prototype = plan.at(selected);
    const auto area = prototype.area.isEmpty() ? prototype.columnArea : prototype.area;
    const auto sameRegion = [&prototype](const ReportEngine::Instance &item) {
        return item.area == prototype.area && item.columnArea == prototype.columnArea &&
               item.placement == prototype.placement;
    };

    int first = selected, last = selected;
    while (first > 0 && sameRegion(plan.at(first - 1)))
        --first;

    while (last + 1 < plan.size() && sameRegion(plan.at(last + 1)))
        ++last;

    const int maxRows = last - first + 1 + extraRows;
    QDialog dialog(parent);
    Ui::InstanceTable ui;
    ui.setupUi(&dialog);

    dialog.setWindowTitle(
        QCoreApplication::translate("InstanceTable",
                                    "Date pentru regiunea %1")
            .arg(area)
    );

    QStandardItemModel model(last - first + 1, int(columns.size()));
    model.setHorizontalHeaderLabels(columns);

    for (int r = first; r <= last; ++r) {
        const auto &values = plan.at(r).values;
        // Reținem sursa fiecărui rând pentru a păstra și parametrii neafișați.
        model.setHeaderData(r - first, Qt::Vertical, r, Qt::UserRole);
        for (int c = 0; c < columns.size(); ++c)
            if (values.contains(columns.at(c)))
                model.setData(model.index(r - first, c), values.value(columns.at(c)));
    }

    auto grid = ui.grid;
    grid->setModel(&model);
    grid->horizontalHeader()->setMinimumSectionSize(65);
    grid->resizeColumnsToContents();
    grid->horizontalHeader()->setStretchLastSection(true);
    grid->setCurrentIndex(model.index(selected - first, 0));
    grid->setFocus();

    auto sync = [&] {
        ui.removeRow->setEnabled(model.rowCount() > 1);
        ui.addRow->setEnabled(model.rowCount() < maxRows);
        ui.status->setText(
            QCoreApplication::translate("InstanceTable", "Rânduri: %1").arg(model.rowCount()));
    };
    sync();

    QObject scope;
    QObject::connect(ui.addRow, &QPushButton::clicked, &scope, [&] {
        model.insertRow(model.rowCount());
        grid->setCurrentIndex(model.index(model.rowCount() - 1, 0));
        grid->setFocus();
        sync();
    });

    QObject::connect(ui.removeRow, &QPushButton::clicked, &scope, [&] {
        const int r = grid->currentIndex().row();
        if (r < 0 || model.rowCount() <= 1)
            return;
        model.removeRow(r);
        grid->setCurrentIndex(model.index(qMin(r, model.rowCount() - 1), 0));
        sync();
    });

    auto paste = [&]
    {
        const auto *mime = QApplication::clipboard()->mimeData();
        auto target = grid->currentIndex();
        const auto ranges = grid->selectionModel()->selection();
        if (ranges.size() == 1)
            target = ranges.first().topLeft();

        QList<QStringList> rows;
        if (!target.isValid() ||
            ranges.size() > 1 ||
            !mime ||
            !mime->hasText() ||
            !Tsv::parse(mime->text(), maxRows - target.row(), model.columnCount() - target.column(),
                        rows))
        {
            ui.status->setText(QCoreApplication::translate(
                "InstanceTable", "Lipire anulată. Verificați selecția, numărul de coloane și "
                                 "forma dreptunghiulară a datelor.")
            );
            return;
        }

        int extra = target.row() + int(rows.size()) - model.rowCount();
        if (extra > 0)
            model.insertRows(model.rowCount(), extra);

        for (int r = 0; r < rows.size(); ++r)
            for (int c = 0; c < rows.at(r).size(); ++c)
                model.setData(model.index(target.row() + r, target.column() + c), rows.at(r).at(c));
        sync();
        grid->setFocus();
    };

    auto shortcut = grid->addAction(QCoreApplication::translate("InstanceTable", "Lipește"),
                                    QKeySequence::Paste, &scope, paste);

    shortcut->setShortcutContext(Qt::WidgetShortcut);
    grid->setContextMenuPolicy(Qt::ActionsContextMenu);
    QObject::connect(ui.paste, &QPushButton::clicked, &scope, paste);
    QObject::connect(ui.cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(ui.apply, &QPushButton::clicked, &dialog, [&] {
        grid->setFocus();
        dialog.accept();
    });

    if (dialog.exec() != QDialog::Accepted)
        return false;

    QList<ReportEngine::Instance> result = plan.mid(0, first);
    for (int r = 0; r < model.rowCount(); ++r) {
        auto source = model.headerData(r, Qt::Vertical, Qt::UserRole);
        ReportEngine::Parameters values;
        if (source.isValid())
            values = plan.at(source.toInt()).values;

        for (int c = 0; c < model.columnCount(); ++c) {
            auto value = model.index(r, c).data(Qt::EditRole);
            if (value.isValid())
                values.insert(columns.at(c), value);
        }
        result.append({prototype.area, values, prototype.columnArea, prototype.placement});
    }
    result.append(plan.mid(last + 1));
    plan = std::move(result);
    selected = first + qMax(0, grid->currentIndex().row());

    return true;
}
