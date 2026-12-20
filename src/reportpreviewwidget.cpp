#include "reportpreviewwidget.h"
#include "pagesettingsdialog.h"
#include "reporttable.h"
#include "reportpdf.h"
#include "reportprint.h"
#include "reportxlsx.h"
#include <QFileDialog>
#include <QMessageBox>
#include "reportunits.h"
#include "ui_documentpreview.h"
#include "ui_printcopyeditor.h"
#include <QHeaderView>
#include <QMenu>
#include <QPaintEvent>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStyle>
#include <QTimer>
#include <functional>
#include <limits>
#include <utility>

namespace {
constexpr int kMargin = 24;

void setupPreviewIcons(const Ui::DocumentPreview &ui)
{
    const auto theme = ui.canvas->palette().base().color().lightness() < 128
                           ? QStringLiteral("dark") : QStringLiteral("light");
    const auto icon = [&theme](const QString &name, const QString &collection = QStringLiteral("icons")) {
        return QIcon(QStringLiteral(":/designer/%1/%2/%3.svg").arg(collection, theme, name));
    };
    ui.zoomOut->setIcon(icon(QStringLiteral("zoom_out")));
    ui.zoomIn->setIcon(icon(QStringLiteral("zoom_in")));
    ui.actualSize->setIcon(icon(QStringLiteral("zoom_reset")));
    ui.fitPage->setIcon(icon(QStringLiteral("preview_pages")));
    ui.fitWidth->setIcon(icon(QStringLiteral("fit_width")));
    ui.printReport->setIcon(icon(QStringLiteral("print")));
    ui.exportPdf->setIcon(icon(QStringLiteral("export_pdf")));
    ui.exportXlsx->setIcon(icon(QStringLiteral("export_xlsx")));
    ui.editPageLayout->setIcon(icon(QStringLiteral("page_settings")));
    ui.editPrintCopy->setIcon(icon(QStringLiteral("edit"), QStringLiteral("actions")));

    auto *style = ui.canvas->style();
    ui.closePreview->setIcon(style->standardIcon(QStyle::SP_DialogCloseButton, nullptr, ui.closePreview));
    ui.previousPage->setIcon(style->standardIcon(QStyle::SP_ArrowBack, nullptr, ui.previousPage));
    ui.nextPage->setIcon(style->standardIcon(QStyle::SP_ArrowForward, nullptr, ui.nextPage));
    for (auto *button : {ui.zoomOut, ui.zoomIn, ui.previousPage, ui.nextPage})
        button->setAccessibleName(button->toolTip());
}

ReportPageSettings effectiveSettings(const ReportBook::Sheet &sheet)
{
    if (sheet.settings)
        return *sheet.settings;
    return ReportPageSettings::fromJson(sheet.document.root.value("page").toObject());
}

bool editPrintCopy(QWidget *parent, ReportBook::Sheet &sheet)
{
    QDialog dialog(parent);
    Ui::PrintCopyEditor ui;
    ui.setupUi(&dialog);
    auto *view = ui.printCopyTable;
    view->displayPrintCopy(sheet.document, sheet.parameters, sheet.images, sheet.fallback);
    for (auto *header : {view->horizontalHeader(), view->verticalHeader()}) {
        header->setSectionResizeMode(QHeaderView::Fixed);
        header->setContextMenuPolicy(Qt::NoContextMenu);
    }
    view->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    QObject::connect(ui.apply, &QPushButton::clicked, &dialog, [&dialog, view] {
        view->commitCurrentEdit();
        dialog.accept();
    });
    QObject::connect(ui.cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(new QShortcut(QKeySequence::Undo, &dialog), &QShortcut::activated,
                     &view->history, &QUndoStack::undo);
    QObject::connect(new QShortcut(QKeySequence::Redo, &dialog), &QShortcut::activated,
                     &view->history, &QUndoStack::redo);
    view->setFocus();
    if (dialog.exec() != QDialog::Accepted || view->history.isClean())
        return false;
    sheet.document = view->table.doc;
    return true;
}
}

ReportPreviewWidget::ReportPreviewWidget(QWidget *parent) : QAbstractScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
}

void ReportPreviewWidget::setBook(const ReportBook &book)
{
    m_book = book;
    m_renderer.reset();
    m_singleSheetPaper = QSizeF(0, 0);
    setPageIndex(0);
}

