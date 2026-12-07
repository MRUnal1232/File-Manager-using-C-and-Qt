#include "propertiesdialog.h"

#include "services/fileoperation.h"

#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QLabel>
#include <QLocale>
#include <QMimeDatabase>
#include <QPointer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

namespace {

struct SizeResult
{
    qint64 bytes = 0;
    int files = 0;
    int folders = 0;
};

SizeResult measure(const QStringList &paths)
{
    SizeResult r;
    for (const QString &p : paths) {
        const QFileInfo fi(p);
        if (fi.isDir() && !fi.isSymLink()) {
            ++r.folders;
            QDirIterator it(p, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                            QDirIterator::Subdirectories);
            while (it.hasNext()) {
                it.next();
                const QFileInfo c = it.fileInfo();
                if (c.isDir())
                    ++r.folders;
                else {
                    ++r.files;
                    r.bytes += c.size();
                }
            }
        } else {
            ++r.files;
            r.bytes += fi.size();
        }
    }
    return r;
}

QString permissionString(QFile::Permissions p)
{
    auto bit = [p](QFile::Permission flag, QChar c) { return (p & flag) ? c : QLatin1Char('-'); };
    QString s;
    s += bit(QFile::ReadOwner, QLatin1Char('r')); s += bit(QFile::WriteOwner, QLatin1Char('w')); s += bit(QFile::ExeOwner, QLatin1Char('x'));
    s += bit(QFile::ReadGroup, QLatin1Char('r')); s += bit(QFile::WriteGroup, QLatin1Char('w')); s += bit(QFile::ExeGroup, QLatin1Char('x'));
    s += bit(QFile::ReadOther, QLatin1Char('r')); s += bit(QFile::WriteOther, QLatin1Char('w')); s += bit(QFile::ExeOther, QLatin1Char('x'));
    return s;
}

} // namespace

PropertiesDialog::PropertiesDialog(const QStringList &paths, QWidget *parent)
    : QDialog(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    layout->addLayout(form);
    const QLocale locale;

    auto addRow = [form](const QString &label, const QString &value) {
        auto *l = new QLabel(value);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        l->setWordWrap(true);
        form->addRow(label, l);
        return l;
    };

    if (paths.size() == 1) {
        const QFileInfo fi(paths.first());
        setWindowTitle(tr("%1 Properties").arg(fi.fileName()));
        auto *icon = new QLabel;
        icon->setPixmap(QFileIconProvider().icon(fi).pixmap(48, 48));
        form->addRow(icon, new QLabel(QStringLiteral("<b>%1</b>").arg(fi.fileName().toHtmlEscaped())));
        addRow(tr("Type:"), fi.isDir() ? tr("Folder") : QMimeDatabase().mimeTypeForFile(fi).comment());
        addRow(tr("Location:"), QDir::toNativeSeparators(fi.absolutePath()));
        if (fi.isSymLink())
            addRow(tr("Link target:"), QDir::toNativeSeparators(fi.symLinkTarget()));
        m_sizeLabel = addRow(tr("Size:"), tr("Calculating…"));
        addRow(tr("Created:"), locale.toString(fi.birthTime(), QLocale::LongFormat));
        addRow(tr("Modified:"), locale.toString(fi.lastModified(), QLocale::LongFormat));
        addRow(tr("Accessed:"), locale.toString(fi.lastRead(), QLocale::LongFormat));
        addRow(tr("Permissions:"), permissionString(fi.permissions()));
        if (!fi.owner().isEmpty())
            addRow(tr("Owner:"), fi.owner());
        addRow(tr("Hidden:"), fi.isHidden() ? tr("Yes") : tr("No"));
    } else {
        setWindowTitle(tr("%n items", nullptr, int(paths.size())));
        addRow(tr("Location:"), QDir::toNativeSeparators(QFileInfo(paths.first()).absolutePath()));
        m_sizeLabel = addRow(tr("Size:"), tr("Calculating…"));
    }

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    auto *watcher = new QFutureWatcher<SizeResult>(this);
    connect(watcher, &QFutureWatcher<SizeResult>::finished, this, [this, watcher] {
        const SizeResult r = watcher->result();
        m_sizeLabel->setText(tr("%1 (%2 bytes) · %3 files, %4 folders")
                                 .arg(fm::formatBytes(r.bytes), QLocale().toString(r.bytes))
                                 .arg(r.files)
                                 .arg(r.folders));
    });
    watcher->setFuture(QtConcurrent::run(measure, paths));
}
