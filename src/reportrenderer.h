#pragma once
#include "reportengine.h"
#include <QFont>
#include <QImage>
#include <QPainter>

class ReportPagination;

// Geometria este calculată o singură dată pentru un document continuu.
class ReportRenderer {
public:
    using Images = QHash<QString, QImage>;
    explicit ReportRenderer(const ReportDocument &document,
                            const ReportEngine::Parameters &parameters = {},
                            const Images &images = {},
                            const QFont &fallback = QFont(QStringLiteral("Arial"), 10));
    [[nodiscard]] const QString &formatWarning() const { return m_formatWarning; }
    [[nodiscard]] QSizeF sizeMm() const;
    [[nodiscard]] QRectF cellRectMm(const QRect &cells) const;
    void paint(QPainter &painter, QPointF origin = {}, double zoom = 1.0) const;

    void paintPage(QPainter &painter, const ReportPagination &plan, int index,
                   QPointF origin = {}, double zoom = 1.0) const;

    [[nodiscard]] static QFont fontFromJson(const QJsonObject &fields);
    [[nodiscard]] static Qt::Alignment alignment(const QJsonObject &fields);
    static void drawBorders(QPainter &painter, const QRectF &bounds, const QJsonObject &borders,
                            double scale);

private:
    friend class ReportBook;
    void paintPage(QPainter &painter, const ReportPagination &plan, int index,
                   int pageOffset, int totalPages, QPointF origin, double zoom) const;

    struct Cell {
        QRectF rect;
        QJsonObject fields;
        QString text;
        int font;
        double textWidth = 0;
    };
    struct Image {
        QRectF rect;
        QImage data;
    };
    QString m_formatWarning;
    QList<double> m_x, m_y;
    QList<QFont> m_fonts;
    QList<Cell> m_cells;
    QList<Image> m_images;
    double m_maxHeight = 0;
};
