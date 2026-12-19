#include "reportpagesettings.h"

QSizeF ReportPageSettings::standardSize(const QString &paper, bool landscape)
{
    QSizeF result;
    if (paper == QLatin1StringView("A3"))
        result = {297, 420};

    else if (paper == QLatin1StringView("A4"))
        result = {210, 297};

    else if (paper == QLatin1StringView("A5"))
        result = {148, 210};

    else if (paper == QLatin1StringView("A6"))
        result = {105, 148};

    else if (paper == QLatin1StringView("Letter"))
        result = {215.9, 279.4};

    return landscape ? result.transposed() : result;
}

QPageLayout ReportPageSettings::fullPageLayout(QSizeF orientedSize)
{
    const bool landscape = orientedSize.width() > orientedSize.height();
    const QPageSize paper(landscape ? orientedSize.transposed() : orientedSize,
                         QPageSize::Millimeter, {}, QPageSize::ExactMatch);
    QPageLayout layout(paper, landscape ? QPageLayout::Landscape : QPageLayout::Portrait, {},
                       QPageLayout::Millimeter);
    layout.setMode(QPageLayout::FullPageMode);
    return layout;
}

ReportPageSettings ReportPageSettings::fromJson(const QJsonObject &page)
{
    ReportPageSettings result;
    result.paperSize = page.value("paperSize").toString(result.paperSize);
    result.landscape = page.value("orientation").toString() == QLatin1StringView("landscape");

    const auto standard = standardSize(result.paperSize, result.landscape);
    result.size = {page.value("width").toDouble(standard.width()),
                   page.value("height").toDouble(standard.height())};

    const auto edges = page.value("margins").toObject();
    result.margins = {edges.value("left").toDouble(result.margins.left()),
                      edges.value("top").toDouble(result.margins.top()),
                      edges.value("right").toDouble(result.margins.right()),
                      edges.value("bottom").toDouble(result.margins.bottom())};
    result.scale = page.value("scale").toDouble(result.scale);
    result.fitToWidth = page.value("fitToWidth").toBool();
    result.fitToPage = page.value("fitToPage").toBool();
    result.centerHorizontally = page.value("centerHorizontally").toBool();
    result.centerVertically = page.value("centerVertically").toBool();

    const auto readBand = [](const QJsonObject &object, ReportPageBand &band) {
        band.enabled = object.value("enabled").toBool();
        band.height  = object.value("height").toDouble(band.height);
        band.font    = object.value("font").toInt(band.font);
        band.left    = object.value("left").toString();
        band.center  = object.value("center").toString(band.center);
        band.right  = object.value("right").toString();
    };

    readBand(page.value("header").toObject(), result.header);
    readBand(page.value("footer").toObject(), result.footer);

    return result;
}

