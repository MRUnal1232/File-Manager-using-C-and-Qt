#pragma once

#include "duplicates/duplicatefinder.h"

#include <QDialog>

#include <atomic>
#include <memory>

namespace fm { class FileOpsService; }
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTreeWidget;
class QTreeWidgetItem;

// Finds duplicate files below a folder and lets the user reclaim the space
// by moving extra copies to the Trash (undoable) or turning them into hard links.
class DuplicatesDialog : public QDialog
{
    Q_OBJECT
public:
    DuplicatesDialog(fm::FileOpsService *ops, const QString &folder, QWidget *parent = nullptr);
    ~DuplicatesDialog() override;

signals:
    void revealRequested(const QString &path);

private:
    void startScan();
    void showGroups(const QList<fm::duplicates::DuplicateGroup> &groups);
    void autoSelect(bool keepNewest);
    void updateSummary();
    QStringList checkedPaths() const;
    bool confirmNoGroupFullyChecked();
    void trashChecked();
    void hardLinkChecked();

    fm::FileOpsService *m_ops;
    std::shared_ptr<std::atomic_bool> m_cancel;
    QLineEdit *m_folder;
    QSpinBox *m_minSizeKb;
    QCheckBox *m_hidden;
    QPushButton *m_scanButton;
    QLabel *m_status;
    QTreeWidget *m_tree;
    QLabel *m_summary;
    QPushButton *m_trashButton;
    QPushButton *m_linkButton;
};
