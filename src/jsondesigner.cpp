#include "parameterinput.h"
#include "reportnumberformat.h"
#include "reportpreviewwidget.h"
#include "jsondesigner.h"
#include "cellformatdialog.h"
#include "reportsearchbar.h"
#include "reportvalidator.h"
#include "reportunits.h"
#include "reportruler.h"
#include "ui_areaeditor.h"
#include "ui_imageeditor.h"
#include "ui_jsondesigner.h"
#include "ui_parameterpreview.h"
#include "ui_newreport.h"
#include "ui_reportvalidation.h"
#include <QActionGroup>
#include <QCloseEvent>
#include <QColorDialog>
#include <QPainter>
#include <QFile>
#include <QFileDialog>
#include <QHeaderView>
#include <QImageReader>
#include <QMessageBox>
#include <QMouseEvent>
#include <QShortcut>
#include <QScrollBar>
#include <QStyle>
#include <QToolButton>
#include <algorithm>

JSONDesigner::~JSONDesigner()
{
    // La distrugerea ferestrei, pierderea focusului poate emite editingFinished.
    m_ui->parameter->disconnect(this);
    m_ui->view->history.disconnect(this);
    m_ui->view->horizontalHeader()->disconnect(this);
    m_ui->view->verticalHeader()->disconnect(this);
    m_ui->view->viewport()->removeEventFilter(this);
    m_ui->view->removeEventFilter(this);
    m_ui->workspace->removeEventFilter(this);
    m_ui->cellText->removeEventFilter(this);
}

void JSONDesigner::setupEditing()
{

    auto menu = m_ui->editMenu;
    auto &history = m_ui->view->history;

    auto undo = new QAction(tr("Anulează"), this);
    auto redo = new QAction(tr("Refă"), this);

    undo->setEnabled(history.canUndo());
    redo->setEnabled(history.canRedo());

    connect(undo, &QAction::triggered, &history, &QUndoStack::undo);
    connect(redo, &QAction::triggered, &history, &QUndoStack::redo);
    connect(&history, &QUndoStack::canUndoChanged, undo, &QAction::setEnabled);
    connect(&history, &QUndoStack::canRedoChanged, redo, &QAction::setEnabled);

    undo->setShortcut(QKeySequence::Undo);
    redo->setShortcuts(QKeySequence::Redo);
    menu->addAction(undo);
    menu->addAction(redo);

    auto clipboardAction = [this, menu](const QString &label, QKeySequence::StandardKey shortcut,
                                        auto operation) {
        auto action = menu->addAction(label, this, [this, operation] {
            const auto error = (m_ui->view->*operation)();
            if (!error.isEmpty())
                statusBar()->showMessage(error, 6000);
        });
        action->setShortcuts(shortcut);
        action->setShortcutContext(Qt::WidgetShortcut);
        m_ui->view->addAction(action);
    };

    clipboardAction(tr("Decupează"), QKeySequence::Cut, &ReportTableView::cutSelection);
    clipboardAction(tr("Copiază"), QKeySequence::Copy, &ReportTableView::copySelection);
    clipboardAction(tr("Lipește"), QKeySequence::Paste, &ReportTableView::pasteSelection);
    auto *special = m_ui->pasteSpecialMenu;
    menu->addMenu(special);
    m_ui->view->addAction(special->menuAction());
    using Mode = ReportTableView::PasteMode;
    const auto addPaste = [this, special](const QString &label, Mode mode) {
        special->addAction(label, this, [this, mode] {
            const auto error = m_ui->view->pasteSpecial(mode);
            if (!error.isEmpty())
                statusBar()->showMessage(error, 6000);
        });
    };
    addPaste(tr("Totul"), Mode::All);
    addPaste(tr("Numai conținutul"), Mode::Content);
    addPaste(tr("Numai formatarea"), Mode::Formatting);
    auto *shortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V), m_ui->view);
    shortcut->setContext(Qt::WidgetShortcut);
    connect(shortcut, &QShortcut::activated, this, [this, special] {
        auto *view = m_ui->view;
        special->popup(view->viewport()->mapToGlobal(view->visualRect(view->currentIndex()).bottomLeft()));
    });
    m_ui->view->setContextMenuPolicy(Qt::ActionsContextMenu);
    menu->addSeparator();

    auto *search = new ReportSearchBar(m_ui->view, m_ui->centralwidget);
    m_ui->layout->insertWidget(0, search);
    menu->addAction(tr("Caută…"), QKeySequence::Find, this, [this, search] {
        m_ui->formatPainter->setChecked(false);
        search->openSearch(false);
    });
    menu->addAction(tr("Înlocuiește…"), QKeySequence(Qt::CTRL | Qt::Key_H), this, [this, search] {
        m_ui->formatPainter->setChecked(false);
        search->openSearch(true);
    });
    menu->addSeparator();

    auto merge = menu->addAction(tr("Unește celulele"), this, [this] {
        auto error = m_ui->view->mergeSelection();
        if (!error.isEmpty())
            statusBar()->showMessage(error, 6000);
    });

    auto split = menu->addAction(tr("Separă celula"), m_ui->view, &ReportTableView::splitCell);
    menu->addSeparator();
    menu->addAction(tr("Inserează un rând deasupra"), this,
                    [this] { m_ui->view->changeSection(Qt::Vertical, true); });
    menu->addAction(tr("Inserează o coloană la stânga"), this,
                    [this] { m_ui->view->changeSection(Qt::Horizontal, true); });
    menu->addAction(tr("Șterge rândul curent"), this,
                    [this] { m_ui->view->changeSection(Qt::Vertical, false); });
    menu->addAction(tr("Șterge coloana curentă"), this,
                    [this] { m_ui->view->changeSection(Qt::Horizontal, false); });
    auto bar = addToolBar(tr("Editare"));

    bar->setMovable(false);
    undo->setObjectName("undo");
    redo->setObjectName("redo");
    merge->setObjectName("merge_cells");
    split->setObjectName("split_cells");

    bar->addActions({undo, redo});
    bar->addSeparator();
    bar->addActions({merge, split});

    connect(&m_ui->view->history, &QUndoStack::cleanChanged, this,
            [this](bool clean) { setWindowModified(!clean); });

    const auto updateWarnings = [this] {
        const auto warnings = m_ui->view->table.doc.warnings();
        m_ui->warning->setText(warnings.join(QLatin1Char('\n')));
        m_ui->warning->setVisible(!warnings.isEmpty());
    };
    connect(&history, &QUndoStack::indexChanged, this, updateWarnings);
    connect(&m_ui->view->table, &QAbstractItemModel::modelReset, this, [this, updateWarnings] {
        setReportActive(m_ui->view->table.rowCount() > 0);
        refreshAreas();
        refreshImages();
        updateWarnings();
        refreshFonts();
    });
}

void JSONDesigner::refreshFonts()
{

    const auto &doc = m_ui->view->table.doc;
    const QSignalBlocker blocker(m_ui->fonts);

    m_ui->fonts->clear();
    m_ui->fonts->addItem(tr("Font (−1)"), -1);
    auto fonts = doc.root["fonts"].toArray();

    for (int i = 0; i < fonts.size(); ++i) {
        auto f = fonts.at(i).toObject();
        m_ui->fonts->addItem(
            QString("#%1 · %2 · %3")
                .arg(i)
                .arg(f["family"].toString())
                .arg(f["size"].toDouble()),
            i);
        QFont sample(f["family"].toString());
        sample.setBold(f["bold"].toBool());
        sample.setItalic(f["italic"].toBool());
        sample.setUnderline(f["underline"].toBool());
        m_ui->fonts->setItemData(i + 1, sample, Qt::FontRole);
    }

}

