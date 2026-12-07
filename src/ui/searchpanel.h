#pragma once

#include "search/searchservice.h"

#include <QWidget>

class QCheckBox;
class QLabel;
class QLineEdit;
class QMenu;
class QTimer;
class QToolButton;
class QTreeWidget;

// "Search everywhere" panel backed by the SQLite index.
class SearchPanel : public QWidget
{
    Q_OBJECT
public:
    explicit SearchPanel(fm::search::SearchService *service, QWidget *parent = nullptr);

    void setCurrentFolder(const QString &path) { m_currentFolder = path; }
    void focusQuery();

signals:
    void openRequested(const QString &path);   // folder: browse it; file: open it
    void revealRequested(const QString &path); // show the item in its folder

private:
    void runQuery();
    void showResults(quint64 ticket, const QList<fm::search::SearchResult> &results, qint64 ms,
                     const QStringList &errors);
    void updateRootsMenu();
    void updateHint();

    fm::search::SearchService *m_service;
    QLineEdit *m_query;
    QCheckBox *m_onlyHere;
    QToolButton *m_indexButton;
    QMenu *m_rootsMenu;
    QTreeWidget *m_results;
    QLabel *m_status;
    QTimer *m_debounce;
    QString m_currentFolder;
    quint64 m_ticket = 0;
    QString m_indexStatus;
};
