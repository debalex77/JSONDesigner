#include "cellformatdialog.h"
#include "reportvalueformatter.h"
#include "ui_cellformatdialog.h"
#include <QDateTime>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QScopedValueRollback>

namespace {
using Format = ReportNumberFormat;
using Type = Format::Type;

QString option(const QComboBox *box)
{
    if (box->currentText() == box->itemText(0))
        return {};
    const int index = box->findText(box->currentText());
    return index >= 0 && box->itemData(index).isValid() ? box->itemData(index).toString()
                                                        : box->currentText();
}

void selectOption(QComboBox *box, const QString &text)
{
    if (text.isEmpty())
        box->setCurrentIndex(0);
    else if (const int index = box->findData(text); index >= 0)
        box->setCurrentIndex(index);
    else
        box->setCurrentText(text);
}

bool temporal(Type type)
{
    return type == Type::Date || type == Type::Time || type == Type::DateTime;
}
}

void CellFormatDialog::setupNumberFormat(const SelectionFormat &selection)
{
    auto &ui = *m_ui;
    const auto locale = ReportNumberFormat::documentLocale(m_sample.root);
    const ReportCell active{m_sample.cell(0, 0)};
    if (active.content() == ReportCell::Content::Template) {
        const auto names = ReportEngine::parameterNames(active);
        for (const auto &name : names) {
            if (name.trimmed().isEmpty())
                continue;
            ui.formatParameter->addItem(QStringLiteral("[%1]").arg(name), name);
            m_formats.insert(name, selection.parameterFormats.value(name));
        }
    }
    const bool individual = ui.formatParameter->count() > 0;
    ui.formatParameter->setVisible(individual);
    ui.formatParameterLabel->setVisible(individual);
    ui.templateBox->setVisible(individual);
    ui.templateLocale->setVisible(individual);
    ui.templateLocaleLabel->setVisible(individual);
    if (individual) {
        const auto original = active.fields.value("numberFormat").toObject();
        m_templateLocale = original.value("locale").toString();
        m_mixedLocales = selection.templateLocales.size() > 1;
        ui.templateLocale->addItem(tr("Implicit (%1)").arg(locale.name()));
        ui.templateLocale->addItems({"ro_MD", "ro_RO", "ru_RU", "en_US", "en_GB"});
        if (m_mixedLocales) {
            ui.templateLocale->addItem(tr("Mixt"));
            ui.templateLocale->setCurrentIndex(ui.templateLocale->count() - 1);
        } else {
            selectOption(ui.templateLocale, m_templateLocale);
        }
    } else {
        m_formats.insert(QString(), selection.numberFormats);
    }
    auto *type = ui.formatType;
    type->addItem(tr("Automat"), int(Type::Automatic));
    type->addItem(tr("Număr"), int(Type::Number));
    type->addItem(tr("Monetar"), int(Type::Currency));
    type->addItem(tr("Procent"), int(Type::Percent));
    type->addItem(tr("Dată"), int(Type::Date));
    type->addItem(tr("Oră"), int(Type::Time));
    type->addItem(tr("Dată și oră"), int(Type::DateTime));
    type->addItem(tr("Logic"), int(Type::Boolean));
    ui.formatLocale->addItem(tr("Implicit (%1)").arg(locale.name()));
    ui.formatLocale->addItems({"ro_MD", "ro_RO", "ru_RU", "en_US", "en_GB"});
    for (auto *box : {ui.decimalSeparator, ui.groupSeparator}) {
        box->addItems({tr("Implicit"), ",", "."});
        box->addItem(tr("Spațiu"), QStringLiteral(" "));
    }
    ui.negativeStyle->addItems({"−123", "(123)", "123−"});
    ui.currency->addItems({"MDL", "RON", "EUR", "USD", "RUB"});
    ui.currencyPosition->addItems({tr("Înaintea sumei"), tr("După sumă")});

    // Rezervăm lățimea cerută de traduceri și de fontul curent, inclusiv în rândul monedei.
    for (auto *box : {type, ui.formatLocale, ui.currencyPosition, ui.decimalSeparator, ui.groupSeparator})
        box->setMinimumWidth(box->sizeHint().width());
    ui.zeroText->setMinimumWidth(ui.zeroText->fontMetrics().horizontalAdvance(ui.zeroText->placeholderText())
                                 + ui.zeroText->fontMetrics().height());
    connect(ui.formatParameter, &QComboBox::currentIndexChanged, this, &CellFormatDialog::loadFormat);
    connect(ui.templateLocale, &QComboBox::currentTextChanged, this, &CellFormatDialog::refreshNumberFormat);
    connect(type, &QComboBox::currentIndexChanged, this, &CellFormatDialog::changeCategory);
    for (auto *box : {ui.formatLocale, ui.decimalSeparator, ui.groupSeparator, ui.negativeStyle,
                      ui.currency, ui.currencyPosition})
        connect(box, &QComboBox::currentTextChanged, this, &CellFormatDialog::refreshNumberFormat);
    connect(ui.pattern, &QComboBox::currentTextChanged, this, [this] {
        m_patterns.insert(m_ui->formatType->currentData().toInt(), option(m_ui->pattern));
        refreshNumberFormat();
    });
    for (auto *spin : {ui.decimals, ui.minimumIntegerDigits})
        connect(spin, &QSpinBox::valueChanged, this, &CellFormatDialog::refreshNumberFormat);
    for (auto *box : {ui.grouping, ui.trimTrailingZeros, ui.replaceZero, ui.currencySpacing, ui.multiplyBy100})
        connect(box, &QCheckBox::toggled, this, &CellFormatDialog::refreshNumberFormat);
    for (auto *edit : {ui.prefix, ui.suffix, ui.zeroText, ui.trueText, ui.falseText})
        connect(edit, &QLineEdit::textChanged, this, &CellFormatDialog::refreshNumberFormat);
    loadFormat();
}