void JSONDesigner::setupFormatting()
{

    auto *fontBar = addToolBar(tr("Font"));
    fontBar->setMovable(false);

    auto *painter = m_ui->formatPainter;
    fontBar->addActions({painter, m_ui->clearFormatting});
    fontBar->addSeparator();

    m_ui->formatCells->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_1));
    m_ui->formatCells->setShortcutContext(Qt::WidgetShortcut);
    m_ui->editMenu->addAction(m_ui->formatCells);
    m_ui->view->addAction(m_ui->formatCells);
    m_ui->editMenu->addAction(painter);
    m_ui->clearContents->setShortcut(QKeySequence(Qt::Key_Delete));
    m_ui->clearContents->setShortcutContext(Qt::WidgetShortcut);
    using Mode = ReportTableView::PasteMode;
    const auto addClear = [this, painter](QAction *action, Mode mode) {
        m_ui->editMenu->addAction(action);
        m_ui->view->addAction(action);
        connect(action, &QAction::triggered, this, [this, painter, mode] {
            painter->setChecked(false);
            m_ui->view->clearCells(mode);
        });
    };
    addClear(m_ui->clearContents, Mode::Content);
    addClear(m_ui->clearFormatting, Mode::Formatting);
    addClear(m_ui->clearAll, Mode::All);

    m_painterButton = fontBar->widgetForAction(painter);
    m_painterButton->installEventFilter(this);
    m_ui->view->viewport()->installEventFilter(this);
    m_ui->view->installEventFilter(this);
    connect(painter, &QAction::toggled, this, &JSONDesigner::setFormatPainter);

    auto *escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escape->setEnabled(false);
    connect(painter, &QAction::toggled, escape, &QShortcut::setEnabled);
    connect(escape, &QShortcut::activated, this, [painter] { painter->setChecked(false); });
    connect(&m_ui->view->table, &QAbstractItemModel::modelAboutToBeReset, this,
            [painter] { painter->setChecked(false); });
    connect(m_ui->fonts, &QComboBox::activated, this, [this](int index) {
        m_ui->view->formatSelection("font", m_ui->fonts->itemData(index).toInt());
    });

    fontBar->addWidget(m_ui->fontControls);
    m_ui->fontControls->setEnabled(false);
    connect(m_ui->fontFamily, &QComboBox::textActivated, this, [this](const QString &family) {
        if (!m_ui->view->setFontFamily(family))
            syncProperties();
    });
    connect(m_ui->fontSize, &QDoubleSpinBox::valueChanged, this, [this](double points) {
        if (!m_ui->view->setFontSize(points))
            syncProperties();
    });
    const auto stepFont = [this](int step) {
        if (!m_ui->view->adjustFontSize(step))
            statusBar()->showMessage(tr("Dimensiunea fontului trebuie să fie pozitivă."), 5000);
    };
    connect(m_ui->decreaseFont, &QToolButton::clicked, this, [stepFont] { stepFont(-1); });
    connect(m_ui->increaseFont, &QToolButton::clicked, this, [stepFont] { stepFont(1); });

    auto fontStyle = [this, fontBar](QString property, QString label,
                                 QKeySequence::StandardKey shortcut) {
        auto action = fontBar->addAction(label);
        action->setObjectName("font_" + property);
        action->setCheckable(true);
        action->setShortcuts(shortcut);
        m_fontButtons.insert(property, qobject_cast<QToolButton *>(fontBar->widgetForAction(action)));
        connect(action, &QAction::triggered, this, [this, property](bool enabled) {
            if (!m_ui->view->setFontStyle(property, enabled)) {
                syncSelectionFormat();
                statusBar()->showMessage(
                    tr("Alegeți mai întâi un font pentru toate celulele selectate."), 6000);
                m_ui->properties->show();
                m_ui->fonts->setFocus();
            }
        });
    };

    fontStyle("bold", tr("Aldin"), QKeySequence::Bold);
    fontStyle("italic", tr("Cursiv"), QKeySequence::Italic);
    fontStyle("underline", tr("Subliniat"), QKeySequence::Underline);

    connect(m_ui->view->selectionModel(), &QItemSelectionModel::selectionChanged, this,
            &JSONDesigner::syncSelectionFormat);

    addToolBarBreak();
    auto *bar = addToolBar(tr("Formatare"));
    bar->setMovable(false);
    auto alignment = [this, bar](QString key, QStringList labels, QStringList values) {
        auto group = new QActionGroup(bar);
        for (int i = 0; i < labels.size(); ++i) {
            auto action = bar->addAction(labels.at(i));
            action->setObjectName(
                (key == "hAlign" ? "align_" : "align_vertical_") +
                (key == "vAlign" && i == 1 ? QStringLiteral("middle") : values.at(i)));
            action->setCheckable(true);
            m_alignmentButtons.insert(key + values.at(i),
                                      qobject_cast<QToolButton *>(bar->widgetForAction(action)));
            group->addAction(action);
            connect(action, &QAction::triggered, this,
                    [this, key, value = values.at(i)] { m_ui->view->formatSelection(key, value); });
        }
        bar->addSeparator();
    };

    alignment("hAlign",
              {tr("Stânga"), tr("Centru"), tr("Dreapta")},
              {"left", "center", "right"});
    alignment("vAlign",
              {tr("Sus"), tr("Mijloc"), tr("Jos")},
              {"top", "center", "bottom"});

    bar->addWidget(m_ui->zoomControls);
    bar->addSeparator();
    auto wrap = bar->addAction(tr("Text pe mai multe rânduri"));
    wrap->setObjectName("wrapAction");
    wrap->setCheckable(true);
    connect(wrap, &QAction::triggered, this,
            [this](bool checked) { m_ui->view->formatSelection("wrap", checked); });

    auto syncWrap = [this, wrap] {
        wrap->setChecked(
            m_ui->view->currentIndex().data(Qt::UserRole).toJsonObject().value("wrap").toBool());
    };

    connect(m_ui->view->selectionModel(), &QItemSelectionModel::currentChanged, wrap, syncWrap);
    connect(&m_ui->view->table, &QAbstractItemModel::dataChanged, wrap, syncWrap);

    bar->addSeparator();
    auto borders = new QComboBox;
    borders->setObjectName("borderCodes");
    connect(m_ui->formatCells, &QAction::triggered, this, [this, borders] {
        m_ui->formatPainter->setChecked(false);
        openCellFormat(borders);
    });
    borders->setIconSize(QSize(24, 24));
    borders->setAccessibleName(tr("Stil de bordură"));
    auto addStyle = [borders](ReportBorder style, const QString &name, const QString &icon) {
        borders->addItem(name, static_cast<int>(style));
        borders->setItemData(borders->count() - 1, icon, Qt::UserRole + 2);
    };

    addStyle(ReportBorder::None,   tr("Fără borduri"), "none");
    addStyle(ReportBorder::Thin,   tr("Linie subțire"), "thin");
    addStyle(ReportBorder::Dotted, tr("Linie punctată"), "dotted");
    addStyle(ReportBorder::Medium, tr("Linie medie"), "medium");
    addStyle(ReportBorder::Thick,  tr("Linie groasă"), "thick");
    addStyle(ReportBorder::Double, tr("Linie dublă"), "double");
    addStyle(ReportBorder::Dashed, tr("Linie întreruptă"), "dashed");
    bar->addWidget(borders);
    borders->setCurrentIndex(borders->findData(static_cast<int>(ReportBorder::Thin)));

    using Target = ReportTableView::BorderTarget;
    auto menu = m_ui->borderMenu;
    m_ui->editMenu->addSeparator();
    m_ui->editMenu->addMenu(menu);

    auto addBorder = [this, bar, borders, menu](Target target, const QString &name,
                                                const QString &label) {
        auto action = menu->addAction(label);
        if (target != Target::InsideHorizontal && target != Target::InsideVertical &&
            target != Target::Clear)
            bar->addAction(action);
        action->setObjectName(name);
        connect(action, &QAction::triggered, this, [this, borders, target] {
            auto style = static_cast<ReportBorder>(borders->currentData().toInt());
            auto error = m_ui->view->applyBorder(target, style);
            if (!error.isEmpty())
                statusBar()->showMessage(error, 6000);
        });
        return action;
    };

    const auto sideButton = [this, bar, &addBorder](Target target, const QString &side,
                                                     const QString &label) {
        auto *action = addBorder(target, QStringLiteral("border_") + side, label);
        m_borderButtons.insert(side, qobject_cast<QToolButton *>(bar->widgetForAction(action)));
    };
    sideButton(Target::Left, "left", tr("Bordură stânga"));
    sideButton(Target::Right, "right", tr("Bordură dreapta"));
    sideButton(Target::Top, "top", tr("Bordură sus"));
    sideButton(Target::Bottom, "bottom", tr("Bordură jos"));
    addBorder(Target::Outline, "border_outline", tr("Contur exterior"));
    auto all = addBorder(Target::All, "border_all", tr("Toate bordurile"));
    menu->addSeparator();
    auto horizontal = addBorder(Target::InsideHorizontal, "border_horizontal",
                                tr("Borduri interioare orizontale"));
    auto vertical = addBorder(Target::InsideVertical,
                              "border_vertical",
                              tr("Borduri interioare verticale"));
    auto clear = addBorder(Target::Clear,
                           "border_none",
                           tr("Elimină toate bordurile"));
    auto button = qobject_cast<QToolButton *>(bar->widgetForAction(all));
    auto extra = new QMenu(button);
    extra->addActions({horizontal, vertical});
    extra->addSeparator();
    extra->addAction(clear);
    button->setMenu(extra);
    button->setPopupMode(QToolButton::MenuButtonPopup);
    m_ui->view->addAction(menu->menuAction());
}

