#pragma once

#include <QList>
#include <QRectF>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace fm::diskusage {

struct Node
{
    QString name;
    QString path;
    qint64 size = 0;        // total bytes, including everything below
    qint64 fileCount = 0;
    bool isDir = false;
    Node *parent = nullptr;
    std::vector<std::unique_ptr<Node>> children; // sorted by size, largest first
};

// Recursively measures a folder. Does not follow symlinks. Returns nullptr
// if cancelled. progress(filesSeen, bytesSeen, currentDir) is throttled.
std::unique_ptr<Node> analyze(const QString &root, const std::atomic_bool *cancel = nullptr,
                              const std::function<void(qint64, qint64, const QString &)> &progress = {});

// Squarified treemap layout (Bruls, Huizing, van Wijk): returns one rect per
// size, in the same order, tiling `bounds` with areas proportional to size.
// Sizes should be sorted descending for best aspect ratios.
QList<QRectF> squarify(const QList<qint64> &sizes, const QRectF &bounds);

} // namespace fm::diskusage
