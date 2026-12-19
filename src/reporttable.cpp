#include "reportnumberformat.h"
#include "reportrenderer.h"
#include "reporttable.h"
#include "reportpagesettings.h"
#include <algorithm>
#include "reportunits.h"
#include "reportlayout.h"
#include "reportheaderview.h"
#include "tsv.h"
#include <QApplication>
#include <QClipboard>
#include <QFontInfo>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPlainTextEdit>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <utility>

QVariant ReportTableModel::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.model() != this)
        return {};

    const auto c = doc.cell(i.row(), i.column());
    auto param = c["parameter"].toString();

    switch (role) {
    case Qt::DisplayRole:
        if (m_preview)
            return ReportEngine::evaluate(ReportCell{c}, *m_preview, ReportNumberFormat::documentLocale(doc.root));
        return ReportCell{c}.displayText();

    case Qt::ToolTipRole: {
        if (m_preview) {
            QString warning;
            auto text = ReportEngine::evaluate(ReportCell{c}, *m_preview,
                                               ReportNumberFormat::documentLocale(doc.root), &warning);
            if (!warning.isEmpty())
                text += QLatin1Char('\n') + warning;
            return text.toHtmlEscaped().replace("\n", "<br>").prepend("<qt>").append("</qt>");
        }
        QStringList codes;
        auto borders = c["borders"].toObject();
        for (auto side : {"left", "right", "top", "bottom"})
            if (borders.contains(side))
                codes.append(QString("%1 = %2").arg(side).arg(borders[side].toInt()));
        return codes.isEmpty() ? QString() : tr("Coduri de bordură: %1").arg(codes.join(", "));
    }

    case Qt::EditRole:
        if (m_editPrintCopy)
            return ReportEngine::evaluate(ReportCell{c}, *m_preview,
                                          ReportNumberFormat::documentLocale(doc.root));
        return c["text"].toString();

    case Qt::UserRole:
        return c;

    case Qt::BackgroundRole:
        if (const auto color = c.value("backgroundColor"); color.isString())
            return QColor::fromString(color.toString());
        break;

    case Qt::ForegroundRole:
        if (const auto color = c.value("textColor"); color.isString())
            return QColor::fromString(color.toString());
        if (!m_preview && (!param.isEmpty() || c.value("template").toBool()))
            return QColor(0x156EB3);
        break;

    case Qt::FontRole: {
        const auto fonts = doc.root.value("fonts").toArray();
        const auto f = fonts.at(c.value("font").toInt(-1)).toObject();
        if (f.isEmpty())
            break;
        return ReportRenderer::fontFromJson(f);
    }

    case Qt::TextAlignmentRole: {
        return int(ReportRenderer::alignment(c));
    }
    }
    return {};
}
bool ReportTableModel::setData(const QModelIndex &i, const QVariant &value, int role)
{
    if (isPreview() ||
        !i.isValid() ||
        i.model() != this ||
        (role != Qt::EditRole && role != Qt::UserRole))
        return false;

    if (m_editPrintCopy) {
        if (role != Qt::EditRole || value.toString() == data(i, Qt::EditRole).toString())
            return false;

        // Numai celula editată devine text literal în copia de tipar.
        doc.setField(i.row(), i.column(), QStringLiteral("text"), value.toString());
        doc.setField(i.row(), i.column(), QStringLiteral("parameter"), QString());
        doc.setField(i.row(), i.column(), QStringLiteral("template"), false);
        emit dataChanged(i, i);
        return true;
    }

    QString key = role == Qt::EditRole ? "text" : "parameter";
    if (doc.cell(i.row(), i.column()).value(key).toString() == value.toString())
        return false;

    doc.setField(i.row(), i.column(), key, value.toString());

    emit dataChanged(i, i);
    return true;
}

//-------------------------------------------------------------------------------------

class ReportCellDelegate : public QStyledItemDelegate {

public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        const auto *view = qobject_cast<const ReportTableView *>(parent());
        if (view && view->zoom() != 100 && index.data(Qt::FontRole).isValid()) {
            option->font.setPointSizeF(option->font.pointSizeF() * view->zoom() / 100.0);
            option->fontMetrics = QFontMetrics(option->font);
        }
    }

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option,
                          const QModelIndex &index) const override
    {
        auto e = new QPlainTextEdit(parent);
        auto style = option;
        initStyleOption(&style, index);
        e->setFont(style.font);
        e->setFrameShape(QFrame::NoFrame);
        e->document()->setDocumentMargin(1);
        return e;
    }

    void setEditorData(QWidget *e, const QModelIndex &i) const override
    {
        static_cast<QPlainTextEdit *>(e)->setPlainText(i.data(Qt::EditRole).toString());
    }

    void setModelData(QWidget *e, QAbstractItemModel *m, const QModelIndex &i) const override
    {
        m->setData(i, static_cast<QPlainTextEdit *>(e)->toPlainText());
    }

    void paint(QPainter *p,
               const QStyleOptionViewItem &option,
               const QModelIndex &i) const override
    {
        auto c = i.data(Qt::UserRole).toJsonObject();
        auto o = option;
        o.palette.setColor(QPalette::Base, Qt::white);
        o.palette.setColor(QPalette::Text, Qt::black);
        o.features.setFlag(QStyleOptionViewItem::WrapText, c["wrap"].toBool());

        const bool outline = o.state.testFlag(QStyle::State_Selected) &&
                             (c.value("textColor").isString() || c.value("backgroundColor").isString());

        if (outline)
            o.state.setFlag(QStyle::State_Selected, false);

        QStyledItemDelegate::paint(p, o, i);
        if (outline) {
            p->save();
            p->setPen(QPen(o.palette.highlight().color(), 2));
            p->drawRect(o.rect.adjusted(2, 2, -2, -2));
            p->restore();
        }

        const auto *view = qobject_cast<const ReportTableView *>(parent());
        const double scale = view ? view->zoom() / 100.0 : 1.0;
        ReportRenderer::drawBorders(*p, o.rect, c.value("borders").toObject(), scale);
    }
};

ReportTableView::ReportTableView(QWidget *parent) : QTableView(parent)
{
    m_areaHeader = new ReportHeaderView(Qt::Vertical, this);
    m_columnHeader = new ReportHeaderView(Qt::Horizontal, this);
    setVerticalHeader(m_areaHeader);
    setHorizontalHeader(m_columnHeader);
    for (auto *header : {m_areaHeader, m_columnHeader}) {
        connect(header, &ReportHeaderView::dragStarted, this, [this] { m_dragging = true; });
        connect(header, &ReportHeaderView::dragFinished, this, [this] {
            m_dragging = false;
            recordDimensions();
        });
        auto *bar = header == m_areaHeader ? verticalScrollBar() : horizontalScrollBar();
        connect(bar, &QScrollBar::valueChanged, header->viewport(), qOverload<>(&QWidget::update));
        connect(header, &ReportHeaderView::areaClicked, this, [this, header](const QString &name) {
            emit areaClicked(name, header->orientation());
        });
    }

    setModel(&table);
    setSelectionMode(QAbstractItemView::ExtendedSelection);

    // Înlocuim ajustarea Qt pentru o singură secțiune cu cea pentru selecție.
    disconnect(horizontalHeader(), &QHeaderView::sectionHandleDoubleClicked, this,
               &QTableView::resizeColumnToContents);

    disconnect(verticalHeader(), &QHeaderView::sectionHandleDoubleClicked, this,
               &QTableView::resizeRowToContents);

    for (auto *header : {verticalHeader(), horizontalHeader()}) {
        connect(header, &QHeaderView::sectionHandleDoubleClicked, this, [this, header](int index) {
            if (index < 0 || index >= header->count())
                return;
            auto sections = selectedSections(header->orientation());
            if (!sections.testBit(index)) {
                sections.fill(false);
                sections.setBit(index);
            }
            fitSections(header, sections);
        });
        header->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(header, &QHeaderView::customContextMenuRequested, this,
                [this, header](const QPoint &point) { showSectionMenu(header, point); });
    }

    QPalette paper = palette();
    paper.setColor(QPalette::Base, Qt::white);
    paper.setColor(QPalette::Text, Qt::black);
    paper.setColor(QPalette::AlternateBase, Qt::white);
    viewport()->setPalette(paper);
    history.setUndoLimit(100);
    connect(&table, &QAbstractItemModel::dataChanged, this, &ReportTableView::record);
    connect(&table, &QAbstractItemModel::dataChanged, this, [this] { applyDimensions(true); });

    setItemDelegate(new ReportCellDelegate(this));
    horizontalHeader()->setMinimumSectionSize(1);
    verticalHeader()->setMinimumSectionSize(1);
    setHorizontalScrollMode(ScrollPerPixel);
    setVerticalScrollMode(ScrollPerPixel);
    horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);

    translateHeaders();

    m_baseFont = font();
    for (auto *header : {verticalHeader(), horizontalHeader()}) {
        connect(header, &QHeaderView::sectionResized, this,
                [this, header](int index, int, int size)
                { sectionResized(header, index, size); });
    }
}

