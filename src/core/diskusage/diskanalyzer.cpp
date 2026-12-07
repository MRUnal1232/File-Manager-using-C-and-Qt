#include "diskanalyzer.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>

#include <algorithm>
#include <limits>

namespace fm::diskusage {

namespace {

struct Walker
{
    const std::atomic_bool *cancel;
    const std::function<void(qint64, qint64, const QString &)> &progress;
    qint64 files = 0;
    qint64 bytes = 0;
    QElapsedTimer tick;

    bool walk(Node *node)
    {
        const QFileInfoList entries = QDir(node->path).entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System | QDir::NoSymLinks);
        for (const QFileInfo &fi : entries) {
            if (cancel && *cancel)
                return false;
            auto child = std::make_unique<Node>();
            child->name = fi.fileName();
            child->path = fi.absoluteFilePath();
            child->parent = node;
            child->isDir = fi.isDir();
            if (child->isDir) {
                if (!walk(child.get()))
                    return false;
            } else {
                child->size = fi.size();
                child->fileCount = 1;
                ++files;
                bytes += child->size;
            }
            node->size += child->size;
            node->fileCount += child->fileCount;
            node->children.push_back(std::move(child));
        }
        std::sort(node->children.begin(), node->children.end(),
                  [](const auto &a, const auto &b) { return a->size > b->size; });
        if (progress && tick.elapsed() > 100) {
            progress(files, bytes, node->path);
            tick.restart();
        }
        return true;
    }
};

double worstRatio(const QList<double> &row, double side)
{
    if (row.isEmpty() || side <= 0)
        return std::numeric_limits<double>::max();
    double sum = 0, mx = 0, mn = std::numeric_limits<double>::max();
    for (double a : row) {
        sum += a;
        mx = std::max(mx, a);
        mn = std::min(mn, a);
    }
    if (mn <= 0)
        return std::numeric_limits<double>::max();
    const double s2 = side * side, sum2 = sum * sum;
    return std::max(s2 * mx / sum2, sum2 / (s2 * mn));
}

} // namespace

std::unique_ptr<Node> analyze(const QString &rootPath, const std::atomic_bool *cancel,
                              const std::function<void(qint64, qint64, const QString &)> &progress)
{
    auto root = std::make_unique<Node>();
    const QFileInfo fi(rootPath);
    root->path = QDir::cleanPath(fi.absoluteFilePath());
    root->name = fi.fileName().isEmpty() ? QDir::toNativeSeparators(root->path) : fi.fileName();
    root->isDir = true;
    Walker w{cancel, progress, 0, 0, {}};
    w.tick.start();
    if (!w.walk(root.get()))
        return nullptr;
    if (progress)
        progress(w.files, w.bytes, root->path);
    return root;
}

QList<QRectF> squarify(const QList<qint64> &sizes, const QRectF &bounds)
{
    QList<QRectF> rects(sizes.size());
    double total = 0;
    for (qint64 s : sizes)
        total += double(qMax<qint64>(0, s));
    if (total <= 0 || bounds.isEmpty())
        return rects;

    // Convert sizes to areas in the target rectangle.
    const double scale = bounds.width() * bounds.height() / total;
    QRectF free = bounds;
    int i = 0;
    const int n = int(sizes.size());
    while (i < n) {
        if (sizes.at(i) <= 0) {
            ++i;
            continue;
        }
        const bool horizontal = free.width() >= free.height(); // lay row along the short side
        const double side = horizontal ? free.height() : free.width();
        QList<double> row;
        int j = i;
        while (j < n) {
            const double a = double(qMax<qint64>(0, sizes.at(j))) * scale;
            if (a <= 0) {
                ++j;
                continue;
            }
            QList<double> candidate = row;
            candidate << a;
            if (!row.isEmpty() && worstRatio(candidate, side) > worstRatio(row, side))
                break;
            row = candidate;
            ++j;
        }
        double rowArea = 0;
        for (double a : row)
            rowArea += a;
        const double thickness = side > 0 ? rowArea / side : 0;
        double offset = 0;
        int k = 0;
        for (int idx = i; idx < j; ++idx) {
            if (sizes.at(idx) <= 0)
                continue;
            const double len = thickness > 0 ? row.at(k++) / thickness : 0;
            rects[idx] = horizontal ? QRectF(free.left(), free.top() + offset, thickness, len)
                                    : QRectF(free.left() + offset, free.top(), len, thickness);
            offset += len;
        }
        free = horizontal ? QRectF(free.left() + thickness, free.top(), free.width() - thickness, free.height())
                          : QRectF(free.left(), free.top() + thickness, free.width(), free.height() - thickness);
        i = j;
    }
    return rects;
}

} // namespace fm::diskusage
