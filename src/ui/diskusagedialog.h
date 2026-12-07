#pragma once

#include "diskusage/diskanalyzer.h"

#include <QDialog>

#include <atomic>
#include <memory>

class QLabel;
class QPushButton;
class QTreeWidget;
class TreemapWidget;

// Scans a folder on a worker thread and shows where the space goes.
class DiskUsageDialog : public QDialog
{
    Q_OBJECT
public:
    explicit DiskUsageDialog(const QString &folder, QWidget *parent = nullptr);
    ~DiskUsageDialog() override;

signals:
    void openRequested(const QString &path);
    void revealRequested(const QString &path);

private:
    void scan();
    void showNode(fm::diskusage::Node *node);

    QString m_folder;
    std::shared_ptr<fm::diskusage::Node> m_root;
    std::shared_ptr<std::atomic_bool> m_cancel;
    QLabel *m_pathLabel;
    QLabel *m_status;
    QPushButton *m_upButton;
    QPushButton *m_rescanButton;
    TreemapWidget *m_treemap;
    QTreeWidget *m_list;
};