void ReportPreviewWidget::setPageIndex(int index)
{
    m_pageIndex = qBound(0, index, qMax(0, pageCount() - 1));
    horizontalScrollBar()->setValue(0);
    verticalScrollBar()->setValue(0);
    updateRanges();
}

QSizeF ReportPreviewWidget::documentSize() const
{
    if (m_book)
        return pageCount() ? m_book->paperSize(pageIndex()) : m_singleSheetPaper;
    return m_renderer ? m_renderer->sizeMm() : QSizeF(0, 0);
}

QSizeF ReportPreviewWidget::pixelSize() const
{
    const auto size = documentSize();
    return QSizeF(ReportUnits::pixels(size.width(), logicalDpiX()),
                  ReportUnits::pixels(size.height(), logicalDpiY())) * (m_zoom / 100.0);
}

void ReportPreviewWidget::updateRanges()
{
    const auto size = pixelSize();
    const auto adjust = [](QScrollBar *bar, int visible, double length) {
        bar->setPageStep(visible);
        bar->setRange(0, qCeil(qBound(0.0, length + 2 * kMargin - visible,
                                      double(std::numeric_limits<int>::max()))));
    };
    adjust(horizontalScrollBar(), viewport()->width(), size.width());
    adjust(verticalScrollBar(), viewport()->height(), size.height());
    viewport()->update();
}

void ReportPreviewWidget::setZoom(int percent)
{
    const int next = qBound(m_book ? 1 : 25, percent, 400);
    if (next == m_zoom)
        return;
    const double ratio = double(next) / m_zoom;
    const auto center = viewport()->rect().center();
    const int x = horizontalScrollBar()->value();
    const int y = verticalScrollBar()->value();
    m_zoom = next;
    updateRanges();
    if (x > 0)
        horizontalScrollBar()->setValue(qRound((x + center.x() - kMargin) * ratio) - center.x() + kMargin);
    if (y > 0)
        verticalScrollBar()->setValue(qRound((y + center.y() - kMargin) * ratio) - center.y() + kMargin);
}

void ReportPreviewWidget::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateRanges();
}

void ReportPreviewWidget::scrollContentsBy(int, int)
{
    viewport()->update();
}

void ReportPreviewWidget::paintEvent(QPaintEvent *event)
{
    QPainter painter(viewport());
    painter.fillRect(event->rect(), palette().dark());
    if (!m_renderer && !m_book)
        return;
    painter.setClipRect(event->rect());
    const double x = qMax(double(kMargin), (viewport()->width() - pixelSize().width()) / 2);
    if (m_book) {
        const double y = qMax(double(kMargin), (viewport()->height() - pixelSize().height()) / 2);
        const QPointF position(x - horizontalScrollBar()->value(), y - verticalScrollBar()->value());
        m_book->paintPage(painter, m_pageIndex, position, m_zoom / 100.0);
        return;
    }
    const QPointF origin(x - horizontalScrollBar()->value(), kMargin - verticalScrollBar()->value());
    m_renderer->paint(painter, origin, m_zoom / 100.0);
}

std::optional<ReportPageSettings> ReportPreviewWidget::showDocument(
    QWidget *parent, const ReportTableView &view, const ReportEngine::Parameters &values,
    ReportPreviewPermissions permissions, const QString &title)
{
    return showDocument(parent, view.table.doc, view.imagePreviews(), values, view.baseFont(),
                        permissions, title);
}

std::optional<ReportPageSettings> ReportPreviewWidget::showDocument(
    QWidget *parent, const ReportDocument &document, const ReportRenderer::Images &images,
    const ReportEngine::Parameters &values, const QFont &fallback,
    ReportPreviewPermissions permissions, const QString &title,
    const std::optional<ReportPageSettings> &settings)
{
    QList<ReportBook::Sheet> sheets{{document, settings, images, values, fallback}};
    const auto original = effectiveSettings(sheets.constFirst());
    showPreview(parent, sheets, false, permissions, title);
    return sheets.constFirst().settings && *sheets.constFirst().settings != original
               ? sheets.constFirst().settings : std::nullopt;
}

void ReportPreviewWidget::printDocument(QWidget *parent, const ReportTableView &view,
                                        const ReportEngine::Parameters &values)
{
    const ReportRenderer renderer(view.table.doc, values, view.imagePreviews(), view.baseFont());
    const ReportPagination plan(view.table.doc, renderer, values);
    ReportPrint::showDialog(parent, renderer, plan);
}

