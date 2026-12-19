#include "reportnumberformat.h"

namespace
{
using Format = ReportNumberFormat;
using Type = Format::Type;
using Qt::Literals::StringLiterals::operator""_L1;

constexpr QLatin1StringView kTypes[] = {""_L1,     "number"_L1,   "currency"_L1, "percent"_L1, "date"_L1,
                                        "time"_L1, "datetime"_L1, "boolean"_L1,  "template"_L1};
constexpr QLatin1StringView kStyles[] = {"minus"_L1, "parentheses"_L1, "trailingMinus"_L1};
constexpr QLatin1StringView kPositions[] = {"before"_L1, "after"_L1};

template <size_t N> int indexOf(const QLatin1StringView (&names)[N], const QJsonValue &value)
{
    if (value.isString()) {
        const auto name = value.toString();
        for (size_t i = 0; i < N; ++i)
            if (names[i] == name)
                return int(i);
    }

    return -1;
}

bool numeric(Type type)
{
    return type == Type::Number ||
           type == Type::Currency ||
           type == Type::Percent;
}

QString validate(const QJsonObject &obj, Type type)
{
    const bool number = numeric(type);
    const bool temporal = type == Type::Date ||
                          type == Type::Time ||
                          type == Type::DateTime;

    if (obj.contains("locale") && !Format::validLocale(obj.value("locale")))
        return QStringLiteral("locale");

    for (auto key : {"grouping", "trimTrailingZeros", "currencySpacing", "multiplyBy100"}) {
        const auto value = obj.value(key);
        if (value.isUndefined())
            continue;

        if (!number || !value.isBool() ||
            (QLatin1StringView(key) == "currencySpacing" && type != Type::Currency) ||
            (QLatin1StringView(key) == "multiplyBy100" && type != Type::Percent))
            return key;
    }

    for (auto key : {"prefix", "suffix", "zeroText", "decimalSeparator", "groupSeparator"}) {
        const auto value = obj.value(key);
        if (value.isUndefined())
            continue;

        const QLatin1StringView name(key);
        if (!number || (!value.isString() && !(name == "zeroText" && value.isNull())))
            return key;

        if (name == "decimalSeparator" || name == "groupSeparator") {
            const auto separator = value.toString();
            if (separator.size() != 1 || separator.front().isDigit() || !separator.front().isPrint())
                return key;
        }
    }

    if (obj.contains("decimalSeparator") &&
        obj.value("decimalSeparator") == obj.value("groupSeparator"))
        return QStringLiteral("groupSeparator");

    if (obj.contains("decimals") &&
        (!number || obj.value("decimals").toInt(-1) < 0 || obj.value("decimals").toInt() > 15))
        return QStringLiteral("decimals");

    if (obj.contains("minimumIntegerDigits") &&
        (!number || obj.value("minimumIntegerDigits").toInt() < 1 ||
                                                 obj.value("minimumIntegerDigits").toInt() > 1000))
        return QStringLiteral("minimumIntegerDigits");

    if (obj.contains("negativeStyle") &&
        (!number || indexOf(kStyles, obj.value("negativeStyle")) < 0))
        return QStringLiteral("negativeStyle");

    if (type == Type::Currency ? obj.value("currency").toString().trimmed().isEmpty()
                               : obj.contains("currency"))
        return QStringLiteral("currency");

    if (obj.contains("currencyPosition") &&
        (type != Type::Currency || indexOf(kPositions, obj.value("currencyPosition")) < 0))
        return QStringLiteral("currencyPosition");

    if (obj.contains("pattern") &&
        (!temporal || obj.value("pattern").toString().trimmed().isEmpty()))
        return QStringLiteral("pattern");

    for (auto key : {"trueText", "falseText"})
        if (obj.contains(key) && (type != Type::Boolean || !obj.value(key).isString()))
            return key;

    if (type == Type::Template ? !obj.value("parameters").isObject() : obj.contains("parameters"))
        return QStringLiteral("parameters");

    return {};
}
}

bool ReportNumberFormat::validLocale(const QJsonValue &value)
{
    const auto name = value.toString();

    return !name.isEmpty() &&
           QLocale(name).name() == name;
}

QLocale ReportNumberFormat::documentLocale(const QJsonObject &root, const QLocale &fallback)
{
    const auto name = root.value("locale").toString();

    return name.isEmpty()
               ? fallback
               : QLocale(name);
}

QLocale ReportNumberFormat::resolvedLocale(const QLocale &fallback) const
{
    return locale.isEmpty()
               ? fallback
               : QLocale(locale);
}

