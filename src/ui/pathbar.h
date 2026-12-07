#pragma once

#include <QWidget>

class QHBoxLayout;
class QLineEdit;
class QStackedWidget;

// Breadcrumb path bar. Click a segment to jump there; click the empty area
// (or press Ctrl+L) to type a path.
class PathBar : public QWidget
{
    Q_OBJECT
public:
    explicit PathBar(QWidget *parent = nullptr);

    void setPath(const QString &path);
    QString path() const { return m_path; }

public slots:
    void startEditing();

signals:
    void pathRequested(const QString &path);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void rebuildCrumbs();
    void stopEditing();

    QString m_path;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_crumbs = nullptr;
    QHBoxLayout *m_crumbLayout = nullptr;
    QLineEdit *m_edit = nullptr;
};