void ReportPreviewWidget::exportPdf(QWidget *parent, const ReportTableView &view,
                                    const ReportEngine::Parameters &values)
{
    const ReportRenderer renderer(view.table.doc, values, view.imagePreviews(), view.baseFont());
    const ReportPagination plan(view.table.doc, renderer, values);
    savePdf(parent, ReportBook(renderer, plan));
}

void ReportPreviewWidget::savePdf(QWidget *parent, const ReportBook &book)
{
    const auto title = tr("Export PDF");
    if (!book.error().isEmpty()) {
        QMessageBox::warning(parent, title, book.error());
        return;
    }
    QFileDialog dialog(parent, title, {}, tr("Document PDF (*.pdf)"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(QStringLiteral("pdf"));
    dialog.selectFile(QStringLiteral("raport.pdf"));
    while (dialog.exec() == QDialog::Accepted) {
        const auto path = dialog.selectedFiles().value(0);
        if (!path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) {
            QMessageBox::warning(parent, title, tr("Alegeți un fișier cu extensia .pdf."));
            continue;
        }
        const auto error = ReportPdf::save(path, book);
        if (error.isEmpty())
            return;
        QMessageBox::warning(parent, title, error);
    }
}

void ReportPreviewWidget::exportXlsx(QWidget *parent, const ReportTableView &view,
                                     const ReportEngine::Parameters &values)
{
    exportXlsx(parent, {{view.table.doc, {}, view.imagePreviews(), values, view.baseFont()}});
}

void ReportPreviewWidget::exportXlsx(QWidget *parent, const QList<ReportBook::Sheet> &sheets)
{
    const auto title = tr("Export Excel");
    QFileDialog dialog(parent, title, {}, tr("Registru Excel (*.xlsx)"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setDefaultSuffix(QStringLiteral("xlsx"));
    dialog.selectFile(QStringLiteral("raport.xlsx"));
    while (dialog.exec() == QDialog::Accepted) {
        const auto path = dialog.selectedFiles().value(0);
        if (!path.endsWith(QStringLiteral(".xlsx"), Qt::CaseInsensitive)) {
            QMessageBox::warning(parent, title, tr("Alegeți un fișier cu extensia .xlsx."));
            continue;
        }
        const auto error = ReportXlsx::saveWorkbook(path, sheets);
        if (error.isEmpty())
            return;
        QMessageBox::warning(parent, title, error);
    }
}

std::optional<ReportPageSettings> ReportPreviewWidget::showPages(
    QWidget *parent, const ReportTableView &view, const ReportEngine::Parameters &values,
    ReportPreviewPermissions permissions, const QString &title)
{
    return showPages(parent, view.table.doc, std::nullopt, view.imagePreviews(), values,
                     view.baseFont(), permissions, title);
}

std::optional<ReportPageSettings> ReportPreviewWidget::showPages(
    QWidget *parent, ReportDocument document, const std::optional<ReportPageSettings> &settings,
    const ReportRenderer::Images &images, const ReportEngine::Parameters &values,
    const QFont &fallback, ReportPreviewPermissions permissions, const QString &title)
{
    QList<ReportBook::Sheet> sheets{{std::move(document), settings, images, values, fallback}};
    const auto original = effectiveSettings(sheets.constFirst());
    showPreview(parent, sheets, true, permissions, title);
    return sheets.constFirst().settings && *sheets.constFirst().settings != original
               ? sheets.constFirst().settings : std::nullopt;
}

QMap<int, ReportPageSettings> ReportPreviewWidget::showPages(
    QWidget *parent, const ReportBook &book, ReportPreviewPermissions permissions,
    const ReportPageSettingsHandler &settingsHandler, const ReportPdfMenuHandler &pdfMenuHandler)
{
    auto sheets = book.sourceSheets();
    auto reference = sheets;
    ReportPageSettingsHandler handler;
    if (settingsHandler) {
        handler = [&settingsHandler, &reference](int sheet, const ReportPageSettings &settings) {
            auto replacement = settingsHandler(sheet, settings);
            // Un registru fără foi sursă nu se poate pagina din nou în fereastră.
            if (replacement && replacement->sourceSheets().isEmpty())
                replacement.reset();
            if (replacement)
                reference = replacement->sourceSheets();
            return replacement;
        };
    }
    showPreview(parent, sheets, true, permissions, book.title(), &book, handler,
                pdfMenuHandler);
    QMap<int, ReportPageSettings> changes;
    for (int index = 0; index < sheets.size(); ++index) {
        const auto &settings = sheets.at(index).settings;
        if (settings && *settings != effectiveSettings(reference.at(index)))
            changes.insert(index, *settings);
    }
    return changes;
}

void ReportPreviewWidget::showPreview(QWidget *parent, QList<ReportBook::Sheet> &sheets, bool paged,
                                      ReportPreviewPermissions permissions, const QString &title,
                                      const ReportBook *initialBook,
                                      const ReportPageSettingsHandler &settingsHandler,
                                      const ReportPdfMenuHandler &pdfMenuHandler)
{
    const bool hasSource = !sheets.isEmpty();
    if (!initialBook &&
        (!hasSource || !sheets.constFirst().document.rows || !sheets.constFirst().document.columns()))
        return;
    QDialog dialog(parent);
    Ui::DocumentPreview ui;
    ui.setupUi(&dialog);
    setupPreviewIcons(ui);
    auto *canvas = ui.canvas;
    const auto rebuildRenderer = [canvas, &sheets] {
        const auto &sheet = sheets.constFirst();
        canvas->m_renderer.emplace(sheet.document, sheet.parameters, sheet.images, sheet.fallback);
    };
    if (!paged)
        rebuildRenderer();

    const bool canExportXlsx = hasSource && permissions.exportXlsx;
    const bool canEditCopy = hasSource && permissions.editPrintCopy;
    ui.exportPdf->setVisible(permissions.exportPdf);
    ui.exportPdf->setEnabled(permissions.exportPdf);
    ui.exportXlsx->setVisible(canExportXlsx);
    ui.exportXlsx->setEnabled(canExportXlsx);
    ui.editPrintCopy->setVisible(canEditCopy);
    ui.editPrintCopy->setEnabled(canEditCopy);
    if (canExportXlsx) {
        connect(ui.exportXlsx, &QPushButton::clicked, &dialog, [&dialog, &sheets] {
            exportXlsx(&dialog, sheets);
        });
    }
    ui.previousPage->setVisible(paged);
    ui.pageNumber->setVisible(paged);
    ui.pageCount->setVisible(paged);
    ui.nextPage->setVisible(paged);
    ui.editPageLayout->setVisible(hasSource);
    ui.temporary->setVisible(hasSource);
    ui.headerHeight->hide();
    ui.footerHeight->hide();
    ui.fitPage->setVisible(paged);
    const auto updateDimensions = [&ui, canvas, locale = dialog.locale()] {
        const auto mm = canvas->documentSize();
        ui.dimensions->setText(QStringLiteral("%1 × %2 mm").arg(locale.toString(mm.width(), 'f', 2),
                                                               locale.toString(mm.height(), 'f', 2)));
    };
    const auto showWarning = [&ui](const QString &message) {
        ui.pageError->setText(message);
        ui.pageError->setVisible(!message.isEmpty());
    };
    const auto timestamp = initialBook ? initialBook->timestamp() : QDateTime::currentDateTime();
    const auto makeBook = [&sheets, &title, timestamp] {
        ReportBook book(sheets, timestamp);
        book.setTitle(title);
        return book;
    };
    int activeSheet = 0;
    std::function<void()> refreshCopy;
    QObject scope;
    ui.printReport->setShortcut(QKeySequence::Print);
    if (paged) {
        dialog.setWindowTitle(tr("Previzualizare pe pagini"));
        ui.previewZoom->setMinimum(1);
        const auto updateBandControls = [&ui, &sheets, &activeSheet] {
            if (sheets.isEmpty())
                return;
            const auto settings = effectiveSettings(sheets.at(activeSheet));
            const QSignalBlocker headerBlocker(ui.headerHeight);
            const QSignalBlocker footerBlocker(ui.footerHeight);
            ui.headerHeight->setValue(settings.header.height);
            ui.footerHeight->setValue(settings.footer.height);
            ui.headerHeight->setVisible(settings.header.enabled);
            ui.footerHeight->setVisible(settings.footer.enabled);
        };
        const auto navigate = [&ui, canvas, &activeSheet, updateDimensions, updateBandControls] {
            canvas->setPageIndex(ui.pageNumber->value() - 1);
            if (const int index = canvas->m_book->sheetIndexForPage(canvas->pageIndex()); index >= 0)
                activeSheet = index;
            ui.previousPage->setEnabled(canvas->pageIndex() > 0);
            ui.nextPage->setEnabled(canvas->pageIndex() + 1 < canvas->pageCount());
            updateBandControls();
            updateDimensions();
        };
        const auto refreshPages = [&ui, canvas, &sheets, &activeSheet, navigate, showWarning,
                                   canExportPdf = permissions.exportPdf](int page) {
            const QSignalBlocker numberBlocker(ui.pageNumber);
            const int count = canvas->pageCount();
            const auto &error = canvas->m_book->error();
            if (!sheets.isEmpty()) {
                if (const int index = canvas->m_book->errorSheetIndex(); index >= 0)
                    activeSheet = index;
                canvas->m_singleSheetPaper = effectiveSettings(sheets.at(activeSheet)).orientedSize();
            }
            showWarning(error.isEmpty() ? canvas->m_book->formatWarning() : error);
            ui.printReport->setEnabled(count > 0);
            ui.exportPdf->setEnabled(canExportPdf && count > 0);
            ui.pageNumber->setEnabled(count > 0);
            ui.pageNumber->setMaximum(qMax(1, count));
            ui.pageNumber->setValue(page + 1);
            ui.pageCount->setText(tr("din %1").arg(count));
            navigate();
        };
        canvas->setBook(initialBook ? *initialBook : makeBook());
        refreshCopy = [canvas, &activeSheet, makeBook, refreshPages] {
            const int oldFirst = canvas->m_book->firstPageOfSheet(activeSheet);
            const int offset = oldFirst >= 0 ? canvas->pageIndex() - oldFirst : 0;
            canvas->m_book = makeBook();
            const int first = canvas->m_book->firstPageOfSheet(activeSheet);
            const int next = canvas->m_book->firstPageOfSheet(activeSheet + 1);
            const int end = next >= 0 ? next : canvas->pageCount();
            refreshPages(end > first && first >= 0 ? qBound(first, first + offset, end - 1) : 0);
        };
        refreshPages(0);
        connect(ui.printReport, &QPushButton::clicked, &scope, [&dialog, canvas] {
            ReportPrint::showDialog(&dialog, *canvas->m_book, canvas->pageIndex() + 1);
        });
        if (permissions.exportPdf) {
            const auto exportPlain = [&dialog, canvas] { savePdf(&dialog, *canvas->m_book); };
            if (pdfMenuHandler) {
                auto *menu = new QMenu(ui.exportPdf);
                auto *plain = menu->addAction(tr("PDF simplu…"));
                plain->setObjectName(QStringLiteral("exportPlainPdf"));
                connect(plain, &QAction::triggered, &scope, exportPlain);
                pdfMenuHandler(*menu, [canvas] { return *canvas->m_book; });
                ui.exportPdf->setMenu(menu);
            } else {
                connect(ui.exportPdf, &QPushButton::clicked, &scope, exportPlain);
            }
        }
        if (hasSource) {
            const auto changeBandHeight = [&sheets, &activeSheet, refreshCopy](double height,
                                                                             bool header) {
                auto &sheet = sheets[activeSheet];
                auto settings = effectiveSettings(sheet);
                (header ? settings.header : settings.footer).height = height;
                sheet.settings = settings;
                refreshCopy();
            };
            connect(ui.headerHeight, &QDoubleSpinBox::valueChanged, &scope,
                    [changeBandHeight](double height) { changeBandHeight(height, true); });
            connect(ui.footerHeight, &QDoubleSpinBox::valueChanged, &scope,
                    [changeBandHeight](double height) { changeBandHeight(height, false); });
        }
        connect(ui.pageNumber, &QSpinBox::valueChanged, &scope, navigate);
        connect(ui.previousPage, &QToolButton::clicked, ui.pageNumber, &QSpinBox::stepDown);
        connect(ui.nextPage, &QToolButton::clicked, ui.pageNumber, &QSpinBox::stepUp);
        connect(new QShortcut(Qt::Key_PageUp, &dialog), &QShortcut::activated,
                ui.pageNumber, &QSpinBox::stepDown);
        connect(new QShortcut(Qt::Key_PageDown, &dialog), &QShortcut::activated,
                ui.pageNumber, &QSpinBox::stepUp);
        connect(ui.fitPage, &QPushButton::clicked, &scope, [canvas, zoom = ui.previewZoom] {
            const auto size = canvas->maximumViewportSize();
            const auto paper = canvas->documentSize();
            const double w = ReportUnits::pixels(paper.width(), canvas->logicalDpiX());
            const double h = ReportUnits::pixels(paper.height(), canvas->logicalDpiY());
            if (w > 0 && h > 0) {
                const double fit = qMin((size.width() - 2 * kMargin) / w, (size.height() - 2 * kMargin) / h);
                zoom->setValue(qFloor(qBound(1.0, fit * 100, 400.0)));
            }
        });
        QTimer::singleShot(0, ui.fitPage, &QPushButton::click);
    } else {
        refreshCopy = [canvas, rebuildRenderer, updateDimensions, showWarning] {
            rebuildRenderer();
            showWarning(canvas->m_renderer->formatWarning());
            canvas->updateRanges();
            updateDimensions();
        };
        showWarning(canvas->m_renderer->formatWarning());
        if (permissions.exportPdf) {
            connect(ui.exportPdf, &QPushButton::clicked, &scope, [&dialog, makeBook] {
                savePdf(&dialog, makeBook());
            });
        }
        connect(ui.printReport, &QPushButton::clicked, &scope, [&dialog, makeBook] {
            ReportPrint::showDialog(&dialog, makeBook());
        });
    }
    if (hasSource) {
        connect(ui.editPageLayout, &QPushButton::clicked, &scope,
                [&dialog, canvas, &sheets, &activeSheet, paged, permissions, &title, refreshCopy,
                 &settingsHandler] {
                    auto &sheet = sheets[activeSheet];
                    const auto fonts = sheet.document.root.value("fonts").toArray();
                    const double width = paged
                        ? ReportRenderer(sheet.document, sheet.parameters, sheet.images, sheet.fallback)
                              .sizeMm().width()
                        : canvas->m_renderer->sizeMm().width();
                    if (const auto edited = PageSettingsDialog::edit(
                            &dialog, effectiveSettings(sheet), fonts, width)) {
                        sheet.settings = *edited;
                        if (settingsHandler) {
                            if (const auto replacement = settingsHandler(activeSheet, *edited)) {
                                sheets = replacement->sourceSheets();
                                activeSheet = qMin(activeSheet, int(sheets.size()) - 1);
                            }
                        }
                        if (!paged)
                            showPreview(&dialog, sheets, true, permissions, title);
                        refreshCopy();
                    }
                });
    }
    if (canEditCopy) {
        connect(ui.editPrintCopy, &QPushButton::clicked, &scope,
                [&dialog, &sheets, &activeSheet, refreshCopy] {
                    if (editPrintCopy(&dialog, sheets[activeSheet]))
                        refreshCopy();
                });
    }
    canvas->updateRanges();
    updateDimensions();
    auto *zoom = ui.previewZoom;
    connect(zoom, &QSpinBox::valueChanged, canvas, &ReportPreviewWidget::setZoom);
    connect(ui.zoomIn, &QToolButton::clicked, zoom, &QSpinBox::stepUp);
    connect(ui.zoomOut, &QToolButton::clicked, zoom, &QSpinBox::stepDown);
    connect(ui.actualSize, &QPushButton::clicked, zoom, [zoom] { zoom->setValue(100); });
    connect(ui.fitWidth, &QPushButton::clicked, canvas, [canvas, zoom] {
        const double width = ReportUnits::pixels(canvas->documentSize().width(), canvas->logicalDpiX());
        if (width > 0)
            zoom->setValue(qFloor(qBound(double(zoom->minimum()), (canvas->viewport()->width() - 2 * kMargin) * 100.0 / width, 400.0)));
    });
    connect(ui.closePreview, &QPushButton::clicked, &dialog, &QDialog::accept);
    auto *plus = new QShortcut(QKeySequence::ZoomIn, &dialog);
    auto *minus = new QShortcut(QKeySequence::ZoomOut, &dialog);
    connect(plus, &QShortcut::activated, zoom, &QSpinBox::stepUp);
    connect(minus, &QShortcut::activated, zoom, &QSpinBox::stepDown);
    canvas->setFocus();
    dialog.exec();
}
