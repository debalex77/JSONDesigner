#pragma once
#include "reportpagesettings.h"
#include "reportrenderer.h"
#include <QDateTime>

class ReportPagination {
public:

    struct Fragment {
        QRect cells;
        QRectF sourceMm;
        QRectF targetMm;
        bool repeated = false;
    };

    struct Page {
        int number = 0;
        QSizeF paperMm;
        QRectF headerMm, footerMm;
        ReportPageBand header, footer;
        QList<Fragment> fragments;
    };

    explicit ReportPagination(const ReportDocument &document, const ReportRenderer &renderer,
                              const ReportEngine::Parameters &parameters = {},
                              const QDateTime &timestamp = QDateTime::currentDateTime());
    ReportPagination(const ReportDocument &document, const ReportRenderer &renderer,
                     const ReportEngine::Parameters &parameters, const QDateTime &timestamp,
                     const ReportPageSettings &settings);

    [[nodiscard]] const QString &error() const { return m_error; }
    [[nodiscard]] QRect errorCells() const { return m_errorCells; }
    [[nodiscard]] int pageCount() const;
    [[nodiscard]] double scale() const { return m_scale; }
    [[nodiscard]] QSizeF paperSize() const { return m_settings.size; }

    // Indicele începe de la zero. Numărul afișat pe pagină începe de la unu.
    [[nodiscard]] Page page(int index) const;

private:
    friend class ReportBook;
    friend class ReportRenderer;
    [[nodiscard]] Page page(int index, int pageOffset, int totalPages) const;

    struct Slice {
        int first;
        int last;
        double start;
        double length;
        int repeatedCount = 0;
    };

    ReportPageSettings m_settings;
    ReportEngine::Parameters m_parameters;
    double m_scale = 1;
    QList<Slice> m_rows, m_columns, m_repeated;
    QString m_error;
    QRect m_errorCells;
};