void CellFormatDialog::loadFormat()
{
    auto &ui = *m_ui;
    const auto name = ui.formatParameter->currentData().toString();
    const auto originals = m_formats.value(name);
    m_mixedFormats = originals.size() > 1;
    m_initialFormat = originals.size() == 1 ? Format::fromJson(*originals.cbegin()).value_or(Format{})
                                           : Format{};
    const auto f = m_changes.parameterFormats.value(name, m_initialFormat);
    {
        const QScopedValueRollback<bool> guard(m_loadingFormat, true);
        auto *type = ui.formatType;
        if (type->findData(-1) >= 0)
            type->removeItem(type->findData(-1));
        if (m_mixedFormats)
            type->insertItem(0, tr("Mixt"), -1);
        if (f.type == Type::Template && name.isEmpty() && type->findData(int(Type::Template)) < 0)
            type->addItem(tr("Șablon"), int(Type::Template));
        const bool mixed = m_mixedFormats && !m_changes.parameterFormats.contains(name);
        type->setCurrentIndex(type->findData(mixed ? -1 : int(f.type)));
        selectOption(ui.formatLocale, f.locale);
        ui.decimals->setValue(f.decimals);
        ui.minimumIntegerDigits->setValue(f.minimumIntegerDigits);
        selectOption(ui.decimalSeparator, f.decimalSeparator);
        selectOption(ui.groupSeparator, f.groupSeparator);
        ui.grouping->setChecked(f.grouping);
        ui.trimTrailingZeros->setChecked(f.trimTrailingZeros);
        ui.negativeStyle->setCurrentIndex(int(f.negativeStyle));
        ui.prefix->setText(f.prefix);
        ui.suffix->setText(f.suffix);
        ui.replaceZero->setChecked(f.zeroText.has_value());
        ui.zeroText->setText(f.zeroText.value_or(QString()));
        ui.currency->setCurrentText(f.currency.isEmpty() ? QStringLiteral("MDL") : f.currency);
        ui.currencyPosition->setCurrentIndex(int(f.currencyPosition));
        ui.currencySpacing->setChecked(f.currencySpacing);
        ui.multiplyBy100->setChecked(f.multiplyBy100);
        ui.trueText->setText(f.trueText);
        ui.falseText->setText(f.falseText);
        m_patterns.clear();
        if (temporal(f.type))
            m_patterns.insert(int(f.type), f.pattern);
    }
    changeCategory();
}

