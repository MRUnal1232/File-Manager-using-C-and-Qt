#pragma once

#include "services/fileoperation.h"

#include <QHash>
#include <QWidget>

namespace fm { class FileOpsService; }
class QLabel;
class QProgressBar;
class QPushButton;
class QToolButton;
class QVBoxLayout;

// Shows the file-operation queue: one row per operation with progress,
// speed, time remaining, and pause/resume/cancel buttons.
class OperationQueueWidget : public QWidget
{
    Q_OBJECT
public:
    explicit OperationQueueWidget(fm::FileOpsService *service, QWidget *parent = nullptr);

signals:
    void activeCountChanged(int count);

private:
    struct Row
    {
        QWidget *widget = nullptr;
        QLabel *title = nullptr;
        QLabel *detail = nullptr;
        QProgressBar *progress = nullptr;
        QToolButton *pauseButton = nullptr;
        QToolButton *cancelButton = nullptr;
    };

    void addRow(const fm::OperationInfo &info);
    void updateRow(const fm::OperationInfo &info);
    void removeRow(fm::OperationId id);
    void updateActiveCount();

    fm::FileOpsService *m_service;
    QVBoxLayout *m_rowsLayout = nullptr;
    QLabel *m_emptyLabel = nullptr;
    QHash<fm::OperationId, Row> m_rows;
};
