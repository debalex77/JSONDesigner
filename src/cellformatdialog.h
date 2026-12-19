#pragma once
#include "reporttable.h"
#include <QDialog>
#include <QSet>
#include <memory>

class QComboBox;
class QPushButton;
namespace Ui {
class CellFormatDialog;
}

struct SelectionFormat {
    QSet<QJsonValue> numberFormats;
    QMap<QString, QSet<QJsonValue>> parameterFormats;
    QSet<QString> templateLocales;
    QSet<int> fonts;
    QSet<QString> horizontal;
    QSet<QString> vertical;
    QSet<bool> wrap;
    QSet<QRgb> text;
    QSet<QRgb> background;
    QHash<QString, QSet<QJsonValue>> borders;
    QString borderLabel;
    void include(const QModelIndex &index, bool collectParameters = false);
};

class CellFormatDialog final : public QDialog {
    Q_OBJECT
public:
    CellFormatDialog(ReportTableView *view,
                     const SelectionFormat &selection,
                     const QComboBox *styles,
                     QWidget *parent, const ReportEngine::Parameters &values = {});
    ~CellFormatDialog() override;

    const CellFormatChanges &changes() const { return m_changes; }

private:
    void setupNumberFormat(const SelectionFormat &selection);
    void loadFormat();
    void previewTemplate();
    void changeCategory();
    void refreshNumberFormat();
    void setupFont(const SelectionFormat &selection);
    void setupAlignment(const SelectionFormat &selection);
    void setupBorders(const SelectionFormat &selection,
                      const QComboBox *styles);
    void setupColor(QPushButton *button,
                    QPushButton *reset,
                    const QString &key,
                    const QSet<QRgb> &colors);
    void updatePreview();

    std::unique_ptr<Ui::CellFormatDialog> m_ui;
    ReportDocument m_sample;
    ReportEngine::Parameters m_values;
    QMap<QString, QSet<QJsonValue>> m_formats;
    QString m_templateLocale;
    bool m_mixedLocales = false;
    bool m_loadingFormat = false;
    ReportNumberFormat m_initialFormat;
    QMap<int, QString> m_patterns;
    bool m_mixedFormats = false;
    CellFormatChanges m_changes;
};
