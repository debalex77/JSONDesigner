#pragma once
#include "reportdocument.h"
#include "reportengine.h"
#include "reportnumberformat.h"
#include <QImage>
#include <QTableView>
#include <QUndoStack>
#include <optional>

class ReportTableModel : public QAbstractTableModel {
    Q_OBJECT

public:
    ReportDocument doc;
    void setPreview(const ReportEngine::Parameters &values);
    void setPrintCopy(const ReportEngine::Parameters &values);
    bool isPreview() const { return m_preview.has_value() && !m_editPrintCopy; }
    int rowCount(const QModelIndex &p = {}) const override { return p.isValid() ? 0 : doc.rows; }
    int columnCount(const QModelIndex &p = {}) const override {
        return p.isValid() ? 0 : doc.columns();
    }
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if (role == Qt::DisplayRole)
            return section;
        return QAbstractTableModel::headerData(section, orientation, role);
    }
    QVariant data(const QModelIndex &, int) const override;
    Qt::ItemFlags flags(const QModelIndex &i) const override {
        auto base = QAbstractTableModel::flags(i);
        return isPreview() ? base : base | Qt::ItemIsEditable;
    }
    bool setData(const QModelIndex &, const QVariant &, int role = Qt::EditRole) override;
    void replace(ReportDocument d) {
        beginResetModel();
        m_preview.reset();
        m_editPrintCopy = false;
        doc = std::move(d);
        endResetModel();
    }

private:
    std::optional<ReportEngine::Parameters> m_preview;
    bool m_editPrintCopy = false;
};

//-----------------------------------------------------------------------------

struct CellFormatChanges {
    std::optional<ReportNumberFormat> numberFormat;
    QMap<QString, ReportNumberFormat> parameterFormats;
    std::optional<QString> templateLocale;
    QJsonObject font;
    QJsonObject fields;
    QJsonObject borders;
    bool applyTo(ReportDocument &doc, int row, int column, const QFont &base) const;
};

class ReportHeaderView;

struct ReportPageSettings;
class ReportTableView : public QTableView {
    Q_OBJECT

public:
    ReportTableModel table;
    explicit ReportTableView(QWidget *parent = nullptr);

    QUndoStack history;
    QString updateImage(int index, const QString &name, const QRect &bounds);
    void removeImage(int index);
    void copyDisplaySettings(const ReportTableView &source);
    [[nodiscard]] const QHash<QString, QImage> &imagePreviews() const { return m_previews; }
    [[nodiscard]] const QFont &baseFont() const { return m_baseFont; }
    void setImagePreview(const QString &name, const QImage &image);
    void setImagesVisible(bool visible);
    void focusImage(int index);

    [[nodiscard]] bool removeArea(const QString &name, Qt::Orientation axis = Qt::Vertical);
    QString updateArea(const QString &original, const ReportArea &area);
    QString updateArea(const QString &original, const SectionArea &area, Qt::Orientation axis,
                       std::optional<ReportAreaSettings> settings = {});
    void highlightArea(const QString &name, Qt::Orientation axis = Qt::Vertical);
    void fitReport();
    void enablePageGuides();
    void setPageSettings(const ReportPageSettings &settings);
    [[nodiscard]] double documentWidth() const;
    [[nodiscard]] double printableLimit() const { return m_limit; }
    [[nodiscard]] int rulerPosition(Qt::Orientation axis, double mm) const;
    [[nodiscard]] double sectionStart(Qt::Orientation axis, int index) const;

    void setZoom(int percent);
    int zoom() const { return m_zoom; }

    enum class PasteMode { All, Content, Formatting };
    void clearCells(PasteMode mode);
    QString cutSelection();
    QString copySelection() const;
    [[nodiscard]] QString pasteSpecial(PasteMode mode);
    QString pasteSelection();

    QString mergeSelection();
    void splitCell();
    void changeSection(Qt::Orientation orientation, bool insert);
    void display(ReportDocument d);
    void displayPrintCopy(const ReportDocument &document, const ReportEngine::Parameters &values,
                          const QHash<QString, QImage> &images, const QFont &fallback);
    void commitCurrentEdit();

    enum class BorderTarget {
        Left,
        Right,
        Top,
        Bottom,
        Outline,
        All,
        InsideHorizontal,
        InsideVertical,
        Clear
    };

    [[nodiscard]] QString applyBorder(BorderTarget target, ReportBorder style);
    [[nodiscard]] bool setFontFamily(const QString &family);
    [[nodiscard]] bool setFontSize(double points);
    [[nodiscard]] bool adjustFontSize(int delta);
    bool setFontStyle(const QString &property, bool enabled);
    void showFormatSample(ReportDocument sample, const CellFormatChanges &changes);
    void applyFormatChanges(const CellFormatChanges &changes);
    void applyCellFormat(const QJsonObject &source);
    void formatSelection(const QString &field, const QJsonValue &value);

signals:
    void guidesChanged();
    void areaClicked(const QString &name, Qt::Orientation axis);

private:
    bool changeFont(const QString &property, const QJsonValue &value, bool relative = false);
    [[nodiscard]] QBitArray selectedSections(Qt::Orientation orientation) const;
    void sectionResized(QHeaderView *header, int index, int size);
    void resizeSections(QHeaderView *header, const QBitArray &sections, double mm);
    void fitSections(QHeaderView *header, const QBitArray &sections);
    void editSectionSize(QHeaderView *header, const QBitArray &sections, int section);
    void showSectionMenu(QHeaderView *header, const QPoint &point);
    void changeSections(Qt::Orientation orientation, const QBitArray &sections, bool insert,
                        QPoint position);
    [[nodiscard]] QString copyBlock(QRect *cutBlock) const;
    void commitBlock(const ReportDocument &result, const QRect &block, bool spansChanged);
    [[nodiscard]] QString pasteCells(const QByteArray &bytes, const QModelIndex &target,
                                     PasteMode mode);

    ReportHeaderView *m_areaHeader;
    ReportHeaderView *m_columnHeader;
    Qt::Orientation m_activeAxis = Qt::Vertical;
    QHash<QString, QImage> m_previews;
    int m_activeImage = -1;
    bool m_imagesVisible = true;
    void translateHeaders();
    void changeEvent(QEvent *event) override;
    void paintImages();
    void paintEvent(QPaintEvent *event) override;
    int m_firstSection = -1, m_lastSection = -1;
    int m_zoom = 100;
    QFont m_baseFont;
    bool m_guidesEnabled = false;
    QList<double> m_columnStarts, m_rowStarts;
    double m_limit = 0;
    void updatePageGuide();
    bool m_dragging = false;
    void recordDimensions();
    void applyDimensions(bool automaticOnly = false);
    QList<double> fittedSizes(Qt::Orientation axis, const QBitArray &sections) const;
    bool m_scaling = false;
    bool loading = false;
    ReportDocument previous;

    void restore(const ReportDocument &doc, QPoint position);
    void record(const QModelIndex &first = {}, const QModelIndex &last = {});
};
