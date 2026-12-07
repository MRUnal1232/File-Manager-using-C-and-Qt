#include "previewpane.h"

#include "codehighlighter.h"
#include "preview/textpreview.h"
#include "services/fileoperation.h"

#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFutureWatcher>
#include <QImageReader>
#include <QLabel>
#include <QLocale>
#include <QMimeDatabase>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

using namespace fm;

struct PreviewPane::Result
{
    enum Kind { Image, Text, Info } kind = Info;
    quint64 generation = 0;
    QString path;
    QImage image;
    QSize originalSize;
    preview::TextPreview text;
    QString message;
};

namespace {
constexpr int kMaxImageSide = 2048; // decode big photos at a reduced size

bool isImage(const QString &path)
{
    const QByteArray format = QImageReader::imageFormat(path);
    return !format.isEmpty();
}
} // namespace

PreviewPane::PreviewPane(QWidget *parent)
    : QWidget(parent)
    , m_debounce(new QTimer(this))
    , m_icon(new QLabel)
    , m_title(new QLabel)
    , m_details(new QLabel)
    , m_stack(new QStackedWidget)
    , m_message(new QLabel)
    , m_imageScroll(new QScrollArea)
    , m_image(new QLabel)
    , m_text(new QPlainTextEdit)
    , m_highlighter(new CodeHighlighter(m_text->document()))
{
    m_debounce->setSingleShot(true);
    m_debounce->setInterval(120); // don't load every file while arrowing through a list
    connect(m_debounce, &QTimer::timeout, this, &PreviewPane::load);

    m_icon->setAlignment(Qt::AlignCenter);
    m_title->setAlignment(Qt::AlignCenter);
    m_title->setWordWrap(true);
    m_title->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont titleFont = m_title->font();
    titleFont.setBold(true);
    m_title->setFont(titleFont);
    m_details->setWordWrap(true);
    m_details->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_details->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_message->setAlignment(Qt::AlignCenter);
    m_message->setWordWrap(true);
    m_message->setEnabled(false);

    m_image->setAlignment(Qt::AlignCenter);
    m_imageScroll->setWidget(m_image);
    m_imageScroll->setWidgetResizable(true);
    m_imageScroll->setFrameShape(QFrame::NoFrame);

    m_text->setReadOnly(true);
    m_text->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    m_stack->addWidget(m_message);
    m_stack->addWidget(m_imageScroll);
    m_stack->addWidget(m_text);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->addWidget(m_stack, 1);
    layout->addWidget(m_icon);
    layout->addWidget(m_title);
    layout->addWidget(m_details);

    m_highlighter->updateColors(palette().color(QPalette::Base).lightness() < 128);
    setMinimumWidth(220);
}

void PreviewPane::showItems(const QStringList &paths, const QString &currentFolder)
{
    m_paths = paths;
    m_folder = currentFolder;
    ++m_generation;
    m_debounce->start();
}

