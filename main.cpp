#include "jsondesigner.h"
#include "reportdocument.h"
#include <QApplication>
#include <QFile>
#include <QIcon>
#include <QJsonDocument>
#include <QSettings>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QTextStream>
#include <cstdio>
#include <string_view>

namespace {
constexpr std::string_view kCheckCompatibility = "--check-compatibility";
constexpr std::string_view kVersion = "--version";

QString checkTemplate(const QString &source, const QTemporaryDir &directory)
{
    QFile file(source);
    if (!file.open(QIODevice::ReadOnly))
        return file.errorString();
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError)
        return file.errorString();

    // Comparăm aceeași versiune a fișierului chiar dacă originalul se schimbă în timpul verificării.
    QTemporaryFile snapshot(directory.filePath(QStringLiteral("sursa-XXXXXX")));
    if (!snapshot.open() || snapshot.write(bytes) != bytes.size() || !snapshot.flush())
        return QStringLiteral("Copie temporară: %1").arg(snapshot.errorString());
    snapshot.close();
    ReportDocument document;
    if (const auto error = ReportSerializer::load(snapshot.fileName(), document); !error.isEmpty())
        return QStringLiteral("Încărcare: %1").arg(error);
    const auto original = QJsonDocument::fromJson(bytes);

    const auto destination = directory.filePath(QStringLiteral("verificare.json"));
    if (const auto error = ReportSerializer::save(destination, document); !error.isEmpty())
        return QStringLiteral("Salvare temporară: %1").arg(error);

    QFile saved(destination);
    if (!saved.open(QIODevice::ReadOnly))
        return saved.errorString();
    const auto savedBytes = saved.readAll();
    if (saved.error() != QFileDevice::NoError)
        return saved.errorString();
    if (original != QJsonDocument::fromJson(savedBytes))
        return QStringLiteral("Salvarea fără editare nu a păstrat conținutul JSON.");
    return {};
}

int checkCompatibility(const QStringList &paths)
{
    QTextStream out(stdout);
    QTextStream errors(stderr);
    if (paths.isEmpty()) {
        errors << "Utilizare: JSONDesignerApp --check-compatibility <machetă.json> [...]\n";
        return 2;
    }

    const QTemporaryDir directory;
    if (!directory.isValid()) {
        errors << "Nu s-a putut crea directorul temporar: " << directory.errorString() << '\n';
        return 2;
    }

    qsizetype failed = 0;
    for (const auto &path : paths) {
        const auto error = checkTemplate(path, directory);
        if (error.isEmpty()) {
            out << "OK: " << path << '\n';
        } else {
            ++failed;
            errors << "EROARE: " << path << ": " << error << '\n';
        }
    }
    out << "Machete verificate: " << paths.size() << " · Compatibile: " << paths.size() - failed
        << " · Cu erori: " << failed << '\n';
    return failed == 0 ? 0 : 1;
}
}

int main(int argc, char **argv)
{
    if (argc > 1 && std::string_view(argv[1]) == kVersion) {
        QTextStream(stdout) << "JSONDesigner " << JSONDesigner::version() << '\n';
        return 0;
    }
    if (argc > 1 && std::string_view(argv[1]) == kCheckCompatibility) {
        const QCoreApplication app(argc, argv);
        return checkCompatibility(app.arguments().mid(2));
    }

    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("JSONDesigner"));
    QCoreApplication::setApplicationVersion(JSONDesigner::version());
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/branding/jsondesigner.svg")));
    QSettings settings("JSONDesigner", "JSONDesigner");

    JSONDesigner window;
    window.enablePreferences(settings);
    window.open(":/invoice.json");

    if (argc > 1)
        window.open(app.arguments().at(1));
    window.show();

    return app.exec();
}