void CellFormatDialog::changeCategory()
{
    if (m_loadingFormat)
        return;
    auto &ui = *m_ui;
    const int category = ui.formatType->currentData().toInt();
    const auto type = Type(category);
    ui.formatLocale->setEnabled(category > 0);
    ui.numericOptions->setVisible(type == Type::Number || type == Type::Currency || type == Type::Percent);
    ui.currencyOptions->setVisible(type == Type::Currency);
    ui.multiplyBy100->setVisible(type == Type::Percent);
    ui.booleanOptions->setVisible(type == Type::Boolean);
    ui.dateOptions->setVisible(temporal(type));
    if (temporal(type)) {
        const QSignalBlocker blocker(ui.pattern);
        ui.pattern->clear();
        ui.pattern->addItem(tr("Implicit"));
        if (type == Type::Date)
            ui.pattern->addItems({"dd.MM.yyyy", "dd/MM/yyyy", "yyyy-MM-dd", "d MMMM yyyy", "MMMM yyyy"});
        else if (type == Type::Time)
            ui.pattern->addItems({"HH:mm:ss", "HH:mm", "hh:mm AP"});
        else
            ui.pattern->addItems({"dd.MM.yyyy HH:mm:ss", "dd.MM.yyyy HH:mm", "yyyy-MM-dd HH:mm"});
        selectOption(ui.pattern, m_patterns.value(category));
    }
    refreshNumberFormat();
}

