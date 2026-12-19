#include "reportvalueformatter.h"
#include <QCoreApplication>
#include <QDateTime>
#include <cmath>

namespace
{
using Format = ReportNumberFormat;
using Type = Format::Type;

// Separăm cifrele întregi de fracție fără a converti întregii pe 64 de biți în double.
std::optional<QString> magnitude(const QVariant &value, int decimals, bool scale, bool &negative)
{
    QString digits;
    switch (value.typeId()) {
    case QMetaType::Int:
    case QMetaType::Long:
    case QMetaType::Short:
    case QMetaType::SChar:
    case QMetaType::LongLong:
        digits = QString::number(value.toLongLong());
        break;
    case QMetaType::UInt:
    case QMetaType::ULong:
    case QMetaType::UShort:
    case QMetaType::UChar:
    case QMetaType::ULongLong:
        digits = QString::number(value.toULongLong());
        break;
    case QMetaType::Float:
    case QMetaType::Double: {
        const double number = value.toDouble() * (scale ? 100.0 : 1.0);
        if (!std::isfinite(number))
            return std::nullopt;
        negative = number < 0;
        return QString::number(std::abs(number), 'f', decimals);
    }
    default:
        return std::nullopt;
    }
    negative = digits.startsWith('-');
    if (negative)
        digits.remove(0, 1);
    if (scale && digits != "0")
        digits += QStringLiteral("00");
    if (decimals)
        digits += QLatin1Char('.') + QString(decimals, '0');
    return digits;
}

std::optional<QString> numericText(const QVariant &value, const Format &f, const QLocale &locale)
{
    if (f.decimals < 0 || f.decimals > 15 || f.minimumIntegerDigits < 1 || f.minimumIntegerDigits > 1000 ||
        (f.type == Type::Currency && f.currency.trimmed().isEmpty()))
        return std::nullopt;
    bool negative = false;
    const auto amount = magnitude(value, f.decimals, f.type == Type::Percent && f.multiplyBy100, negative);
    if (!amount)
        return std::nullopt;
    const auto point = amount->indexOf('.');
    auto whole = amount->left(point).rightJustified(f.minimumIntegerDigits, '0');
    auto fraction = point < 0 ? QString() : amount->mid(point + 1);
    const bool zero = value.toDouble() == 0;
    if (zero && f.zeroText)
        return *f.zeroText;
    if (f.trimTrailingZeros)
        while (fraction.endsWith('0'))
            fraction.chop(1);
    const auto decimal = f.decimalSeparator.isEmpty() ? locale.decimalPoint() : f.decimalSeparator;
    const auto group = f.groupSeparator.isEmpty() ? locale.groupSeparator() : f.groupSeparator;
    if (f.grouping && decimal == group)
        return std::nullopt;
    if (f.grouping)
        for (auto i = whole.size() - 3; i > 0; i -= 3)
            whole.insert(i, group);
    QString text = whole;
    if (!fraction.isEmpty())
        text += decimal + fraction;
    if (f.type == Type::Currency) {
        const auto space = f.currencySpacing ? QStringLiteral(" ") : QString();
        text = f.currencyPosition == Format::CurrencyPosition::Before ? f.currency + space + text
                                                                      : text + space + f.currency;
    } else if (f.type == Type::Percent) {
        text += QLatin1Char(' ') + locale.percent();
    }
    text = f.prefix + text + f.suffix;
    if (negative) {
        switch (f.negativeStyle) {
        case Format::NegativeStyle::Minus:
            text.prepend(locale.negativeSign());
            break;
        case Format::NegativeStyle::Parentheses:
            text = '(' + text + ')';
            break;
        case Format::NegativeStyle::TrailingMinus:
            text += locale.negativeSign();
            break;
        }
    }
    return text;
}
}

QString ReportValueFormatter::format(const QVariant &value, const Format &f, const QLocale &documentLocale,
                                     QString *error)
{
    if (error)
        error->clear();
    if (value.isNull())
        return {};
    const auto locale = f.resolvedLocale(documentLocale);
    switch (f.type) {
    case Type::Automatic: {
        auto converted = value;
        if (converted.convert(QMetaType::fromType<QString>()))
            return converted.toString();
        break;
    }
    case Type::Number:
    case Type::Currency:
    case Type::Percent:
        if (const auto text = numericText(value, f, locale))
            return *text;
        break;
    case Type::Boolean:
        if (value.typeId() == QMetaType::Bool)
            return value.toBool() ? f.trueText : f.falseText;
        break;
    case Type::Date:
        if ((value.typeId() == QMetaType::QDate || value.typeId() == QMetaType::QDateTime) &&
            value.toDate().isValid())
            return locale.toString(value.toDate(),
                                   f.pattern.isEmpty() ? QStringLiteral("dd.MM.yyyy") : f.pattern);
        break;
    case Type::Time:
        if ((value.typeId() == QMetaType::QTime || value.typeId() == QMetaType::QDateTime) &&
            value.toTime().isValid())
            return locale.toString(value.toTime(),
                                   f.pattern.isEmpty() ? QStringLiteral("HH:mm:ss") : f.pattern);
        break;
    case Type::DateTime:
        if (value.typeId() == QMetaType::QDateTime && value.toDateTime().isValid())
            return locale.toString(value.toDateTime(),
                                   f.pattern.isEmpty() ? QStringLiteral("dd.MM.yyyy HH:mm:ss") : f.pattern);
        break;
    case Type::Template:
        break;
    }
    if (error)
        *error =
            QCoreApplication::translate("ReportValueFormatter", "Valoarea este incompatibilă cu formatul.");
    return value.toString();
}

QString ReportValueFormatter::formatParameter(const QString &name, const QVariant &value, const Format &f,
                                              const QLocale &documentLocale, QString *error)
{
    if (f.type != Type::Template)
        return format(value, f, documentLocale, error);
    return format(value, f.parameters.value(name), f.resolvedLocale(documentLocale), error);
}
