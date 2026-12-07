#pragma once

#include <QImage>
#include <QWidget>

class CodeHighlighter;
class QLabel;
class QPlainTextEdit;
class QScrollArea;
class QStackedWidget;
class QTimer;

// Shows a preview of the selected item: images, text and source code (with
// syntax highlighting), or an icon with details for everything else. Files
// are read on a worker thread so large files never block the UI.
class PreviewPane : public QWidget
{
    Q_OBJECT
public:
    explicit PreviewPane(QWidget *parent = nullptr);

    // Empty list = show the folder itself.
    void showItems(const QStringList &paths, const QString &currentFolder);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    struct Result;
    void load();
    void apply(const Result &result);
    void showInfoOnly(const QString &path);
    void setDetails(const QString &path);
    void updateImage();

    QStringList m_paths;
    QString m_folder;
    quint64 m_generation = 0;
    QTimer *m_debounce;

    QLabel *m_icon;
    QLabel *m_title;
    QLabel *m_details;
    QStackedWidget *m_stack;
    QLabel *m_message;
    QScrollArea *m_imageScroll;
    QLabel *m_image;
    QPlainTextEdit *m_text;
    CodeHighlighter *m_highlighter;
    QImage m_currentImage;
};