QBitArray ReportTableView::selectedSections(Qt::Orientation orientation) const
{
    const bool vertical = orientation == Qt::Vertical;
    const auto selected = vertical ? selectionModel()->selectedRows()
                                   : selectionModel()->selectedColumns();
    QBitArray sections(vertical
                           ? table.rowCount()
                           : table.columnCount());

    for (const auto &index : selected)
        sections.setBit(vertical
                            ? index.row()
                            : index.column());

    return sections;
}

QList<double> ReportTableView::fittedSizes(Qt::Orientation axis, const QBitArray &sections) const
{
    // Măsurăm mereu la 100%, inclusiv când editorul este mărit.
    const bool vertical = axis == Qt::Vertical;
    return ReportLayout::fit(table.doc, axis, sections, [this, vertical](const QRect &rect, double width) {
        const auto index = table.index(rect.top(), rect.left());
        const auto text = index.data().toString();
        if (text.isEmpty())
            return 0.0;

        const auto font = index.data(Qt::FontRole);
        const QFontMetricsF metrics(font.isValid() ? font.value<QFont>() : m_baseFont, viewport());
        const bool wrap = vertical && table.doc.cell(rect.top(), rect.left()).value("wrap").toBool();
        const int margin = style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, this) + 1;
        const int padding = 2 * margin + (showGrid() ? 1 : 0);
        const double available = qMax(1.0, ReportUnits::pixels(width, logicalDpiX()) - padding);
        const auto bounds = metrics.boundingRect(QRectF(0, 0, available, 0),
                                                  wrap ? Qt::TextWordWrap | Qt::TextWrapAnywhere : 0,
                                                  text);
        const double pixels = vertical ? qCeil(bounds.height()) + 3 : qCeil(bounds.width()) + padding;
        return ReportUnits::millimeters(pixels, vertical ? logicalDpiY() : logicalDpiX());
    });
}

void ReportTableView::enablePageGuides()
{
    m_guidesEnabled = true;
    applyDimensions();
}

double ReportTableView::documentWidth() const
{
    return m_columnStarts.isEmpty() ? 0 : m_columnStarts.last();
}

double ReportTableView::sectionStart(Qt::Orientation axis, int index) const
{
    const auto &starts = axis == Qt::Horizontal ? m_columnStarts : m_rowStarts;
    return starts.value(index);
}

int ReportTableView::rulerPosition(Qt::Orientation axis, double mm) const
{
    const auto &starts = axis == Qt::Horizontal ? m_columnStarts : m_rowStarts;
    const auto *header = axis == Qt::Horizontal ? horizontalHeader() : verticalHeader();
    if (starts.size() < 2 || starts.size() != header->count() + 1)
        return -1;
    if (mm >= starts.last() || qFuzzyCompare(mm, starts.last()))
        return header->length() - header->offset();
    const auto found = std::upper_bound(starts.cbegin(), starts.cend(), mm);
    const int section = qMax(0, int(found - starts.cbegin()) - 1);
    const double length = starts.at(section + 1) - starts.at(section);
    const double fraction = length > 0 ? (mm - starts.at(section)) / length : 0;
    return header->sectionViewportPosition(section) + qRound(fraction * header->sectionSize(section));
}

void ReportTableView::updatePageGuide()
{
    if (!m_guidesEnabled)
        return;
    const auto settings = ReportPageSettings::fromJson(table.doc.root.value("page").toObject());
    m_limit = settings.widthLimit(documentWidth());
    const auto first = std::upper_bound(m_columnStarts.cbegin(), m_columnStarts.cend(), m_limit + 1e-8);
    m_columnHeader->setOverflowColumn(first == m_columnStarts.cend()
                                          ? -1 : int(first - m_columnStarts.cbegin()) - 1);
    viewport()->update();
    emit guidesChanged();
}

void ReportTableView::setPageSettings(const ReportPageSettings &settings)
{
    if (table.isPreview() || !table.rowCount())
        return;
    const auto current = table.doc.root.value("page").toObject();
    const auto page = settings.toJson(current);
    if (!ReportPageSettings::invalidField(page, table.doc.root.value("fonts").toArray().size()).isEmpty() ||
        page == ReportPageSettings::fromJson(current).toJson(current))
        return;
    table.doc.root.insert("page", page);
    recordDimensions();
    updatePageGuide();
}

void ReportTableView::applyDimensions(bool automaticOnly)
{
    if (automaticOnly && verticalHeader()->count() &&
        verticalHeader()->sectionResizeMode(0) == QHeaderView::Stretch)
        return;
    QScopedValueRollback<bool> guard(m_scaling, true);
    const auto apply = [this](QHeaderView *header, const QList<double> &sizes, double base,
                              const QBitArray &mask) {
        if (m_guidesEnabled) {
            auto &starts = header->orientation() == Qt::Vertical ? m_rowStarts : m_columnStarts;
            starts.resize(sizes.size() + 1);
            starts[0] = 0;
            for (int i = 0; i < sizes.size(); ++i)
                starts[i + 1] = starts.at(i) + sizes.at(i);
        }
        const double dpi = header->orientation() == Qt::Vertical ? logicalDpiY() : logicalDpiX();
        const auto pixels = [this, header, dpi](double mm) {
            const double value = ReportUnits::pixels(mm, dpi) * m_zoom / 100.0;
            return qRound(qBound(1.0, value, double(header->maximumSectionSize())));
        };
        if (mask.isEmpty())
            header->setDefaultSectionSize(pixels(base));
        for (int i = 0; i < sizes.size(); ++i) {
            if (!mask.isEmpty() && !mask.testBit(i))
                continue;
            const int size = pixels(sizes.at(i));
            if (header->sectionSize(i) != size)
                header->resizeSection(i, size);
        }
    };

    if (!automaticOnly)
        apply(horizontalHeader(), table.doc.sectionSizes(Qt::Horizontal), ReportUnits::kColumnWidth, {});

    auto heights = table.doc.sectionSizes(Qt::Vertical);
    QBitArray automatic(heights.size());
    for (int i = 0; i < heights.size(); ++i)
        if (heights.at(i) == 0)
            automatic.setBit(i);
    if (automatic.count(true))
        heights = fittedSizes(Qt::Vertical, automatic);
    else if (automaticOnly)
        return;
    apply(verticalHeader(), heights, ReportUnits::kRowHeight, automaticOnly ? automatic : QBitArray{});
    updatePageGuide();
}

