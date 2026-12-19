#include "parameterinput.h"
#include "reportnumberformat.h"
#include "reportpagination.h"
#include "reportpreviewwidget.h"
#include "instancetable.h"
#include "jsondesigner.h"
#include "ui_generationdialog.h"
#include "ui_jsondesigner.h"
#include <QFileDialog>
#include <QMessageBox>
#include <algorithm>

void JSONDesigner::generateReport() {
    m_ui->view->setFocus();
    const auto &source = m_ui->view->table.doc;
    auto areas = source.areas();
    std::stable_sort(areas.begin(), areas.end(),
                     [](const auto &a, const auto &b) { return a.firstRow < b.firstRow; });
    QDialog dialog(this);
    Ui::GenerationDialog ui;
    ui.setupUi(&dialog);
    ui.splitter->setStretchFactor(1, 1);
    ui.result->setEditTriggers(QAbstractItemView::NoEditTriggers);
    QList<ReportEngine::Instance> initial;
    const ReportEngine engine(source);
    const auto columns = source.areas(Qt::Horizontal);
    for (const auto &area : std::as_const(areas)) {
        ui.available->addItem(area.name, area.name);
        initial.append({area.name, m_sampleValues});
    }
    ui.available->addItem(tr("Toate rândurile"));
    ui.availableColumns->addItem(tr("Toate coloanele"));
    for (const auto &column : columns)
        ui.availableColumns->addItem(column.name, column.name);
    if (areas.isEmpty() && !columns.isEmpty())
        ui.availableColumns->setCurrentIndex(1);
    auto plan = m_generation ? m_generation->plan : initial;
    QList<QRect> placements;
    const auto updateInsert = [&ui] {
        const bool valid = ui.available->currentData().isValid() ||
                           ui.availableColumns->currentData().isValid();
        ui.insertArea->setEnabled(valid);
        ui.appendRight->setEnabled(valid && ui.instances->currentRow() >= 0);
    };
    connect(ui.available, &QComboBox::currentIndexChanged, &dialog, updateInsert);
    connect(ui.availableColumns, &QComboBox::currentIndexChanged, &dialog, updateInsert);
    auto render = [&source, &plan, &ui, &placements, this] {
        ReportDocument output;
        QString warning;
        const auto error = ReportEngine::generate(source, plan, output, &placements, &warning);
        ui.saveResult->setEnabled(error.isEmpty());
        ui.printReport->setEnabled(error.isEmpty());
        ui.exportPdf->setEnabled(error.isEmpty());
        ui.exportXlsx->setEnabled(error.isEmpty());
        ui.previewResultPages->setEnabled(error.isEmpty());
        ui.viewResult->setEnabled(error.isEmpty());
        ui.calculatePages->setEnabled(error.isEmpty());
        ui.result->setVisible(error.isEmpty());
        if (!error.isEmpty()) {
            ui.message->setText(error);
            return;
        }
        const auto summary = tr("%1 regiuni, %2 rânduri. Valorile lipsă rămân marcaje în textul rezultat.")
                                 .arg(plan.size()).arg(output.rows);
        ui.message->setText(warning.isEmpty() ? summary : warning);
        ui.result->display(std::move(output));
        ui.result->copyDisplaySettings(*m_ui->view);
        ui.result->table.setPreview({});
    };
    auto scrollToInstance = [&ui, &placements] {
        const int index = ui.instances->currentRow();
        if (!ui.saveResult->isEnabled() || index < 0 || index >= placements.size())
            return;
        const auto rect = placements.at(index);
        ui.result->scrollTo(ui.result->table.index(rect.top(), rect.left()),
                            QAbstractItemView::PositionAtCenter);
    };
    auto updateValue = [&ui, &plan, &source, &engine, &placements] {
        const int selected = ui.instances->currentRow();
        if (!ui.saveResult->isEnabled() || selected < 0 || selected >= placements.size())
            return;
        ui.message->clear();
        const auto &instance = plan.at(selected);
        const auto bounds = engine.bounds(instance);
        const auto offset = placements.at(selected).topLeft() - bounds.topLeft();
        auto &model = ui.result->table;
        const auto locale = ReportNumberFormat::documentLocale(source.root);
        for (const auto &value : source.cells) {
            const ReportCell cell{value.toObject()};
            if (!bounds.contains(cell.bounds()) ||
                !ReportEngine::parameterNames(cell).contains(ui.parameterName->currentText()))
                continue;
            const auto pos = cell.bounds().topLeft() + offset;
            const auto index = model.index(pos.y(), pos.x());
            QString warning;
            const auto text = ReportEngine::evaluate(cell, instance.values, locale, &warning);
            if (!warning.isEmpty() && ui.message->text().isEmpty())
                ui.message->setText(warning);
            model.doc.setField(index.row(), index.column(), "text", text);
            emit model.dataChanged(index, index,
                                   {Qt::DisplayRole, Qt::EditRole, Qt::ToolTipRole, Qt::UserRole});
        }
    };
    ParameterInput input(ui.parameterType, ui.parameterValue, ui.inputWarning,
                         ReportNumberFormat::documentLocale(source.root));
    auto syncValue = [&ui, &plan, &input] {
        const int index = ui.instances->currentRow();
        const bool valid = index >= 0 && ui.parameterName->currentIndex() >= 0;
        const auto key = ui.parameterName->currentText();
        input.display(valid ? plan.at(index).parameter(key) : QVariant(), valid);
        ui.resetValue->setEnabled(valid && plan.at(index).values.contains(key));
    };
    auto select = [&ui, &plan, &engine, &updateInsert, &syncValue, &scrollToInstance](int index) {
        updateInsert();
        ui.up->setEnabled(index > 0);
        ui.down->setEnabled(index >= 0 && index + 1 < plan.size());
        ui.duplicate->setEnabled(index >= 0);
        ui.remove->setEnabled(index >= 0);
        const QSignalBlocker block(ui.parameterName);
        ui.parameterName->clear();
        if (index >= 0)
            ui.parameterName->addItems(engine.parameterNames(plan.at(index)));
        ui.editRows->setEnabled(ui.parameterName->count() > 0);
        syncValue();
        scrollToInstance();
    };
    auto refresh = [&](int index) {
        const QSignalBlocker block(ui.instances);
        ui.instances->clear();
        for (const auto &instance : std::as_const(plan)) {
            auto label = instance.area;
            if (!instance.columnArea.isEmpty()) {
                if (!label.isEmpty())
                    label += QStringLiteral(" × ");
                label += instance.columnArea;
            }
            const auto arrow = instance.placement == ReportEngine::Placement::Right
                                   ? QStringLiteral("→") : QStringLiteral("↓");
            ui.instances->addItem(QStringLiteral("%1. %2 %3")
                                      .arg(ui.instances->count() + 1).arg(arrow, label));
        }
        ui.instances->setCurrentRow(index);
        render();
        select(index);
    };
    QObject scope;
    connect(ui.instances, &QListWidget::currentRowChanged, &scope, select);
    connect(ui.parameterName, &QComboBox::currentIndexChanged, &scope, syncValue);
    connect(&input, &ParameterInput::valueChanged, &scope, [&ui, &plan, &updateValue](const QVariant &value) {
        plan[ui.instances->currentRow()].setParameter(ui.parameterName->currentText(), value);
        ui.resetValue->setEnabled(true);
        updateValue();
    });
    connect(ui.resetValue, &QPushButton::clicked, &scope, [&] {
        plan[ui.instances->currentRow()].values.remove(ui.parameterName->currentText());
        syncValue();
        updateValue();
    });
    const auto insert = [this, &ui, &plan, &refresh](ReportEngine::Placement placement) {
        const int pos = ui.instances->currentRow() + 1;
        plan.insert(pos, ReportEngine::Instance{ui.available->currentData().toString(), m_sampleValues,
                                                ui.availableColumns->currentData().toString(), placement});
        refresh(pos);
    };
    connect(ui.insertArea, &QPushButton::clicked, &scope,
            [insert] { insert(ReportEngine::Placement::Below); });
    connect(ui.appendRight, &QPushButton::clicked, &scope,
            [insert] { insert(ReportEngine::Placement::Right); });
    connect(ui.editRows, &QPushButton::clicked, &scope, [&ui, &plan, &engine, &dialog, &refresh] {
        int selected = ui.instances->currentRow();
        const auto &instance = plan.at(selected);
        const auto rect = engine.bounds(instance);
        const bool right = instance.placement == ReportEngine::Placement::Right;
        const int remaining = right ? ReportDocument::kMaxColumns - ui.result->table.columnCount()
                                    : ReportDocument::kMaxRows - ui.result->table.rowCount();
        const int extent = right ? rect.width() : rect.height();
        if (extent > 0 && InstanceTable::edit(&dialog, engine.parameterNames(instance), plan,
                                               selected, qMax(0, remaining) / extent))
            refresh(selected);
    });
    connect(ui.duplicate, &QPushButton::clicked, &scope, [&] {
        const int pos = ui.instances->currentRow();
        const auto copy = plan.at(pos);
        plan.insert(pos + 1, copy);
        refresh(pos + 1);
    });
    connect(ui.remove, &QPushButton::clicked, &scope, [&] {
        const int pos = ui.instances->currentRow();
        plan.removeAt(pos);
        refresh(qMin(pos, int(plan.size()) - 1));
    });
    auto move = [&](int delta) {
        int pos = ui.instances->currentRow();
        plan.move(pos, pos + delta);
        refresh(pos + delta);
    };
    connect(ui.up, &QPushButton::clicked, &scope, [&] { move(-1); });
    connect(ui.down, &QPushButton::clicked, &scope, [&] { move(1); });
    connect(ui.calculatePages, &QPushButton::clicked, &scope, [this, &ui] {
        const auto &doc = ui.result->table.doc;
        const ReportRenderer renderer(doc, {}, ui.result->imagePreviews(), ui.result->baseFont());
        const ReportPagination pagination(doc, renderer, m_sampleValues);
        ui.message->setText(pagination.error().isEmpty()
            ? tr("Pagini: %1. Scara efectivă: %2%.").arg(pagination.pageCount())
                  .arg(ui.message->locale().toString(pagination.scale() * 100, 'f', 2))
            : pagination.error());
    });
    ui.printReport->setIcon(m_ui->printReport->icon());
    ui.printReport->setShortcut(QKeySequence::Print);
    connect(ui.printReport, &QPushButton::clicked, &scope, [this, &dialog, result = ui.result] {
        ReportPreviewWidget::printDocument(&dialog, *result, m_sampleValues);
    });
    ui.exportPdf->setIcon(m_ui->exportPdf->icon());
    connect(ui.exportPdf, &QPushButton::clicked, &scope, [this, &dialog, result = ui.result] {
        ReportPreviewWidget::exportPdf(&dialog, *result, m_sampleValues);
    });
    connect(ui.exportXlsx, &QPushButton::clicked, &scope, [&dialog, result = ui.result] {
        ReportPreviewWidget::exportXlsx(&dialog, *result);
    });
    ui.previewResultPages->setIcon(m_ui->previewPages->icon());
    ui.previewResultPages->setShortcut(m_ui->previewPages->shortcut());
    connect(ui.previewResultPages, &QPushButton::clicked, &scope, [this, &dialog, result = ui.result] {
        ReportPreviewWidget::showPages(&dialog, *result, m_sampleValues);
    });
    ui.viewResult->setIcon(m_ui->viewDocument->icon());
    ui.viewResult->setShortcut(m_ui->viewDocument->shortcut());
    connect(ui.viewResult, &QPushButton::clicked, &scope, [&dialog, result = ui.result] {
        ReportPreviewWidget::showDocument(&dialog, *result);
    });
    connect(ui.saveResult, &QPushButton::clicked, &scope, [&] {
        auto file = QFileDialog::getSaveFileName(&dialog, tr("Salvează documentul generat"),
                                                 "rezultat.json", tr("JSON (*.json)"));
        if (file.isEmpty())
            return;
        if (!m_path.isEmpty() && QFileInfo(file) == QFileInfo(m_path)) {
            QMessageBox::warning(&dialog, tr("Machetă protejată"),
                                 tr("Alegeți un fișier diferit de macheta originală."));
            return;
        }
        auto error = ReportSerializer::save(file, ui.result->table.doc);
        if (!error.isEmpty())
            QMessageBox::warning(&dialog, tr("Eroare la salvare"), error);
        else
            ui.message->setText(tr("Document salvat în %1").arg(file));
    });
    connect(ui.closeDialog, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(ui.resetPlan, &QPushButton::clicked, &scope, [&] {
        if (QMessageBox::question(
                &dialog, tr("Reinițializare"),
                tr("Înlocuiți regiunile și valorile introduse aici cu cele din machetă și din F5?"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        plan = initial;
        refresh(plan.isEmpty() ? -1 : 0);
    });
    refresh(m_generation ? m_generation->selected : (plan.isEmpty() ? -1 : 0));
    if (m_generation)
        ui.parameterName->setCurrentText(m_generation->parameter);
    dialog.exec();
    m_generation = GenerationState{std::move(plan), ui.instances->currentRow(),
                                   ui.parameterName->currentText()};
}