void CellFormatDialog::refreshNumberFormat()
{
    if (m_loadingFormat)
        return;
    auto &ui = *m_ui;
    const auto name = ui.formatParameter->currentData().toString();
    auto locale = ReportNumberFormat::documentLocale(m_sample.root);
    QString error;
    if (!name.isEmpty()) {
        const bool mixed = m_mixedLocales && ui.templateLocale->currentText() == tr("Mixt");
        const auto selected = mixed ? m_templateLocale : option(ui.templateLocale);
        if (!selected.isEmpty() && !Format::validLocale(selected))
            error = tr("Verificați câmpul %1.").arg(ui.templateLocaleLabel->text());
        else if (!selected.isEmpty())
            locale = QLocale(selected);
        m_changes.templateLocale.reset();
        if (!mixed && (m_mixedLocales || selected != m_templateLocale))
            m_changes.templateLocale = selected;
        const auto label = tr("Implicit (%1)").arg(locale.name());
        if (label != ui.formatLocale->itemText(0)) {
            const QSignalBlocker blocker(ui.formatLocale);
            const auto current = option(ui.formatLocale);
            ui.formatLocale->setItemText(0, label);
            selectOption(ui.formatLocale, current);
        }
    }
    ui.zeroText->setEnabled(ui.replaceZero->isChecked());
    ui.groupSeparator->setEnabled(ui.grouping->isChecked() || !option(ui.groupSeparator).isEmpty());
    const int category = ui.formatType->currentData().toInt();
    auto f = m_initialFormat;
    f.type = category < 0 ? Type::Automatic : Type(category);
    f.locale = option(ui.formatLocale);
    f.decimals = ui.decimals->value();
    f.minimumIntegerDigits = ui.minimumIntegerDigits->value();
    f.grouping = ui.grouping->isChecked();
    f.trimTrailingZeros = ui.trimTrailingZeros->isChecked();
    f.groupSeparator = option(ui.groupSeparator);
    f.decimalSeparator = option(ui.decimalSeparator);
    f.negativeStyle = Format::NegativeStyle(ui.negativeStyle->currentIndex());
    f.prefix = ui.prefix->text();
    f.suffix = ui.suffix->text();
    f.zeroText.reset();
    if (ui.replaceZero->isChecked())
        f.zeroText = ui.zeroText->text();
    f.currency = ui.currency->currentText();
    f.currencyPosition = Format::CurrencyPosition(ui.currencyPosition->currentIndex());
    f.currencySpacing = ui.currencySpacing->isChecked();
    f.multiplyBy100 = ui.multiplyBy100->isChecked();
    f.pattern = m_patterns.value(category);
    f.trueText = ui.trueText->text();
    f.falseText = ui.falseText->text();

    const auto json = f.toJson();
    QString field;
    const auto parsed = Format::fromJson(json, &field);
    QStringList examples;
    QVariant sampleValue;
    if (category < 0)
        examples << tr("Formate diferite. Selectați o categorie pentru a le înlocui.");
    else if (!parsed)
        error = tr("Verificați câmpul %1.").arg(field);
    else if (f.type == Type::Template)
        examples << tr("Formate individuale pentru %1 parametri.").arg(f.parameters.size());
    else {
        const auto example = [&examples, &f, &locale, &error, &sampleValue](const QVariant &value) {
            if (!error.isEmpty())
                return;
            if (!sampleValue.isValid())
                sampleValue = value;
            const auto text = ReportValueFormatter::format(value, f, locale, &error);
            examples << (text.isEmpty() ? tr("(gol)") : text);
        };
        const QDateTime stamp(QDate(2026, 12, 16), QTime(14, 35, 20));
        if (temporal(f.type))
            example(stamp);
        else if (f.type == Type::Boolean) {
            example(true);
            example(false);
        } else {
            const double value = f.type == Type::Percent ? 0.2 : 12345.5;
            example(value);
            example(-value);
            example(0);
        }
    }
    if (!error.isEmpty())
        examples.clear();
    ui.formatExample->setText(examples.join(QStringLiteral("     •     ")));
    ui.formatError->setText(error);
    ui.formatError->setVisible(!error.isEmpty());
    ui.buttons->button(QDialogButtonBox::Ok)->setEnabled(error.isEmpty());
    const bool changed = category >= 0 && error.isEmpty() &&
                         (m_mixedFormats || json != m_initialFormat.toJson());
    if (!name.isEmpty()) {
        ui.formatParameter->setEnabled(error.isEmpty());
        if (changed)
            m_changes.parameterFormats.insert(name, f);
        else
            m_changes.parameterFormats.remove(name);
        updatePreview();
        previewTemplate();
        return;
    }
    m_changes.numberFormat.reset();
    if (changed)
        m_changes.numberFormat = f;
    const ReportCell active{m_sample.cell(0, 0)};
    if (active.content() == ReportCell::Content::Parameter) {
        ReportEngine::Parameters values;
        if (category > 0 && sampleValue.isValid() && error.isEmpty())
            values.insert(active.fields.value("parameter").toString(), sampleValue);
        ui.sample->table.setPreview(values);
    }
    updatePreview();
}

void CellFormatDialog::previewTemplate()
{
    auto &ui = *m_ui;
    const ReportCell cell{ui.sample->table.doc.cell(0, 0)};
    const auto current = Format::fromJson(cell.fields.value("numberFormat")).value_or(Format{});
    auto values = m_values;
    // Folosim datele din F5 și completăm doar parametrii formatați fără valoare de probă.
    for (int i = 0; i < ui.formatParameter->count(); ++i) {
        const auto name = ui.formatParameter->itemData(i).toString();
        if (values.contains(name))
            continue;
        const auto type = current.type == Type::Template ? current.parameters.value(name).type : current.type;
        if (temporal(type))
            values.insert(name, QDateTime(QDate(2026, 12, 16), QTime(14, 35, 20)));
        else if (type == Type::Boolean)
            values.insert(name, true);
        else if (type == Type::Number)
            values.insert(name, 125);
        else if (type == Type::Currency)
            values.insert(name, 12345.5);
        else if (type == Type::Percent)
            values.insert(name, 0.2);
    }
    ui.sample->table.setPreview(values);
    QString warning;
    const auto locale = Format::documentLocale(m_sample.root);
    ui.templateExample->setText(ReportEngine::evaluate(cell, values, locale, &warning));
    ui.templateWarning->setText(warning);
    ui.templateWarning->setVisible(!warning.isEmpty());
}
