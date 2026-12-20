#include "reportnumberformat.h"
#include "reportrenderer.h"
#include "reportlayout.h"
#include "reportpagination.h"
#include "reportunits.h"
#include <QFontMetricsF>
#include <algorithm>

namespace {
// Coordonate de lucru cu 10 subdiviziuni pe punct tipografic.
// Transformarea finală depinde de DPI-ul dispozitivului, nu de ecranul editorului.
constexpr double kUnitsPerPoint = 10;
constexpr double kUnitsPerMm = kUnitsPerPoint * 72 / ReportUnits::kMillimetersPerInch;
constexpr double kPaddingX = 0.8;
constexpr double kPaddingY = 0.35;
constexpr double kThinLine = 0.75 * kUnitsPerPoint;

QList<double> offsets(const QList<double> &lengths)
{
    QList<double> positions;
    positions.reserve(lengths.size() + 1);
    positions.append(0);
    for (double length : lengths)
        positions.append(positions.constLast() + length);
    return positions;
}

QFont layoutFont(QFont font)
{
    const double points = font.pointSizeF() > 0 ? font.pointSizeF() : 10.0;
    font.setPixelSize(qMax(1, qRound(points * kUnitsPerPoint)));
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}

int textFlags(const QJsonObject &fields, const QString &text, const QFont &font, double available)
{
    int flags = int(ReportRenderer::alignment(fields));
    if (fields.value("wrap").toBool()) {
        flags |= Qt::TextWordWrap;
        const QFontMetricsF metrics(font);
        // Și sfârșitul de rând desparte cuvintele; altfel două cuvinte scurte de pe
        // rânduri vecine ar părea unul prea lat și textul s-ar rupe în mijlocul lor.
        for (const auto lines = QStringView(text).split(u'\n'); const auto line : lines) {
            for (const auto words = line.split(u' '); const auto word : words) {
                if (metrics.horizontalAdvance(word.toString()) > available)
                    return flags | Qt::TextWrapAnywhere;
            }
        }
    }
    return flags;
}

QRectF toLayout(const QRectF &mm)
{
    return {mm.topLeft() * kUnitsPerMm, mm.size() * kUnitsPerMm};
}
}

QFont ReportRenderer::fontFromJson(const QJsonObject &fields)
{
    QFont font(fields.value("family").toString());
    font.setPointSizeF(fields.value("size").toDouble());
    font.setBold(fields.value("bold").toBool());
    font.setItalic(fields.value("italic").toBool());
    font.setUnderline(fields.value("underline").toBool());
    return font;
}

Qt::Alignment ReportRenderer::alignment(const QJsonObject &fields)
{
    const auto h = fields.value("hAlign");
    const auto v = fields.value("vAlign");
    return (h == "right" ? Qt::AlignRight : h == "center" ? Qt::AlignHCenter : Qt::AlignLeft)
           | (v == "top" ? Qt::AlignTop : v == "center" ? Qt::AlignVCenter : Qt::AlignBottom);
}