void ReportTableView::sectionResized(QHeaderView *header, int index, int size)
{
    if (loading || m_scaling || size <= 0 || index < 0 || index >= header->count() ||
        table.isPreview() || header->sectionResizeMode(index) != QHeaderView::Interactive)
        return;

    const auto axis = header->orientation();
    const bool vertical = axis == Qt::Vertical;
    const bool selected = vertical ? selectionModel()->isRowSelected(index)
                                   : selectionModel()->isColumnSelected(index);
    auto sections = selected ? selectedSections(axis) : QBitArray(header->count());
    sections.setBit(index);
    const double dpi = vertical ? logicalDpiY() : logicalDpiX();
    resizeSections(header, sections, ReportUnits::millimeters(size * 100.0 / m_zoom, dpi));
}

void ReportTableView::resizeSections(QHeaderView *header, const QBitArray &sections, double mm)
{
    if (table.isPreview())
        return;
    if (table.doc.setSectionSizes(header->orientation(), sections, QList<double>(sections.size(), mm))) {
        applyDimensions();
        if (!m_dragging)
            recordDimensions();
    }
}

void ReportTableView::fitReport()
{
    if (table.isPreview())
        return;
    for (auto *header : {horizontalHeader(), verticalHeader()}) {
        const QBitArray sections(header->count(), true);
        const auto axis = header->orientation();
        table.doc.setSectionSizes(axis, sections, fittedSizes(axis, sections));
    }
    recordDimensions();
    applyDimensions();
}

void ReportTableView::fitSections(QHeaderView *header, const QBitArray &sections)
{
    if (table.isPreview())
        return;
    const auto axis = header->orientation();
    if (table.doc.setSectionSizes(axis, sections, fittedSizes(axis, sections))) {
        recordDimensions();
        applyDimensions();
    }
}

void ReportTableView::editSectionSize(QHeaderView *header, const QBitArray &sections, int section)
{
    const auto axis = header->orientation();
    const bool vertical = axis == Qt::Vertical;
    QInputDialog dialog(this);
    dialog.setWindowTitle(vertical ? tr("Înălțimea rândurilor (%1)").arg(sections.count(true))
                                   : tr("Lățimea coloanelor (%1)").arg(sections.count(true)));
    dialog.setLabelText(vertical ? tr("Înălțime în mm (0 = automat)") : tr("Lățime în mm"));
    dialog.setInputMode(QInputDialog::DoubleInput);
    dialog.setDoubleDecimals(2);
    dialog.setDoubleRange(vertical ? 0 : ReportUnits::kPrecision, ReportUnits::kMaxSize);
    dialog.setDoubleStep(0.1);
    dialog.setDoubleValue(table.doc.sectionSizes(axis).at(section));
    dialog.setOkButtonText(tr("Aplică"));
    dialog.setCancelButtonText(tr("Renunță"));
    if (dialog.exec() == QDialog::Accepted)
        resizeSections(header, sections, dialog.doubleValue());
}

void ReportTableView::setZoom(int percent)
{
    QScopedValueRollback<bool> guard(m_scaling, true);
    m_zoom = qBound(25, percent, 400);
    const double scale = m_zoom / 100.0;
    auto scaled = m_baseFont;
    if (scaled.pointSizeF() > 0)
        scaled.setPointSizeF(scaled.pointSizeF() * scale);
    else
        scaled.setPixelSize(qMax(1, qRound(scaled.pixelSize() * scale)));

    setFont(scaled);

    applyDimensions();

    if (m_activeImage >= 0 && m_imagesVisible)
        focusImage(m_activeImage);

    else if (currentIndex().isValid())
        scrollTo(currentIndex(), EnsureVisible);

}

class DocumentEdit : public QUndoCommand
{
    std::function<void(bool)> apply;
    bool initial = true;

public:
    explicit DocumentEdit(std::function<void(bool)> fn) : apply(std::move(fn)) {}
    void undo() override { apply(false); }
    void redo() override {
        // Modelul a aplicat deja modificarea la înregistrarea comenzii.
        if (!initial)
            apply(true);
        initial = false;
    }
};

void ReportTableView::recordDimensions()
{
    if (loading || table.isPreview() || previous.root == table.doc.root)
        return;
    history.push(new DocumentEdit([this, before = previous, after = table.doc](bool redo) {
        previous = redo ? after : before;
        table.doc = previous;
        applyDimensions();
    }));
    previous = table.doc;
}

void ReportTableView::record(const QModelIndex &first, const QModelIndex &last)
{
    if (table.isPreview())
        return;

    if (loading)
        return;

    QPoint position(currentIndex().column(), currentIndex().row());
    const QRect range(QPoint(first.column(), first.row()), QPoint(last.column(), last.row()));

    history.push(
        new DocumentEdit([this, before = previous, after = table.doc, position, range](bool redo) {
            const auto &document = redo ? after : before;
            if (range.top() < 0) {
                restore(document, position);
                return;
            }
            // Editările de celule nu reconstruiesc tabelul și nu schimbă selecția.
            QScopedValueRollback<bool> guard(loading, true);
            previous = document;
            table.doc = document;
            emit table.dataChanged(table.index(range.top(), range.left()),
                                   table.index(range.bottom(), range.right()));
        }));
    previous = table.doc;
}

void ReportTableView::display(ReportDocument d)
{
    history.clear();
    m_previews.clear();
    m_dragging = false;
    m_baseFont = d.root.value("source").toString() == QLatin1StringView("JSONDesigner")
                     ? QFont(QStringLiteral("Arial"), 10) : QApplication::font(this);
    restore(d, {0, 0});
}

void ReportTableView::displayPrintCopy(const ReportDocument &document,
                                      const ReportEngine::Parameters &values,
                                      const QHash<QString, QImage> &images, const QFont &fallback)
{
    display(document);
    const QScopedValueRollback<bool> guard(loading, true);
    m_baseFont = fallback;
    m_previews = images;
    table.setPrintCopy(values);
    setZoom(zoom());
}

void ReportTableView::commitCurrentEdit()
{
    if (state() == EditingState) {
        if (auto *editor = indexWidget(currentIndex()))
            commitData(editor);
    }
}

void ReportTableView::restore(const ReportDocument &d, QPoint position)
{
    previous = d;

    QScopedValueRollback<bool> guard(loading, true);
    m_firstSection = m_lastSection = -1;
    clearSpans();
    m_activeImage = -1;
    table.replace(d);
    m_areaHeader->setAreas(d.areas(Qt::Vertical));
    m_columnHeader->setAreas(d.areas(Qt::Horizontal));

    auto &doc = table.doc;

    setZoom(m_zoom);
    for (auto v : std::as_const(doc.cells)) {
        auto c = v.toObject();
        int h = c["rowSpan"].toInt(1), w = c["colSpan"].toInt(1);
        if (h > 1 || w > 1)
            setSpan(c["row"].toInt(), c["col"].toInt(), h, w);
    }
    if (!doc.rows || !doc.columns())
        return;
    setCurrentIndex(table.index(qBound(0, position.y(), doc.rows - 1),
                                qBound(0, position.x(), doc.columns() - 1)));
}

static int importFont(QJsonArray &fonts, const QJsonValue &font)
{
    for (int i = 0; i < fonts.size(); ++i)
        if (fonts.at(i) == font)
            return i;
    fonts.append(font);

    return int(fonts.size() - 1);
}

static QJsonObject newFont(const QFont &base)
{
    return {{"family", base.family()}, {"size", QFontInfo(base).pointSizeF()},
            {"bold", false}, {"italic", false}, {"underline", false}};
}

