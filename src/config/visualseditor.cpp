// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "visualseditor.h"
#include "config/buttonlistview.h"
#include "config/colorpickereditor.h"
#include "config/extendedslider.h"
#include "config/uicoloreditor.h"
#include "utils/confighandler.h"

#include <QCompleter>
#include <QDirIterator>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>

VisualsEditor::VisualsEditor(QWidget* parent)
  : QWidget(parent)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 5, 0);
    m_layout->setSpacing(10);
    initWidgets();
}

void VisualsEditor::updateComponents()
{
    m_buttonList->updateComponents();
    m_colorEditor->updateComponents();
    m_colorpickerEditor->updateComponents();

    ConfigHandler config;
    const QSignalBlocker block(m_opacitySlider);
    m_opacitySlider->setMapedValue(0, config.contrastOpacity(), 255);
    m_opacityValue->setText(QString::number(m_opacitySlider->value()) + "%");

    const auto language = config.value("uiLanguage").toString();
    const int index = m_selectTranslation->findData(language);
    if (m_selectTranslation->currentIndex() != index) {
        m_selectTranslation->setCurrentIndex(index);
    }
}

void VisualsEditor::initOpacitySlider()
{
    m_opacitySlider = new ExtendedSlider(this);
    m_opacitySlider->setOrientation(Qt::Horizontal);
    m_opacitySlider->setRange(0, 100);
    m_opacitySlider->setObjectName(QStringLiteral("settingsOpacity"));

    auto* label = new QLabel(tr("Opacity of area outside selection:"), this);
    label->setBuddy(m_opacitySlider);
    m_opacityValue = new QLabel(this);
    m_opacityValue->setMinimumWidth(
      m_opacityValue->fontMetrics().horizontalAdvance(QStringLiteral("100%")));
    m_opacityValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    auto* row = new QHBoxLayout();
    row->addWidget(label);
    row->addWidget(m_opacitySlider, 1);
    row->addWidget(m_opacityValue);
    m_layout->addLayout(row);

    connect(
      m_opacitySlider, &ExtendedSlider::valueChanged, this, [this](int value) {
          m_opacityValue->setText(QString::number(value) + "%");
          ConfigHandler().setContrastOpacity(
            m_opacitySlider->mappedValue(0, 255));
      });
}

void VisualsEditor::initWidgets()
{
    initTranslations();

    auto* tabs = new QTabWidget(this);
    m_colorEditor = new UIcolorEditor(tabs);
    tabs->addTab(m_colorEditor, tr("UI Color Editor"));
    m_colorpickerEditor = new ColorPickerEditor(tabs);
    tabs->addTab(m_colorpickerEditor, tr("Colorpicker Editor"));
    const auto fitCurrentTab = [tabs](int current) {
        for (int i = 0; i < tabs->count(); ++i) {
            auto* page = tabs->widget(i);
            auto policy = page->sizePolicy();
            policy.setVerticalPolicy(i == current ? QSizePolicy::Preferred
                                                  : QSizePolicy::Ignored);
            page->setSizePolicy(policy);
        }
        tabs->updateGeometry();
    };
    connect(tabs, &QTabWidget::currentChanged, this, fitCurrentTab);
    fitCurrentTab(tabs->currentIndex());
    m_layout->addWidget(tabs);

    initOpacitySlider();

    auto* box = new QGroupBox(tr("Button Selection"), this);
    auto* listLayout = new QVBoxLayout(box);
    listLayout->setContentsMargins(10, 6, 10, 10);
    m_buttonList = new ButtonListView(box);
    auto* selectAll = new QPushButton(tr("Select All"), box);
    connect(selectAll,
            &QPushButton::clicked,
            m_buttonList,
            &ButtonListView::selectAll);
    listLayout->addWidget(selectAll, 0, Qt::AlignRight);
    listLayout->addWidget(m_buttonList);
    m_layout->addWidget(box);
    m_layout->addStretch();
    updateComponents();
}

void VisualsEditor::initTranslations()
{
    auto* localLayout = new QHBoxLayout();
    auto* label = new QLabel(tr("UI language"), this);
    localLayout->addWidget(label);
    m_selectTranslation = new QComboBox(this);
    // The translation list is long enough to overflow the screen as a
    // plain dropdown, so make it editable with a filtering completer -
    // typing narrows the popup instead of showing every item at once.
    m_selectTranslation->setEditable(true);
    m_selectTranslation->setInsertPolicy(QComboBox::NoInsert);
    m_selectTranslation->completer()->setCompletionMode(
      QCompleter::PopupCompletion);
    m_selectTranslation->completer()->setFilterMode(Qt::MatchContains);
    m_selectTranslation->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    m_selectTranslation->setMaxVisibleItems(12);

    QStringList translations;
    QString tmpFilename;
    for (const QString& path : PathInfo::translationsPaths()) {
        QDirIterator it(path,
                        QStringList() << QStringLiteral("*.qm"),
                        QDir::NoDotAndDotDot | QDir::Files);
        while (it.hasNext()) {
            it.next();
            tmpFilename = it.fileName();

            if (tmpFilename.startsWith(
                  QStringLiteral("Internationalization_"))) {
                tmpFilename =
                  tmpFilename.remove(QStringLiteral("Internationalization_"))
                    .remove(QStringLiteral(".qm"));
                if (!translations.contains(tmpFilename)) {
                    translations << tmpFilename;
                }
            }
        }
    }
    translations.sort();
    m_selectTranslation->addItem(tr("System default"), QStringLiteral("auto"));
    for (const QString& language : translations) {
        m_selectTranslation->addItem(language, language);
    }

    QString language = ConfigHandler().value("uiLanguage").toString();
    m_selectTranslation->setCurrentIndex(
      m_selectTranslation->findData(language));

    // activated only fires once the user has actually picked an item
    // (popup click, or Enter on a completed match) - unlike
    // currentTextChanged, which the now-editable/filterable combobox would
    // otherwise emit on every keystroke while typing to search.
    connect(m_selectTranslation,
            &QComboBox::activated,
            this,
            [this](int index) {
                ConfigHandler().setUiLanguage(
                  m_selectTranslation->itemData(index).toString());
                // TODO: Retranslate UI without restart
                QMessageBox::information(
                  this,
                  tr("Configuration"),
                  tr("Flameshot must be restarted to apply these changes!"));
            });

    label->setBuddy(m_selectTranslation);
    localLayout->addWidget(m_selectTranslation, 1);
    m_layout->addLayout(localLayout);
}
