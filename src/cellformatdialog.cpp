#include "cellformatdialog.h"
#include "ui_cellformatdialog.h"
#include <QColorDialog>
#include <QHeaderView>
#include <QLineEdit>

namespace {
void setCheck(QCheckBox *box, const QSet<bool> &values)
{
    if (values.size() > 1)
        box->setCheckState(Qt::PartiallyChecked);
    else
        box->setChecked(values.contains(true));
}

void setColorButton(QPushButton *button, const QColor &color, const QString &label)
{
    button->setText(label);
    if (!color.isValid()) {
        button->setIcon({});
        return;
    }

    const auto ratio = button->devicePixelRatioF();

    QPixmap icon(button->iconSize() * ratio);
    icon.setDevicePixelRatio(ratio);
    icon.fill(color);
    button->setIcon(QIcon(icon));
}
}

CellFormatDialog::CellFormatDialog(ReportTableView *view,
                                   const SelectionFormat &selection,
                                   const QComboBox *styles,
                                   QWidget *parent, const ReportEngine::Parameters &values)
    : QDialog(parent), m_ui(std::make_unique<Ui::CellFormatDialog>()), m_values(values)
{
    m_ui->setupUi(this);
    m_ui->buttons->button(QDialogButtonBox::Ok)->setText(tr("Aplică"));
    m_ui->buttons->button(QDialogButtonBox::Cancel)->setText(tr("Renunță"));
    connect(m_ui->buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_ui->buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    const auto &doc = view->table.doc;
    const auto index = view->currentIndex();
    auto cell = doc.cellOrDefault(index.row(), index.column());
    cell.insert("row", 0);
    cell.insert("col", 0);
    cell.insert("rowSpan", 1);
    cell.insert("colSpan", 1);

    if (ReportCell{cell}.displayText().isEmpty())
        cell.insert("text", tr("Exemplu de text"));

    m_sample.root.insert("locale", doc.root.value("locale"));
    m_sample.root.insert("columns", QJsonArray{0});
    m_sample.root.insert("fonts", doc.root.value("fonts"));
    m_sample.rows = 1;
    m_sample.cells.append(cell);
    m_sample.positions.insert({0, 0}, 0);

    auto *sample = m_ui->sample;
    sample->setAttribute(Qt::WA_TransparentForMouseEvents);
    sample->table.replace(m_sample);
    for (auto *header : {sample->horizontalHeader(), sample->verticalHeader()}) {
        header->hide();
        header->setSectionResizeMode(QHeaderView::Stretch);
    }

    setupNumberFormat(selection);
    setupFont(selection);
    setupAlignment(selection);
    setupBorders(selection, styles);
    setupColor(m_ui->foreground, m_ui->foregroundReset, QStringLiteral("textColor"), selection.text);
    setupColor(m_ui->background, m_ui->backgroundReset, QStringLiteral("backgroundColor"),
               selection.background);
    updatePreview();
}

CellFormatDialog::~CellFormatDialog() = default;

void CellFormatDialog::setupFont(const SelectionFormat &selection)
{
    const auto fonts = m_sample.root.value("fonts").toArray();
    QSet<QString> families;
    QSet<double> sizes;
    QSet<bool> bold, italic, underline;

    for (int id : selection.fonts) {

        const auto font = fonts.at(id).toObject();

        families.insert(font.value("family").toString());
        sizes.insert(font.value("size").toDouble());
        bold.insert(font.value("bold").toBool());
        italic.insert(font.value("italic").toBool());
        underline.insert(font.value("underline").toBool());

    }

    auto *family = m_ui->family;
    family->setCurrentIndex(-1);
    family->lineEdit()->setPlaceholderText(families.size() > 1
                                               ? tr("Mixt")
                                               : tr("Nespecificat"));
    if (families.size() == 1)
        family->setEditText(*families.cbegin());

    connect(family, &QComboBox::currentTextChanged, this, [this](const QString &name) {
        if (name.trimmed().isEmpty())
            m_changes.font.remove("family");
        else
            m_changes.font.insert("family", name);

        updatePreview();
    });

    m_ui->points->setSpecialValueText(sizes.size() > 1
                                          ? tr("Mixt")
                                          : tr("Nespecificat"));

    if (sizes.size() == 1)
        m_ui->points->setValue(*sizes.cbegin());

    connect(m_ui->points, &QDoubleSpinBox::valueChanged, this, [this](double points) {
        if (points > 0)
            m_changes.font.insert("size", points);
        else
            m_changes.font.remove("size");
        updatePreview();
    });

    setCheck(m_ui->bold, bold);
    setCheck(m_ui->italic, italic);
    setCheck(m_ui->underline, underline);

    const auto bind = [this](QCheckBox *box, const QString &key) {
        connect(box, &QCheckBox::checkStateChanged, this, [this, key](Qt::CheckState state) {
            if (state == Qt::PartiallyChecked)
                m_changes.font.remove(key);
            else
                m_changes.font.insert(key, state == Qt::Checked);

            updatePreview();
        });
    };

    bind(m_ui->bold, QStringLiteral("bold"));
    bind(m_ui->italic, QStringLiteral("italic"));
    bind(m_ui->underline, QStringLiteral("underline"));
}

void CellFormatDialog::setupAlignment(const SelectionFormat &selection)
{
    const auto bind = [this](QComboBox *box, const QString &key, const QSet<QString> &values) {
        box->setPlaceholderText(tr("Mixt"));
        box->setCurrentIndex(values.size() == 1 ? box->findData(*values.cbegin()) : -1);
        connect(box, &QComboBox::currentIndexChanged, this, [this, key, box](int index) {
            if (index >= 0)
                m_changes.fields.insert(key, box->itemData(index).toString());

            updatePreview();
        });
    };

    m_ui->horizontal->addItem(tr("Stânga"), "left");
    m_ui->horizontal->addItem(tr("Centru"), "center");
    m_ui->horizontal->addItem(tr("Dreapta"), "right");
    m_ui->vertical->addItem(tr("Sus"), "top");
    m_ui->vertical->addItem(tr("Mijloc"), "center");
    m_ui->vertical->addItem(tr("Jos"), "bottom");

    bind(m_ui->horizontal, QStringLiteral("hAlign"), selection.horizontal);
    bind(m_ui->vertical, QStringLiteral("vAlign"), selection.vertical);

    setCheck(m_ui->wrap, selection.wrap);
    connect(m_ui->wrap, &QCheckBox::checkStateChanged, this, [this](Qt::CheckState state) {
        if (state == Qt::PartiallyChecked)
            m_changes.fields.remove("wrap");
        else
            m_changes.fields.insert("wrap", state == Qt::Checked);

        updatePreview();
    });
}

void CellFormatDialog::setupBorders(const SelectionFormat &selection, const QComboBox *styles)
{
    const auto bind = [this, &selection, styles](QComboBox *box, const QString &side) {

        box->setIconSize(styles->iconSize());
        box->setPlaceholderText(tr("Mixt"));
        box->addItem(tr("Fără cod explicit"));

        for (int i = 0; i < styles->count(); ++i)
            box->addItem(styles->itemIcon(i), styles->itemText(i), styles->itemData(i));

        const auto codes = selection.borders.value(side);

        if (codes.size() > 1) {
            box->setCurrentIndex(-1);

        } else if (codes.cbegin()->isDouble()) {
            const int code = codes.cbegin()->toInt();
            if (box->findData(code) < 0)
                box->addItem(tr("Cod necunoscut (%1)").arg(code), code);
            box->setCurrentIndex(box->findData(code));

        }

        connect(box, &QComboBox::currentIndexChanged, this, [this, box, side](int index) {
            if (index >= 0)
                m_changes.borders.insert(side, index == 0
                                                   ? QJsonValue(QJsonValue::Null)
                                                   : QJsonValue(box->itemData(index).toInt()));
            updatePreview();
        });
    };

    bind(m_ui->leftBorder, QStringLiteral("left"));
    bind(m_ui->rightBorder, QStringLiteral("right"));
    bind(m_ui->topBorder, QStringLiteral("top"));
    bind(m_ui->bottomBorder, QStringLiteral("bottom"));
}

void CellFormatDialog::setupColor(QPushButton *button, QPushButton *reset, const QString &key,
                                  const QSet<QRgb> &colors)
{
    const auto initial = colors.size() == 1
                             ? QColor(*colors.cbegin())
                             : QColor();

    setColorButton(button, initial, initial.isValid()
                                        ? initial.name().toUpper()
                                        : tr("Mixt"));

    connect(button, &QPushButton::clicked, this, [this, button, key, initial] {

        const auto field = m_changes.fields.value(key);
        const auto chosen = field.isUndefined()
                                ? initial
                                : QColor::fromString(field.toString());
        const auto fallback = key == "textColor"
                                  ? QColor(Qt::black)
                                  : QColor(Qt::white);
        const auto color = QColorDialog::getColor(chosen.isValid()
                                                      ? chosen
                                                      : fallback, this);

        if (color.isValid()) {
            const auto code = color.name().toUpper();
            m_changes.fields.insert(key, code);
            setColorButton(button, color, code);
            updatePreview();
        }

    });

    connect(reset, &QPushButton::clicked, this, [this, button, key] {

        m_changes.fields.insert(key, QJsonValue::Null);
        setColorButton(button, {}, tr("Implicit"));
        updatePreview();

    });

}

void CellFormatDialog::updatePreview()
{
    m_ui->sample->showFormatSample(m_sample, m_changes);
}
