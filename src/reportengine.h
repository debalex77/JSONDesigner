#pragma once
#include "reportdocument.h"
#include <optional>
#include <QSet>
#include <QVariant>
#include <QLocale>

class ReportEngine {
public:

    // Pastram tipurile pana la substitutie si acceptam si dictionarele text existente
    class Parameters final : public QVariantHash
    {

    public:
        using QVariantHash::QVariantHash;
        Parameters() = default;
        Parameters(const QVariantHash &values) : QVariantHash(values) {}
        Parameters(const QHash<QString, QString> &values);
    };

    //---------------------------------------------------------------------------------

    enum class Placement { Below, Right };

    struct Instance {
        QString area;
        Parameters values;
        QString columnArea = {};
        Placement placement = Placement::Below;

        Instance &setParameter(const QString &name, const QVariant &value);

        // Actualizeaza doar cheile furnizate.
        Instance &setParameters(const Parameters &parameters);
        [[nodiscard]] bool hasParameter(const QString &name) const { return values.contains(name); }
        [[nodiscard]] QVariant parameter(const QString &name) const { return values.value(name); }
        bool removeParameter(const QString &name) { return values.remove(name) != 0; }
    };

    explicit ReportEngine(const ReportDocument &source);

    // Pentru generare directa
    // output() si appendRight() raporteaza regiunile inexistente
    [[nodiscard]] Instance getArea(const QString &name,
                                   const QString &columnArea = {}) const;

    // Pentru verificare inainte de completarea parametrilor
    [[nodiscard]] std::optional<Instance> area(const QString &name,
                                               const QString &columnArea = {}) const;

    [[nodiscard]] QRect bounds(const Instance &instance) const;
    [[nodiscard]] QStringList parameterNames(const Instance &instance) const;
    [[nodiscard]] QString output(const Instance &instance);
    [[nodiscard]] QString appendRight(const Instance &instance);
    // Adaugă regiuni din altă machetă pe aceeași grilă. Setările paginii rămân cele ale machetei inițiale.
    [[nodiscard]] QString output(const ReportDocument &source, const Instance &instance);
    [[nodiscard]] QString appendRight(const ReportDocument &source, const Instance &instance);
    [[nodiscard]] ReportDocument result() const;
    // Prima incompatibilitate de format. Rezultatul rămâne utilizabil cu textul inițial.
    [[nodiscard]] const QString &formatWarning() const { return m_formatWarning; }

    [[nodiscard]] static QString generate(const ReportDocument &source,
                                          const QList<Instance> &instances,
                                          ReportDocument &output,
                                          QList<QRect> *placements = nullptr,
                                          QString *formatWarning = nullptr);

    [[nodiscard]] static QStringList parameterNames(const ReportCell &cell,
                                                     bool *complete = nullptr);
    [[nodiscard]] static QStringList parameterNames(const ReportDocument &document);

    // Cheile absente pastreaza marcajul
    // O valoare explicit nula produce text gol
    [[nodiscard]] static QString evaluate(const ReportCell &cell, const Parameters &values,
                                          const QLocale &documentLocale = QLocale(),
                                          QString *warning = nullptr);

private:
    struct AreaKey {
        QString name;
        int first;
        int last;
        QJsonValue settings = QJsonValue::Undefined;

        bool operator==(const AreaKey &) const = default;
        friend size_t qHash(const AreaKey &key, size_t seed)
        {
            return qHashMulti(seed, key.name, key.first, key.last, key.settings);
        }
    };

    [[nodiscard]] static QRect bounds(const ReportDocument &source, const Instance &instance);
    [[nodiscard]] QString place(const ReportDocument &document, const Instance &instance,
                                Placement placement);

    ReportDocument m_source;
    ReportDocument m_result;

    QJsonArray  m_rows, m_columns, m_images;
    QJsonObject m_areas, m_columnAreas, m_areaSettings;

    QHash<QString, int> m_rowCounts, m_columnCounts;

    QSet<AreaKey> m_rowRanges, m_columnRanges;

    QString m_formatWarning;
    QRect m_last;
};