QString JSONDesigner::version()
{
    return QStringLiteral(JSONDESIGNER_VERSION);
}

void JSONDesigner::showAbout()
{
    QMessageBox::about(this, tr("Despre JSONDesigner"),
                       tr("Versiunea %1").arg(version()) + QStringLiteral("\n\n")
                           + tr("Editor pentru crearea, editarea și tipărirea documentelor tabelare în format JSON."));
}

void JSONDesigner::title()
{
    const auto designerTitle = QStringLiteral("JSONDesigner %1").arg(version());
    if (!m_ui->view->table.rowCount()) {
        setWindowTitle(designerTitle);
        return;
    }
    const auto name = m_hostSave ? m_hostName
                      : m_example ? tr("Exemplu de factură")
                                : m_path.isEmpty() ? tr("Raport nou") : QFileInfo(m_path).fileName();
    setWindowTitle(QStringLiteral("%1[*] — %2").arg(name, designerTitle));
}

void JSONDesigner::newReport()
{
    m_ui->view->setFocus();
    QDialog dialog(this);
    Ui::NewReport form;
    form.setupUi(&dialog);
    form.rowCount->setRange(1, ReportDocument::kMaxRows);
    form.columnCount->setRange(1, ReportDocument::kMaxColumns);
    form.rowCount->setValue(30);
    form.columnCount->setValue(10);
    form.columnWidth->setRange(ReportUnits::kPrecision, ReportUnits::kMaxSize);
    form.columnWidth->setValue(ReportUnits::kColumnWidth);
    form.rowHeight->setRange(0, ReportUnits::kMaxSize);
    form.rowHeight->setSpecialValueText(tr("Automat"));
    form.rowHeight->setValue(ReportUnits::kRowHeight);
    form.buttons->button(QDialogButtonBox::Ok)->setText(tr("Creează"));
    form.buttons->button(QDialogButtonBox::Cancel)->setText(tr("Renunță"));
    connect(form.buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(form.buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || !confirm())
        return;

    showDocument(ReportDocument::create(form.rowCount->value(), form.columnCount->value(),
                                        form.rowHeight->value(), form.columnWidth->value()), {});
    m_ui->view->history.resetClean();
}

void JSONDesigner::removeReport()
{
    m_ui->view->setFocus();
    if (!m_ui->view->table.rowCount())
        return;

    QMessageBox question(QMessageBox::Warning, tr("Elimină raportul"),
                         m_path.isEmpty() ? tr("Eliminați raportul din editor?")
                                          : tr("Ștergeți definitiv fișierul de pe disc?"),
                         QMessageBox::Cancel, this);
    question.setTextFormat(Qt::PlainText);
    QStringList details;
    if (!m_path.isEmpty())
        details.append(m_path);
    if (isWindowModified())
        details.append(tr("Modificările nesalvate se vor pierde."));
    question.setInformativeText(details.join(QLatin1Char('\n')));
    auto *remove = question.addButton(m_path.isEmpty() ? tr("Elimină") : tr("Șterge definitiv"),
                                      QMessageBox::DestructiveRole);
    question.button(QMessageBox::Cancel)->setText(tr("Renunță"));
    question.setDefaultButton(QMessageBox::Cancel);
    question.exec();
    if (question.clickedButton() != remove)
        return;

    if (!m_path.isEmpty()) {
        QFile file(m_path);
        if (!file.remove()) {
            QMessageBox::warning(this, tr("Eroare la ștergere"), file.errorString());
            return;
        }
    }
    showDocument({}, {});
    statusBar()->showMessage(tr("Raport eliminat."), 4000);
}

void JSONDesigner::setReportActive(bool active)
{
    for (auto *action : {m_ui->saveFile, m_ui->saveAs, m_ui->pageSettings, m_ui->removeReport,
                         m_ui->previewParameters, m_ui->generateReport, m_ui->viewDocument,
                         m_ui->previewPages, m_ui->validateReport, m_ui->exportPdf, m_ui->exportXlsx,
                         m_ui->printReport, m_ui->fitReport})
        action->setEnabled(active);
    m_ui->editMenu->setEnabled(active);
    m_ui->areaTools->setEnabled(active);
    m_ui->imageTools->setEnabled(active);
    m_ui->view->setVisible(active);
    const auto bars = findChildren<QToolBar *>();
    for (auto *bar : bars)
        if (bar != m_ui->fileBar)
            bar->setEnabled(active);
    if (!active) {
        m_ui->cellText->clear();
        m_ui->parameter->clear();
        m_ui->position->clear();
        m_ui->contentType->clear();
        syncProperties();
    }
}

bool JSONDesigner::save(bool choose)
{
    if (m_hostSave) {
        QByteArray json;
        if (const auto error = ReportSerializer::toJson(m_ui->view->table.doc, json);
            !error.isEmpty()) {
            QMessageBox::warning(this, tr("Eroare la salvare"), error);
            return false;
        }
        if (!m_hostSave(json))
            return false;

        m_ui->view->history.setClean();
        setWindowModified(false);
        statusBar()->showMessage(tr("Salvat în ") + m_hostName, 4000);
        return true;
    }

    auto file = m_path;
    if (choose || file.isEmpty())
        file = QFileDialog::getSaveFileName(this, tr("Salvare machetă"), file, tr("JSON (*.json)"));

    if (file.isEmpty())
        return false;

    auto error = ReportSerializer::save(file, m_ui->view->table.doc);
    if (!error.isEmpty()) {
        QMessageBox::warning(this, tr("Eroare la salvare"), error);
        return false;
    }

    m_ui->view->history.setClean();
    m_path = QFileInfo(file).absoluteFilePath();
    m_example = false;
    title();
    setWindowModified(false);
    statusBar()->showMessage(tr("Salvat în ") + file, 4000);

    return true;
}

bool JSONDesigner::confirm()
{
    if (!isWindowModified())
        return true;

    auto answer = QMessageBox::question(this,
                                        tr("Modificări nesalvate"), tr("Salvați modificările?"),
                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);

    return answer == QMessageBox::Discard || (answer == QMessageBox::Save && save(false));
}

void JSONDesigner::closeEvent(QCloseEvent *e)
{
    m_ui->view->setFocus();
    if (!confirm())
        e->ignore();
    else
        e->accept();
}

JSONDesigner::JSONDesigner(QWidget *parent)
    : QMainWindow(parent), m_ui(std::make_unique<Ui::JSONDesigner>())
{
    m_ui->setupUi(this);
    m_ui->workspace->setBackgroundRole(QPalette::Shadow);

    auto background = m_ui->workspace->palette();
    background.setColor(QPalette::Shadow, QColor(0xA1A1A5));

    m_ui->workspace->setPalette(background);
    m_ui->workspace->installEventFilter(this);
    m_ui->view->enablePageGuides();
    new ReportRuler(Qt::Horizontal, m_ui->view, m_ui->workspace);
    new ReportRuler(Qt::Vertical, m_ui->view, m_ui->workspace);

    for (auto header : {m_ui->view->horizontalHeader(), m_ui->view->verticalHeader()}) {
        connect(header, &QHeaderView::geometriesChanged, this, &JSONDesigner::updateWorkspace);
        connect(header, &QHeaderView::sectionResized, this, &JSONDesigner::updateWorkspace);
    }

    m_ui->settingsMenu->menuAction()->setVisible(false);
    connect(m_ui->aboutDesigner, &QAction::triggered, this, &JSONDesigner::showAbout);
    connect(m_ui->pageSettings, &QAction::triggered, this, &JSONDesigner::editPageSettings);
    m_ui->newReport->setShortcuts(QKeySequence::New);
    connect(m_ui->newReport, &QAction::triggered, this, &JSONDesigner::newReport);
    connect(m_ui->removeReport, &QAction::triggered, this, &JSONDesigner::removeReport);
    m_ui->openFile->setShortcut(QKeySequence::Open);
    m_ui->saveFile->setShortcut(QKeySequence::Save);
    m_ui->saveAs->setShortcuts(QKeySequence::SaveAs);
    connect(m_ui->openFile, &QAction::triggered, this, [this] {
        m_ui->view->setFocus();
        auto file =
            QFileDialog::getOpenFileName(this, tr("Deschidere machetă"), {}, tr("JSON (*.json)"));
        if (!file.isEmpty() && confirm())
            open(file);
    });

    connect(m_ui->saveFile, &QAction::triggered, this, [this] {
        m_ui->view->setFocus();
        save(false);
    });

    connect(m_ui->saveAs, &QAction::triggered, this, [this] {
        m_ui->view->setFocus();
        save(true);
    });

    m_ui->printReport->setShortcut(QKeySequence::Print);
    connect(m_ui->printReport, &QAction::triggered, this, [this] {
        m_ui->view->setFocus();
        ReportPreviewWidget::printDocument(this, *m_ui->view, m_sampleValues);
    });
    connect(m_ui->exportPdf, &QAction::triggered, this, [this] {
        m_ui->view->setFocus();
        ReportPreviewWidget::exportPdf(this, *m_ui->view, m_sampleValues);
    });
    connect(m_ui->exportXlsx, &QAction::triggered, this, [this] {
        m_ui->view->setFocus();
        ReportPreviewWidget::exportXlsx(this, *m_ui->view, m_sampleValues);
    });
    connect(m_ui->previewPages, &QAction::triggered, this, [this] {
        m_ui->view->setFocus();
        ReportPreviewWidget::showPages(this, *m_ui->view, m_sampleValues);
    });
    connect(m_ui->viewDocument, &QAction::triggered, this, [this] {
        m_ui->view->setFocus();
        ReportPreviewWidget::showDocument(this, *m_ui->view, m_sampleValues);
    });
    connect(m_ui->generateReport, &QAction::triggered, this, &JSONDesigner::generateReport);
    connect(m_ui->previewParameters, &QAction::triggered, this, &JSONDesigner::previewParameters);
    connect(m_ui->validateReport, &QAction::triggered, this, &JSONDesigner::validateReport);

    setupEditing();
    setupFormatting();
    connect(m_ui->areaAxis, &QComboBox::currentIndexChanged, this, [this] { refreshAreas(); });
    connect(m_ui->areas, &QComboBox::currentIndexChanged, this, [this](int index) {
        m_ui->removeArea->setEnabled(index > 0);
        m_ui->editArea->setEnabled(index > 0);
        m_ui->view->highlightArea(m_ui->areas->currentData().toString(), areaAxis());
    });

    connect(m_ui->view, &ReportTableView::areaClicked, this,
            [this](const QString &name, Qt::Orientation axis) {
        m_ui->areaAxis->setCurrentIndex(axis == Qt::Horizontal ? 1 : 0);
        m_ui->areas->setCurrentIndex(m_ui->areas->findData(name));
    });

    connect(m_ui->newArea, &QPushButton::clicked, this, [this] { editArea(true); });
    connect(m_ui->editArea, &QPushButton::clicked, this, [this] { editArea(false); });
    connect(m_ui->removeArea, &QPushButton::clicked, this, [this] {
        const auto name = m_ui->areas->currentData().toString();
        if (m_ui->view->removeArea(name, areaAxis()))
            refreshAreas();
    });

    setupProperties();
    setupImages();
    setIconSize(QSize(20, 20));
    updateIcons();
    applyButtonStyle();
    m_ui->fileBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    setReportActive(false);
    title();
    statusBar()->showMessage(
        tr("Dublu clic pentru editare  •  Tab pentru confirmare  •  Esc pentru anulare"));

}

void JSONDesigner::open(QString file)
{
    ReportDocument d;
    auto error = ReportSerializer::load(file, d);
    if (!error.isEmpty()) {
        QMessageBox::warning(this, tr("Eroare la deschidere"), error);
        return;
    }

    showDocument(std::move(d), file);
}

QString JSONDesigner::openHosted(const QByteArray &json, const QString &name, HostSave save,
                                 const ReportEngine::Parameters &sampleValues)
{
    ReportDocument document;
    if (const auto error = ReportSerializer::fromJson(json, document); !error.isEmpty())
        return error;

    m_hostName = name;
    m_hostSave = std::move(save);
    for (auto *action : {m_ui->newReport, m_ui->openFile, m_ui->saveAs, m_ui->removeReport})
        action->setVisible(false);
    showDocument(std::move(document), {});
    m_sampleValues = sampleValues;
    return {};
}

void JSONDesigner::showDocument(ReportDocument document, const QString &file)
{
    m_ui->formatPainter->setChecked(false);
    if (auto *search = findChild<ReportSearchBar *>())
        search->hide();
    m_example = file.startsWith(QLatin1StringView(":/"));
    m_path = file.isEmpty() || m_example ? QString() : QFileInfo(file).absoluteFilePath();
    m_generation.reset();
    m_sampleValues.clear();
    const bool active = document.rows > 0;
    m_ui->view->display(std::move(document));
    if (active)
        m_ui->view->setFocus();
    title();
    setWindowModified(false);
}

static QIcon colorSample(const QToolButton *button, const QColor &color)
{
    const QSize size = button->iconSize();
    const auto ratio = button->devicePixelRatioF();

    QPixmap sample(size * ratio);
    sample.setDevicePixelRatio(ratio);
    sample.fill(color.isValid() ? color : button->palette().base().color());

    QPainter painter(&sample);
    if (!color.isValid())
        painter.fillRect(QRect(QPoint(), size), QBrush(button->palette().text().color(), Qt::BDiagPattern));
    painter.setPen(button->palette().mid().color());
    painter.drawRect(QRect(QPoint(), size).adjusted(0, 0, -1, -1));
    painter.end();

    return QIcon(sample);
}

void JSONDesigner::setupProperties()
{
    connect(m_ui->fitReport, &QAction::triggered, m_ui->view, &ReportTableView::fitReport);
    m_ui->viewMenu->addAction(m_ui->areaDock->toggleViewAction());
    m_ui->viewMenu->addAction(m_ui->imageDock->toggleViewAction());
    m_ui->viewMenu->addAction(m_ui->properties->toggleViewAction());
    m_ui->viewMenu->addSeparator();

    auto zoomIn = m_ui->viewMenu->addAction(tr("Mărește"),
                                            QKeySequence::ZoomIn,
                                            m_ui->zoom,
                                            &QSpinBox::stepUp);
    auto zoomOut = m_ui->viewMenu->addAction(tr("Micșorează"),
                                             QKeySequence::ZoomOut,
                                             m_ui->zoom,
                                             &QSpinBox::stepDown);
    zoomIn->setObjectName("zoom_in");
    zoomOut->setObjectName("zoom_out");
    m_ui->zoomInButton->setDefaultAction(zoomIn);
    m_ui->zoomOutButton->setDefaultAction(zoomOut);

    connect(m_ui->zoom, &QSpinBox::valueChanged, m_ui->view, &ReportTableView::setZoom);
    connect(m_ui->resetZoom, &QPushButton::clicked, this, [this] { m_ui->zoom->setValue(100); });
    connect(m_ui->view->selectionModel(), &QItemSelectionModel::currentChanged, this,
            &JSONDesigner::syncProperties);
    connect(&m_ui->view->table, &QAbstractItemModel::dataChanged, this,
            &JSONDesigner::syncProperties);

    struct ColorPair {
        QString label;
        QColor text;
        QColor background;
    };

    const ColorPair colors[] = {
        {tr("Negru"), QColor(Qt::black), QColor(Qt::black)},
        {tr("Alb"), QColor(Qt::white), QColor(Qt::white)},
        {tr("Gri"), QColor(0x475569), QColor(0xE2E8F0)},
        {tr("Albastru"), QColor(0x1565C0), QColor(0xDBEAFE)},
        {tr("Verde"), QColor(0x166534), QColor(0xDCFCE7)},
        {tr("Galben"), QColor(0x854D0E), QColor(0xFFF3CD)},
        {tr("Roșu"), QColor(0xB91C1C), QColor(0xFEE2E2)},
        {tr("Violet"), QColor(0x6B21A8), QColor(0xF3E8FF)}
    };

    for (auto *button : {m_ui->textColor, m_ui->backgroundColor}) {
        const auto field = button == m_ui->textColor
                               ? QStringLiteral("textColor")
                               : QStringLiteral("backgroundColor");
        const auto role = button == m_ui->textColor
                              ? Qt::ForegroundRole
                              : Qt::BackgroundRole;
        auto *menu = new QMenu(button);
        menu->addAction(tr("Culoare implicită"), this, [this, field] {
            m_ui->view->formatSelection(field, QJsonValue::Undefined);
        });

        menu->addSeparator();
        menu->setToolTipsVisible(true);
        for (const auto &pair : colors) {
            const auto color = role == Qt::ForegroundRole
                                   ? pair.text
                                   : pair.background;
            const auto code = color.name(QColor::HexRgb).toUpper();
            auto *action = menu->addAction(colorSample(button, color), pair.label, this,
                                           [this, field, code] {
                                               m_ui->view->formatSelection(field, code);
                                           });
            action->setIconVisibleInMenu(true);
            action->setToolTip(code);
        }

        button->setMenu(menu);
        connect(button, &QToolButton::clicked, this, [this, button, field, role] {
            const auto initial = m_ui->view->currentIndex().data(role).value<QColor>();
            const auto fallback = role == Qt::ForegroundRole ? QColor(Qt::black) : QColor(Qt::white);
            QColorDialog dialog(initial.isValid() ? initial : fallback, this);
            dialog.setWindowTitle(button->toolTip());
            if (dialog.exec() == QDialog::Accepted) {
                const auto color = dialog.selectedColor();
                if (color.isValid())
                    m_ui->view->formatSelection(field, color.name(QColor::HexRgb).toUpper());
            }
        });
    }

    m_ui->cellText->installEventFilter(this);
    connect(m_ui->parameter, &QLineEdit::editingFinished, this, [this] {
        if (m_ui->parameter->isModified())
            m_ui->view->table.setData(m_ui->view->currentIndex(), m_ui->parameter->text(),
                                      Qt::UserRole);
    });

    connect(m_ui->wrapText, &QCheckBox::clicked, this,
            [this](bool checked) { m_ui->view->formatSelection("wrap", checked); });

    connect(m_ui->isTemplate, &QCheckBox::clicked, this, [this](bool checked) {
        auto &model = m_ui->view->table;
        auto index = m_ui->view->currentIndex();
        if (!index.isValid())
            return;
        model.doc.setField(index.row(), index.column(), "template", checked);
        emit model.dataChanged(index, index);
    });
}

void JSONDesigner::updateWorkspace()
{
    auto view = m_ui->view;
    if (!view->table.rowCount())
        return;

    const auto size =
        m_ui->workspace->contentsRect().marginsRemoved(m_ui->paperLayout->contentsMargins()).size();

    auto columns = view->horizontalHeader();
    auto rows = view->verticalHeader();

    int width = columns->length() + rows->sizeHint().width() + 2 * view->frameWidth();
    int height = rows->length() + columns->sizeHint().height() + 2 * view->frameWidth();

    // Rezervăm loc pentru barele de derulare doar când foaia nu încape.
    const int barWidth = view->verticalScrollBar()->sizeHint().width();
    const int barHeight = view->horizontalScrollBar()->sizeHint().height();
    const bool vertical = height > size.height() ||
                          (width > size.width() && height + barHeight > size.height());
    const bool horizontal = width > size.width() ||
                            (vertical && width + barWidth > size.width());

    view->setMaximumSize(width + (vertical ? barWidth : 0),
                         height + (horizontal ? barHeight : 0));

}
void JSONDesigner::setFormatPainter(bool enabled)
{
    auto *view = m_ui->view;
    if (!enabled) {
        m_sourceFormat = {};
        m_repeatFormat = false;
        view->viewport()->unsetCursor();
        statusBar()->clearMessage();
        return;
    }

    view->setFocus();

    const auto index = view->currentIndex();
    m_sourceFormat = view->table.doc.cellOrDefault(index.row(), index.column());

    view->viewport()->setCursor(Qt::CrossCursor);
    statusBar()->showMessage(tr("Selectați destinația formatării · Esc pentru oprire"));
}

void JSONDesigner::paintSelection()
{
    m_ui->view->applyCellFormat(m_sourceFormat);
    if (!m_repeatFormat)
        m_ui->formatPainter->setChecked(false);
}

bool JSONDesigner::eventFilter(QObject *object, QEvent *event)
{
    if (object == m_painterButton && event->type() == QEvent::MouseButtonDblClick &&
        static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
        m_ui->formatPainter->setChecked(true);
        m_repeatFormat = true;
        statusBar()->showMessage(tr("Pensulă activă pentru aplicări repetate · Esc pentru oprire"));
        return true;
    }

    if (m_ui->formatPainter->isChecked()) {

        if (object == m_ui->view->viewport() && event->type() == QEvent::MouseButtonRelease) {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton && m_ui->view->indexAt(mouse->pos()).isValid())
                paintSelection();
        }

        if (object == m_ui->view && event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent *>(event)->key();
            if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                paintSelection();
                return true;
            }
        }
    }

    if (object == m_ui->workspace && event->type() == QEvent::Resize)
        updateWorkspace();

    if (object == m_ui->cellText && event->type() == QEvent::FocusOut &&
        m_ui->cellText->document()->isModified()) {
        m_ui->view->table.setData(m_ui->view->currentIndex(), m_ui->cellText->toPlainText());
    }

    return QMainWindow::eventFilter(object, event);
}
void SelectionFormat::include(const QModelIndex &index, bool collectParameters)
{
    const auto fields = index.data(Qt::UserRole).toJsonObject();
    if (fonts.isEmpty())
        borderLabel = index.data(Qt::ToolTipRole).toString();
    const auto format = fields.value("numberFormat");
    numberFormats.insert(format.isUndefined() ? QJsonValue(QJsonValue::Null) : format);
    if (collectParameters && fields.value("template").toBool()) {
        const auto names = ReportEngine::parameterNames(ReportCell{fields});
        const auto obj = format.toObject();
        const auto children = obj.value("parameters").toObject();
        if (!names.isEmpty())
            templateLocales.insert(obj.value("locale").toString());
        for (const auto &name : names) {
            auto child = children.value(name);
            if (format.isObject() && obj.value("type").toString() != "template") {
                auto common = obj;
                common.remove("locale");
                child = common;
            }
            parameterFormats[name].insert(child.isUndefined() ? QJsonValue(QJsonValue::Null) : child);
        }
    }
    wrap.insert(fields.value("wrap").toBool());
    fonts.insert(fields.value("font").toInt(-1));
    const auto alignment = index.data(Qt::TextAlignmentRole).toInt();
    horizontal.insert(alignment & Qt::AlignRight ? "right" :
                      alignment & Qt::AlignHCenter ? "center" : "left");
    vertical.insert(alignment & Qt::AlignTop ? "top" :
                    alignment & Qt::AlignVCenter ? "center" : "bottom");
    const auto foreground = index.data(Qt::ForegroundRole).value<QColor>();
    const auto fill = index.data(Qt::BackgroundRole).value<QColor>();
    text.insert(foreground.isValid() ? foreground.rgb() : QColor(Qt::black).rgb());
    background.insert(fill.isValid() ? fill.rgb() : QColor(Qt::white).rgb());
    const auto edges = fields.value("borders").toObject();
    for (const auto *side : {"left", "right", "top", "bottom"})
        borders[side].insert(edges.value(side));
}

