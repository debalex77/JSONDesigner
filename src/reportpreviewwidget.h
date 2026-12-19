#pragma once
#include "reportbook.h"
#include <QAbstractScrollArea>
#include <optional>
#include <variant>

class ReportTableView;

// Permisiunile sunt furnizate de aplicația gazdă pentru fiecare previzualizare.
struct ReportPreviewPermissions {
    bool editPrintCopy = true;
    bool exportPdf = true;
    bool exportXlsx = true;
};

class ReportPreviewWidget final : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit ReportPreviewWidget(QWidget *parent = nullptr);
    // Reține o copie a raportului și revine la prima pagină, fără a schimba zoomul.
    void setBook(const ReportBook &book);
    [[nodiscard]] int pageCount() const { return m_book ? m_book->pageCount() : 0; }
    // Indice global de la zero. Fără pagini, indicele rămâne zero.
    [[nodiscard]] int pageIndex() const { return m_pageIndex; }
    void setPageIndex(int index);

    static void showDocument(QWidget *parent, const ReportTableView &view,
                             const ReportEngine::Parameters &values = {},
                             ReportPreviewPermissions permissions = {});
    static void showDocument(QWidget *parent, const ReportDocument &document,
                             const ReportRenderer::Images &images = {},
                             const ReportEngine::Parameters &values = {},
                             const QFont &fallback = QFont(QStringLiteral("Arial"), 10),
                             ReportPreviewPermissions permissions = {});
    static void printDocument(QWidget *parent, const ReportTableView &view,
                              const ReportEngine::Parameters &values = {});
    static void exportPdf(QWidget *parent, const ReportTableView &view,
                          const ReportEngine::Parameters &values = {});
    static void exportXlsx(QWidget *parent, const ReportTableView &view,
                           const ReportEngine::Parameters &values = {});
    static void showPages(QWidget *parent, const ReportTableView &view,
                          const ReportEngine::Parameters &values = {},
                          ReportPreviewPermissions permissions = {});
    // Setările furnizate înlocuiesc setările documentului numai în previzualizare și în ieșirile ei.
    static void showPages(QWidget *parent, ReportDocument document,
                          const std::optional<ReportPageSettings> &settings = std::nullopt,
                          const ReportRenderer::Images &images = {},
                          const ReportEngine::Parameters &values = {},
                          const QFont &fallback = QFont(QStringLiteral("Arial"), 10),
                          ReportPreviewPermissions permissions = {});
    static void showPages(QWidget *parent, const ReportBook &book,
                          ReportPreviewPermissions permissions = {});
    [[nodiscard]] int zoom() const { return m_zoom; }
    [[nodiscard]] QSizeF documentSize() const;
    void setZoom(int percent);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    static void savePdf(QWidget *parent, const ReportBook &book);
    static void exportXlsx(QWidget *parent, const ReportDocument &document,
                           const ReportEngine::Parameters &values, const QFont &fallback,
                           const ReportRenderer::Images &images);
    static void showPreview(QWidget *parent, std::variant<ReportBook::Sheet *, const ReportBook *> source,
                            bool paged, ReportPreviewPermissions permissions);
    std::optional<ReportBook> m_book;
    QSizeF m_singleSheetPaper{0, 0};
    int m_pageIndex = 0;
    std::optional<ReportRenderer> m_renderer;
    int m_zoom = 100;
    [[nodiscard]] QSizeF pixelSize() const;
    void updateRanges();
};
