#include "jsondesigner.h"
#include "pagesettingsdialog.h"
#include "ui_jsondesigner.h"
#include "ui_pagesettingsdialog.h"
#include <QPushButton>

#include "ui_pagebandeditor.h"
#include "reportunits.h"
#include <QPainter>

namespace {
class BandPreview final : public QWidget {
public:
    explicit BandPreview(QWidget *parent) : QWidget(parent) {}

    QSize sizeHint() const override
    {
        return {fontMetrics().horizontalAdvance(QStringLiteral("M")) * 50,
                fontMetrics().height() * 6};
    }

    QSize minimumSizeHint() const override { return sizeHint(); }

    void display(const ReportPageBand &band, double width, const QFont &font, bool footer)
    {
        m_band = band;
        m_width = width;
        m_font = font;
        m_footer = footer;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), palette().alternateBase());
        if (!m_band.enabled || m_width <= 0)
            return;

        // Păstrăm proporțiile zonei în mm, fără a genera pagini.
        const double factor = qMin((width() - 2.0) / m_width, (height() - 2.0) / m_band.height);
        const QSizeF size(m_width * factor, m_band.height * factor);
        const QRectF paper((width() - size.width()) / 2, (height() - size.height()) / 2,
                           size.width(), size.height());
        painter.fillRect(paper, QColor(Qt::white));
        painter.setPen(QColor(0xABB6C4));
        painter.drawRect(paper);
        const double edge = m_footer ? paper.top() : paper.bottom();
        painter.setPen(QPen(QColor(0x1677BF), 2));
        painter.drawLine(QPointF(paper.left(), edge), QPointF(paper.right(), edge));
        auto font = m_font;
        font.setPixelSize(qMax(1, qRound(ReportUnits::pointsToMillimeters(font.pointSizeF()) * factor)));
        painter.setFont(font);
        const QString texts[] = {m_band.left, m_band.center, m_band.right};
        constexpr Qt::Alignment alignments[] = {Qt::AlignLeft, Qt::AlignHCenter, Qt::AlignRight};
        const double third = paper.width() / 3;
        for (int i = 0; i < 3; ++i) {
            const QRectF part(paper.x() + i * third, paper.y(), third, paper.height());
            if (i) {
                painter.setPen(QPen(QColor(0xCBD5DF), 1, Qt::DashLine));
                painter.drawLine(part.topLeft(), part.bottomLeft());
            }
            painter.setPen(QColor(0x19293D));
            painter.drawText(part.adjusted(3, 0, -3, 0), alignments[i] | Qt::AlignVCenter,
                             painter.fontMetrics().elidedText(texts[i], Qt::ElideRight,
                                                              qMax(0, int(third) - 6)));
        }
    }

private:
    ReportPageBand m_band;
    QFont m_font;
    double m_width = 0;
    bool m_footer = false;
};

class BandEditor {
public:
    BandEditor(QWidget *tab, const ReportPageBand &band, const QJsonArray &fonts, bool footer)
        : m_footer(footer), m_initial(band), m_noFonts(fonts.isEmpty())
    {
        const auto name = tab->objectName();
        m_ui.setupUi(tab);
        tab->setObjectName(name);
        m_preview = new BandPreview(m_ui.previewGroup);
        m_preview->setObjectName(QStringLiteral("bandPreview"));
        m_ui.previewLayout->addWidget(m_preview);
        m_ui.enabledBox->setChecked(band.enabled);
        m_ui.fields->setEnabled(band.enabled);
        QObject::connect(m_ui.enabledBox, &QCheckBox::toggled, m_ui.fields, &QWidget::setEnabled);
        m_ui.bandHeight->setValue(band.height);
        m_ui.leftText->setText(band.left);
        m_ui.centerText->setText(band.center);
        m_ui.rightText->setText(band.right);
        for (int i = 0; i < fonts.size(); ++i) {
            const auto data = fonts.at(i).toObject();
            QFont font(data.value("family").toString());
            font.setPointSizeF(data.value("size").toDouble());
            font.setBold(data.value("bold").toBool());
            font.setItalic(data.value("italic").toBool());
            font.setUnderline(data.value("underline").toBool());
            m_ui.bandFont->addItem(QStringLiteral("#%1 · %2 · %3 pt").arg(i).arg(font.family())
                                       .arg(font.pointSizeF()), font);
            m_ui.bandFont->setItemData(i, font, Qt::FontRole);
        }
        if (fonts.isEmpty()) {
            m_ui.bandFont->addItem(QCoreApplication::translate("PageBandEditor", "Font implicit"),
                                   tab->font());
            m_ui.bandFont->setEnabled(false);
        }
        m_ui.bandFont->setCurrentIndex(m_noFonts ? 0 : band.font);
    }

