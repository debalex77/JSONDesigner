#pragma once
#include <QJsonObject>
#include <QLocale>
#include <QMap>
#include <optional>

struct ReportNumberFormat {

    enum class Type
    {
        Automatic,
        Number,
        Currency,
        Percent,
        Date,
        Time,
        DateTime,
        Boolean,
        Template
    };

    enum class NegativeStyle
    {
        Minus,
        Parentheses,
        TrailingMinus
    };

    enum class CurrencyPosition
    {
        Before,
        After
    };

    Type type = Type::Automatic;
    QString locale;
    int decimals = 2;
    bool grouping = true;
    QString decimalSeparator, groupSeparator;
    bool trimTrailingZeros = false;
    std::optional<QString> zeroText;
    NegativeStyle negativeStyle = NegativeStyle::Minus;
    int minimumIntegerDigits = 1;
    QString prefix, suffix;
    QString currency;
    CurrencyPosition currencyPosition = CurrencyPosition::After;
    bool currencySpacing = true;
    bool multiplyBy100 = true;
    QString pattern;
    QString trueText = QStringLiteral("true");
    QString falseText = QStringLiteral("false");
    QMap<QString, ReportNumberFormat> parameters;

    [[nodiscard]] static bool validLocale(const QJsonValue &value);

    // Pentru rădăcina unui document validat de ReportSerializer.
    [[nodiscard]] static QLocale documentLocale(const QJsonObject &root,
                                                const QLocale &fallback = QLocale());

    [[nodiscard]] QLocale resolvedLocale(const QLocale &fallback = QLocale()) const;

    // Calea erorii începe cu numberFormat, inclusiv pentru parametrii din șabloane.
    [[nodiscard]] static std::optional<ReportNumberFormat> fromJson(const QJsonValue &value,
                                                                    QString *invalidField = nullptr);
    [[nodiscard]] QJsonValue toJson() const;
    // Scrie opțiunile editate păstrând extensiile proprii fiecărei celule destinație.
    [[nodiscard]] QJsonValue toJson(QJsonObject original) const;

private:
    QJsonObject m_original;
};