namespace {
SelectionFormat selectedFormat(const ReportTableView *view, bool collectParameters = false)
{
    SelectionFormat format;
    const auto &model = view->table;
    const auto ranges = view->selectionModel()->selection();
    if (ranges.isEmpty()) {
        format.include(view->currentIndex(), collectParameters);
        return format;
    }
    for (const auto &range : ranges) {
        const QRect block(range.left(), range.top(), range.width(), range.height());
        const auto anchor = model.doc.cell(range.top(), range.left());
        if (!anchor.isEmpty() && ReportCell{anchor}.bounds().contains(block)) {
            format.include(range.topLeft(), collectParameters);
            continue;
        }

        // O celulă unită contribuie o singură dată, indiferent de suprafața acoperită.
        qint64 remaining = qint64(block.width()) * block.height();
        for (const auto &value : model.doc.cells) {
            const auto bounds = ReportCell{value.toObject()}.bounds();
            const auto covered = block.intersected(bounds);
            if (covered.isEmpty())
                continue;
            format.include(model.index(bounds.top(), bounds.left()), collectParameters);
            remaining -= qint64(covered.width()) * covered.height();
            if (!remaining)
                break;
        }
        if (remaining > 0)
            format.include({});
    }
    return format;
}
}

void JSONDesigner::openCellFormat(const QComboBox *styles)
{
    auto *view = m_ui->view;
    if (!view->currentIndex().isValid() || view->table.isPreview())
        return;
    CellFormatDialog dialog(view, selectedFormat(view, true), styles, this, m_sampleValues);
    if (dialog.exec() == QDialog::Accepted)
        view->applyFormatChanges(dialog.changes());
}