    ReportPageBand read() const
    {
        ReportPageBand band{m_ui.enabledBox->isChecked(), m_ui.bandHeight->value(),
                            m_ui.leftText->text(), m_ui.centerText->text(), m_ui.rightText->text(),
                            m_noFonts ? m_initial.font : m_ui.bandFont->currentIndex()};
        if (band != m_initial && m_noFonts)
            band.font = -1;
        return band;
    }

    void preview(const ReportPageBand &band, double width) const
    {
        m_preview->display(band, width, m_ui.bandFont->currentData().value<QFont>(), m_footer);
    }

    template<typename Callback>
    void connectChanges(QObject *context, const Callback &update) const
    {
        QObject::connect(m_ui.enabledBox, &QCheckBox::toggled, context, update);
        QObject::connect(m_ui.bandHeight, &QDoubleSpinBox::valueChanged, context, update);
        QObject::connect(m_ui.bandFont, &QComboBox::currentIndexChanged, context, update);
        for (auto *field : {m_ui.leftText, m_ui.centerText, m_ui.rightText})
            QObject::connect(field, &QLineEdit::textChanged, context, update);
    }

private:
    Ui::PageBandEditor m_ui;
    BandPreview *m_preview = nullptr;
    bool m_footer;
    ReportPageBand m_initial;
    bool m_noFonts;
};
}

void JSONDesigner::editPageSettings()
{
    auto *view = m_ui->view;
    view->setFocus();
    const auto &root = view->table.doc.root;
    const auto page = ReportPageSettings::fromJson(root.value("page").toObject());
    if (const auto settings = PageSettingsDialog::edit(this, page, root.value("fonts").toArray(),
                                                       view->documentWidth()))
        view->setPageSettings(*settings);
}

