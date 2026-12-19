#include "parameterinput.h"
#include <QComboBox>
#include <QDateTime>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSignalBlocker>

ParameterInput::ParameterInput(QComboBox *type, QPlainTextEdit *editor, QLabel *warning,
                               const QLocale &locale)
    : m_type(type), m_editor(editor), m_warning(warning), m_locale(locale)
{
    m_locale.setNumberOptions(QLocale::RejectGroupSeparator | QLocale::OmitGroupSeparator);
    m_type->addItem(tr("Text"), int(QMetaType::QString));
    m_type->addItem(tr("Număr"), int(QMetaType::Double));
    m_type->addItem(tr("Dată (AAAA-LL-ZZ)"), int(QMetaType::QDate));
    m_type->addItem(tr("Oră (HH:mm:ss)"), int(QMetaType::QTime));
    m_type->addItem(tr("Dată și oră (ISO 8601)"), int(QMetaType::QDateTime));
    m_type->addItem(tr("Logic (true / false)"), int(QMetaType::Bool));
    m_warning->setText(tr("Valoare invalidă pentru tipul ales. Se păstrează ca text."));
    m_warning->hide();
    connect(m_editor, &QPlainTextEdit::textChanged, this, &ParameterInput::readValue);
    connect(m_type, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_editor->document()->isEmpty())
            readValue();
        else
            m_warning->hide();
    });
}

void ParameterInput::display(const QVariant &value, bool enabled)
{
    const QSignalBlocker typeBlock(m_type);
    const QSignalBlocker editorBlock(m_editor);
    m_warning->hide();
    m_editor->setEnabled(enabled);
    m_type->setEnabled(enabled);
    int type = value.typeId();
    if (type == QMetaType::Int || type == QMetaType::LongLong || type == QMetaType::UInt ||
        type == QMetaType::ULongLong || type == QMetaType::Float)
        type = QMetaType::Double;
    m_type->setCurrentIndex(qMax(0, m_type->findData(type)));
    m_editor->setPlainText(value.toString());
}

void ParameterInput::readValue()
{
    const auto raw = m_editor->toPlainText();
    const auto text = raw.trimmed();
    QVariant value;
    switch (m_type->currentData().toInt()) {
    case QMetaType::Double: {
        bool ok = false;
        const auto integer = text.toLongLong(&ok);
        if (ok) {
            value = integer;
            break;
        }
        const auto positive = text.toULongLong(&ok);
        if (ok) {
            value = positive;
            break;
        }
        auto number = m_locale.toDouble(text, &ok);
        if (!ok)
            number = text.toDouble(&ok);
        if (ok && qIsFinite(number))
            value = number;
        break;
    }
    case QMetaType::QDate:
        if (const auto date = QDate::fromString(text, Qt::ISODate); date.isValid())
            value = date;
        break;
    case QMetaType::QTime:
        if (const auto time = QTime::fromString(text, Qt::ISODateWithMs); time.isValid())
            value = time;
        break;
    case QMetaType::QDateTime:
        if (const auto stamp = QDateTime::fromString(text, Qt::ISODateWithMs); stamp.isValid())
            value = stamp;
        break;
    case QMetaType::Bool:
        if (text == "1" || text.compare("true", Qt::CaseInsensitive) == 0)
            value = true;
        else if (text == "0" || text.compare("false", Qt::CaseInsensitive) == 0)
            value = false;
        break;
    default:
        value = raw;
    }
    m_warning->setVisible(!value.isValid());
    emit valueChanged(value.isValid() ? value : QVariant(raw));
}
