#pragma once
#include <QJsonObject>
#include <QMarginsF>
#include <QPageLayout>
#include <QSizeF>

struct ReportPageBand {
    bool enabled = false;
    double height = 10;
    QString left, center, right;
    int font = 0;

    bool operator==(const ReportPageBand &) const = default;
};

struct ReportPageSettings {

    QString paperSize = QStringLiteral("A4");
    bool landscape = false;
    QSizeF size{210, 297};
    QMarginsF margins{15, 10, 15, 10};
    double scale = 100;
    bool fitToWidth = false;
    ReportPageBand header;
    ReportPageBand footer{false, 10, {}, QStringLiteral("Pagina [Page] din [Pages]"), {}, 0};
    bool fitToPage = false;
    bool centerHorizontally = false;
    bool centerVertically = false;

    bool operator==(const ReportPageSettings &) const = default;

    [[nodiscard]] static QSizeF standardSize(const QString &paper, bool landscape);
    [[nodiscard]] static QPageLayout fullPageLayout(QSizeF orientedSize);
    [[nodiscard]] static ReportPageSettings fromJson(const QJsonObject &page);
    [[nodiscard]] static QString invalidField(const QJsonObject &page, qsizetype fontCount = -1);
    [[nodiscard]] QJsonObject toJson(QJsonObject page = {}) const;
    [[nodiscard]] QSizeF orientedSize() const;
    [[nodiscard]] QSizeF printableSize() const;
    [[nodiscard]] double bodyHeight() const;
    [[nodiscard]] double widthLimit(double documentWidth) const;
};