void PreviewPane::load()
{
    if (!isVisible())
        return; // the dock is hidden: skip work, reload when it shows
    m_currentImage = QImage();
    m_text->clear();

    if (m_paths.size() > 1) {
        qint64 bytes = 0;
        for (const QString &p : std::as_const(m_paths)) {
            const QFileInfo fi(p);
            if (!fi.isDir())
                bytes += fi.size();
        }
        m_icon->setPixmap(QFileIconProvider().icon(QFileIconProvider::File).pixmap(48, 48));
        m_title->setText(tr("%n items selected", nullptr, int(m_paths.size())));
        m_details->setText(bytes > 0 ? tr("Files total %1").arg(formatBytes(bytes)) : QString());
        m_message->setText(QString());
        m_stack->setCurrentWidget(m_message);
        return;
    }

    const QString path = m_paths.isEmpty() ? m_folder : m_paths.first();
    if (path.isEmpty())
        return;
    const QFileInfo fi(path);
    setDetails(path);
    if (fi.isDir() || !fi.isReadable()) {
        showInfoOnly(path);
        return;
    }

    m_message->setText(tr("Loading preview…"));
    m_stack->setCurrentWidget(m_message);

    const quint64 generation = m_generation;
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher] {
        apply(watcher->result());
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([path, generation] {
        Result r;
        r.generation = generation;
        r.path = path;
        if (isImage(path)) {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            r.originalSize = reader.size();
            if (r.originalSize.isValid()
                && qMax(r.originalSize.width(), r.originalSize.height()) > kMaxImageSide)
                reader.setScaledSize(r.originalSize.scaled(kMaxImageSide, kMaxImageSide, Qt::KeepAspectRatio));
            r.image = reader.read();
            if (!r.image.isNull()) {
                r.kind = Result::Image;
                return r;
            }
        }
        r.text = preview::loadText(path);
        if (r.text.kind == preview::Kind::Text) {
            r.kind = Result::Text;
        } else {
            r.kind = Result::Info;
            r.message = r.text.kind == preview::Kind::Binary ? QString() : r.text.error;
        }
        return r;
    }));
}

void PreviewPane::apply(const Result &result)
{
    if (result.generation != m_generation)
        return; // selection moved on while this was loading
    switch (result.kind) {
    case Result::Image:
        m_currentImage = result.image;
        m_stack->setCurrentWidget(m_imageScroll);
        updateImage();
        if (result.originalSize.isValid())
            m_details->setText(m_details->text() + tr("\nDimensions: %1 × %2")
                                                       .arg(result.originalSize.width())
                                                       .arg(result.originalSize.height()));
        break;
    case Result::Text: {
        m_highlighter->setLanguage(result.text.language);
        QString text = result.text.text;
        if (result.text.truncated)
            text += tr("\n… (preview shows the first %1)").arg(formatBytes(preview::kDefaultMaxBytes));
        m_text->setPlainText(text);
        m_stack->setCurrentWidget(m_text);
        break;
    }
    case Result::Info:
        showInfoOnly(result.path);
        if (!result.message.isEmpty())
            m_message->setText(result.message);
        break;
    }
}

void PreviewPane::showInfoOnly(const QString &path)
{
    const QFileInfo fi(path);
    m_message->setText(fi.isDir() ? QString() : tr("No preview available"));
    m_stack->setCurrentWidget(m_message);
}

void PreviewPane::setDetails(const QString &path)
{
    const QFileInfo fi(path);
    m_icon->setPixmap(QFileIconProvider().icon(fi).pixmap(48, 48));
    const QString name = fi.fileName().isEmpty() ? QDir::toNativeSeparators(path) : fi.fileName();
    m_title->setText(name);
    const QLocale locale;
    QStringList lines;
    if (fi.isDir()) {
        const int count = int(QDir(path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size());
        lines << tr("Folder · %n item(s)", nullptr, count);
    } else {
        lines << QMimeDatabase().mimeTypeForFile(fi).comment();
        lines << tr("Size: %1").arg(formatBytes(fi.size()));
    }
    lines << tr("Modified: %1").arg(locale.toString(fi.lastModified(), QLocale::ShortFormat));
    m_details->setText(lines.join(QLatin1Char('\n')));
}

void PreviewPane::updateImage()
{
    if (m_currentImage.isNull())
        return;
    // Measure the stack, not the scroll viewport: the viewport may not be laid out yet.
    const QSize area = m_stack->contentsRect().size() - QSize(4, 4);
    if (area.width() <= 0 || area.height() <= 0)
        return;
    QImage shown = m_currentImage;
    if (shown.width() > area.width() || shown.height() > area.height())
        shown = shown.scaled(area, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_image->setPixmap(QPixmap::fromImage(shown));
}

void PreviewPane::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    updateImage();
}

void PreviewPane::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange)
        m_highlighter->updateColors(palette().color(QPalette::Base).lightness() < 128);
}

void PreviewPane::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_debounce->start(); // catch up on selection changes made while hidden
}