QString ReportPageSettings::invalidField(const QJsonObject &page, qsizetype fontCount)
{
    const auto settings = fromJson(page);
    const auto standard = standardSize(settings.paperSize, settings.landscape);

    if ((page.contains("paperSize") && !page.value("paperSize").isString()) ||
        (!standard.isValid() && settings.paperSize != QLatin1StringView("custom")))
        return QStringLiteral("page.paperSize");

    const auto orientation = page.value("orientation");
    if (!orientation.isUndefined() && orientation != QLatin1StringView("portrait") &&
        orientation != QLatin1StringView("landscape"))
        return QStringLiteral("page.orientation");
    for (const auto key : {"width", "height", "scale"}) {
        const auto value = page.value(key);
        if (!value.isUndefined() && value.toDouble() <= 0)
            return QStringLiteral("page.") + QLatin1StringView(key);
    }

    if (settings.size.isEmpty() || (standard.isValid() && settings.size != standard))
        return QStringLiteral("page.width/height");

    for (const auto key : {"fitToWidth", "fitToPage", "centerHorizontally", "centerVertically"})
        if (page.contains(key) && !page.value(key).isBool())
            return QStringLiteral("page.") + QLatin1StringView(key);

    if (page.contains("margins") && !page.value("margins").isObject())
        return QStringLiteral("page.margins");

    const auto edges = page.value("margins").toObject();
    for (const auto key : {"left", "top", "right", "bottom"})
        if (edges.contains(key) && edges.value(key).toDouble(-1) < 0)
            return QStringLiteral("page.margins.") + QLatin1StringView(key);

    if (settings.printableSize().isEmpty())
        return QStringLiteral("page.margins");

    for (const auto key : {"header", "footer"}) {
        const auto value = page.value(key);
        if (value.isUndefined())
            continue;

        const auto path = QStringLiteral("page.") + QLatin1StringView(key);
        if (!value.isObject())
            return path;

        const auto band = value.toObject();
        if (band.contains("enabled") && !band.value("enabled").isBool())
            return path + QStringLiteral(".enabled");

        if (band.contains("height") && band.value("height").toDouble() <= 0)
            return path + QStringLiteral(".height");

        for (const auto field : {"left", "center", "right"})
            if (band.contains(field) && !band.value(field).isString())
                return path + QLatin1Char('.') + QLatin1StringView(field);

        const int font = band.value("font").toInt(-1);
        if (band.contains("font") && (font < 0 || (fontCount >= 0 && font >= fontCount)))
            return path + QStringLiteral(".font");
    }

    if (settings.bodyHeight() <= 0)
        return QStringLiteral("page.header/footer.height");

    return {};
}

QJsonObject ReportPageSettings::toJson(QJsonObject page) const
{
    page.insert("paperSize", paperSize);
    page.insert("orientation", landscape
                                   ? QStringLiteral("landscape")
                                   : QStringLiteral("portrait"));
    const auto paper = orientedSize();
    page.insert("width", paper.width());
    page.insert("height", paper.height());

    auto edges = page.value("margins").toObject();
    edges.insert("left", margins.left());
    edges.insert("right", margins.right());
    edges.insert("top", margins.top());
    edges.insert("bottom", margins.bottom());
    page.insert("margins", edges);

    page.insert("scale", scale);
    page.insert("fitToWidth", fitToWidth);
    if (fitToPage || page.contains("fitToPage"))
        page.insert("fitToPage", fitToPage);
    if (centerHorizontally || page.contains("centerHorizontally"))
        page.insert("centerHorizontally", centerHorizontally);
    if (centerVertically || page.contains("centerVertically"))
        page.insert("centerVertically", centerVertically);

    const auto original = fromJson(page);
    const auto writeBand = [&page](const QString &key, const ReportPageBand &band) {
        auto object = page.value(key).toObject();
        object.insert("enabled", band.enabled);
        object.insert("height", band.height);
        object.insert("left", band.left);
        object.insert("center", band.center);
        object.insert("right", band.right);
        if (band.font >= 0)
            object.insert("font", band.font);
        else
            object.remove("font");
        page.insert(key, object);
    };

    if (header != original.header)
        writeBand(QStringLiteral("header"), header);

    if (footer != original.footer)
        writeBand(QStringLiteral("footer"), footer);

    return page;
}

QSizeF ReportPageSettings::orientedSize() const
{
    const auto standard = standardSize(paperSize, landscape);
    return standard.isValid() ? standard : size;
}

QSizeF ReportPageSettings::printableSize() const
{
    return {size.width() - margins.left() - margins.right(),
            size.height() - margins.top() - margins.bottom()};
}

double ReportPageSettings::bodyHeight() const
{
    return printableSize().height() - (header.enabled ? header.height : 0)
           - (footer.enabled ? footer.height : 0);
}

double ReportPageSettings::widthLimit(double documentWidth) const
{
    return (fitToWidth || fitToPage) && documentWidth > 0
               ? documentWidth
               : printableSize().width() * 100.0 / scale;
}
