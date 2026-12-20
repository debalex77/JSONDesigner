#pragma once
#include "reportbook.h"
#include <QAbstractScrollArea>
#include <QMap>
#include <functional>
#include <optional>

class QMenu;
class ReportTableView;

// Permisiunile sunt furnizate de aplicația gazdă pentru fiecare previzualizare.
struct ReportPreviewPermissions {
    bool editPrintCopy = true;
    bool exportPdf = true;
    bool exportXlsx = true;
};

// Apelat după „Aplică” în setările paginii, cu indicele foii de la zero. Gazda poate
// întoarce un registru recompus, de exemplu cu altă machetă pentru noua orientare;
// fără rezultat, setările se aplică numai foii.
using ReportPageSettingsHandler =
    std::function<std::optional<ReportBook>(int sheet, const ReportPageSettings &settings)>;

// Adaugă acțiunile gazdei în meniul butonului PDF, după exportul simplu. `book` dă
// registrul afișat, cu modificările din copia de tipar, și este valabil cât timp
// fereastra este deschisă.
using ReportPdfMenuHandler =
    std::function<void(QMenu &menu, const std::function<ReportBook()> &book)>;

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

    // Întorc setările finale numai dacă diferă de cele de la deschidere.
    static std::optional<ReportPageSettings> showDocument(
        QWidget *parent, const ReportTableView &view, const ReportEngine::Parameters &values = {},
        ReportPreviewPermissions permissions = {}, const QString &title = {});
    static std::optional<ReportPageSettings> showDocument(
        QWidget *parent, const ReportDocument &document, const ReportRenderer::Images &images = {},
        const ReportEngine::Parameters &values = {},
        const QFont &fallback = QFont(QStringLiteral("Arial"), 10),
        ReportPreviewPermissions permissions = {}, const QString &title = {},
        const std::optional<ReportPageSettings> &settings = std::nullopt);
    static void printDocument(QWidget *parent, const ReportTableView &view,
                              const ReportEngine::Parameters &values = {});
    static void exportPdf(QWidget *parent, const ReportTableView &view,
                          const ReportEngine::Parameters &values = {});
    static void exportXlsx(QWidget *parent, const ReportTableView &view,
                           const ReportEngine::Parameters &values = {});
    static std::optional<ReportPageSettings> showPages(
        QWidget *parent, const ReportTableView &view, const ReportEngine::Parameters &values = {},
        ReportPreviewPermissions permissions = {}, const QString &title = {});
    // Setările furnizate înlocuiesc setările documentului numai în previzualizare și în ieșirile ei.
    static std::optional<ReportPageSettings> showPages(
        QWidget *parent, ReportDocument document,
        const std::optional<ReportPageSettings> &settings = std::nullopt,
        const ReportRenderer::Images &images = {}, const ReportEngine::Parameters &values = {},
        const QFont &fallback = QFont(QStringLiteral("Arial"), 10),
        ReportPreviewPermissions permissions = {}, const QString &title = {});
    // Întoarce numai foile cu setări schimbate; cheile sunt indicii foilor de la zero.
    // Dacă gazda a recompus registrul, schimbările se raportează la ultimul primit, iar
    // modificările făcute în copia de tipar se pierd.
    static QMap<int, ReportPageSettings> showPages(
        QWidget *parent, const ReportBook &book, ReportPreviewPermissions permissions = {},
        const ReportPageSettingsHandler &settingsHandler = {},
        const ReportPdfMenuHandler &pdfMenuHandler = {});
    [[nodiscard]] int zoom() const { return m_zoom; }
    [[nodiscard]] QSizeF documentSize() const;
    void setZoom(int percent);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    static void savePdf(QWidget *parent, const ReportBook &book);
    static void exportXlsx(QWidget *parent, const QList<ReportBook::Sheet> &sheets);
    static void showPreview(QWidget *parent, QList<ReportBook::Sheet> &sheets, bool paged,
                            ReportPreviewPermissions permissions, const QString &title,
                            const ReportBook *initialBook = nullptr,
                            const ReportPageSettingsHandler &settingsHandler = {},
                            const ReportPdfMenuHandler &pdfMenuHandler = {});
    std::optional<ReportBook> m_book;
    QSizeF m_singleSheetPaper{0, 0};
    int m_pageIndex = 0;
    std::optional<ReportRenderer> m_renderer;
    int m_zoom = 100;
    [[nodiscard]] QSizeF pixelSize() const;
    void updateRanges();
};