namespace {
QJsonValue updatedTemplateFormat(const ReportCell &cell, const CellFormatChanges &changes)
{
    const auto original = cell.fields.value("numberFormat");
    const auto names = ReportEngine::parameterNames(cell);
    if (names.isEmpty())
        return original;

    const auto current = ReportNumberFormat::fromJson(original);
    if (!current)
        return original;
    auto result = *current;
    bool changed = false;
    if (changes.templateLocale && result.locale != *changes.templateLocale) {
        result.locale = *changes.templateLocale;
        changed = true;
    }

    // Un format comun rămâne valabil pentru ceilalți parametri la trecerea la formate individuale.
    const bool common = current->type != ReportNumberFormat::Type::Template &&
                        current->type != ReportNumberFormat::Type::Automatic;
    if (common) {
        auto inherited = *current;
        inherited.locale.clear();
        const auto child = ReportNumberFormat::fromJson(inherited.toJson({}));
        if (!child)
            return original;
        for (const auto &name : names)
            if (!name.trimmed().isEmpty())
                result.parameters.insert(name, *child);
    }
    for (const auto &name : names) {
        const auto change = changes.parameterFormats.constFind(name);
        if (change == changes.parameterFormats.cend())
            continue;
        const auto previous = result.parameters.value(name).toJson();
        const auto next = change->toJson(previous.toObject());
        if (next == previous)
            continue;
        const auto parsed = ReportNumberFormat::fromJson(next);
        if (parsed) {
            result.parameters.insert(name, *parsed);
            changed = true;
        }
    }
    if (!changed)
        return original;
    result.type = ReportNumberFormat::Type::Template;
    return result.toJson();
}
}

bool CellFormatChanges::applyTo(ReportDocument &doc, int row, int column, const QFont &base) const
{
    const auto cell = doc.cellOrDefault(row, column);
    auto updates = fields;
    if (numberFormat)
        updates.insert("numberFormat", numberFormat->toJson(cell.value("numberFormat").toObject()));
    if ((!parameterFormats.isEmpty() || templateLocale) && cell.value("template").toBool())
        updates.insert("numberFormat", updatedTemplateFormat(ReportCell{cell}, *this));
    if (!font.isEmpty()) {
        auto fonts = doc.root.value("fonts").toArray();
        const int id = cell.value("font").toInt(-1);
        auto definition = id < 0 ? newFont(base) : fonts.at(id).toObject();
        for (auto it = font.constBegin(); it != font.constEnd(); ++it)
            definition.insert(it.key(), it.value());
        if (id < 0 || definition != fonts.at(id).toObject()) {
            updates.insert("font", importFont(fonts, definition));
            doc.root.insert("fonts", fonts);
        }
    }
    if (!borders.isEmpty()) {
        auto edges = cell.value("borders").toObject();
        for (auto it = borders.constBegin(); it != borders.constEnd(); ++it) {
            if (it.value().isNull())
                edges.remove(it.key());
            else
                edges.insert(it.key(), it.value());
        }
        updates.insert("borders", edges);
    }
    bool changed = false;
    for (auto it = updates.constBegin(); it != updates.constEnd(); ++it) {
        const auto before = cell.value(it.key());
        const QJsonValue after = it.value();
        if (before == after || (after.isNull() && before.isUndefined()))
            continue;
        const bool remove = after.isNull() && it.key() != "numberFormat";
        doc.setField(row, column, it.key(), remove ? QJsonValue::Undefined : after);
        changed = true;
    }
    return changed;
}

void ReportTableView::showFormatSample(ReportDocument sample, const CellFormatChanges &changes)
{
    if (sample.rows != 1 || sample.columns() != 1 || table.rowCount() != 1 || table.columnCount() != 1)
        return;
    QScopedValueRollback<bool> guard(loading, true);
    changes.applyTo(sample, 0, 0, m_baseFont);
    table.doc = std::move(sample);
    const auto index = table.index(0, 0);
    emit table.dataChanged(index, index);
}

void ReportTableView::applyFormatChanges(const CellFormatChanges &changes)
{
    if (table.isPreview() ||
        (!changes.numberFormat && changes.parameterFormats.isEmpty() && !changes.templateLocale &&
         changes.font.isEmpty() && changes.fields.isEmpty() && changes.borders.isEmpty()))
        return;
    auto indexes = selectedIndexes();
    if (indexes.isEmpty() && currentIndex().isValid())
        indexes.append(currentIndex());

    auto result = table.doc;
    QRect changed;
    for (const auto &index : std::as_const(indexes)) {
        if (changes.applyTo(result, index.row(), index.column(), m_baseFont))
            changed |= QRect(index.column(), index.row(), 1, 1);
    }
    if (changed.isValid())
        commitBlock(result, changed, false);
}

bool ReportTableView::setFontFamily(const QString &family)
{
    return !family.trimmed().isEmpty() && changeFont(QStringLiteral("family"), family);
}

bool ReportTableView::setFontSize(double points)
{
    return qIsFinite(points) && points > 0 && changeFont(QStringLiteral("size"), points);
}

bool ReportTableView::adjustFontSize(int delta)
{
    return changeFont(QStringLiteral("size"), delta, true);
}

bool ReportTableView::setFontStyle(const QString &property, bool enabled)
{
    if (property != "bold" && property != "italic" && property != "underline")
        return false;
    return changeFont(property, enabled);
}

bool ReportTableView::changeFont(const QString &property, const QJsonValue &value, bool relative)
{
    if (table.isPreview())
        return false;

    auto indexes = selectedIndexes();
    if (indexes.isEmpty() && currentIndex().isValid())
        indexes.append(currentIndex());

    if (indexes.isEmpty())
        return false;

    auto fonts = table.doc.root.value("fonts").toArray();
    QHash<int, int> replacements;

    // Validăm selecția înainte de a modifica documentul.
    for (const auto &index : std::as_const(indexes)) {
        const int id = table.doc.cell(index.row(), index.column()).value("font").toInt(-1);
        if (replacements.contains(id))
            continue;

        auto font = fonts.at(id).toObject();
        if (id == -1 && (property == "family" || property == "size")) {
            // La alegerea explicită a unui font nou pornim de la fontul editorului fără zoom.
            font = newFont(m_baseFont);
        }
        if (font.isEmpty())
            return false;
        const auto updated = relative ? QJsonValue(font.value("size").toDouble() + value.toInt())
                                      : value;
        if (property == "size" && updated.toDouble() <= 0)
            return false;
        if (id >= 0 && font.value(property) == updated) {
            replacements.insert(id, id);
            continue;
        }

        font.insert(property, updated);
        const int target = importFont(fonts, font);
        replacements.insert(id, target);
    }

    QRect changed;
    for (const auto &index : std::as_const(indexes)) {
        const int id = table.doc.cell(index.row(), index.column()).value("font").toInt(-1);
        int target = replacements.value(id);
        if (target == id)
            continue;

        table.doc.setField(index.row(), index.column(), "font", target);
        changed = changed.united(QRect(index.column(), index.row(), 1, 1));
    }

    if (!changed.isEmpty()) {
        table.doc.root["fonts"] = fonts;
        emit table.dataChanged(table.index(changed.top(), changed.left()),
                               table.index(changed.bottom(), changed.right()));
    }

    return true;
}

