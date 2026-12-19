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

void ReportPreviewWidget::showDocument(QWidget *parent, const ReportTableView &view,
                                       const ReportEngine::Parameters &values,
                                       ReportPreviewPermissions permissions)
{
    showDocument(parent, view.table.doc, view.imagePreviews(), values, view.baseFont(), permissions);
}

void ReportPreviewWidget::showDocument(QWidget *parent, const ReportDocument &document,
                                       const ReportRenderer::Images &images,
                                       const ReportEngine::Parameters &values, const QFont &fallback,
                                       ReportPreviewPermissions permissions)
{
    ReportBook::Sheet sheet{document, {}, images, values, fallback};
    showPreview(parent, &sheet, false, permissions);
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
    exportXlsx(parent, view.table.doc, values, view.baseFont(), view.imagePreviews());
}

void ReportPreviewWidget::exportXlsx(QWidget *parent, const ReportDocument &document,
                                    const ReportEngine::Parameters &values, const QFont &fallback,
                                    const ReportRenderer::Images &images)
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
        const auto error = ReportXlsx::save(path, document, values, fallback, images);
        if (error.isEmpty())
            return;
        QMessageBox::warning(parent, title, error);
    }
}

void ReportPreviewWidget::showPages(QWidget *parent, const ReportTableView &view,
                                    const ReportEngine::Parameters &values,
                                    ReportPreviewPermissions permissions)
{
    showPages(parent, view.table.doc, std::nullopt, view.imagePreviews(), values, view.baseFont(),
              permissions);
}

void ReportPreviewWidget::showPages(QWidget *parent, ReportDocument document,
                                    const std::optional<ReportPageSettings> &settings,
                                    const ReportRenderer::Images &images,
                                    const ReportEngine::Parameters &values, const QFont &fallback,
                                    ReportPreviewPermissions permissions)
{
    ReportBook::Sheet sheet{std::move(document), settings, images, values, fallback};
    showPreview(parent, &sheet, true, permissions);
}

void ReportPreviewWidget::showPages(QWidget *parent, const ReportBook &book,
                                    ReportPreviewPermissions permissions)
{
    showPreview(parent, &book, true, permissions);
}