ReportRenderer::ReportRenderer(const ReportDocument &document,
                               const ReportEngine::Parameters &parameters,
                               const Images &images, const QFont &fallback)
{
    m_x = offsets(document.sectionSizes(Qt::Horizontal));
    const auto fonts = document.root.value("fonts").toArray();
    for (const auto &font : fonts)
        m_fonts.append(layoutFont(fontFromJson(font.toObject())));
    const int defaultFont = int(m_fonts.size());
    m_fonts.append(layoutFont(fallback));

    // Marginile obstacolelor se caută separat în cele două direcții.
    struct RowStops {
        QList<int> left;
        QList<int> right;
    };
    QHash<int, RowStops> stops;
    const auto locale = ReportNumberFormat::documentLocale(document.root);
    m_cells.reserve(document.cells.size());
    for (const auto &value : document.cells) {
        const ReportCell cell{value.toObject()};
        const auto rect = cell.bounds();
        const auto borders = cell.fields.value("borders").toObject();
        const auto text = ReportEngine::evaluate(cell, parameters, locale,
                                                 m_formatWarning.isEmpty() ? &m_formatWarning : nullptr);
        if (rect.width() > 1 || rect.height() > 1 || !text.isEmpty() ||
            cell.fields.value("backgroundColor").isString()) {
            for (int row = rect.top(); row <= rect.bottom(); ++row) {
                auto &edges = stops[row];
                edges.right.append(rect.left());
                edges.left.append(rect.right() + 1);
            }
        }
        if (borders.value("left").toInt() != 0) {
            stops[rect.top()].right.append(rect.left());
            stops[rect.top()].left.append(rect.left());
        }
        if (borders.value("right").toInt() != 0) {
            stops[rect.top()].right.append(rect.right() + 1);
            stops[rect.top()].left.append(rect.right() + 1);
        }
        const int id = cell.fields.value("font").toInt(-1);
        m_cells.append({{}, cell.fields, text,
                        id >= 0 && id < defaultFont ? id : defaultFont});
    }

    auto heights = document.sectionSizes(Qt::Vertical);
    QBitArray automatic(heights.size());
    for (int i = 0; i < heights.size(); ++i)
        if (heights.at(i) == 0)
            automatic.setBit(i);
    if (automatic.count(true)) {
        heights = ReportLayout::fit(document, Qt::Vertical, automatic,
                                    [this, &document](const QRect &rect, double width) {
            const int index = document.positions.value({rect.top(), rect.left()}, -1);
            if (index < 0 || m_cells.at(index).text.isEmpty())
                return 0.0;
            const auto &cell = m_cells.at(index);
            const QFontMetricsF metrics(m_fonts.at(cell.font));
            const double available = qMax(1.0, (width - 2 * kPaddingX) * kUnitsPerMm);
            const auto bounds = metrics.boundingRect(QRectF(0, 0, available, 0),
                                                      textFlags(cell.fields, cell.text, m_fonts.at(cell.font), available), cell.text);
            return bounds.height() / kUnitsPerMm + 2 * kPaddingY;
        });
    }
    m_y = offsets(heights);
    for (auto &row : stops) {
        std::sort(row.left.begin(), row.left.end());
        std::sort(row.right.begin(), row.right.end());
    }
    for (auto &cell : m_cells) {
        const auto rect = ReportCell{cell.fields}.bounds();
        cell.rect = toLayout(cellRectMm(rect));
        cell.textBounds = cell.rect;
        if (!cell.text.isEmpty() && rect.size() == QSize(1, 1) &&
            !cell.fields.value("wrap").toBool()) {
            const auto &row = std::as_const(stops).constFind(rect.top()).value();
            const auto align = alignment(cell.fields);
            const QFontMetricsF metrics(m_fonts.at(cell.font));
            double textWidth = 0;
            for (const auto lines = QStringView(cell.text).split(u'\n'); const auto line : lines)
                textWidth = qMax(textWidth, metrics.horizontalAdvance(line.toString()));
            const double overflow = qMax(0.0, textWidth + 2 * kPaddingX * kUnitsPerMm - cell.rect.width());
            const double extension = align.testFlag(Qt::AlignHCenter) ? overflow / 2 : overflow;
            if (!align.testFlag(Qt::AlignLeft)) {
                const auto stop = std::upper_bound(row.left.cbegin(), row.left.cend(), rect.left());
                const double limit = stop == row.left.cbegin() ? 0 : m_x.at(*std::prev(stop)) * kUnitsPerMm;
                cell.textBounds.setLeft(qMax(limit, cell.rect.left() - extension));
            }
            if (!align.testFlag(Qt::AlignRight)) {
                const auto stop = std::lower_bound(row.right.cbegin(), row.right.cend(), rect.right() + 1);
                const double limit = (stop == row.right.cend() ? m_x.last() : m_x.at(*stop)) * kUnitsPerMm;
                cell.textBounds.setRight(qMin(limit, cell.rect.right() + extension));
            }
        }
        m_maxHeight = qMax(m_maxHeight, cell.rect.height());
    }
    std::sort(m_cells.begin(), m_cells.end(), [](const Cell &a, const Cell &b) {
        return std::pair(a.rect.top(), a.rect.left()) < std::pair(b.rect.top(), b.rect.left());
    });
    Cell *previous = nullptr;
    for (auto &cell : m_cells) {
        if (cell.text.isEmpty())
            continue;
        if (previous && previous->rect.top() == cell.rect.top()
            && previous->rect.right() <= cell.rect.left() && previous->textBounds.right() > cell.textBounds.left()) {
            // Două texte care revendică același spațiu gol se decupează în zona comună.
            const double split = (previous->textBounds.right() + cell.textBounds.left()) / 2;
            previous->textBounds.setRight(split);
            cell.textBounds.setLeft(split);
        }
        previous = &cell;
    }

    for (const auto items = document.images(); const auto &image : items) {
        const auto data = images.value(image.name);
        if (!data.isNull())
            m_images.append({toLayout(cellRectMm(image.bounds)), data});
    }
}

