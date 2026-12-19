#include "reportvalidator.h"
#include "reportpagination.h"
#include "reportstructure_p.h"
#include "reportvalueformatter.h"
#include <QGuiApplication>
#include <algorithm>

namespace {
using Code = ReportValidator::Code;
using Severity = ReportValidator::Severity;
using Result = ReportValidator::Result;
using Context = ReportValidator::Context;

bool reservedInBand(const QString &name)
{
    return name == "Page" || name == "Pages" || name == "Date" || name == "Time";
}

void checkContent(Result &result, const ReportCell &cell, const QString &path, const QRect &bounds,
                  const ReportEngine::Parameters &values, const QLocale &locale, bool band = false)
{
    if (cell.content() == ReportCell::Content::Text)
        return;
    bool complete = true;
    const auto names = ReportEngine::parameterNames(cell, &complete);
    if (!complete || (!band && names.isEmpty()))
        result.issues.append({Severity::Warning, Code::InvalidTemplate,
            QCoreApplication::translate("ReportValidator", "Verificați numele parametrului și parantezele marcajelor."),
            path, bounds, {}, {}});

    const auto format = ReportNumberFormat::fromJson(cell.fields.value("numberFormat"));
    if (!format)
        return; // Structura invalidă este raportată separat.
    for (const auto &name : names) {
        if (name.trimmed().isEmpty() || (band && reservedInBand(name)))
            continue;
        const auto value = values.constFind(name);
        if (value == values.cend()) {
            result.issues.append({Severity::Warning, Code::MissingParameter,
                QCoreApplication::translate("ReportValidator", "Lipsește valoarea parametrului %1.").arg(name),
                path, bounds, {}, name});
            continue;
        }
        QString error;
        const auto text = ReportValueFormatter::formatParameter(name, value.value(), *format, locale, &error);
        Q_UNUSED(text)
        if (!error.isEmpty())
            result.issues.append({Severity::Warning, Code::IncompatibleFormat,
                                  QStringLiteral("[%1] %2").arg(name, error), path, bounds, {}, name});
    }
    for (auto it = format->parameters.cbegin(); it != format->parameters.cend(); ++it) {
        if (!names.contains(it.key()))
            result.issues.append({Severity::Warning, Code::UnusedFormat,
                QCoreApplication::translate("ReportValidator", "Formatul pentru %1 nu are un marcaj în șablon.")
                    .arg(it.key()), path + ".numberFormat.parameters." + it.key(), bounds, {}, it.key()});
    }
}

void checkBand(Result &result, const ReportPageBand &band, const QString &path,
               const ReportEngine::Parameters &values, const QLocale &locale)
{
    if (!band.enabled)
        return;
    const auto check = [&result, &path, &values, &locale](const QString &field, const QString &text) {
        const ReportCell cell{QJsonObject{{"template", true}, {"text", text}}};
        checkContent(result, cell, path + "." + field, {}, values, locale, true);
    };
    check("left", band.left);
    check("center", band.center);
    check("right", band.right);
}

void checkRegions(Result &result, const ReportDocument &doc)
{
    for (const auto axis : {Qt::Vertical, Qt::Horizontal}) {
        const auto key = ReportDocument::areaKey(axis);
        for (const auto areas = doc.areas(axis); const auto &area : areas) {
            const int count = area.last - area.first + 1;
            const QRect bounds = axis == Qt::Vertical ? QRect(0, area.first, doc.columns(), count)
                                                       : QRect(area.first, 0, count, doc.rows);
            const auto path = key + "." + area.name;
            if (area.name.trimmed().isEmpty())
                result.issues.append({Severity::Error, Code::InvalidField,
                    QCoreApplication::translate("ReportValidator", "Regiunea nu are denumire."),
                    path, bounds, area.name, {}});
            const auto crossing = ReportStructure::crossingObject(doc, bounds);
            if (crossing.isValid())
                result.issues.append({Severity::Error, Code::AreaBoundary,
                    QCoreApplication::translate("ReportValidator",
                        "Regiunea %1 nu poate fi extrasă integral. Limita ei taie o celulă unită sau o imagine.")
                        .arg(area.name), path, crossing, area.name, {}});
        }
    }
}

void checkLayout(Result &result, const ReportDocument &doc, const Context &context)
{
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        result.issues.append({Severity::Warning, Code::LayoutUnavailable,
            QCoreApplication::translate("ReportValidator", "Verificarea paginării necesită QGuiApplication."),
            "page", {}, {}, {}});
        return;
    }
    const ReportRenderer renderer(doc, context.parameters, context.images, context.fallback);
    const ReportPagination plan(doc, renderer, context.parameters);
    result.pageCount = plan.pageCount();
    if (!plan.error().isEmpty()) {
        const auto cells = plan.errorCells();
        QString name;
        for (const auto areas = doc.areas(); const auto &area : areas) {
            const auto settings = doc.areaSettings(area.name);
            if ((settings.keepTogether || settings.repeatOnEachPage) && cells.left() == 0 &&
                cells.width() == doc.columns() && cells.top() == area.firstRow && cells.bottom() == area.lastRow) {
                name = area.name;
                break;
            }
        }
        result.issues.append({Severity::Error, Code::Pagination, plan.error(),
                              name.isEmpty() ? QStringLiteral("page") : QStringLiteral("areaSettings.") + name,
                              cells, name, {}});
        return;
    }
    const auto first = plan.page(0);
    if (!first.fragments.isEmpty()) {
        const int start = first.fragments.constFirst().cells.right() + 1;
        if (start < doc.columns())
            result.issues.append({Severity::Warning, Code::PrintableWidth,
                QCoreApplication::translate("ReportValidator",
                    "Raportul depășește lățimea imprimabilă. Coloanele de la indicele %1 continuă pe alte pagini.")
                    .arg(start), "columns", QRect(start, 0, doc.columns() - start, doc.rows), {}, {}});
    }
}
}