void ReportPreviewWidget::showPreview(QWidget *parent,
                                      std::variant<ReportBook::Sheet *, const ReportBook *> source,
                                      bool paged, ReportPreviewPermissions permissions)
{
    const auto *sheetSource = std::get_if<ReportBook::Sheet *>(&source);
    auto *sheet = sheetSource ? *sheetSource : nullptr;
    if (sheet && (!sheet->document.rows || !sheet->document.columns()))
        return;
    QDialog dialog(parent);
    Ui::DocumentPreview ui;
    ui.setupUi(&dialog);
    setupPreviewIcons(ui);
    auto *canvas = ui.canvas;
    const auto rebuildRenderer = [canvas, sheet] {
        canvas->m_renderer.emplace(sheet->document, sheet->parameters, sheet->images, sheet->fallback);
    };
    if (sheet)
        rebuildRenderer();
    else
        canvas->setBook(*std::get<const ReportBook *>(source));
    const bool canExportXlsx = sheet && permissions.exportXlsx;
    const bool canEditCopy = sheet && permissions.editPrintCopy;
    ui.exportPdf->setVisible(permissions.exportPdf);
    ui.exportPdf->setEnabled(permissions.exportPdf);
    ui.exportXlsx->setVisible(canExportXlsx);
    ui.exportXlsx->setEnabled(canExportXlsx);
    ui.editPrintCopy->setVisible(canEditCopy);
    ui.editPrintCopy->setEnabled(canEditCopy);
    if (canExportXlsx) {
        connect(ui.exportXlsx, &QPushButton::clicked, &dialog, [&dialog, sheet] {
            exportXlsx(&dialog, sheet->document, sheet->parameters, sheet->fallback, sheet->images);
        });
    }
    if (sheet)
        ui.pageError->setText(canvas->m_renderer->formatWarning());
    ui.previousPage->setVisible(paged);
    ui.pageNumber->setVisible(paged);
    ui.pageCount->setVisible(paged);
    ui.nextPage->setVisible(paged);
    ui.editPageLayout->setVisible(sheet);
    ui.temporary->setVisible(sheet);
    ui.headerHeight->hide();
    ui.footerHeight->hide();
    ui.fitPage->setVisible(paged);
    ui.pageError->setVisible(!ui.pageError->text().isEmpty());
    const auto updateDimensions = [&ui, canvas, locale = dialog.locale()] {
        const auto mm = canvas->documentSize();
        ui.dimensions->setText(QStringLiteral("%1 × %2 mm").arg(locale.toString(mm.width(), 'f', 2),
                                                               locale.toString(mm.height(), 'f', 2)));
    };
    ReportPageSettings settings;
    std::function<void()> refreshCopy;
    QObject scope;
    ui.printReport->setShortcut(QKeySequence::Print);
    if (sheet)
        settings = sheet->settings.value_or(
            ReportPageSettings::fromJson(sheet->document.root.value("page").toObject()));
    if (paged) {
        dialog.setWindowTitle(tr("Previzualizare pe pagini"));
        ui.previewZoom->setMinimum(1);
        const auto navigate = [&ui, canvas, updateDimensions] {
            canvas->setPageIndex(ui.pageNumber->value() - 1);
            ui.previousPage->setEnabled(canvas->pageIndex() > 0);
            ui.nextPage->setEnabled(canvas->pageIndex() + 1 < canvas->pageCount());
            updateDimensions();
        };
        const auto refreshPages = [&ui, canvas, navigate, canExportPdf = permissions.exportPdf] {
            const int count = canvas->pageCount();
            const auto &error = canvas->m_book->error();
            ui.pageError->setText(error.isEmpty() ? canvas->m_book->formatWarning() : error);
            ui.pageError->setVisible(!ui.pageError->text().isEmpty());
            ui.printReport->setEnabled(count > 0);
            ui.exportPdf->setEnabled(canExportPdf && count > 0);
            ui.pageNumber->setEnabled(count > 0);
            ui.pageNumber->setMaximum(qMax(1, count));
            ui.pageCount->setText(tr("din %1").arg(count));
            navigate();
        };
        connect(ui.printReport, &QPushButton::clicked, &scope, [&dialog, canvas] {
            ReportPrint::showDialog(&dialog, *canvas->m_book, canvas->pageIndex() + 1);
        });
        if (permissions.exportPdf) {
            connect(ui.exportPdf, &QPushButton::clicked, &scope, [&dialog, canvas] {
                savePdf(&dialog, *canvas->m_book);
            });
        }
        if (sheet) {
            const auto recalculate = [canvas, sheet, &settings, refreshPages,
                                      timestamp = QDateTime::currentDateTime()] {
                canvas->m_singleSheetPaper = settings.orientedSize();
                const ReportPagination plan(sheet->document, *canvas->m_renderer,
                                            sheet->parameters, timestamp, settings);
                canvas->m_book.emplace(*canvas->m_renderer, plan);
                refreshPages();
            };
            refreshCopy = recalculate;
            const auto updateBandControls = [&ui, &settings] {
                const QSignalBlocker headerBlocker(ui.headerHeight);
                const QSignalBlocker footerBlocker(ui.footerHeight);
                ui.headerHeight->setValue(settings.header.height);
                ui.footerHeight->setValue(settings.footer.height);
                ui.headerHeight->setVisible(settings.header.enabled);
                ui.footerHeight->setVisible(settings.footer.enabled);
            };
            updateBandControls();
            recalculate();
            connect(ui.headerHeight, &QDoubleSpinBox::valueChanged, &scope,
                    [&settings, recalculate](double height) {
                        settings.header.height = height;
                        recalculate();
                    });
            connect(ui.footerHeight, &QDoubleSpinBox::valueChanged, &scope,
                    [&settings, recalculate](double height) {
                        settings.footer.height = height;
                        recalculate();
                    });
            connect(ui.editPageLayout, &QPushButton::clicked, &scope,
                    [&dialog, canvas, sheet, &settings, updateBandControls, recalculate] {
                        const auto fonts = sheet->document.root.value("fonts").toArray();
                        if (const auto edited = PageSettingsDialog::edit(
                                &dialog, settings, fonts, canvas->m_renderer->sizeMm().width())) {
                            settings = *edited;
                            updateBandControls();
                            recalculate();
                        }
                    });
        } else {
            refreshPages();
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
    } else if (sheet) {
        refreshCopy = [&ui, canvas, updateDimensions] {
            ui.pageError->setText(canvas->m_renderer->formatWarning());
            ui.pageError->setVisible(!ui.pageError->text().isEmpty());
            canvas->updateRanges();
            updateDimensions();
        };
        const auto bookForOutput = [canvas, sheet, &settings] {
            const auto &renderer = *canvas->m_renderer;
            const ReportPagination plan(sheet->document, renderer, sheet->parameters,
                                        QDateTime::currentDateTime(), settings);
            return ReportBook(renderer, plan);
        };
        if (permissions.exportPdf) {
            connect(ui.exportPdf, &QPushButton::clicked, &scope, [&dialog, bookForOutput] {
                savePdf(&dialog, bookForOutput());
            });
        }
        connect(ui.printReport, &QPushButton::clicked, &scope, [&dialog, bookForOutput] {
            ReportPrint::showDialog(&dialog, bookForOutput());
        });
        connect(ui.editPageLayout, &QPushButton::clicked, &scope,
                [&dialog, canvas, sheet, &settings, rebuildRenderer, refreshCopy, permissions] {
                    const auto fonts = sheet->document.root.value("fonts").toArray();
                    if (const auto edited = PageSettingsDialog::edit(
                            &dialog, settings, fonts, canvas->m_renderer->sizeMm().width())) {
                        sheet->settings = *edited;
                        showPreview(&dialog, sheet, true, permissions);
                        settings = *sheet->settings;
                        rebuildRenderer();
                        refreshCopy();
                    }
                });
    }
    if (canEditCopy) {
        connect(ui.editPrintCopy, &QPushButton::clicked, &scope,
                [&dialog, sheet, rebuildRenderer, refreshCopy] {
                    if (editPrintCopy(&dialog, *sheet)) {
                        rebuildRenderer();
                        refreshCopy();
                    }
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
    if (sheet)
        sheet->settings = settings;
}