QSizeF ReportRenderer::sizeMm() const
{
    return {m_x.last(), m_y.last()};
}

QRectF ReportRenderer::cellRectMm(const QRect &cells) const
{
    if (!cells.isValid() || cells.left() < 0 || cells.top() < 0 ||
        cells.right() >= m_x.size() - 1 || cells.bottom() >= m_y.size() - 1)
        return {};
    return {QPointF(m_x.at(cells.left()), m_y.at(cells.top())),
            QPointF(m_x.at(cells.right() + 1), m_y.at(cells.bottom() + 1))};
}

void ReportRenderer::paint(QPainter &painter, QPointF origin, double zoom) const
{
    if (!painter.isActive() || sizeMm().isEmpty() || !qIsFinite(zoom) || zoom <= 0)
        return;
    painter.save();
    painter.translate(origin);
    painter.scale(zoom * painter.device()->logicalDpiX() / (72 * kUnitsPerPoint),
                  zoom * painter.device()->logicalDpiY() / (72 * kUnitsPerPoint));
    const QRectF sheet(QPointF(), sizeMm() * kUnitsPerMm);
    auto visible = painter.combinedTransform().inverted().mapRect(QRectF(painter.viewport()));
    if (painter.hasClipping())
        visible = visible.intersected(painter.clipBoundingRect());
    visible = visible.intersected(sheet);
    painter.setClipRect(visible, Qt::IntersectClip);
    painter.fillRect(visible, QColor(Qt::white));
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    // Includem și celulele unite care încep deasupra zonei vizibile.
    const auto first = std::lower_bound(m_cells.cbegin(), m_cells.cend(), visible.top() - m_maxHeight,
                                        [](const Cell &cell, double y) { return cell.rect.top() < y; });
    for (auto it = first; it != m_cells.cend() && it->rect.top() < visible.bottom(); ++it) {
        const auto &cell = *it;
        if (!cell.textBounds.intersects(visible))
            continue;
        const auto background = QColor::fromString(cell.fields.value("backgroundColor").toString());
        if (background.isValid())
            painter.fillRect(cell.rect, background);
        if (!cell.text.isEmpty()) {
            const auto color = QColor::fromString(cell.fields.value("textColor").toString());
            painter.setPen(color.isValid() ? color : QColor(Qt::black));
            painter.setFont(m_fonts.at(cell.font));
            const auto clip = cell.textBounds.adjusted(kPaddingX * kUnitsPerMm, kPaddingY * kUnitsPerMm,
                                                        -kPaddingX * kUnitsPerMm, -kPaddingY * kUnitsPerMm);
            if (!clip.isEmpty()) {
                auto content = clip;
                if (alignment(cell.fields).testFlag(Qt::AlignHCenter)) {
                    // Clipul poate fi asimetric; textul rămâne centrat pe celula sursă.
                    const double center = cell.rect.center().x();
                    const double radius = qMax(center - clip.left(), clip.right() - center);
                    content.setLeft(center - radius);
                    content.setRight(center + radius);
                }
                painter.save();
                painter.setClipRect(clip, Qt::IntersectClip);
                painter.drawText(content, textFlags(cell.fields, cell.text, m_fonts.at(cell.font),
                                                    content.width()), cell.text);
                painter.restore();
            }
        }
        drawBorders(painter, cell.rect, cell.fields.value("borders").toObject(), kThinLine);
    }
    for (const auto &image : m_images) {
        if (!image.rect.intersects(visible))
            continue;
        QRectF target(QPointF(), QSizeF(image.data.size()).scaled(image.rect.size(), Qt::KeepAspectRatio));
        target.moveCenter(image.rect.center());
        painter.drawImage(target, image.data);
    }
    painter.restore();
}

