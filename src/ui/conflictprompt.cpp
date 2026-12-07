#include "conflictprompt.h"

#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>

bool askConflictPolicy(QWidget *parent, const QStringList &sources, const QString &destDir, bool isMove,
                       fm::ConflictPolicy *policy)
{
    *policy = fm::ConflictPolicy::AutoRename;
    const QString dest = QDir::cleanPath(destDir);
    QStringList clashes;
    for (const QString &src : sources) {
        const QFileInfo fi(src);
        if (QDir::cleanPath(fi.absolutePath()) == dest)
            continue; // same folder: auto-rename (copy) or no-op (move)
        if (QFileInfo::exists(QDir(dest).filePath(fi.fileName())))
            clashes << fi.fileName();
    }
    if (clashes.isEmpty())
        return true;

    QMessageBox box(parent);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(isMove ? QObject::tr("Move") : QObject::tr("Copy"));
    box.setText(clashes.size() == 1
                    ? QObject::tr("\"%1\" already exists in \"%2\".").arg(clashes.first(), QDir(dest).dirName())
                    : QObject::tr("%1 items already exist in \"%2\".").arg(clashes.size()).arg(QDir(dest).dirName()));
    QStringList shown = clashes.mid(0, 8);
    if (clashes.size() > 8)
        shown << QObject::tr("…and %1 more").arg(clashes.size() - 8);
    box.setInformativeText(QObject::tr("Replace replaces files (folders are merged). "
                                       "Keep both adds \"(1)\" to the new name."));
    box.setDetailedText(shown.join(QLatin1Char('\n')));
    QPushButton *replace = box.addButton(QObject::tr("Replace"), QMessageBox::DestructiveRole);
    QPushButton *skip = box.addButton(QObject::tr("Skip"), QMessageBox::AcceptRole);
    QPushButton *keepBoth = box.addButton(QObject::tr("Keep both"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(keepBoth);
    box.exec();

    if (box.clickedButton() == replace)
        *policy = fm::ConflictPolicy::Overwrite;
    else if (box.clickedButton() == skip)
        *policy = fm::ConflictPolicy::Skip;
    else if (box.clickedButton() == keepBoth)
        *policy = fm::ConflictPolicy::AutoRename;
    else
        return false;
    return true;
}
