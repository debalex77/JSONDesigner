#include "tsv.h"

bool Tsv::parse(QStringView text,
                int maxRows,
                int maxColumns,
                QList<QStringList> &rows)
{
    QStringList row;
    QString field;
    bool quoted = false, closed = false;

    for (qsizetype i = 0; i < text.size(); ++i) {

        auto ch = text.at(i);
        if (quoted) {

            if (ch != '"')
                field += ch;

            else if (i + 1 < text.size() && text.at(i + 1) == '"') {
                field += '"';
                ++i;

            } else {
                quoted = false;
                closed = true;

            }

        } else if (ch == '\t' || ch == '\n' || ch == '\r') {

            row.append(field);
            field.clear();
            closed = false;

            if (row.size() > maxColumns)
                return false;

            if (ch != '\t') {
                if (ch == '\r' && i + 1 < text.size() && text.at(i + 1) == '\n')
                    ++i;
                rows.append(row);
                row.clear();

                if (rows.size() > maxRows)
                    return false;
            }

        } else if (closed)
            return false;

        else if (ch == '"' && field.isEmpty())
            quoted = true;

        else
            field += ch;

    }

    if (quoted)
        return false;

    if (!row.isEmpty() ||
        !field.isEmpty() ||
        closed) {
        row.append(field);
        rows.append(row);
    }

    if (rows.isEmpty() ||
        rows.size() > maxRows ||
        rows.first().size() > maxColumns)
        return false;

    for (const auto &line : std::as_const(rows))
        if (line.size() != rows.first().size())
            return false;

    return true;
}
