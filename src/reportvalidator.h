#pragma once
#include "reportrenderer.h"

class ReportValidator {
public:
    enum class Severity { Error, Warning, Info };
    enum class Code {
        InvalidJson, InvalidField, DuplicateCell, OverlappingCells, ImplicitRows,
        InvalidTemplate, MissingParameter, IncompatibleFormat, UnusedFormat,
        MissingImage, AreaBoundary, PrintableWidth, Pagination, LayoutUnavailable, Summary
    };

    struct Issue {
        Severity severity;
        Code code;
        QString message;
        QString path;
        // Coordonate de la zero. Un dreptunghi gol indică o problemă fără celulă asociată.
        QRect cells;
        QString area;
        QString parameter;
    };

    struct Result {
        QList<Issue> issues;
        int pageCount = 0;
        [[nodiscard]] bool hasErrors() const;
    };

    struct Context {
        ReportEngine::Parameters parameters;
        ReportRenderer::Images images;
        QFont fallback = QFont(QStringLiteral("Arial"), 10);
    };

    [[nodiscard]] static Result validate(const ReportDocument &document, const Context &context);
    [[nodiscard]] static Result validate(const ReportDocument &document) { return validate(document, {}); }
    [[nodiscard]] static Result validateJson(const QByteArray &data, const Context &context);
    [[nodiscard]] static Result validateJson(const QByteArray &data) { return validateJson(data, {}); }
};
