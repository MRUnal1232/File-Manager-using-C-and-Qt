#pragma once

#include <QDialog>

class QLabel;

// Shows size, dates, type and permissions of one or more items. Folder sizes
// are computed on a worker thread.
class PropertiesDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PropertiesDialog(const QStringList &paths, QWidget *parent = nullptr);

private:
    QLabel *m_sizeLabel = nullptr;
};
