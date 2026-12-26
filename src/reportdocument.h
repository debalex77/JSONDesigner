#pragma once
#include "reporttypes.h"
#include <QBitArray>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QRect>
#include <optional>

class ReportDocument {
  public:

    static constexpr int kMaxRows = 100000;
    static constexpr int kMaxColumns = 16384;

    // section
    [[nodiscard]] static ReportDocument create(int rowCount, int columnCount,
                                               double rowHeight, double columnWidth);
    [[nodiscard]] QList<double> sectionSizes(Qt::Orientation axis) const;
    bool setSectionSizes(Qt::Orientation axis, const QBitArray &sections,
                         const QList<double> &sizes);

    QJsonObject root;
    QJsonArray cells;
    QHash<QPair<int, int>, int> positions;
    int rows = 0;

    [[nodiscard]] QStringList warnings() const;

    //--- area
    [[nodiscard]] ReportAreaSettings areaSettings(const QString &name) const;
    [[nodiscard]] static QString areaKey(Qt::Orientation axis);
    [[nodiscard]] QList<SectionArea> areas(Qt::Orientation axis) const;
    [[nodiscard]] QString updateArea(const QString &original, const SectionArea &area,
                                     Qt::Orientation axis,
                                     std::optional<ReportAreaSettings> settings = {});
    [[nodiscard]] QList<ReportArea> areas() const;

    //--- image
    [[nodiscard]] QString updateImage(int index, const QString &name, const QRect &bounds);
    bool removeImage(int index);
    [[nodiscard]] bool removeArea(const QString &name, Qt::Orientation axis = Qt::Vertical);

    [[nodiscard]] QString updateArea(const QString &original, const ReportArea &area);
    [[nodiscard]] QList<ReportImage> images() const;

    //--- column, cell, row
    int columns() const { return root["columns"].toArray().size(); }
    QJsonObject cell(int row, int col) const;
    [[nodiscard]] static QJsonObject defaultCell(int row, int col);
    [[nodiscard]] QJsonObject cellOrDefault(int row, int col) const;
    void setField(int row, int col, const QString &key, QJsonValue value);

    QJsonObject json() const;

    //--- section
    bool changeSection(Qt::Orientation orientation, int at, bool insert);
    [[nodiscard]] bool canChangeSections(Qt::Orientation orientation, const QBitArray &sections,
                                         bool insert) const;
    [[nodiscard]] bool changeSections(Qt::Orientation orientation, const QBitArray &sections,
                                      bool insert);
    QString merge(const QRect &rect);

  private:
    void reindex();
};

namespace ReportSerializer
{

    [[nodiscard]] QString validateCellBlock(const QJsonArray &cells, const QJsonArray &fonts, QSize size);
    QString load(const QString &path, ReportDocument &out);
    // Aceeași citire și verificare, pentru machetele păstrate de aplicația gazdă.
    [[nodiscard]] QString fromJson(const QByteArray &json, ReportDocument &out);
    QString save(const QString &path, const ReportDocument &doc);
    // Aceleași verificări ca la salvarea în fișier; `json` rămâne neschimbat la eroare.
    [[nodiscard]] QString toJson(const ReportDocument &doc, QByteArray &json);

}
