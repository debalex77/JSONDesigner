#pragma once
#include "reportdocument.h"

// Reguli comune serializării și diagnosticării. Indexarea se face pe copia de lucru.
namespace ReportStructure {
enum class Kind { Field, Duplicate, Overlap };
struct Problem {
    QString path;
    QRect cells;
    QString area;
    Kind kind = Kind::Field;
    [[nodiscard]] QString message() const;
};

[[nodiscard]] QString decode(const QByteArray &data, ReportDocument &document);
[[nodiscard]] QList<Problem> check(ReportDocument &document);
[[nodiscard]] QRect crossingObject(const ReportDocument &document, const QRect &region);
}