void ReportRenderer::drawBorders(QPainter &painter, const QRectF &rect,
                                 const QJsonObject &b, double scale)
{
    if (b.isEmpty())
        return;
    painter.save();
    painter.setClipRect(rect, Qt::IntersectClip);
    auto edge = [&b, &painter, scale](const char *key, QPointF start, QPointF end, QPointF inward)
    {
        const auto style = static_cast<ReportBorder>(b.value(key).toInt());
        QPen pen{QColor(Qt::black)};
        pen.setCapStyle(Qt::FlatCap);
        int weight = 1;
        switch (style) {
        case ReportBorder::Thin:
            break;

        case ReportBorder::Medium:
            weight = 2;
            break;

        case ReportBorder::Thick:
            weight = 3;
            break;

        case ReportBorder::Dotted:
            pen.setStyle(Qt::DotLine);
            pen.setCapStyle(Qt::RoundCap);
            break;

        case ReportBorder::Dashed:
            pen.setStyle(Qt::DashLine);
            break;

        case ReportBorder::Double:
            break;

        default:
            return;
        }

        const double width = weight * scale;
        pen.setWidthF(width);
        painter.setPen(pen);

        const auto offset = inward * (width / 2.0);
        const QLineF line(start + offset, end + offset);
        painter.drawLine(line);
        if (style == ReportBorder::Double)
            painter.drawLine(line.translated(inward * (2 * width)));
    };

    edge("left", rect.topLeft(), rect.bottomLeft(), {1, 0});
    edge("top", rect.topLeft(), rect.topRight(), {0, 1});
    edge("bottom", rect.bottomLeft(), rect.bottomRight(), {0, -1});
    edge("right", rect.topRight(), rect.bottomRight(), {-1, 0});
    painter.restore();
}

void ReportRenderer::paintPage(QPainter &painter, const ReportPagination &plan, int index,
                               QPointF origin, double zoom) const
{
    paintPage(painter, plan, index, 0, plan.pageCount(), origin, zoom);
}

void ReportRenderer::paintPage(QPainter &painter, const ReportPagination &plan, int index,
                               int pageOffset, int totalPages, QPointF origin, double zoom) const
{
    if (!painter.isActive() || !qIsFinite(zoom) || zoom <= 0)
        return;
    const auto page = plan.page(index, pageOffset, totalPages);
    if (!page.number)
        return;

    painter.save();
    painter.translate(origin);
    const double x = ReportUnits::pixels(zoom, painter.device()->logicalDpiX());
    const double y = ReportUnits::pixels(zoom, painter.device()->logicalDpiY());
    const QRectF sheet(0, 0, page.paperMm.width() * x, page.paperMm.height() * y);
    painter.setClipRect(sheet, Qt::IntersectClip);
    painter.fillRect(sheet, QColor(Qt::white));

    // Fiecare fragment folosește aceeași geometrie ca documentul continuu.
    for (const auto &part : page.fragments) {
        const auto &target = part.targetMm;
        const auto offset = target.topLeft() - part.sourceMm.topLeft() * plan.scale();
        painter.save();
        painter.setClipRect(QRectF(target.x() * x, target.y() * y,
                                   target.width() * x, target.height() * y), Qt::IntersectClip);
        paint(painter, QPointF(offset.x() * x, offset.y() * y), zoom * plan.scale());
        painter.restore();
    }

    // Antetul și subsolul păstrează dimensiunile fizice indiferent de scara tabelului.
    painter.scale(x / kUnitsPerMm, y / kUnitsPerMm);
    painter.setPen(QColor(Qt::black));
    const auto drawBand = [this, &painter](const ReportPageBand &band, const QRectF &rect) {
        if (!band.enabled || rect.isEmpty())
            return;
        painter.setFont(m_fonts.value(band.font, m_fonts.constLast()));
        const auto bounds = toLayout(rect);
        const double width = bounds.width() / 3;
        const QString fields[] = {band.left, band.center, band.right};
        constexpr Qt::Alignment align[] = {Qt::AlignLeft, Qt::AlignHCenter, Qt::AlignRight};
        for (int i = 0; i < 3; ++i) {
            const QRectF box(bounds.left() + width * i, bounds.top(), width, bounds.height());
            painter.drawText(box, align[i] | Qt::AlignVCenter, fields[i]);
        }
    };
    drawBand(page.header, page.headerMm);
    drawBand(page.footer, page.footerMm);
    painter.restore();
}