QString ReportTableView::applyBorder(BorderTarget target, ReportBorder style)
{
    if (table.isPreview())
        return {};

    QRegion selection;
    const auto ranges = selectionModel()->selection();
    for (const auto &range : ranges)
        selection += QRect(range.left(), range.top(), range.width(), range.height());

    if (selection.isEmpty() && currentIndex().isValid())
        selection += QRect(currentIndex().column(), currentIndex().row(), 1, 1);

    if (selection.isEmpty())
        return {};

    // O celulă unită are un singur obiect JSON, la colțul din stânga sus.
    QList<QRect> merged;
    for (const auto &v : std::as_const(table.doc.cells)) {
        const auto rect = ReportCell{v.toObject()}.bounds();
        if (rect.size() != QSize(1, 1) && selection.intersects(rect)) {
            selection += rect;
            merged.append(rect);
        }
    }

    struct Side {
        BorderTarget target;
        const char *key;
        QPoint offset;
    };

    const Side sides[] = {{BorderTarget::Left, "left", {-1, 0}},
                          {BorderTarget::Right, "right", {1, 0}},
                          {BorderTarget::Top, "top", {0, -1}},
                          {BorderTarget::Bottom, "bottom", {0, 1}}};

    const bool interior = target == BorderTarget::InsideHorizontal
                          || target == BorderTarget::InsideVertical;

    auto matchesAxis = [target](const Side &side) {
        if (target == BorderTarget::InsideHorizontal)
            return side.offset.y() != 0;
        if (target == BorderTarget::InsideVertical)
            return side.offset.x() != 0;
        return true;
    };

    // Nu putem reprezenta o fracțiune din latura unei celule unite.
    if (target == BorderTarget::Outline || interior) {
        for (const auto &rect : std::as_const(merged)) {
            for (const auto &side : sides) {

                if (!matchesAxis(side))
                    continue;

                const auto adjacent = QRegion(rect.translated(side.offset)).subtracted(rect);
                if (selection.intersects(adjacent) && !adjacent.subtracted(selection).isEmpty())
                    return tr("Conturul ar acoperi doar o parte a unei laturi unite. Extindeți "
                              "selecția.");

            }
        }
    }

    QRegion anchors = selection;
    for (const auto &rect : std::as_const(merged)) {
        anchors -= rect;
        anchors += QRect(rect.topLeft(), QSize(1, 1));
    }

    QRect changed;
    for (const QRect &block : std::as_const(anchors)) {

        for (int r = block.top(); r <= block.bottom(); ++r) {

            for (int c = block.left(); c <= block.right(); ++c) {

                const auto cell = table.doc.cell(r, c);
                const QRect rect(c, r, cell["colSpan"].toInt(1), cell["rowSpan"].toInt(1));
                const auto before = cell["borders"].toObject();

                auto edges = before;
                for (const auto &side : sides) {

                    if (target == BorderTarget::Clear) {
                        edges.remove(side.key);
                        continue;
                    }

                    if (!matchesAxis(side))
                        continue;

                    if (target == BorderTarget::Outline || interior) {

                        auto neighbor = rect.topLeft() + side.offset;

                        if (side.target == BorderTarget::Right ||
                            side.target == BorderTarget::Bottom)
                            neighbor = rect.bottomRight() + side.offset;

                        if (selection.contains(neighbor) != interior)
                            continue;

                    } else if (target != BorderTarget::All && target != side.target)
                        continue;

                    edges[side.key] = static_cast<int>(style);
                }

                if (edges == before)
                    continue;

                table.doc.setField(r, c, "borders", edges);
                changed = changed.united(rect);
            }

        }

    }

    if (!changed.isEmpty())
        emit table.dataChanged(table.index(changed.top(), changed.left()),
                               table.index(changed.bottom(), changed.right()));

    return {};
}

static QJsonObject updatedBorders(QJsonObject existing, const QJsonObject &source)
{
    for (const auto &side : {QStringLiteral("left"), QStringLiteral("right"),
                             QStringLiteral("top"), QStringLiteral("bottom")})
        existing.insert(side, source.value(side));
    return existing;
}

static const QStringList kTransferKeys = {
    QStringLiteral("font"),
    QStringLiteral("hAlign"),
    QStringLiteral("vAlign"),
    QStringLiteral("wrap"),
    QStringLiteral("textColor"),
    QStringLiteral("backgroundColor"),
    QStringLiteral("borders"),
    QStringLiteral("text"),
    QStringLiteral("parameter"),
    QStringLiteral("template")
};

static bool transferFields(ReportDocument &doc,
                           int row, int col,
                           const QJsonObject &source,
                           ReportTableView::PasteMode mode)
{
    const auto target = doc.cellOrDefault(row, col);
    bool changed = false;

    for (const auto &key : kTransferKeys) {

        const bool content = key == "text" || key == "parameter" || key == "template";
        if ((mode == ReportTableView::PasteMode::Formatting && content) ||
            (mode == ReportTableView::PasteMode::Content && !content))
            continue;

        const auto before = target.value(key);
        auto after = source.value(key);

        if (key == "borders")
            after = updatedBorders(before.toObject(), after.toObject());

        if ((key == "textColor" || key == "backgroundColor") &&
            !after.isString() &&
            !(mode == ReportTableView::PasteMode::All && after.isNull())) {

            if (!before.isString())
                continue;

            after = QJsonValue::Undefined;
        }

        if (before == after)
            continue;

        doc.setField(row, col, key, after);
        changed = true;

    }

    return changed;
}

void ReportTableView::applyCellFormat(const QJsonObject &source)
{
    if (table.isPreview() || source.isEmpty())
        return;

    const int font = source.value("font").toInt(-1);
    if (font >= table.doc.root.value("fonts").toArray().size())
        return;

    auto indexes = selectedIndexes();
    if (indexes.isEmpty() && currentIndex().isValid())
        indexes.append(currentIndex());

    QRect changed;
    for (const auto &index : std::as_const(indexes)) {
        if (transferFields(table.doc, index.row(), index.column(), source, PasteMode::Formatting))
            changed |= QRect(index.column(), index.row(), 1, 1);
    }

    if (changed.isValid())
        emit table.dataChanged(table.index(changed.top(), changed.left()),
                               table.index(changed.bottom(), changed.right()));
}

void ReportTableView::formatSelection(const QString &field, const QJsonValue &value)
{
    if (table.isPreview())
        return;

    auto indexes = selectedIndexes();
    if (indexes.isEmpty() && currentIndex().isValid())
        indexes.append(currentIndex());

    int top = table.rowCount(), bottom = -1, left = table.columnCount(), right = -1;

    const bool color = field == "textColor" ||
                       field == "backgroundColor";

    for (const auto &i : std::as_const(indexes)) {

        const int r = i.row(), c = i.column();
        const auto current = table.doc.cell(r, c).value(field);

        if (current == value || (color && value.isUndefined() && current.isNull()))
            continue;

        if (field == "borders") {
            const auto existing = updatedBorders(current.toObject(), value.toObject());
            if (existing == current.toObject())
                continue;

            table.doc.setField(r, c, field, existing);

        } else
            table.doc.setField(r, c, field, value);

        top    = qMin(top, r);
        bottom = qMax(bottom, r);
        left   = qMin(left, c);
        right  = qMax(right, c);
    }

    if (bottom >= 0)
        emit table.dataChanged(table.index(top, left), table.index(bottom, right));
}

QString ReportTableView::mergeSelection()
{
    auto ranges = selectionModel()->selection();
    if (ranges.size() != 1)
        return tr("Selectați o singură zonă dreptunghiulară.");

    auto range = ranges.first();
    auto error = table.doc.merge(QRect(range.left(), range.top(), range.width(), range.height()));
    if (error.isEmpty()) {
        record();
        restore(previous, {range.left(), range.top()});
    }

    return error;
}

