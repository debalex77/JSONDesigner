#pragma once
#include "reportengine.h"
#include <QMainWindow>
#include <functional>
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

    // Salvarea făcută de aplicația gazdă. Ea arată singură motivul unui refuz;
    // `false` păstrează modificările și fereastra deschisă.
    using HostSave = std::function<bool(const QByteArray &json)>;
    // Macheta vine din aplicația gazdă și se întoarce la ea: comenzile de fișiere dispar.
    // `sampleValues` completează previzualizarea; ele se pot schimba din „Previzualizare
    // parametri” și nu se salvează în machetă.
    // Întoarce eroarea de citire; textul gol înseamnă că macheta s-a deschis.
    [[nodiscard]] QString openHosted(const QByteArray &json, const QString &name, HostSave save,
                                     const ReportEngine::Parameters &sampleValues = {});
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
    QString m_hostName;
    HostSave m_hostSave;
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
