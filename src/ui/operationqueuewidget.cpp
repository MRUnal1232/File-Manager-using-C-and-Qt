#include "operationqueuewidget.h"

#include "services/fileopsservice.h"

#include <QDir>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

using namespace fm;

OperationQueueWidget::OperationQueueWidget(FileOpsService *service, QWidget *parent)
    : QWidget(parent)
    , m_service(service)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(4, 4, 4, 4);

    auto *header = new QHBoxLayout;
    header->addStretch(1);
    auto *clearButton = new QPushButton(tr("Clear finished"), this);
    header->addWidget(clearButton);
    outer->addLayout(header);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *content = new QWidget(scroll);
    m_rowsLayout = new QVBoxLayout(content);
    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_emptyLabel = new QLabel(tr("No file operations."), content);
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setEnabled(false);
    m_rowsLayout->addWidget(m_emptyLabel);
    m_rowsLayout->addStretch(1);
    scroll->setWidget(content);
    outer->addWidget(scroll);

    connect(clearButton, &QPushButton::clicked, m_service, &FileOpsService::clearFinished);
    connect(m_service, &FileOpsService::operationAdded, this, &OperationQueueWidget::addRow);
    connect(m_service, &FileOpsService::operationUpdated, this, &OperationQueueWidget::updateRow);
    connect(m_service, &FileOpsService::operationFinished, this, &OperationQueueWidget::updateRow);
    connect(m_service, &FileOpsService::operationRemoved, this, &OperationQueueWidget::removeRow);

    for (const OperationInfo &info : m_service->operations())
        addRow(info);
}

void OperationQueueWidget::addRow(const OperationInfo &info)
{
    if (m_rows.contains(info.id))
        return;
    Row row;
    row.widget = new QFrame;
    static_cast<QFrame *>(row.widget)->setFrameShape(QFrame::StyledPanel);
    auto *grid = new QGridLayout(row.widget);
    row.title = new QLabel(row.widget);
    row.detail = new QLabel(row.widget);
    row.detail->setTextFormat(Qt::PlainText);
    QFont small = row.detail->font();
    small.setPointSizeF(small.pointSizeF() * 0.9);
    row.detail->setFont(small);
    row.progress = new QProgressBar(row.widget);
    row.progress->setRange(0, 100);
    row.pauseButton = new QToolButton(row.widget);
    row.cancelButton = new QToolButton(row.widget);
    row.cancelButton->setIcon(style()->standardIcon(QStyle::SP_DialogCancelButton));
    row.cancelButton->setToolTip(tr("Cancel"));

    grid->addWidget(row.title, 0, 0, 1, 3);
    grid->addWidget(row.progress, 1, 0);
    grid->addWidget(row.pauseButton, 1, 1);
    grid->addWidget(row.cancelButton, 1, 2);
    grid->addWidget(row.detail, 2, 0, 1, 3);

    const OperationId id = info.id;
    connect(row.pauseButton, &QToolButton::clicked, this, [this, id] {
        const OperationInfo current = m_service->info(id);
        if (current.state == OperationState::Paused)
            m_service->resume(id);
        else
            m_service->pause(id);
    });
    connect(row.cancelButton, &QToolButton::clicked, this, [this, id] { m_service->cancel(id); });

    m_rowsLayout->insertWidget(m_rowsLayout->count() - 1, row.widget);
    m_rows.insert(id, row);
    m_emptyLabel->hide();
    updateRow(info);
}

void OperationQueueWidget::updateRow(const OperationInfo &info)
{
    auto it = m_rows.find(info.id);
    if (it == m_rows.end())
        return;
    Row &row = *it;
    row.title->setText(info.description());
    row.progress->setValue(info.percent());

    const bool paused = info.state == OperationState::Paused;
    row.pauseButton->setIcon(style()->standardIcon(paused ? QStyle::SP_MediaPlay : QStyle::SP_MediaPause));
    row.pauseButton->setToolTip(paused ? tr("Resume") : tr("Pause"));
    row.pauseButton->setVisible(!info.isFinished());
    row.cancelButton->setVisible(!info.isFinished());

    QString detail;
    if (info.state == OperationState::Running) {
        if (info.bytesTotal > 0) {
            detail = tr("%1 of %2 · %3/s · %4 left")
                         .arg(formatBytes(info.bytesDone), formatBytes(info.bytesTotal),
                              formatBytes(qint64(info.bytesPerSecond)), formatDuration(info.secondsRemaining));
        } else {
            detail = tr("%1 of %2 items").arg(info.itemsDone).arg(info.itemsTotal);
        }
        if (!info.currentItem.isEmpty())
            detail += QStringLiteral("\n") + QDir::toNativeSeparators(info.currentItem);
    } else {
        detail = toString(info.state);
        if (!info.errors.isEmpty()) {
            detail += tr(" · %n error(s)", nullptr, int(info.errors.size()));
            QStringList lines;
            for (const OperationError &e : info.errors)
                lines << QStringLiteral("%1: %2").arg(QDir::toNativeSeparators(e.path), e.message);
            row.detail->setToolTip(lines.join(QLatin1Char('\n')));
        }
    }
    row.detail->setText(detail);
    updateActiveCount();
}

void OperationQueueWidget::removeRow(OperationId id)
{
    const Row row = m_rows.take(id);
    delete row.widget;
    m_emptyLabel->setVisible(m_rows.isEmpty());
    updateActiveCount();
}

void OperationQueueWidget::updateActiveCount()
{
    int active = 0;
    for (const OperationInfo &info : m_service->operations())
        if (!info.isFinished())
            ++active;
    emit activeCountChanged(active);
}
