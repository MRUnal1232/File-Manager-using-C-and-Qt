#pragma once

#include "rename/batchrename.h"

#include <QDialog>

namespace fm { class FileOpsService; }
class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QPushButton;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTreeWidget;

// Renames many files at once with find/replace (optionally regex), a name
// template with numbering, and case changes. The preview updates as you type
// and the Rename button stays disabled while any name has a problem.
class BatchRenameDialog : public QDialog
{
    Q_OBJECT
public:
    BatchRenameDialog(fm::FileOpsService *ops, const QStringList &paths, QWidget *parent = nullptr);

private:
    fm::rename::Options options() const;
    void updatePreview();
    void apply();

    fm::FileOpsService *m_ops;
    QStringList m_paths;
    QList<fm::rename::Preview> m_preview;

    QLineEdit *m_find;
    QLineEdit *m_replace;
    QCheckBox *m_regex;
    QCheckBox *m_caseSensitive;
    QLineEdit *m_pattern;
    QSpinBox *m_start;
    QSpinBox *m_step;
    QComboBox *m_case;
    QCheckBox *m_keepExt;
    QTreeWidget *m_table;
    QLabel *m_status;
    QDialogButtonBox *m_buttons;
    QPushButton *m_renameButton = nullptr;
};
