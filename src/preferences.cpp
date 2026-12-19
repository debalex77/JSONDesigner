#include "jsondesigner.h"
#include "ui_jsondesigner.h"
#include <QActionGroup>
#include <QApplication>
#include <QHeaderView>
#include <QLibraryInfo>
#include <QSettings>
#include <QStyleHints>
#include <QTimer>
#include <QTranslator>

namespace {

void applyTheme(const QString &theme)
{
    if (theme == "system") {
        QGuiApplication::styleHints()->unsetColorScheme();
        QApplication::setPalette(QPalette());
        return;
    }

    const bool dark = theme == "dark";

    QGuiApplication::styleHints()->setColorScheme(
        dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);

    QPalette palette;

    const QColor text        = dark ? QColor(0xF1F3F5) : QColor(0x17212B);
    const QColor surface     = dark ? QColor(0x30343A) : QColor(0xF3F5F7);
    const QColor base        = dark ? QColor(0x202328) : QColor(Qt::white);
    const QColor disabled    = dark ? QColor(0x969DA6) : QColor(0x737980);
    const QColor placeholder = dark ? QColor(0xACB2BA) : QColor(0x646970);

    for (const auto role : {
             QPalette::WindowText,
             QPalette::Text,
             QPalette::ButtonText,
             QPalette::ToolTipText
         }) {
        palette.setColor(role, text);
        palette.setColor(QPalette::Disabled, role, disabled);
    }

    for (const auto role : {
             QPalette::Window,
             QPalette::Button,
             QPalette::AlternateBase
         }) {
        palette.setColor(role, surface);
    }

    palette.setColor(QPalette::Base, base);
    palette.setColor(QPalette::ToolTipBase, base);
    palette.setColor(QPalette::Highlight, QColor(0x2269AD));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::PlaceholderText, placeholder);
    palette.setColor(QPalette::Light, surface.lighter(125));
    palette.setColor(QPalette::Mid, surface.darker(115));
    palette.setColor(QPalette::Dark, surface.darker(140));

    QApplication::setPalette(palette);
}

}

void JSONDesigner::enablePreferences(QSettings &settings)
{
    auto menu = m_ui->settingsMenu->menuAction();
    if (menu->isVisible())
        return;

    menu->setVisible(true);

    // Reținem etichetele sursă ale comenzilor create dinamic înainte de prima traducere.
    const auto actions = findChildren<QAction *>();
    for (auto action : actions)
        if (!action->text().isEmpty() && !action->menu())
            action->setProperty("sourceLabel", action->text());

    const auto bars = findChildren<QToolBar *>();
    for (auto bar : bars) {
        bar->setProperty("sourceLabel", bar->windowTitle());

        const auto combos = bar->findChildren<QComboBox *>();
        for (auto *box : combos) {
            if (box == m_ui->fontFamily)
                continue;
            for (int i = 0; i < box->count(); ++i)
                box->setItemData(i, box->itemText(i), Qt::UserRole + 1);
        }
    }

    auto translator = new QTranslator(this);
    auto qtTranslator = new QTranslator(this);
    auto language = [this, translator, qtTranslator](const QString &code) {
        m_ui->view->setFocus();
        qApp->removeTranslator(translator);
        qApp->removeTranslator(qtTranslator);

        if (code == "ru" &&
            qtTranslator->load("qtbase_ru", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
            qApp->installTranslator(qtTranslator);

        if (code != "ro") {
            if (!translator->load(":/i18n/designer_" + code + ".qm"))
                return false;
            qApp->installTranslator(translator);
        }

        return true;
    };

    auto group = [&settings](QMenu *parent, QString key, QStringList codes, auto apply) {
        auto actions = new QActionGroup(parent);
        const auto saved = settings.value(key, codes.first()).toString();
        int selected = qMax(0, int(codes.indexOf(saved)));

        for (int i = 0; i < codes.size(); ++i) {
            auto action = parent->actions().at(i);
            actions->addAction(action);
            action->setData(codes.at(i));
        }

        QObject::connect(actions, &QActionGroup::triggered, &settings,
                         [actions, apply, key, &settings](QAction *action) {
                             auto code = action->data().toString();
                             if (!apply(code)) {
                                 actions->actions().constFirst()->setChecked(true);
                                 code = actions->actions().constFirst()->data().toString();
                                 apply(code);
                             }
                             settings.setValue(key, code);
                         });
        if (!apply(codes.at(selected)))
            selected = 0;
        actions->actions().at(selected)->setChecked(true);
    };

    group(m_ui->themeMenu, "interface/theme", {"system", "light", "dark"},
          [](const QString &theme) {
              applyTheme(theme);
              return true;
          });

    group(m_ui->languageMenu, "interface/language", {"ro", "ru", "en"}, language);
}

void JSONDesigner::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && m_ui->fileBar) {
        updateIcons();
        QTimer::singleShot(0, this, &JSONDesigner::applyButtonStyle);
    }

    if (event->type() != QEvent::LanguageChange)
        return;

    const auto actions = findChildren<QAction *>();
    for (auto action : actions) {
        auto source = action->property("sourceLabel").toByteArray();
        if (!source.isEmpty())
            action->setText(tr(source.constData()));
    }

    const auto bars = findChildren<QToolBar *>();
    for (auto bar : bars) {
        auto source = bar->property("sourceLabel").toByteArray();
        if (!source.isEmpty())
            bar->setWindowTitle(tr(source.constData()));

        const auto boxs = bar->findChildren<QComboBox *>();
        for (auto *box : boxs) {
            if (box == m_ui->fontFamily)
                continue;
            for (int i = 0; i < box->count(); ++i) {
                auto label = box->itemData(i, Qt::UserRole + 1).toByteArray();
                if (!label.isEmpty())
                    box->setItemText(i, tr(label.constData()));
            }
        }
    }

    m_ui->retranslateUi(this);
    title();

    const auto &doc = m_ui->view->table.doc;
    m_ui->warning->setText(doc.warnings().join("\n"));
    m_ui->areas->setItemText(0, tr("Regiuni"));
    m_ui->fonts->setItemText(0, tr("Font (−1)"));

    const QSignalBlocker block(m_ui->images);
    refreshImages(m_ui->images->currentIndex() - 1);
    syncProperties();

    statusBar()->showMessage(
        tr("Dublu clic pentru editare  •  Tab pentru confirmare  •  Esc pentru anulare"));
}