void JSONDesigner::setMixedState(QToolButton *button, bool mixed)
{
    const auto *action = button->defaultAction();
    const auto label = action ? action->text() : button->accessibleName();
    button->setToolTip(mixed ? tr("%1 · Selecție mixtă").arg(label) : label);
    if (button->property("mixed").toBool() == mixed)
        return;
    button->setProperty("mixed", mixed);
    button->style()->unpolish(button);
    button->style()->polish(button);
    button->update();
}

void JSONDesigner::syncSelectionFormat()
{
    const auto format = selectedFormat(m_ui->view);
    syncFontControls(format.fonts);
    const auto align = [this](const QString &key, const QSet<QString> &values,
                              const QStringList &options) {
        for (const auto &option : options) {
            auto *button = m_alignmentButtons.value(key + option);
            const bool present = values.contains(option);
            button->defaultAction()->setChecked(present && values.size() == 1);
            setMixedState(button, present && values.size() > 1);
        }
    };
    align("hAlign", format.horizontal, {"left", "center", "right"});
    align("vAlign", format.vertical, {"top", "center", "bottom"});

    const auto swatch = [this](QToolButton *button, const QSet<QRgb> &colors) {
        const bool mixed = colors.size() > 1;
        button->setIcon(colorSample(button, mixed ? QColor() : QColor(*colors.cbegin())));
        setMixedState(button, mixed);
    };
    swatch(m_ui->textColor, format.text);
    swatch(m_ui->backgroundColor, format.background);

    QStringList details;
    bool mixedBorders = false;
    for (const auto *side : {"left", "right", "top", "bottom"}) {
        auto *button = m_borderButtons.value(side);
        const auto codes = format.borders.value(side);
        const bool mixed = codes.size() > 1;
        setMixedState(button, mixed);
        mixedBorders |= mixed;
        const auto code = *codes.cbegin();
        if (mixed || code.isDouble())
            details.append(button->defaultAction()->text() + " — " +
                           (mixed ? tr("Mixt") : QString::number(code.toInt())));
    }
    const auto label = format.borderLabel.isEmpty() ? tr("Fără borduri explicite") : format.borderLabel;
    m_ui->borderInfo->setText(mixedBorders ? details.join(QChar::LineFeed) : label);
}

