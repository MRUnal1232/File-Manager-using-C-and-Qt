#include "batchrenamedialog.h"

#include "services/fileopsservice.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTreeWidget>
#include <QVBoxLayout>

using namespace fm::rename;

BatchRenameDialog::BatchRenameDialog(fm::FileOpsService *ops, const QStringList &paths, QWidget *parent)
    : QDialog(parent)
    , m_ops(ops)
    , m_paths(paths)
    , m_find(new QLineEdit)
    , m_replace(new QLineEdit)
    , m_regex(new QCheckBox(tr("Regular expression")))
    , m_caseSensitive(new QCheckBox(tr("Match case")))
    , m_pattern(new QLineEdit(QStringLiteral("{name}")))
    , m_start(new QSpinBox)
    , m_step(new QSpinBox)
    , m_case(new QComboBox)
    , m_keepExt(new QCheckBox(tr("Keep extension")))
    , m_table(new QTreeWidget)
    , m_status(new QLabel)
    , m_buttons(new QDialogButtonBox(QDialogButtonBox::Cancel))
{
    setWindowTitle(tr("Rename %n Items", nullptr, int(paths.size())));
    resize(820, 560);

    m_find->setPlaceholderText(tr("Text to find (leave empty to skip)"));
    m_replace->setPlaceholderText(tr("Replace with (regex: \\1, \\2 … for groups)"));
    m_pattern->setToolTip(tr("Tokens: {name} name after find/replace · {n} counter · {n:3} padded counter · "
                             "{ext} extension · {date} modified date · {parent} folder name"));
    m_start->setRange(0, 1000000);
    m_start->setValue(1);
    m_step->setRange(1, 1000);
    m_step->setValue(1);
    m_case->addItems({tr("Keep case"), tr("lowercase"), tr("UPPERCASE"), tr("Title Case")});
    m_keepExt->setChecked(true);

    auto *findRow = new QHBoxLayout;
    findRow->addWidget(m_find, 1);
    findRow->addWidget(m_regex);
    findRow->addWidget(m_caseSensitive);
    auto *numberRow = new QHBoxLayout;
    numberRow->addWidget(new QLabel(tr("Start at")));
    numberRow->addWidget(m_start);
    numberRow->addWidget(new QLabel(tr("Step")));
    numberRow->addWidget(m_step);
    numberRow->addSpacing(16);
    numberRow->addWidget(m_case);
    numberRow->addWidget(m_keepExt);
    numberRow->addStretch(1);

    auto *presets = new QComboBox;
    presets->addItem(tr("Presets…"));
    presets->addItem(tr("Number: Name 001"), QStringLiteral("{name} {n:3}"));
    presets->addItem(tr("Prefix date: 2026-12-07 Name"), QStringLiteral("{date} {name}"));
    presets->addItem(tr("Folder + number: Holiday_01"), QStringLiteral("{parent}_{n:2}"));
    connect(presets, &QComboBox::activated, this, [this, presets](int i) {
        if (i > 0)
            m_pattern->setText(presets->itemData(i).toString());
        presets->setCurrentIndex(0);
    });
    auto *patternRow = new QHBoxLayout;
    patternRow->addWidget(m_pattern, 1);
    patternRow->addWidget(presets);

    auto *form = new QFormLayout;
    form->addRow(tr("Find:"), findRow);
    form->addRow(tr("Replace:"), m_replace);
    form->addRow(tr("New name:"), patternRow);
    form->addRow(QString(), numberRow);

    m_table->setColumnCount(3);
    m_table->setHeaderLabels({tr("Current name"), tr("New name"), tr("Status")});
    m_table->setRootIsDecorated(false);
    m_table->setUniformRowHeights(true);
    m_table->header()->resizeSection(0, 280);
    m_table->header()->resizeSection(1, 280);

    m_renameButton = m_buttons->addButton(tr("Rename"), QDialogButtonBox::AcceptRole);
    m_renameButton->setDefault(true);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &BatchRenameDialog::apply);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_table, 1);
    layout->addWidget(m_status);
    layout->addWidget(m_buttons);

    for (QLineEdit *e : {m_find, m_replace, m_pattern})
        connect(e, &QLineEdit::textChanged, this, &BatchRenameDialog::updatePreview);
    for (QCheckBox *c : {m_regex, m_caseSensitive, m_keepExt})
        connect(c, &QCheckBox::toggled, this, &BatchRenameDialog::updatePreview);
    for (QSpinBox *s : {m_start, m_step})
        connect(s, &QSpinBox::valueChanged, this, &BatchRenameDialog::updatePreview);
    connect(m_case, &QComboBox::currentIndexChanged, this, &BatchRenameDialog::updatePreview);

    updatePreview();
    m_find->setFocus();
}

Options BatchRenameDialog::options() const
{
    Options o;
    o.find = m_find->text();
    o.replace = m_replace->text();
    o.regex = m_regex->isChecked();
    o.caseSensitive = m_caseSensitive->isChecked();
    o.pattern = m_pattern->text();
    o.start = m_start->value();
    o.step = m_step->value();
    o.caseChange = static_cast<CaseChange>(m_case->currentIndex());
    o.keepExtension = m_keepExt->isChecked();
    return o;
}

void BatchRenameDialog::updatePreview()
{
    m_preview = computeRenames(m_paths, options());
    m_table->clear();
    int changed = 0, errors = 0;
    const QColor errorColor = palette().color(QPalette::Base).lightness() < 128 ? QColor(0xff, 0x80, 0x80)
                                                                                 : QColor(0xc0, 0x00, 0x00);
    for (const Preview &p : std::as_const(m_preview)) {
        auto *item = new QTreeWidgetItem(m_table);
        item->setText(0, p.oldName);
        item->setText(1, p.newName);
        if (!p.error.isEmpty()) {
            item->setText(2, p.error);
            for (int c = 0; c < 3; ++c)
                item->setForeground(c, errorColor);
            ++errors;
        } else if (p.changed()) {
            item->setText(2, tr("OK"));
            QFont f = item->font(1);
            f.setBold(true);
            item->setFont(1, f);
            ++changed;
        } else {
            item->setText(2, tr("Unchanged"));
        }
    }
    if (m_renameButton)
        m_renameButton->setEnabled(errors == 0 && changed > 0);
    m_status->setText(errors ? tr("%n name(s) need fixing before renaming.", nullptr, errors)
                             : tr("%n of %1 item(s) will be renamed. Undo with Ctrl+Z.", nullptr, changed)
                                   .arg(m_preview.size()));
}

void BatchRenameDialog::apply()
{
    if (hasErrors(m_preview))
        return;
    QList<QPair<QString, QString>> renames;
    for (const Preview &p : std::as_const(m_preview))
        if (p.changed())
            renames.append({p.path, p.newName});
    QString error;
    if (!m_ops->renameBatch(renames, &error)) {
        QMessageBox::warning(this, tr("Rename failed"), tr("Nothing was renamed: %1").arg(error));
        return;
    }
    accept();
}
