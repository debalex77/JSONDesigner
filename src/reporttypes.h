#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QRect>

enum class ReportBorder : int {
    None   = 0,
    Thin   = 1,
    Dotted = 2,
    Medium = 3,
    Thick  = 4,
    Double = 5,
    Dashed = 6
};

struct ReportCell
{
    enum class Content { Text, Parameter, Template };
    QJsonObject fields;
    [[nodiscard]] Content content() const {
        if (fields["template"].toBool())
            return Content::Template;

        return fields["parameter"].toString().isEmpty()
                   ? Content::Text
                   : Content::Parameter;
    }

    [[nodiscard]] QString displayText() const {
        if (content() == Content::Parameter)
            return "<" + fields["parameter"].toString() + ">";

        return fields["text"].toString();
    }

    [[nodiscard]] QRect bounds() const {
        return {fields["col"].toInt(),
                fields["row"].toInt(),
                fields["colSpan"].toInt(1),
                fields["rowSpan"].toInt(1)};
    }
};

struct ReportAreaSettings {
    bool repeatOnEachPage = false;
    bool keepTogether = false;
    bool operator==(const ReportAreaSettings &) const = default;
};

struct SectionArea {
    QString name;
    int first;
    int last;
};

struct ReportArea {
    QString name;
    int firstRow;
    int lastRow;
    [[nodiscard]] int rowCount() const { return lastRow - firstRow + 1; }
};

struct ReportImage {
    QString name;
    QRect bounds;
    QJsonObject properties;
};