void JSONDesigner::syncFontControls(const QSet<int> &ids)
{
    const auto fonts = m_ui->view->table.doc.root.value("fonts").toArray();
    const auto first = fonts.at(*ids.cbegin()).toObject();
    const auto mixed = [&ids, &fonts, &first](const QString &key) {
        for (int id : ids)
            if (fonts.at(id).toObject().value(key) != first.value(key))
                return true;
        return false;
    };

    const QSignalBlocker familyBlock(m_ui->fontFamily);
    const QSignalBlocker sizeBlock(m_ui->fontSize);
    const bool mixedFamily = mixed(QStringLiteral("family"));
    const auto family = mixedFamily ? QString() : first.value("family").toString();
    m_ui->fontFamily->lineEdit()->setPlaceholderText(mixedFamily ? tr("Mixt") : QString());
    m_ui->fontFamily->setCurrentIndex(m_ui->fontFamily->findText(family));
    m_ui->fontFamily->setEditText(family);
    const bool mixedSize = mixed(QStringLiteral("size"));
    m_ui->fontSize->setSpecialValueText(mixedSize ? tr("Mixt") : QStringLiteral("—"));
    m_ui->fontSize->setValue(mixedSize ? 0 : first.value("size").toDouble());

    for (auto it = m_fontButtons.cbegin(); it != m_fontButtons.cend(); ++it) {
        auto *button = it.value();
        auto *action = button->defaultAction();
        const bool partial = mixed(it.key());
        action->setChecked(!partial && first.value(it.key()).toBool());
        setMixedState(button, partial);
    }
}