void JSONDesigner::updateIcons()
{
    const auto theme = palette().base().color().lightness() < 128 ? "dark" : "light";
    const auto icon = [theme](const QString &name, const QString &collection = QStringLiteral("icons")) {
        return QIcon(QStringLiteral(":/designer/%1/%2/%3.svg").arg(collection, theme, name));
    };

    m_ui->pageSettings->setIcon(icon("page_settings"));
    m_ui->newReport->setIcon(icon("add", "actions"));
    m_ui->removeReport->setIcon(icon("remove", "actions"));
    m_ui->openFile->setIcon(icon("open"));
    m_ui->saveFile->setIcon(icon("save"));
    m_ui->saveAs->setIcon(icon("save_as"));
    m_ui->previewParameters->setIcon(icon("preview"));
    m_ui->printReport->setIcon(icon("print"));
    m_ui->exportPdf->setIcon(icon("export_pdf"));
    m_ui->previewPages->setIcon(icon("preview_pages"));
    m_ui->viewDocument->setIcon(icon("view_document"));
    m_ui->generateReport->setIcon(icon("generate"));
    m_ui->newArea->setIcon(icon("region_add", "regions"));
    m_ui->editArea->setIcon(icon("region_edit", "regions"));
    m_ui->removeArea->setIcon(icon("remove", "actions"));
    m_ui->newImage->setIcon(icon("add", "actions"));
    m_ui->editImage->setIcon(icon("edit", "actions"));
    m_ui->previewImage->setIcon(icon("preview"));
    m_ui->removeImage->setIcon(icon("remove", "actions"));
    m_ui->clearFormatting->setIcon(icon("clear_formatting"));
    m_ui->formatPainter->setIcon(icon("format_painter"));
    m_ui->resetZoom->setIcon(icon("zoom_reset"));
    for (auto name : {"border_left",
                      "border_right",
                      "border_top",
                      "border_bottom",
                      "border_outline",
                      "border_all",
                      "border_horizontal",
                      "border_vertical",
                      "border_none",
                      "font_bold",
                      "font_italic",
                      "font_underline",
                      "undo",
                      "redo",
                      "merge_cells",
                      "split_cells",
                      "align_left",
                      "align_center",
                      "align_right",
                      "align_vertical_top",
                      "align_vertical_middle",
                      "align_vertical_bottom",
                      "zoom_in",
                      "zoom_out"}) {
        if (auto action = findChild<QAction *>(name))
            action->setIcon(icon(name));
    }

    if (auto box = findChild<QComboBox *>("borderCodes")) {
        for (int i = 0; i < box->count(); ++i) {
            const auto style = box->itemData(i, Qt::UserRole + 2).toString();
            box->setItemIcon(
                i, QIcon(QStringLiteral(":/designer/borders/%1/line_%2.svg").arg(theme, style)));
        }
    }
}
