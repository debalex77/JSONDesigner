#pragma once
#include <QStringList>

namespace Tsv {

    bool parse(QStringView text,
           int maxRows,
           int maxColumns,
           QList<QStringList> &rows);

}