void JSONDesigner::syncProperties()
{
    const auto index = m_ui->view->currentIndex();
    m_ui->formatCells->setEnabled(index.isValid() && !m_ui->view->table.isPreview());
    m_ui->formatPainter->setEnabled(index.isValid());
    for (auto *action : {m_ui->clearContents, m_ui->clearFormatting, m_ui->clearAll})
        action->setEnabled(index.isValid() && !m_ui->view->table.isPreview());
    m_ui->fontControls->setEnabled(index.isValid() && !m_ui->view->table.isPreview());
    m_ui->cellProperties->setEnabled(index.isValid());

    if (!index.isValid())
        return;

    const ReportCell cell{index.data(Qt::UserRole).toJsonObject()};
    const auto &fields = cell.fields;
    const auto bounds = cell.bounds();
    m_ui->position->setText(tr("Rând %1 · Coloană %2\nExtindere %3 × %4")
                                .arg(index.row())
                                .arg(index.column())
                                .arg(bounds.height())
                                .arg(bounds.width()));

    const auto type = cell.content();
    m_ui->contentType->setText(type == ReportCell::Content::Template
                                   ? tr("Șablon")
                                   : type == ReportCell::Content::Parameter
                                   ? tr("Parametru")
                                   : tr("Text"));

    m_ui->cellText->setPlainText(fields["text"].toString());
    m_ui->parameter->setText(fields["parameter"].toString());
    if (m_ui->fonts->count() != m_ui->view->table.doc.root.value("fonts").toArray().size() + 1)
        refreshFonts();

    const int fontId = fields.value("font").toInt(-1);
    m_ui->fonts->setCurrentIndex(fontId + 1);
    syncSelectionFormat();
    m_ui->wrapText->setChecked(fields["wrap"].toBool());
    m_ui->isTemplate->setChecked(fields["template"].toBool());
}

Qt::Orientation JSONDesigner::areaAxis() const
{
    return m_ui->areaAxis->currentIndex() == 1 ? Qt::Horizontal : Qt::Vertical;
}

void JSONDesigner::refreshAreas(const QString &selected)
{
    auto box = m_ui->areas;
    box->clear();
    box->addItem(tr("Regiuni"));

    const auto areas = m_ui->view->table.doc.areas(areaAxis());
    for (const auto &area : areas) {
        box->addItem(tr("%1  [%2–%3]").arg(area.name).arg(area.first).arg(area.last),
                     area.name);
    }

    if (!selected.isNull())
        box->setCurrentIndex(box->findData(selected));
}

