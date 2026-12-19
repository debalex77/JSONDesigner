#pragma once
#include "reportengine.h"
#include <QMainWindow>
#include <memory>
class QSettings;
class QComboBox;
class QToolButton;
#include <optional>
namespace Ui {
class JSONDesigner;
}
class JSONDesigner : public QMainWindow {
    Q_OBJECT

public:
    explicit JSONDesigner(QWidget *parent = nullptr);
    ~JSONDesigner() override;

    [[nodiscard]] static QString version();
    void open(QString file);
    void enablePreferences(QSettings &settings);
    void changeEvent(QEvent *event) override;

private:
    void showAbout();
    void generateReport();
    void previewParameters();
    void validateReport();

    void applyButtonStyle();
    void updateIcons();
    void setupImages();
    void refreshImages(int selected = -1);
    void editImage(bool create);
    Qt::Orientation areaAxis() const;
    void refreshAreas(const QString &selected = {});
    void editArea(bool create);
    void updateWorkspace();
    void setupProperties();
    void syncProperties();
    void syncSelectionFormat();
    void syncFontControls(const QSet<int> &ids);
    void setMixedState(QToolButton *button, bool mixed);
    void setupEditing();
    void refreshFonts();
    void setupFormatting();
    void openCellFormat(const QComboBox *styles);
    void setFormatPainter(bool enabled);
    void paintSelection();
    void title();
    void editPageSettings();
    void newReport();
    void removeReport();
    void showDocument(ReportDocument document, const QString &file);
    void setReportActive(bool active);
    bool save(bool choose);
    bool confirm();

protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    std::unique_ptr<Ui::JSONDesigner> m_ui;
    QString m_path;
    bool m_example = false;
    QHash<QString, QToolButton *> m_fontButtons;
    QHash<QString, QToolButton *> m_alignmentButtons;
    QHash<QString, QToolButton *> m_borderButtons;
    QWidget *m_painterButton = nullptr;
    QJsonObject m_sourceFormat;
    bool m_repeatFormat = false;
    struct GenerationState {
        QList<ReportEngine::Instance> plan;
        int selected = -1;
        QString parameter;
    };
    std::optional<GenerationState> m_generation;
    ReportEngine::Parameters m_sampleValues;


};