void ReportTableView::splitCell()
{
    auto i = currentIndex();
    if (!i.isValid() || (rowSpan(i.row(), i.column()) == 1 && columnSpan(i.row(), i.column()) == 1))
        return;

    table.doc.setField(i.row(), i.column(), "rowSpan", 1);
    table.doc.setField(i.row(), i.column(), "colSpan", 1);
    record();
    restore(previous, {i.column(), i.row()});
}
void ReportTableView::showSectionMenu(QHeaderView *header, const QPoint &point)
{
    if (auto *regions = qobject_cast<ReportHeaderView *>(header); regions && regions->inLabels(point))
        return;
    const int section = header->logicalIndexAt(point);
    if (section < 0 || table.isPreview())
        return;

    const auto orientation = header->orientation();
    const bool vertical = orientation == Qt::Vertical;

    auto sections = selectedSections(orientation);
    if (!sections.testBit(section)) {
        sections.fill(false);
        sections.setBit(section);
        if (vertical)
            selectRow(section);
        else
            selectColumn(section);
    }

    const auto count = sections.count(true);
    QMenu menu(this);
    auto *insert = menu.addAction(vertical ? tr("Inserează deasupra (%1)").arg(count)
                                           : tr("Inserează la stânga (%1)").arg(count));
    auto *remove = menu.addAction(vertical ? tr("Șterge rânduri (%1)").arg(count)
                                           : tr("Șterge coloane (%1)").arg(count));
    auto *resize = menu.addAction(vertical ? tr("Înălțimea rândurilor (%1)…").arg(count)
                                           : tr("Lățimea coloanelor (%1)…").arg(count));
    auto *reset = menu.addAction(vertical ? tr("Restabilește înălțimea implicită (%1)").arg(count)
                                          : tr("Restabilește lățimea implicită (%1)").arg(count));
    auto *fit = menu.addAction(vertical ? tr("Ajustează înălțimea după conținut (%1)").arg(count)
                                        : tr("Ajustează lățimea după conținut (%1)").arg(count));

    insert->setEnabled(table.doc.canChangeSections(orientation, sections, true));
    remove->setEnabled(table.doc.canChangeSections(orientation, sections, false));

    const auto *chosen = menu.exec(header->viewport()->mapToGlobal(point));
    if (!chosen)
        return;

    if (chosen == fit) {
        fitSections(header, sections);
        return;
    }

    if (chosen == reset) {
        resizeSections(header, sections, vertical ? ReportUnits::kRowHeight : ReportUnits::kColumnWidth);
        return;
    }

    if (chosen == resize) {
        editSectionSize(header, sections, section);
        return;
    }

    const auto current = currentIndex();
    const QPoint position = vertical ? QPoint(current.column(), section)
                                     : QPoint(section, current.row());

    changeSections(orientation, sections, chosen == insert, position);
}

void ReportTableView::changeSection(Qt::Orientation orientation, bool insert)
{
    const auto index = currentIndex();
    if (!index.isValid())
        return;

    const bool vertical = orientation == Qt::Vertical;

    QBitArray sections(vertical
                           ? table.rowCount()
                           : table.columnCount());

    sections.setBit(vertical
                        ? index.row()
                        : index.column());

    changeSections(orientation, sections, insert, {index.column(), index.row()});
}

void ReportTableView::changeSections(Qt::Orientation orientation,
                                     const QBitArray &sections,
                                     bool insert,
                                     QPoint position)
{
    if (table.isPreview())
        return;

    auto document = table.doc;
    if (!document.changeSections(orientation, sections, insert))
        return;

    const auto before = previous;
    restore(document, position);
    previous = before;
    record();
}

// În câmpurile TSV delimitate prin ghilimele, ghilimelele interne se dublează.
static QString encodeField(QString text)
{
    if (text.contains('\t') ||
        text.contains('\n') ||
        text.contains('\r') ||
        text.contains('"')) {
        text.replace("\"", "\"\"");
        return '"' + text + '"';
    }

    return text;
}

namespace {

const QString kCellMime = QStringLiteral("application/x-jsondesigner-cells-v1+json");

QByteArray encodeCells(const ReportDocument &doc, const QRect &block)
{
    QJsonArray cells;
    QJsonArray fonts;

    const auto available = doc.root.value("fonts").toArray();

    QHash<int, int> ids;
    for (const auto &value : doc.cells) {

        const auto source = value.toObject();
        const auto bounds = ReportCell{source}.bounds();

        if (!bounds.intersects(block))
            continue;

        if (!block.contains(bounds))
            return {};

        QJsonObject cell;
        for (const auto &key : kTransferKeys)
            cell.insert(key, source.value(key));

        cell.insert("row", bounds.top() - block.top());
        cell.insert("col", bounds.left() - block.left());
        cell.insert("rowSpan", bounds.height());
        cell.insert("colSpan", bounds.width());

        const int id = source.value("font").toInt(-1);
        if (id >= 0) {
            if (!ids.contains(id)) {
                ids.insert(id, int(fonts.size()));
                fonts.append(available.at(id));
            }
            cell.insert("font", ids.value(id));
        }
        cells.append(cell);
    }

    const QJsonObject data{{"width", block.width()}, {"height", block.height()},
                           {"cells", cells}, {"fonts", fonts}};

    return QJsonDocument(data).toJson(QJsonDocument::Compact);
}

}

QString ReportTableView::pasteCells(const QByteArray &bytes, const QModelIndex &target,
                                    PasteMode mode)
{
    const auto data = QJsonDocument::fromJson(bytes).object();
    const QSize size(data.value("width").toInt(), data.value("height").toInt());

    if (size.isEmpty() ||
        !data.value("cells").isArray() ||
        !data.value("fonts").isArray())
        return tr("Datele celulelor copiate sunt invalide.");

    if (size.width() > table.columnCount() - target.column() ||
        size.height() > table.rowCount() - target.row())
        return tr("Zona copiată depășește limitele tabelului.");

    const QRect block(QPoint(target.column(), target.row()), size);
    const auto cells = data.value("cells").toArray();
    const auto fonts = data.value("fonts").toArray();
    const auto error = ReportSerializer::validateCellBlock(cells, fonts, size);
    if (!error.isEmpty())
        return error;

    // Lucrăm pe o copie, astfel încât un conflict să nu lase o lipire parțială.
    auto result = table.doc;
    auto destinationFonts = result.root.value("fonts").toArray();

    QHash<int, int> ids;
    QHash<QPoint, QJsonObject> incoming;
    for (const auto &value : cells) {

        auto cell = value.toObject();
        const int id = cell.value("font").toInt(-1);
        if (mode != PasteMode::Content && id >= 0) {
            if (!ids.contains(id)) {
                const auto font = fonts.at(id);
                const int mapped = destinationFonts.at(id) == font
                                       ? id
                                       : importFont(destinationFonts, font);
                ids.insert(id, mapped);
            }
            cell.insert("font", ids.value(id));
        }

        const auto bounds = ReportCell{cell}.bounds().translated(block.topLeft());
        incoming.insert(bounds.topLeft(), cell);

    }

    // Pozițiile goale din sursă resetează numai celulele existente din destinație.
    for (const auto &value : std::as_const(table.doc.cells)) {

        const ReportCell dest{value.toObject()};
        const auto bounds = dest.bounds();

        if (!bounds.intersects(block))
            continue;

        const auto pos = bounds.topLeft();
        const auto cell = incoming.value(pos);

        if (bounds.size() != QSize(1, 1) &&
            !(size == QSize(1, 1) && block.topLeft() == pos) &&
            (cell.isEmpty() || ReportCell{cell}.bounds().size() != bounds.size()))
            return tr("Lipiți o singură valoare în celula unită sau separați celulele.");

        if (mode != PasteMode::Formatting && dest.content() == ReportCell::Content::Parameter &&
            dest.fields.value("parameter") != cell.value("parameter"))
            return tr("Destinația conține parametri. Modificați-i în câmpul Parametru.");

        if (cell.isEmpty())
            incoming.insert(pos, ReportDocument::defaultCell(pos.y(), pos.x()));
    }

    bool merged = false;
    for (const auto &value : cells) {

        const auto bounds = ReportCell{value.toObject()}.bounds().translated(block.topLeft());
        if (bounds.size() == QSize(1, 1) ||
            ReportCell{result.cell(bounds.top(), bounds.left())}.bounds() == bounds)
            continue;

        if (mode != PasteMode::All)
            return tr("Pentru lipire specială, celulele unite trebuie să coincidă.");

        const auto conflict = result.merge(bounds);
        if (!conflict.isEmpty())
            return conflict;

        merged = true;

    }

    result.root.insert("fonts", destinationFonts);

    for (auto it = incoming.cbegin(); it != incoming.cend(); ++it) {

        const auto point = it.key();
        if (merged && table.doc.positions.contains({point.y(), point.x()}) &&
            !result.positions.contains({point.y(), point.x()}))
            continue;

        transferFields(result, point.y(), point.x(), it.value(), mode);

    }

    commitBlock(result, block, merged);
    return {};
}

