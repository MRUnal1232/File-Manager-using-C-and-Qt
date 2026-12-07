#pragma once

#include "organizer/rule.h"

#include <QDialog>

namespace fm::organizer { class OrganizerService; }
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTreeWidget;
class QWidget;

// Rule editor for the auto-organiser, with a dry-run preview, "Run now"
// and the automatic schedule.
class OrganizerDialog : public QDialog
{
    Q_OBJECT
public:
    OrganizerDialog(fm::organizer::OrganizerService *service, const QString &currentFolder,
                    QWidget *parent = nullptr);

private:
    void rebuildList();
    void loadEditor(int row);
    void editorChanged();
    void addRule(const fm::organizer::Rule &rule);
    void removeRule();
    void preview();
    void runNow();
    void store();

    fm::organizer::OrganizerService *m_service;
    QString m_currentFolder;
    QList<fm::organizer::Rule> m_rules;
    QList<fm::organizer::PlannedAction> m_planned;
    bool m_loading = false;

    QListWidget *m_list;
    QWidget *m_editor;
    QLineEdit *m_name;
    QLineEdit *m_source;
    QLineEdit *m_patterns;
    QCheckBox *m_subfolders;
    QSpinBox *m_age;
    QSpinBox *m_minSizeMb;
    QComboBox *m_action;
    QLineEdit *m_target;
    QPushButton *m_targetBrowse;
    QLabel *m_ruleProblem;
    QTreeWidget *m_previewTable;
    QLabel *m_previewStatus;
    QPushButton *m_runButton;
    QCheckBox *m_autoRun;
    QSpinBox *m_interval;
};
