#include "organizerdialog.h"

#include "organizer/organizerservice.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace fm::organizer;

namespace {
QStringList splitPatterns(const QString &text)
{
    QStringList out;
    for (QString p : text.split(QRegularExpression(QStringLiteral("[;,]")), Qt::SkipEmptyParts)) {
        p = p.trimmed();
        if (!p.isEmpty())
            out << p;
    }
    return out;
}
} // namespace

OrganizerDialog::OrganizerDialog(OrganizerService *service, const QString &currentFolder, QWidget *parent)
    : QDialog(parent)
    , m_service(service)
    , m_currentFolder(currentFolder)
    , m_rules(service->rules())
    , m_list(new QListWidget)
    , m_editor(new QWidget)
    , m_name(new QLineEdit)
    , m_source(new QLineEdit)
    , m_patterns(new QLineEdit)
    , m_subfolders(new QCheckBox(tr("Include subfolders")))
    , m_age(new QSpinBox)
    , m_minSizeMb(new QSpinBox)
    , m_action(new QComboBox)
    , m_target(new QLineEdit)
    , m_targetBrowse(new QPushButton(QStringLiteral("…")))
    , m_ruleProblem(new QLabel)
    , m_previewTable(new QTreeWidget)
    , m_previewStatus(new QLabel)
    , m_runButton(new QPushButton(tr("Run Now")))
    , m_autoRun(new QCheckBox(tr("Run enabled rules automatically every")))
    , m_interval(new QSpinBox)
{
    setWindowTitle(tr("Auto-Organiser"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(1000, 680);

    // ---- rule list
    auto *addButton = new QToolButton;
    addButton->setText(tr("Add Rule"));
    addButton->setPopupMode(QToolButton::MenuButtonPopup);
    auto *templates = new QMenu(addButton);
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    templates->addAction(tr("Move PDFs from Downloads to Documents/PDFs after 3 days"), this, [=] {
        Rule r;
        r.name = tr("Old PDFs to Documents");
        r.sourceDir = downloads;
        r.patterns = {QStringLiteral("*.pdf")};
        r.olderThanDays = 3;
        r.targetDir = QDir(documents).filePath(QStringLiteral("PDFs"));
        addRule(r);
    });
    templates->addAction(tr("Sort Downloads into folders by type"), this, [=] {
        Rule r;
        r.name = tr("Sort Downloads by type");
        r.sourceDir = downloads;
        r.targetDir = QStringLiteral("{type}");
        addRule(r);
    });
    templates->addAction(tr("Move old installers in Downloads to Trash after 30 days"), this, [=] {
        Rule r;
        r.name = tr("Clean up old installers");
        r.sourceDir = downloads;
        r.patterns = {QStringLiteral("*.exe"), QStringLiteral("*.msi"), QStringLiteral("*.dmg"),
                      QStringLiteral("*.deb"), QStringLiteral("*.AppImage")};
        r.olderThanDays = 30;
        r.action = Action::Trash;
        addRule(r);
    });
    templates->addAction(tr("Archive screenshots by year/month"), this, [=] {
        Rule r;
        r.name = tr("Screenshots by month");
        r.sourceDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        r.patterns = {QStringLiteral("Screenshot*")};
        r.olderThanDays = 7;
        r.targetDir = QStringLiteral("Screenshots/{year}/{month}");
        addRule(r);
    });
    addButton->setMenu(templates);
    connect(addButton, &QToolButton::clicked, this, [this] {
        Rule r;
        r.name = tr("New rule");
        r.sourceDir = m_currentFolder;
        addRule(r);
    });
    auto *removeButton = new QPushButton(tr("Remove"));
    connect(removeButton, &QPushButton::clicked, this, &OrganizerDialog::removeRule);

    auto *listButtons = new QHBoxLayout;
    listButtons->addWidget(addButton);
    listButtons->addWidget(removeButton);
    listButtons->addStretch(1);
    auto *listBox = new QWidget;
    auto *listLayout = new QVBoxLayout(listBox);
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->addWidget(new QLabel(tr("<b>Rules</b> (tick to enable; checked in order, first match wins)")));
    listLayout->addWidget(m_list, 1);
    listLayout->addLayout(listButtons);

    // ---- editor
    auto *sourceBrowse = new QPushButton(QStringLiteral("…"));
    connect(sourceBrowse, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Source folder"), m_source->text());
        if (!d.isEmpty())
            m_source->setText(QDir::toNativeSeparators(d));
    });
    connect(m_targetBrowse, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(this, tr("Target folder"), m_target->text());
        if (!d.isEmpty())
            m_target->setText(QDir::toNativeSeparators(d));
    });
    auto *sourceRow = new QHBoxLayout;
    sourceRow->addWidget(m_source, 1);
    sourceRow->addWidget(sourceBrowse);
    auto *targetRow = new QHBoxLayout;
    targetRow->addWidget(m_target, 1);
    targetRow->addWidget(m_targetBrowse);

    m_patterns->setPlaceholderText(tr("*.pdf; *.docx   (* = everything)"));
    m_age->setRange(0, 3650);
    m_age->setSuffix(tr(" days"));
    m_age->setSpecialValueText(tr("any age"));
    m_minSizeMb->setRange(0, 1000000);
    m_minSizeMb->setSuffix(tr(" MB"));
    m_minSizeMb->setSpecialValueText(tr("any size"));
    m_action->addItems({tr("Move to"), tr("Copy to"), tr("Move to Trash")});
    m_target->setToolTip(tr("Absolute, or relative to the source folder. Tokens: {type} {ext} {year} {month}"));
    m_target->setPlaceholderText(tr("e.g. C:/Users/me/Documents/PDFs  or  {type}  or  Archive/{year}"));
    m_ruleProblem->setStyleSheet(QStringLiteral("color: #c62828"));
    m_ruleProblem->setWordWrap(true);

    auto *form = new QFormLayout(m_editor);
    form->addRow(tr("Name:"), m_name);
    form->addRow(tr("Look in:"), sourceRow);
    form->addRow(QString(), m_subfolders);
    form->addRow(tr("Files matching:"), m_patterns);
    form->addRow(tr("Older than:"), m_age);
    form->addRow(tr("At least:"), m_minSizeMb);
    form->addRow(tr("Action:"), m_action);
    form->addRow(tr("Target folder:"), targetRow);
    form->addRow(QString(), m_ruleProblem);

    for (QLineEdit *e : {m_name, m_source, m_patterns, m_target})
        connect(e, &QLineEdit::textChanged, this, &OrganizerDialog::editorChanged);
    connect(m_subfolders, &QCheckBox::toggled, this, &OrganizerDialog::editorChanged);
    connect(m_age, &QSpinBox::valueChanged, this, &OrganizerDialog::editorChanged);
    connect(m_minSizeMb, &QSpinBox::valueChanged, this, &OrganizerDialog::editorChanged);
    connect(m_action, &QComboBox::currentIndexChanged, this, &OrganizerDialog::editorChanged);

    auto *top = new QSplitter;
    top->addWidget(listBox);
    top->addWidget(m_editor);
    top->setSizes({380, 620});

    // ---- preview
    m_previewTable->setColumnCount(4);
    m_previewTable->setHeaderLabels({tr("File"), tr("Action"), tr("Destination"), tr("Rule")});
    m_previewTable->setRootIsDecorated(false);
    m_previewTable->setUniformRowHeights(true);
    m_previewTable->header()->resizeSection(0, 300);
    m_previewTable->header()->resizeSection(1, 110);
    m_previewTable->header()->resizeSection(2, 330);
    auto *previewButton = new QPushButton(tr("Preview (Dry Run)"));
    connect(previewButton, &QPushButton::clicked, this, &OrganizerDialog::preview);
    connect(m_runButton, &QPushButton::clicked, this, &OrganizerDialog::runNow);

    const Settings settings = m_service->settings();
    m_autoRun->setChecked(settings.autoRun);
    m_interval->setRange(1, 24 * 60);
    m_interval->setValue(settings.intervalMinutes);
    m_interval->setSuffix(tr(" min"));
    auto saveSchedule = [this] {
        Settings s;
        s.autoRun = m_autoRun->isChecked();
        s.intervalMinutes = m_interval->value();
        m_service->setSettings(s);
    };
    connect(m_autoRun, &QCheckBox::toggled, this, saveSchedule);
    connect(m_interval, &QSpinBox::valueChanged, this, saveSchedule);

    auto *actions = new QHBoxLayout;
    actions->addWidget(previewButton);
    actions->addWidget(m_runButton);
    actions->addWidget(m_previewStatus, 1);
    actions->addWidget(m_autoRun);
    actions->addWidget(m_interval);

    auto *previewBox = new QGroupBox(tr("What the enabled rules would do now"));
    auto *previewLayout = new QVBoxLayout(previewBox);
    previewLayout->addWidget(m_previewTable, 1);
    previewLayout->addLayout(actions);

    auto *split = new QSplitter(Qt::Vertical);
    split->addWidget(top);
    split->addWidget(previewBox);
    split->setSizes({330, 350});
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(split);

    connect(m_list, &QListWidget::currentRowChanged, this, &OrganizerDialog::loadEditor);
    connect(m_list, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        if (m_loading)
            return;
        const int row = m_list->row(item);
        if (row >= 0 && row < m_rules.size()) {
            m_rules[row].enabled = item->checkState() == Qt::Checked;
            store();
        }
    });

    rebuildList();
    m_list->setCurrentRow(m_rules.isEmpty() ? -1 : 0);
    loadEditor(m_list->currentRow());
    if (m_rules.isEmpty())
        m_previewStatus->setText(tr("No rules yet. Use Add Rule ▾ for ready-made examples."));
    else
        preview();
}