void ReportTableView::commitBlock(const ReportDocument &result, const QRect &block, bool spansChanged)
{
    if (spansChanged) {
        const auto before = previous;
        restore(result, block.topLeft());
        previous = before;
        record();
    } else if (result.cells != table.doc.cells) {
        table.doc = result;
        emit table.dataChanged(table.index(block.top(), block.left()),
                               table.index(block.bottom(), block.right()));
    }
}

void ReportTableView::clearCells(PasteMode mode)
{
    if (table.isPreview())
        return;

    QRegion selected;
    const auto ranges = selectionModel()->selection();
    for (const auto &range : ranges)
        selected += QRect(range.left(), range.top(), range.width(), range.height());
    const auto current = currentIndex();
    if (selected.isEmpty() && current.isValid())
        selected += QRect(current.column(), current.row(), 1, 1);
    if (selected.isEmpty())
        return;

    // Parcurgem doar celulele existente, inclusiv pentru selecții de coloane întregi.
    auto result = table.doc;
    QRect changed;
    for (const auto &value : std::as_const(table.doc.cells)) {
        const auto bounds = ReportCell{value.toObject()}.bounds();
        if (!selected.intersects(bounds))
            continue;
        const auto defaults = ReportDocument::defaultCell(bounds.top(), bounds.left());
        if (transferFields(result, bounds.top(), bounds.left(), defaults, mode))
            changed |= bounds;
    }
    if (changed.isValid())
        commitBlock(result, changed, false);
}

QString ReportTableView::cutSelection()
{
    if (table.isPreview())
        return tr("Previzualizarea este doar pentru citire.");

    QRect block;
    const auto error = copyBlock(&block);
    if (!error.isEmpty())
        return error;

    auto result = table.doc;
    bool spansChanged = false;
    for (const auto &value : std::as_const(table.doc.cells)) {
        const auto bounds = ReportCell{value.toObject()}.bounds();
        if (!block.contains(bounds))
            continue;
        const int row = bounds.top();
        const int col = bounds.left();
        transferFields(result, row, col, ReportDocument::defaultCell(row, col), PasteMode::All);
        if (bounds.size() != QSize(1, 1)) {
            result.setField(row, col, "rowSpan", 1);
            result.setField(row, col, "colSpan", 1);
            spansChanged = true;
        }
    }
    commitBlock(result, block, spansChanged);
    return {};
}

QString ReportTableView::copySelection() const
{
    return copyBlock(nullptr);
}

QString ReportTableView::copyBlock(QRect *cutBlock) const
{
    const auto ranges = selectionModel()->selection();
    if (ranges.size() != 1)
        return tr("Selectați o singură zonă dreptunghiulară.");

    const auto range = ranges.first();
    QStringList rows;
    for (int r = range.top(); r <= range.bottom(); ++r) {
        QStringList fields;
        for (int c = range.left(); c <= range.right(); ++c)
            fields.append(encodeField(table.index(r, c).data().toString()));
        rows.append(fields.join('\t'));
    }

    // Un ultim rând gol trebuie diferențiat de terminatorul de linie.
    if (rows.last().isEmpty())
        rows.last() = "\"\"";

    QRect block(range.left(), range.top(), range.width(), range.height());
    if (block.size() == QSize(1, 1))
        block.setSize(QSize(columnSpan(block.top(), block.left()),
                            rowSpan(block.top(), block.left())));
    const auto bytes = table.isPreview() ? QByteArray{} : encodeCells(table.doc, block);
    if (cutBlock && bytes.isEmpty())
        return tr("Selectați integral celulele unite pentru decupare.");

    auto *mime = new QMimeData;
    mime->setText(rows.join('\n'));
    if (!bytes.isEmpty())
        mime->setData(kCellMime, bytes);
    auto *clipboard = QApplication::clipboard();
    clipboard->setMimeData(mime);

    if (cutBlock) {
        const auto *stored = clipboard->mimeData();
        if (!stored || stored->data(kCellMime) != bytes)
            return tr("Copierea în clipboard a eșuat. Celulele au rămas intacte.");
        *cutBlock = block;
    }
    if (!table.isPreview() && bytes.isEmpty())
        return tr("S-a copiat doar textul. Pentru formatare, selectați integral celulele unite.");
    return {};
}

QString ReportTableView::pasteSelection()
{
    return pasteSpecial(PasteMode::All);
}

QString ReportTableView::pasteSpecial(PasteMode mode)
{
    if (table.isPreview())
        return tr("Previzualizarea este doar pentru citire.");

    auto target = currentIndex();

    const auto ranges = selectionModel()->selection();
    if (ranges.size() > 1)
        return tr("Selectați o singură destinație.");

    if (!ranges.isEmpty())
        target = ranges.first().topLeft();

    const auto *mime = QApplication::clipboard()->mimeData();
    if (target.isValid() && mime && mime->hasFormat(kCellMime))
        return pasteCells(mime->data(kCellMime), target, mode);
    if (mode == PasteMode::Formatting)
        return tr("Copiați mai întâi celule cu formatare din JSONDesigner.");
    if (!target.isValid() || !mime || !mime->hasText())
        return tr("Selectați o destinație și copiați text.");

    QList<QStringList> rows;
    if (!Tsv::parse(mime->text(), table.rowCount() - target.row(),
                    table.columnCount() - target.column(), rows))
        return tr("Textul nu formează un dreptunghi valid în limitele tabelului.");

    QRect block(target.column(), target.row(), int(rows.first().size()), int(rows.size()));
    for (auto value : std::as_const(table.doc.cells)) {

        const ReportCell cell{value.toObject()};
        const auto bounds = cell.bounds();
        if (!bounds.intersects(block))
            continue;

        if (bounds.size() != QSize(1, 1) &&
            (block.topLeft() != bounds.topLeft() || block.size() != QSize(1, 1)))
            return tr("Lipiți o singură valoare în celula unită sau separați celulele.");

        if (cell.content() == ReportCell::Content::Parameter)
            return tr("Destinația conține parametri. Modificați-i în câmpul Parametru.");

    }

    bool changed = false;
    for (int r = block.top(); r <= block.bottom(); ++r) {

        for (int c = block.left(); c <= block.right(); ++c) {

            const auto &value = rows.at(r - block.top()).at(c - block.left());
            if (table.doc.cell(r, c).value("text").toString() == value)
                continue;

            table.doc.setField(r, c, "text", value);
            changed = true;
        }

    }

    if (changed)
        emit table.dataChanged(target, table.index(block.bottom(), block.right()));

    return {};
}

bool ReportTableView::removeArea(const QString &name, Qt::Orientation axis)
{
    if (table.isPreview() || !table.doc.removeArea(name, axis))
        return false;

    (axis == Qt::Vertical ? m_areaHeader : m_columnHeader)->setAreas(table.doc.areas(axis));
    highlightArea({});
    record();

    return true;
}