std::optional<ReportPageSettings> PageSettingsDialog::edit(QWidget *parent,
                                                         const ReportPageSettings &page,
                                                         const QJsonArray &fonts,
                                                         double documentWidth)
{
    QDialog dialog(parent);
    Ui::PageSettingsDialog ui;
    ui.setupUi(&dialog);
    auto *apply = ui.buttons->button(QDialogButtonBox::Ok);
    apply->setText(JSONDesigner::tr("Aplică"));
    ui.buttons->button(QDialogButtonBox::Cancel)->setText(JSONDesigner::tr("Renunță"));
    BandEditor header(ui.headerTab, page.header, fonts, false);
    BandEditor footer(ui.footerTab, page.footer, fonts, true);
    const int custom = ui.paperSize->count() - 1;
    ui.paperSize->setCurrentIndex(page.paperSize == QLatin1StringView("custom")
                                      ? custom : ui.paperSize->findText(page.paperSize));
    ui.orientation->setCurrentIndex(page.landscape ? 1 : 0);
    ui.paperWidth->setValue(page.size.width());
    ui.paperHeight->setValue(page.size.height());
    ui.left->setValue(page.margins.left());
    ui.right->setValue(page.margins.right());
    ui.top->setValue(page.margins.top());
    ui.bottom->setValue(page.margins.bottom());
    ui.scale->setValue(page.scale);
    ui.fitToWidth->setChecked(page.fitToWidth);
    ui.fitToPage->setChecked(page.fitToPage);
    ui.centerHorizontally->setChecked(page.centerHorizontally);
    ui.centerVertically->setChecked(page.centerVertically);

    const auto read = [&ui, custom, &header, &footer] {
        ReportPageSettings settings;
        settings.paperSize = ui.paperSize->currentIndex() == custom
                                 ? QStringLiteral("custom") : ui.paperSize->currentText();
        settings.landscape = ui.orientation->currentIndex() == 1;
        settings.size = {ui.paperWidth->value(), ui.paperHeight->value()};
        settings.margins = {ui.left->value(), ui.top->value(), ui.right->value(), ui.bottom->value()};
        settings.scale = ui.scale->value();
        settings.fitToWidth = ui.fitToWidth->isChecked();
        settings.fitToPage = ui.fitToPage->isChecked();
        settings.centerHorizontally = ui.centerHorizontally->isChecked();
        settings.centerVertically = ui.centerVertically->isChecked();
        settings.header = header.read();
        settings.footer = footer.read();
        return settings;
    };
    const auto update = [&ui, &read, apply, documentWidth, &header, &footer] {
        const auto settings = read();
        ui.fitToWidth->setDisabled(settings.fitToPage);
        ui.scale->setDisabled(settings.fitToWidth || settings.fitToPage);
        const auto size = settings.printableSize();
        header.preview(settings.header, size.width());
        footer.preview(settings.footer, size.width());
        apply->setEnabled(!size.isEmpty() && settings.bodyHeight() > 0);
        if (size.isEmpty()) {
            ui.summary->setText(JSONDesigner::tr("Reduceți marginile pentru a lăsa o suprafață imprimabilă."));
            return;
        }
        if (settings.bodyHeight() <= 0) {
            ui.summary->setText(JSONDesigner::tr("Reduceți înălțimea antetului sau a subsolului pentru a lăsa loc tabelului."));
            return;
        }
        const auto locale = ui.summary->locale();
        ui.summary->setText(JSONDesigner::tr("Spațiu pentru tabel: %1 × %2 mm. Limita în machetă: %3 mm.")
                                .arg(locale.toString(size.width(), 'f', 2),
                                     locale.toString(settings.bodyHeight(), 'f', 2),
                                     locale.toString(settings.widthLimit(documentWidth), 'f', 2)));
    };
    const auto setFormat = [&ui, &update, custom] {
        const bool manual = ui.paperSize->currentIndex() == custom;
        ui.paperWidth->setEnabled(manual);
        ui.paperHeight->setEnabled(manual);
        if (!manual) {
            const auto size = ReportPageSettings::standardSize(ui.paperSize->currentText(),
                                                                ui.orientation->currentIndex() == 1);
            ui.paperWidth->setValue(size.width());
            ui.paperHeight->setValue(size.height());
        }
        update();
    };
    QObject scope;
    header.connectChanges(&scope, update);
    footer.connectChanges(&scope, update);
    QObject::connect(ui.paperSize, &QComboBox::currentIndexChanged, &scope, setFormat);
    const auto fitsWidth = [&ui, documentWidth] {
        constexpr double kWidthToleranceMm = 0.001;
        const double printable = ui.paperWidth->value() - ui.left->value() - ui.right->value();
        return documentWidth * ui.scale->value() / 100 <= printable + kWidthToleranceMm;
    };
    QObject::connect(ui.orientation, &QComboBox::currentIndexChanged, &scope,
                     [&ui, &setFormat, &fitsWidth, custom] {
        // Câmpurile hârtiei au încă dimensiunile orientării precedente.
        const bool fittedBefore = fitsWidth();
        if (ui.paperSize->currentIndex() == custom) {
            const double width = ui.paperWidth->value();
            ui.paperWidth->setValue(ui.paperHeight->value());
            ui.paperHeight->setValue(width);
        }
        setFormat();

        // Un document care încăpea nu trebuie să se taie la rotirea foii. Cel
        // împărțit deja pe mai multe pagini în lățime își păstrează scara.
        if (fittedBefore && !fitsWidth() && !ui.fitToPage->isChecked()) {
            ui.fitToWidth->setChecked(true);
        }
    });
    for (auto *field : {ui.paperWidth, ui.paperHeight, ui.left, ui.right, ui.top, ui.bottom, ui.scale})
        QObject::connect(field, &QDoubleSpinBox::valueChanged, &scope, update);
    QObject::connect(ui.fitToWidth, &QCheckBox::toggled, &scope, update);
    QObject::connect(ui.fitToPage, &QCheckBox::toggled, &scope, update);
    QObject::connect(ui.buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(ui.buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    setFormat();
    if (dialog.exec() == QDialog::Accepted)
        return read();
    return std::nullopt;
}
