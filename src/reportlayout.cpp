#include "reportlayout.h"
#include "reportunits.h"

QList<double> ReportLayout::fit(const ReportDocument &doc,
                                Qt::Orientation axis,
                                const QBitArray &sections,
                                const Measure &measure)
{
    const bool vertical = axis == Qt::Vertical;
    auto sizes = doc.sectionSizes(axis);
    if (sizes.size() != sections.size())
        return {};

    const auto widths = vertical
                            ? doc.sectionSizes(Qt::Horizontal)
                            : QList<double>{};

    for (int i = 0; i < sizes.size(); ++i)
        if (sections.testBit(i))
            sizes[i] = 0;

    struct Span {
        int first;
        int last;
        double required;
    };

    QList<Span> spans;
    for (const auto &item : doc.cells) {

        const auto rect = ReportCell{item.toObject()}.bounds();
        const int first = vertical ? rect.top() : rect.left();
        const int last  = vertical ? rect.bottom() : rect.right();

        int i = first;
        while (i <= last && !sections.testBit(i))
            ++i;

        if (i > last)
            continue;

        double width = 0;
        if (vertical)
            for (int col = rect.left(); col <= rect.right(); ++col)
                width += widths.at(col);

        const double required = measure(rect, width);
        if (first == last)
            sizes[first] = qMax(sizes.at(first), required);
        else if (required > 0)
            spans.append({first, last, required});
    }

    for (int i = 0; i < sizes.size(); ++i)
        if (sizes.at(i) == 0 && sections.testBit(i))
            sizes[i] = vertical
                           ? ReportUnits::kRowHeight
                           : ReportUnits::kColumnWidth;

    // Distribuim doar deficitul celulelor unite, fără să schimbăm secțiunile fixe.
    for (const auto &span : std::as_const(spans)) {
        double missing = span.required;
        int selected = 0;
        for (int i = span.first; i <= span.last; ++i) {
            missing -= sizes.at(i);
            if (sections.testBit(i))
                ++selected;
        }

        if (missing > 0)
            for (int i = span.first; i <= span.last; ++i)
                if (sections.testBit(i))
                    sizes[i] += missing / selected;
    }

    return sizes;
}