QString ReportTableView::updateArea(const QString &original, const ReportArea &area)
{
    return updateArea(original, {area.name, area.firstRow, area.lastRow}, Qt::Vertical);
}

QString ReportTableView::updateArea(const QString &original, const SectionArea &area,
                                    Qt::Orientation axis, std::optional<ReportAreaSettings> settings)
{
    if (table.isPreview())
        return tr("Previzualizarea este doar pentru citire.");
    const auto before = table.doc.root;
    const auto error = table.doc.updateArea(original, area, axis, settings);

    if (error.isEmpty() && before != table.doc.root) {
        (axis == Qt::Vertical ? m_areaHeader : m_columnHeader)->setAreas(table.doc.areas(axis));
        viewport()->update();
        record();
    }

    return error;
}

void ReportTableView::highlightArea(const QString &name, Qt::Orientation axis)
{
    m_activeAxis = axis;
    m_areaHeader->setActiveArea(axis == Qt::Vertical ? name : QString());
    m_columnHeader->setActiveArea(axis == Qt::Horizontal ? name : QString());
    m_firstSection = m_lastSection = -1;
    const auto range = table.doc.root.value(ReportDocument::areaKey(axis)).toObject().value(name).toArray();

    if (!name.isNull() && range.size() == 2) {
        m_firstSection = range.at(0).toInt();
        m_lastSection = range.at(1).toInt();
        if (axis == Qt::Vertical)
            scrollTo(table.index(m_firstSection, 0), PositionAtTop);
        else
            scrollTo(table.index(qMax(0, rowAt(0)), m_firstSection), EnsureVisible);
    }

    viewport()->update();
}

void ReportTableView::paintEvent(QPaintEvent *event)
{
    QTableView::paintEvent(event);
    if (m_imagesVisible)
        paintImages();

    if (table.isPreview())
        return;

    QPainter painter(viewport());
    if (m_guidesEnabled && m_limit > 0 && m_limit <= documentWidth() + 1e-8) {
        const int x = qMin(rulerPosition(Qt::Horizontal, m_limit),
                           horizontalHeader()->length() - horizontalHeader()->offset() - 1);
        painter.save();
        painter.setPen(QPen(QColor(0x1677BF), 2, Qt::DashLine));
        painter.drawLine(x, 0, x, viewport()->height() - 1);
        painter.restore();
    }
    m_areaHeader->drawBoundaries(painter, columnViewportPosition(0),
                                 columnViewportPosition(0) + horizontalHeader()->length() - 1);

    m_columnHeader->drawBoundaries(painter, rowViewportPosition(0),
                                   rowViewportPosition(0) + verticalHeader()->length() - 1);
    const bool vertical = m_activeAxis == Qt::Vertical;
    const auto *header = vertical ? verticalHeader() : horizontalHeader();
    if (m_firstSection < 0 || m_lastSection >= header->count())
        return;

    // Evidențierea este independentă de selecția utilizată pentru editare.
    const int start = header->sectionViewportPosition(m_firstSection);
    const int end = header->sectionViewportPosition(m_lastSection) + header->sectionSize(m_lastSection);
    const QRect band = vertical
        ? QRect(columnViewportPosition(0), start, horizontalHeader()->length(), end - start)
        : QRect(start, rowViewportPosition(0), end - start, verticalHeader()->length());
    auto color = palette().highlight().color();

    painter.setPen(QPen(color, 2));
    color.setAlpha(35);
    painter.setBrush(color);
    painter.drawRect(band.adjusted(1, 1, -1, -1));
}

QString ReportTableView::updateImage(int index, const QString &name, const QRect &bounds)
{
    const auto before = table.doc.root.value("images");
    auto error = table.doc.updateImage(index, name, bounds);
    if (error.isEmpty()) {
        if (before != table.doc.root.value("images"))
            record();
        focusImage(index);
    }

    return error;
}
void ReportTableView::removeImage(int index)
{
    if (table.doc.removeImage(index)) {
        record();
        focusImage(-1);
    }
}

void ReportTableView::setImagePreview(const QString &name, const QImage &image)
{
    if (image.isNull())
        m_previews.remove(name);
    else
        m_previews.insert(name, image);

    viewport()->update();
}

void ReportTableView::setImagesVisible(bool visible)
{
    m_imagesVisible = visible;
    viewport()->update();
}

void ReportTableView::focusImage(int index)
{
    m_activeImage = index;
    const auto images = table.doc.images();
    if (index >= 0 && index < images.size()) {
        const auto bounds = images.at(index).bounds;
        scrollTo(table.index(bounds.top(), bounds.left()), PositionAtCenter);
    }

    viewport()->update();
}

void ReportTableView::paintImages()
{
    // Convenții de previzualizare ale editorului, independente de formatul JSON.
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    const auto images = table.doc.images();
    for (int i = 0; i < images.size(); ++i) {

        const auto &image = images.at(i);
        const QRect &b = image.bounds;
        QRect rect(QPoint(columnViewportPosition(b.left()), rowViewportPosition(b.top())),
                   QPoint(columnViewportPosition(b.right()) + columnWidth(b.right()) - 1,
                          rowViewportPosition(b.bottom()) + rowHeight(b.bottom()) - 1));

        if (!rect.intersects(viewport()->rect()))
            continue;

        painter.save();
        painter.setClipRect(rect);
        const auto preview = m_previews.value(image.name);
        if (!preview.isNull()) {
            QRect target(QPoint(), preview.size().scaled(rect.size(), Qt::KeepAspectRatio));
            target.moveCenter(rect.center());
            painter.drawImage(target, preview);
        }

        const bool active = i == m_activeImage;
        auto color = palette().highlight().color();
        painter.setPen(QPen(color, active ? 2 : 1, active ? Qt::SolidLine : Qt::DashLine));
        painter.drawRect(rect.adjusted(1, 1, -1, -1));
        if (preview.isNull() || active) {
            auto label = painter.fontMetrics().elidedText(image.name, Qt::ElideRight,
                                                          qMax(0, rect.width() - 10));
            QRect tag(rect.topLeft() + QPoint(2, 2),
                      QSize(painter.fontMetrics().horizontalAdvance(label) + 8,
                            painter.fontMetrics().height() + 4));
            painter.fillRect(tag, palette().highlight());
            painter.setPen(palette().highlightedText().color());
            painter.drawText(tag, Qt::AlignCenter, label);
        }
        painter.restore();
    }

}

void ReportTableModel::setPreview(const ReportEngine::Parameters &values)
{
    m_editPrintCopy = false;
    m_preview = values;
    if (rowCount() && columnCount())
        emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1),
                         {Qt::DisplayRole, Qt::ForegroundRole, Qt::ToolTipRole});
}

void ReportTableModel::setPrintCopy(const ReportEngine::Parameters &values)
{
    m_preview = values;
    m_editPrintCopy = true;
    if (rowCount() && columnCount())
        emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1));
}

void ReportTableView::copyDisplaySettings(const ReportTableView &source)
{
    m_areaHeader->setAreas({});
    m_columnHeader->setAreas({});
    m_baseFont      = source.m_baseFont;
    m_previews      = source.m_previews;
    m_imagesVisible = source.m_imagesVisible;
    setZoom(source.zoom());
}

void ReportTableView::translateHeaders()
{
    horizontalHeader()->setToolTip(
        tr("Lățimea coloanelor se salvează în mm."));

    verticalHeader()->setToolTip(
        tr("Înălțimea se salvează în mm. Valoarea 0 activează ajustarea automată."));
}

void ReportTableView::changeEvent(QEvent *event)
{
    QTableView::changeEvent(event);
    if (event->type() == QEvent::LanguageChange)
        translateHeaders();
}
