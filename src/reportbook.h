#pragma once
#include "reportpagination.h"
#include <optional>

// Planul în memorie al unui raport tipăribil. Fiecare foaie are propria grilă.
class ReportBook {
public:
    struct Sheet {
        ReportDocument document;
        std::optional<ReportPageSettings> settings;
        ReportRenderer::Images images;
        ReportEngine::Parameters parameters;
        QFont fallback = QFont(QStringLiteral("Arial"), 10);
    };

    explicit ReportBook(const QList<Sheet> &sheets,
                        const QDateTime &timestamp = QDateTime::currentDateTime());
    ReportBook(const ReportRenderer &renderer, const ReportPagination &plan);

    // Metadată pentru export și tipărire; nu se scrie în machetă.
    [[nodiscard]] const QString &title() const { return m_title; }
    void setTitle(const QString &title) { m_title = title; }
    [[nodiscard]] const QString &error() const { return m_error; }
    [[nodiscard]] const QString &formatWarning() const { return m_formatWarning; }
    [[nodiscard]] int pageCount() const { return m_error.isEmpty() ? m_pageCount : 0; }
    [[nodiscard]] bool hasSingleSheet() const { return m_sheets.size() == 1; }
    // Gol pentru un registru construit numai din renderer și plan.
    [[nodiscard]] const QList<Sheet> &sourceSheets() const { return m_sourceSheets; }
    [[nodiscard]] int sheetIndexForPage(int index) const;
    [[nodiscard]] int firstPageOfSheet(int index) const;
    // Indice global de la zero, indiferent de foaia pe care se află pagina.
    [[nodiscard]] QSizeF paperSize(int index) const;
    [[nodiscard]] ReportPagination::Page page(int index) const;
    void paintPage(QPainter &painter, int index, QPointF origin = {}, double zoom = 1.0) const;

private:
    struct PlannedSheet {
        int first;
        ReportRenderer renderer;
        ReportPagination plan;
    };

    [[nodiscard]] const PlannedSheet *sheetAt(int index) const;

    QList<Sheet> m_sourceSheets;
    QList<PlannedSheet> m_sheets;
    int m_pageCount = 0;
    QString m_title;
    QString m_error;
    QString m_formatWarning;
};