void JSONDesigner::editArea(bool create)
{
    auto view = m_ui->view;
    if (!view->table.rowCount())
        return;

    QDialog dialog(this);
    Ui::AreaEditor form;
    form.setupUi(&dialog);
    form.buttons->button(QDialogButtonBox::Save)->setText(tr("Salvează"));
    form.buttons->button(QDialogButtonBox::Cancel)->setText(tr("Renunță"));
    const auto axis = areaAxis();
    const bool columns = axis == Qt::Horizontal;
    const int count = columns ? view->table.columnCount() : view->table.rowCount();
    form.firstRow->setMaximum(count - 1);
    form.lastRow->setMaximum(count - 1);
    if (columns) {
        form.firstLabel->setText(tr("Prima coloană"));
        form.lastLabel->setText(tr("Ultima coloană"));
    }

    form.repeatOnEachPage->setVisible(!columns);
    form.keepTogether->setVisible(!columns);
    const QString original = create ? QString() : m_ui->areas->currentData().toString();
    if (!columns && !create) {
        const auto settings = view->table.doc.areaSettings(original);
        form.repeatOnEachPage->setChecked(settings.repeatOnEachPage);
        form.keepTogether->setChecked(settings.keepTogether);
    }
    if (create) {
        const auto ranges = view->selectionModel()->selection();
        if (ranges.size() > 1) {
            statusBar()->showMessage(columns ? tr("Selectați un singur interval de coloane.")
                                             : tr("Selectați un singur interval de rânduri."), 5000);
            return;
        }
        const auto range = ranges.isEmpty() ? QItemSelectionRange(view->currentIndex()) : ranges.first();
        form.firstRow->setValue(columns ? range.left() : range.top());
        form.lastRow->setValue(columns ? range.right() : range.bottom());
    } else {
        const auto items = view->table.doc.root.value(ReportDocument::areaKey(axis)).toObject();
        const auto range = items.value(original).toArray();
        form.areaName->setText(original);
        form.firstRow->setValue(range.at(0).toInt());
        form.lastRow->setValue(range.at(1).toInt());
    }

    connect(form.buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(form.buttons, &QDialogButtonBox::accepted, &dialog, [this, &dialog, &form, view, original, axis] {
        const SectionArea area{form.areaName->text(), form.firstRow->value(), form.lastRow->value()};
        const ReportAreaSettings settings{form.repeatOnEachPage->isChecked(),
                                          form.keepTogether->isChecked()};
        const auto error = view->updateArea(original, area, axis, settings);
        if (!error.isEmpty()) {
            form.error->setText(error);
            return;
        }
        refreshAreas(area.name);
        dialog.accept();
    });
    dialog.exec();
}

void JSONDesigner::refreshImages(int selected)
{
    auto box = m_ui->images;
    box->clear();
    box->addItem(tr("Selectați imaginea"));

    const auto images = m_ui->view->table.doc.images();
    for (const auto &image : images) {
        const auto b = image.bounds;
        box->addItem(tr("%1 · rând %2, coloană %3 · %4 × %5")
                         .arg(image.name)
                         .arg(b.top())
                         .arg(b.left())
                         .arg(b.height())
                         .arg(b.width()),
                     image.name);
    }
    box->setCurrentIndex(selected + 1);
}

void JSONDesigner::setupImages()
{
    auto box = m_ui->images;
    connect(m_ui->showImages, &QCheckBox::toggled, m_ui->view, &ReportTableView::setImagesVisible);
    connect(box, &QComboBox::currentIndexChanged, this, [this](int index) {
        m_ui->editImage->setEnabled(index > 0);
        m_ui->removeImage->setEnabled(index > 0);
        m_ui->previewImage->setEnabled(index > 0);
        m_ui->view->focusImage(index - 1);
    });

    connect(m_ui->newImage, &QPushButton::clicked, this, [this] { editImage(true); });
    connect(m_ui->editImage, &QPushButton::clicked, this, [this] { editImage(false); });
    connect(m_ui->removeImage, &QPushButton::clicked, this, [this, box] {
        m_ui->view->removeImage(box->currentIndex() - 1);
        refreshImages();
    });

    connect(m_ui->previewImage, &QPushButton::clicked, this, [this, box] {
        const auto path = QFileDialog::getOpenFileName(
            this, tr("Previzualizare temporară pentru acest identificator"), {},
            tr("Imagini (*.png *.jpg *.jpeg *.bmp *.webp)")
        );

        if (path.isEmpty())
            return;

        QImageReader reader(path);
        reader.setAutoTransform(true);

        auto image = reader.read();
        if (image.isNull()) {
            QMessageBox::warning(this,
                                 tr("Imagine indisponibilă"),
                                 reader.errorString());
            return;
        }

        m_ui->view->setImagePreview(box->currentData().toString(), image);
        m_ui->showImages->setChecked(true);
        statusBar()->showMessage(tr("Previzualizarea locală se închide la schimbarea documentului. "
                                    "Fișierul nu este salvat în JSON."),
                                 8000);
    });

    refreshImages();
}

void JSONDesigner::editImage(bool create)
{
    auto view = m_ui->view;
    if (!view->table.rowCount())
        return;

    const auto images = view->table.doc.images();
    int index = create ? int(images.size()) : m_ui->images->currentIndex() - 1;

    QRect bounds;
    QDialog dialog(this);
    Ui::ImageEditor form;
    form.setupUi(&dialog);
    form.buttons->button(QDialogButtonBox::Save)->setText(tr("Salvează"));
    form.buttons->button(QDialogButtonBox::Cancel)->setText(tr("Renunță"));

    if (create) {
        auto ranges = view->selectionModel()->selection();
        if (ranges.size() != 1) {
            statusBar()->showMessage(tr("Selectați o singură zonă dreptunghiulară."), 5000);
            return;
        }
        const auto range = ranges.first();
        bounds = QRect(range.left(), range.top(), range.width(), range.height());
    } else {
        bounds = images.at(index).bounds;
        form.imageName->setText(images.at(index).name);
    }

    form.row->setRange(0, view->table.rowCount() - 1);
    form.column->setRange(0, view->table.columnCount() - 1);
    form.rowSpan->setRange(1, view->table.rowCount());
    form.colSpan->setRange(1, view->table.columnCount());
    form.row->setValue(bounds.top());
    form.column->setValue(bounds.left());
    form.rowSpan->setValue(bounds.height());
    form.colSpan->setValue(bounds.width());

    connect(form.buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(form.buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        auto error = view->updateImage(index,
                                       form.imageName->text(),
                                       QRect(form.column->value(),
                                             form.row->value(),
                                             form.colSpan->value(),
                                             form.rowSpan->value()));
        if (!error.isEmpty()) {
            form.error->setText(error);
            return;
        }

        m_ui->showImages->setChecked(true);
        refreshImages(index);
        dialog.accept();
    });

    dialog.exec();
}

void JSONDesigner::validateReport()
{
    auto *view = m_ui->view;
    view->setFocus();
    const auto &table = view->table;
    auto result = ReportValidator::validate(table.doc,
        {m_sampleValues, view->imagePreviews(), view->baseFont()});
    std::stable_sort(result.issues.begin(), result.issues.end(), [](const auto &left, const auto &right) {
        return left.severity < right.severity;
    });

    QDialog dialog(this);
    Ui::ReportValidation form;
    form.setupUi(&dialog);
    auto *goTo = form.buttons->addButton(tr("Mergi la celule"), QDialogButtonBox::ActionRole);
    goTo->setObjectName(QStringLiteral("goToIssue"));
    const QRect sheet(0, 0, table.columnCount(), table.rowCount());
    int errors = 0;
    int warnings = 0;
    for (const auto &issue : std::as_const(result.issues)) {
        QString severity;
        switch (issue.severity) {
        case ReportValidator::Severity::Error:
            severity = tr("Eroare");
            ++errors;
            break;
        case ReportValidator::Severity::Warning:
            severity = tr("Avertisment");
            ++warnings;
            break;
        case ReportValidator::Severity::Info:
            severity = tr("Info");
            break;
        }
        auto *item = new QTreeWidgetItem(form.issues, {severity, issue.path, issue.message});
        item->setData(0, Qt::UserRole, (issue.cells & sheet));
        item->setToolTip(2, issue.message);
    }
    auto summary = tr("Erori: %L1 · Avertismente: %L2").arg(errors).arg(warnings);
    if (result.pageCount > 0)
        summary += tr(" · Pagini: %L1").arg(result.pageCount);
    form.summary->setText(summary);
    form.issues->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    form.issues->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);

    const auto updateNavigation = [goTo](const QTreeWidgetItem *item) {
        goTo->setEnabled(item && !item->data(0, Qt::UserRole).toRect().isEmpty());
    };
    connect(form.issues, &QTreeWidget::currentItemChanged, goTo, updateNavigation);
    connect(goTo, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(form.buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(form.issues, &QTreeWidget::itemActivated, &dialog, [goTo] {
        if (goTo->isEnabled())
            goTo->click();
    });
    form.issues->setCurrentItem(form.issues->topLevelItem(0));
    updateNavigation(form.issues->currentItem());
    if (dialog.exec() != QDialog::Accepted || !goTo->isEnabled())
        return;

    const auto bounds = form.issues->currentItem()->data(0, Qt::UserRole).toRect();
    const auto first = table.index(bounds.top(), bounds.left());
    const auto last = table.index(bounds.bottom(), bounds.right());
    auto *selection = view->selectionModel();
    selection->setCurrentIndex(first, QItemSelectionModel::NoUpdate);
    selection->select(QItemSelection(first, last), QItemSelectionModel::ClearAndSelect);
    view->scrollTo(first, QAbstractItemView::PositionAtCenter);
    view->setFocus();
}

void JSONDesigner::previewParameters()
{
    m_ui->view->setFocus();

    QDialog dialog(this);
    Ui::ParameterPreview form;
    form.setupUi(&dialog);
    form.splitter->setStretchFactor(1, 1);

    auto preview = form.previewTable;
    preview->display(m_ui->view->table.doc);
    preview->copyDisplaySettings(*m_ui->view);
    preview->setEditTriggers(QAbstractItemView::NoEditTriggers);

    const auto &doc = preview->table.doc;
    const auto names = ReportEngine::parameterNames(doc);
    form.names->addItems(names);
    ParameterInput input(form.parameterType, form.value, form.inputWarning,
                         ReportNumberFormat::documentLocale(doc.root));
    input.display({}, !names.isEmpty());

    auto refresh = [&] {
        int filled = 0;
        for (const auto &name : names)
            if (m_sampleValues.contains(name))
                ++filled;

        form.count->setText(tr("Parametri completați: %1 din %2")
                                .arg(filled)
                                .arg(names.size()));
        form.resetValue->setEnabled(form.names->currentItem() &&
                                    m_sampleValues.contains(form.names->currentItem()->text()));
        preview->table.setPreview(m_sampleValues);
    };

    connect(form.names, &QListWidget::currentTextChanged, &input,
            [this, &input, &form, &doc, preview](const QString &name) {
        input.display(m_sampleValues.value(name));
        form.resetValue->setEnabled(m_sampleValues.contains(name));

        for (auto v : doc.cells) {
            ReportCell cell{v.toObject()};
            if (!ReportEngine::parameterNames(cell).contains(name))
                continue;

            auto pos = cell.bounds().topLeft();
            auto index = preview->table.index(pos.y(), pos.x());
            preview->setCurrentIndex(index);
            preview->scrollTo(index, QAbstractItemView::PositionAtCenter);
            break;
        }
    });

    connect(&input, &ParameterInput::valueChanged, &input,
            [this, &form, &refresh](const QVariant &value) {
        if (!form.names->currentItem())
            return;

        m_sampleValues.insert(form.names->currentItem()->text(), value);
        refresh();
    });

    connect(form.resetValue, &QPushButton::clicked, &input, [this, &input, &form, &refresh] {
        if (!form.names->currentItem())
            return;

        m_sampleValues.remove(form.names->currentItem()->text());
        input.display({});
        refresh();
    });

    connect(form.closePreview, &QPushButton::clicked, &dialog, &QDialog::accept);
    refresh();
    if (!names.isEmpty())
        form.names->setCurrentRow(0);

    dialog.exec();
}

void JSONDesigner::applyButtonStyle()
{
    QFile style(":/designer/buttons.qss");
    if (!style.open(QFile::ReadOnly))
        return;

    const auto rules = QString::fromUtf8(style.readAll());
    auto apply = [&rules](QWidget *widget) {
        widget->setStyleSheet({});
        widget->setStyleSheet(rules);
    };

    const auto toolBars = findChildren<QToolBar *>();
    for (auto *bar : toolBars)
        apply(bar);

    apply(m_ui->areaTools);
    apply(m_ui->imageTools);
}
