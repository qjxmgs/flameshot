// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "filenameeditor.h"
#include "config/strftimechooserwidget.h"
#include "utils/confighandler.h"
#include "utils/filenamehandler.h"

#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QVBoxLayout>

FileNameEditor::FileNameEditor(QWidget* parent)
  : QWidget(parent)
{
    initWidgets();
    initLayout();
}

void FileNameEditor::initLayout()
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("settingsScroll"));
    scroll->viewport()->setObjectName(QStringLiteral("settingsViewport"));
    scroll->setWidgetResizable(true);
    auto* content = new QWidget(scroll);
    content->setObjectName(QStringLiteral("settingsScrollContent"));
    scroll->setWidget(content);
    layout->addWidget(scroll, 1);

    auto* body = new QVBoxLayout(content);
    body->setContentsMargins(0, 0, 5, 0);
    body->setSpacing(12);
    auto* card = new QFrame(content);
    card->setObjectName(QStringLiteral("settingsFormat"));
    auto* form = new QFormLayout(card);
    form->setContentsMargins(14, 13, 14, 13);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setVerticalSpacing(8);
    form->addRow(tr("Filename format"), m_nameEditor);
    form->addRow(tr("Preview:"), m_outputLabel);
    body->addWidget(card);
    body->addWidget(m_helperButtons);
    body->addStretch();

    auto* actions = new QHBoxLayout();
    actions->addWidget(m_defaultButton, 1);
    actions->addWidget(m_resetButton, 1);
    actions->addWidget(m_saveButton, 1);
    layout->addLayout(actions);
}

void FileNameEditor::initWidgets()
{
    m_nameHandler = new FileNameHandler(this);

    // editor
    m_nameEditor = new QLineEdit(this);
    m_nameEditor->setMaxLength(FileNameHandler::MAX_CHARACTERS);

    // preview
    m_outputLabel = new QLineEdit(this);
    m_outputLabel->setReadOnly(true);

    connect(m_nameEditor,
            &QLineEdit::textChanged,
            this,
            &FileNameEditor::showParsedPattern);
    updateComponents();

    // helper buttons
    m_helperButtons = new StrftimeChooserWidget(this);
    connect(m_helperButtons,
            &StrftimeChooserWidget::variableEmitted,
            this,
            &FileNameEditor::addToNameEditor);

    // save
    m_saveButton = new QPushButton(tr("Save"), this);
    m_saveButton->setObjectName(QStringLiteral("settingsPrimary"));
    connect(
      m_saveButton, &QPushButton::clicked, this, &FileNameEditor::savePattern);
    m_saveButton->setToolTip(tr("Saves the pattern"));
    auto* saveShortcut = new QShortcut(QKeySequence::Save, this);
    saveShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(
      saveShortcut, &QShortcut::activated, m_saveButton, &QPushButton::click);
    // restore previous saved values
    m_resetButton = new QPushButton(tr("Restore saved format"), this);
    connect(
      m_resetButton, &QPushButton::clicked, this, &FileNameEditor::resetName);
    m_resetButton->setToolTip(tr("Restores the saved pattern"));
    m_defaultButton = new QPushButton(tr("Default format"), this);
    connect(m_defaultButton, &QPushButton::clicked, this, [this]() {
        m_nameEditor->setText(ConfigHandler().filenamePatternDefault());
        m_nameEditor->selectAll();
        m_nameEditor->setFocus();
    });
}

void FileNameEditor::savePattern()
{
    QString pattern = m_nameEditor->text();
    ConfigHandler().setFilenamePattern(pattern);
    m_savedPattern = ConfigHandler().filenamePattern();
}

void FileNameEditor::showParsedPattern(const QString& p)
{
    QString output = m_nameHandler->parseFilename(p);
    m_outputLabel->setText(output);
}

void FileNameEditor::resetName()
{
    m_nameEditor->setText(ConfigHandler().filenamePattern());
}

void FileNameEditor::addToNameEditor(const QString& s)
{
    m_nameEditor->setText(m_nameEditor->text() + s);
    m_nameEditor->setFocus();
}

void FileNameEditor::updateComponents()
{
    const auto pattern = ConfigHandler().filenamePattern();
    if (m_savedPattern != pattern || m_outputLabel->text().isEmpty()) {
        m_savedPattern = pattern;
        m_nameEditor->setText(pattern);
        showParsedPattern(pattern);
    }
}