std::optional<ReportNumberFormat> ReportNumberFormat::fromJson(const QJsonValue &value, QString *invalidField)
{
    if (invalidField)
        invalidField->clear();

    ReportNumberFormat result;
    if (value.isNull() || value.isUndefined())
        return result;

    const auto fail = [invalidField](const QString &field) -> std::optional<ReportNumberFormat> {
        if (invalidField)
            *invalidField =
                field.isEmpty()
                                ? QStringLiteral("numberFormat")
                                : QStringLiteral("numberFormat.") + field;
        return std::nullopt;
    };

    if (!value.isObject())
        return fail({});

    const auto obj = value.toObject();
    const int index = indexOf(kTypes, obj.value("type"));

    if (index <= 0)
        return fail(QStringLiteral("type"));

    result.type = Type(index);
    if (const auto error = validate(obj, result.type); !error.isEmpty())
        return fail(error);

    result.m_original = obj;
    result.locale            = obj.value("locale").toString();
    result.decimals          = obj.value("decimals").toInt(result.decimals);
    result.grouping          = obj.value("grouping").toBool(result.grouping);
    result.decimalSeparator  = obj.value("decimalSeparator").toString();
    result.groupSeparator    = obj.value("groupSeparator").toString();
    result.trimTrailingZeros = obj.value("trimTrailingZeros").toBool();

    if (obj.value("zeroText").isString())
        result.zeroText = obj.value("zeroText").toString();

    if (obj.contains("negativeStyle"))
        result.negativeStyle = NegativeStyle(indexOf(kStyles, obj.value("negativeStyle")));

    result.minimumIntegerDigits = obj.value("minimumIntegerDigits").toInt(1);
    result.prefix   = obj.value("prefix").toString();
    result.suffix   = obj.value("suffix").toString();
    result.currency = obj.value("currency").toString();

    if (obj.contains("currencyPosition"))
        result.currencyPosition = CurrencyPosition(indexOf(kPositions, obj.value("currencyPosition")));

    result.currencySpacing = obj.value("currencySpacing").toBool(true);
    result.multiplyBy100   = obj.value("multiplyBy100").toBool(true);
    result.pattern         = obj.value("pattern").toString();
    result.trueText        = obj.value("trueText").toString(result.trueText);
    result.falseText       = obj.value("falseText").toString(result.falseText);

    const auto formats = obj.value("parameters").toObject();
    for (auto it = formats.begin(); it != formats.end(); ++it) {
        const auto key = it.key();
        const auto path = QStringLiteral("parameters.") + key;
        if (key.trimmed().isEmpty() ||
            key.contains('[') ||
            key.contains(']') ||
            key.contains('\r') ||
            key.contains('\n'))
            return fail(path);

        if (it.value().toObject().value("type") == QStringLiteral("template"))
            return fail(path + QStringLiteral(".type"));

        QString error;
        const auto child = fromJson(it.value(), &error);
        if (!child)
            return fail(path + error.sliced(QStringLiteral("numberFormat").size()));

        result.parameters.insert(key, *child);
    }

    return result;
}

QJsonValue ReportNumberFormat::toJson() const
{
    return toJson(m_original);
}

QJsonValue ReportNumberFormat::toJson(QJsonObject obj) const
{
    if (type == Type::Automatic)
        return QJsonValue::Null;

    obj.insert("type", QString(kTypes[int(type)]));

    // Păstrăm câmpurile explicite, inclusiv valorile implicite și extensiile necunoscute.
    const auto put = [&obj](const QString &key,
                            const QJsonValue &value,
                            const QJsonValue &initial,
                            bool applicable) {
        if (!applicable)
            obj.remove(key);
        else if (obj.contains(key) || value != initial)
            obj.insert(key, value);
    };

    put("locale", locale, {}, !locale.isEmpty());
    const bool number = numeric(type);
    put("decimals",          decimals, 2, number);
    put("grouping",          grouping, true, number);
    put("decimalSeparator",  decimalSeparator, {}, number && !decimalSeparator.isEmpty());
    put("groupSeparator",    groupSeparator, {}, number && !groupSeparator.isEmpty());
    put("trimTrailingZeros", trimTrailingZeros, false, number);
    put("zeroText", zeroText ? QJsonValue(*zeroText) : QJsonValue(QJsonValue::Null), {}, number);
    put("negativeStyle",     QString(kStyles[int(negativeStyle)]), "minus", number);
    put("minimumIntegerDigits", minimumIntegerDigits, 1, number);
    put("prefix",           prefix, "", number);
    put("suffix",           suffix, "", number);
    put("currency",         currency, {}, type == Type::Currency);
    put("currencyPosition", QString(kPositions[int(currencyPosition)]), "after", type == Type::Currency);
    put("currencySpacing",  currencySpacing, true, type == Type::Currency);
    put("multiplyBy100",    multiplyBy100, true, type == Type::Percent);
    const bool temporal = type == Type::Date || type == Type::Time || type == Type::DateTime;
    put("pattern",   pattern, {}, temporal && !pattern.isEmpty());
    put("trueText",  trueText, "true", type == Type::Boolean);
    put("falseText", falseText, "false", type == Type::Boolean);

    QJsonObject children;
    if (type == Type::Template)
        for (auto it = parameters.cbegin(); it != parameters.cend(); ++it)
            children.insert(it.key(), it.value().toJson());
    put("parameters", children, {}, type == Type::Template);

    return obj;
}