void OrganizerDialog::rebuildList()
{
    m_loading = true;
    const int row = m_list->currentRow();
    m_list->clear();
    for (const Rule &r : std::as_const(m_rules)) {
        auto *item = new QListWidgetItem(r.name.isEmpty() ? r.summary() : r.name, m_list);
        item->setToolTip(r.summary());
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(r.enabled ? Qt::Checked : Qt::Unchecked);
        if (!r.validate().isEmpty())
            item->setForeground(QColor(0xc6, 0x28, 0x28));
    }
    m_list->setCurrentRow(qMin(row, int(m_rules.size()) - 1));
    m_loading = false;
}

void OrganizerDialog::loadEditor(int row)
{
    m_editor->setEnabled(row >= 0 && row < m_rules.size());
    if (!m_editor->isEnabled())
        return;
    m_loading = true;
    const Rule &r = m_rules.at(row);
    m_name->setText(r.name);
    m_source->setText(QDir::toNativeSeparators(r.sourceDir));
    m_patterns->setText(r.patterns.join(QStringLiteral("; ")));
    m_subfolders->setChecked(r.includeSubfolders);
    m_age->setValue(r.olderThanDays);
    m_minSizeMb->setValue(int(r.minSize / (1024 * 1024)));
    m_action->setCurrentIndex(int(r.action));
    m_target->setText(QDir::toNativeSeparators(r.targetDir));
    m_target->setEnabled(r.action != Action::Trash);
    m_targetBrowse->setEnabled(r.action != Action::Trash);
    m_ruleProblem->setText(r.validate());
    m_loading = false;
}