bool ReportValidator::Result::hasErrors() const
{
    return std::any_of(issues.cbegin(), issues.cend(), [](const Issue &issue) {
        return issue.severity == Severity::Error;
    });
}

ReportValidator::Result ReportValidator::validateJson(const QByteArray &data, const Context &context)
{
    ReportDocument doc;
    const auto error = ReportStructure::decode(data, doc);
    if (error.isEmpty())
        return validate(doc, context);
    Result result;
    result.issues.append({Severity::Error, Code::InvalidJson, error, "$", {}, {}, {}});
    return result;
}

ReportValidator::Result ReportValidator::validate(const ReportDocument &document, const Context &context)
{
    Result result;
    ReportDocument doc;
    doc.root = document.root;
    doc.cells = document.cells;
    const auto problems = ReportStructure::check(doc);
    for (const auto &problem : problems) {
        auto code = Code::InvalidField;
        if (problem.kind == ReportStructure::Kind::Duplicate)
            code = Code::DuplicateCell;
        if (problem.kind == ReportStructure::Kind::Overlap)
            code = Code::OverlappingCells;
        result.issues.append({Severity::Error, code, problem.message(), problem.path,
                              problem.cells, problem.area, {}});
    }
    // Rendererul și paginarea au nevoie de indici și intervale deja validate.
    if (result.hasErrors())
        return result;

    for (const auto warnings = doc.warnings(); const auto &warning : warnings)
        result.issues.append({Severity::Warning, Code::ImplicitRows, warning, "rows", {}, {}, {}});

    const auto locale = ReportNumberFormat::documentLocale(doc.root);
    for (int i = 0; i < doc.cells.size(); ++i) {
        const ReportCell cell{doc.cells.at(i).toObject()};
        checkContent(result, cell, QStringLiteral("cells[%1]").arg(i), cell.bounds(),
                     context.parameters, locale);
    }
    const auto page = ReportPageSettings::fromJson(doc.root.value("page").toObject());
    checkBand(result, page.header, "page.header", context.parameters, locale);
    checkBand(result, page.footer, "page.footer", context.parameters, locale);

    const auto images = doc.images();
    for (int i = 0; i < images.size(); ++i) {
        const auto &image = images.at(i);
        const auto path = QStringLiteral("images[%1]").arg(i);
        if (image.name.trimmed().isEmpty())
            result.issues.append({Severity::Error, Code::InvalidField,
                QCoreApplication::translate("ReportValidator", "Imaginea nu are identificator."),
                path + ".name", image.bounds, {}, {}});
        else if (context.images.value(image.name).isNull())
            result.issues.append({Severity::Warning, Code::MissingImage,
                QCoreApplication::translate("ReportValidator", "Imaginea %1 nu a fost furnizată.").arg(image.name),
                path, image.bounds, {}, {}});
    }
    checkRegions(result, doc);
    checkLayout(result, doc, context);
    result.issues.append({Severity::Info, Code::Summary,
        QCoreApplication::translate("ReportValidator", "Regiuni pe rânduri: %1. Regiuni pe coloane: %2. Parametri în celule: %3.")
            .arg(doc.root.value("areas").toObject().size()).arg(doc.root.value("columnAreas").toObject().size())
            .arg(ReportEngine::parameterNames(doc).size()), "$", {}, {}, {}});
    return result;
}
