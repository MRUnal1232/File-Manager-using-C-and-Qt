#include "pathbar.h"

#include <QCompleter>
#include <QDir>
#include <QEvent>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QStackedWidget>
#include <QToolButton>

PathBar::PathBar(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_stack = new QStackedWidget(this);
    layout->addWidget(m_stack);

    m_crumbs = new QWidget(m_stack);
    m_crumbs->setObjectName(QStringLiteral("crumbs"));
    m_crumbs->setCursor(Qt::IBeamCursor);
    m_crumbs->installEventFilter(this);
    m_crumbLayout = new QHBoxLayout(m_crumbs);
    m_crumbLayout->setContentsMargins(2, 0, 2, 0);
    m_crumbLayout->setSpacing(0);
    m_stack->addWidget(m_crumbs);

    m_edit = new QLineEdit(m_stack);
    m_edit->setClearButtonEnabled(true);
    m_edit->installEventFilter(this);
    auto *completerModel = new QFileSystemModel(this);
    completerModel->setFilter(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Drives);
    completerModel->setRootPath(QString());
    auto *completer = new QCompleter(completerModel, this);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_edit->setCompleter(completer);
    m_stack->addWidget(m_edit);

    connect(m_edit, &QLineEdit::returnPressed, this, [this] {
        const QString text = m_edit->text().trimmed();
        stopEditing();
        if (!text.isEmpty())
            emit pathRequested(QDir::fromNativeSeparators(text));
    });

    setFixedHeight(m_edit->sizeHint().height());
}

void PathBar::setPath(const QString &path)
{
    m_path = path;
    m_edit->setText(QDir::toNativeSeparators(path));
    rebuildCrumbs();
}

void PathBar::startEditing()
{
    m_edit->setText(QDir::toNativeSeparators(m_path));
    m_stack->setCurrentWidget(m_edit);
    m_edit->setFocus();
    m_edit->selectAll();
}

void PathBar::stopEditing()
{
    m_stack->setCurrentWidget(m_crumbs);
}

bool PathBar::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_crumbs && event->type() == QEvent::MouseButtonPress) {
        startEditing();
        return true;
    }
    if (watched == m_edit) {
        if (event->type() == QEvent::FocusOut) {
            stopEditing();
        } else if (event->type() == QEvent::KeyPress
                   && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
            stopEditing();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void PathBar::rebuildCrumbs()
{
    while (QLayoutItem *item = m_crumbLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }

    QStringList paths;
    QDir dir(m_path);
    while (!dir.isRoot()) {
        paths.prepend(dir.absolutePath());
        if (!dir.cdUp())
            break;
    }
    paths.prepend(dir.absolutePath());

    for (int i = 0; i < paths.size(); ++i) {
        const QString &p = paths.at(i);
        auto *button = new QToolButton(m_crumbs);
        button->setAutoRaise(true);
        button->setCursor(Qt::PointingHandCursor);
        const QString name = QDir(p).dirName();
        button->setText(name.isEmpty() ? QDir::toNativeSeparators(p) : name);
        button->setToolTip(QDir::toNativeSeparators(p));
        if (i == paths.size() - 1) {
            QFont f = button->font();
            f.setBold(true);
            button->setFont(f);
        }
        connect(button, &QToolButton::clicked, this, [this, p] { emit pathRequested(p); });
        m_crumbLayout->addWidget(button);
        if (i < paths.size() - 1) {
            auto *sep = new QToolButton(m_crumbs);
            sep->setAutoRaise(true);
            sep->setEnabled(false);
            sep->setText(QStringLiteral("›"));
            m_crumbLayout->addWidget(sep);
        }
    }
    m_crumbLayout->addStretch(1);
}