void OrganizerDialog::editorChanged()
{
    if (m_loading)
        return;
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_rules.size())
        return;
    Rule &r = m_rules[row];
    r.name = m_name->text().trimmed();
    r.sourceDir = QDir::fromNativeSeparators(m_source->text().trimmed());
    r.patterns = splitPatterns(m_patterns->text());
    r.includeSubfolders = m_subfolders->isChecked();
    r.olderThanDays = m_age->value();
    r.minSize = qint64(m_minSizeMb->value()) * 1024 * 1024;
    r.action = static_cast<Action>(m_action->currentIndex());
    r.targetDir = QDir::fromNativeSeparators(m_target->text().trimmed());
    m_target->setEnabled(r.action != Action::Trash);
    m_targetBrowse->setEnabled(r.action != Action::Trash);
    m_ruleProblem->setText(r.validate());

    QListWidgetItem *item = m_list->item(row);
    m_loading = true;
    item->setText(r.name.isEmpty() ? r.summary() : r.name);
    item->setToolTip(r.summary());
    item->setForeground(r.validate().isEmpty() ? m_list->palette().color(QPalette::Text) : QColor(0xc6, 0x28, 0x28));
    m_loading = false;
    store();
}

void OrganizerDialog::addRule(const Rule &rule)
{
    Rule r = rule;
    if (r.id.isEmpty())
        r.id = Rule::newId();
    m_rules.append(r);
    store();
    rebuildList();
    m_list->setCurrentRow(int(m_rules.size()) - 1);
    m_name->setFocus();
    m_name->selectAll();
}

void OrganizerDialog::removeRule()
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_rules.size())
        return;
    m_rules.removeAt(row);
    store();
    rebuildList();
    loadEditor(m_list->currentRow());
}

void OrganizerDialog::store()
{
    m_service->setRules(m_rules);
    m_planned.clear(); // the preview no longer matches the rules
    m_previewTable->clear();
    m_previewStatus->setText(tr("Rules changed. Click Preview to see what they would do."));
}

void OrganizerDialog::preview()
{
    m_previewStatus->setText(tr("Checking files…"));
    m_service->planAsync(m_rules, [this](const QList<PlannedAction> &actions) {
        m_planned = actions;
        m_previewTable->clear();
        for (const PlannedAction &a : actions) {
            auto *item = new QTreeWidgetItem(m_previewTable);
            item->setText(0, QDir::toNativeSeparators(a.source));
            item->setText(1, toString(a.action));
            item->setText(2, a.action == Action::Trash ? tr("Trash") : QDir::toNativeSeparators(a.targetDir));
            item->setText(3, a.ruleName);
            item->setToolTip(0, QDir::toNativeSeparators(a.source));
        }
        m_previewStatus->setText(actions.isEmpty() ? tr("Nothing to do: no files match the enabled rules right now.")
                                                   : tr("%n file(s) would be organised. Nothing has changed yet.",
                                                        nullptr, int(actions.size())));
        m_runButton->setEnabled(true);
    });
}

void OrganizerDialog::runNow()
{
    auto run = [this](const QList<PlannedAction> &actions) {
        if (actions.isEmpty()) {
            m_previewStatus->setText(tr("Nothing to do."));
            return;
        }
        const auto answer = QMessageBox::question(
            this, tr("Run rules"),
            tr("Organise %n file(s) now? You can undo it with Ctrl+Z in the main window.", nullptr,
               int(actions.size())));
        if (answer != QMessageBox::Yes)
            return;
        const int n = m_service->apply(actions);
        m_planned.clear();
        m_previewTable->clear();
        m_previewStatus->setText(tr("Queued %n file(s). Progress is in the Operations panel.", nullptr, n));
    };
    if (!m_planned.isEmpty())
        run(m_planned); // exactly what the user just previewed
    else
        m_service->planAsync(m_rules, run);
}
