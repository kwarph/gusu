// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuFindBar.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QSizePolicy>
#include <QSpacerItem>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{

const QSize IconSize { 16, 16 };
const QSize ButtonSize { 22, 22 };

} // namespace

class SuFindBarPrivate
{
public:
    void setReplaceMode(bool replace);
    void updateShowReplaceButton();

public:
    QLineEdit* findEdit { nullptr };
    QLineEdit* replaceEdit { nullptr };
    QToolButton* showReplaceButton { nullptr };
    QToolButton* caseButton { nullptr };
    QToolButton* wordsButton { nullptr };
    QToolButton* regexButton { nullptr };
    QToolButton* previousButton { nullptr };
    QToolButton* nextButton { nullptr };
    QToolButton* preserveCaseButton { nullptr };
    QToolButton* replaceButton { nullptr };
    QToolButton* replaceAllButton { nullptr };
    QToolButton* closeButton { nullptr };
    QLabel* statusLabel { nullptr };
    QFrame* findFrame { nullptr };
    QFrame* replaceFrame { nullptr };
    QSplitter* splitter { nullptr };
    bool replaceMode { false };
    bool firstShown { true };
};

// -----------------------------------------------------------------------------

SuFindBar::SuFindBar(QWidget* parent) :
    QWidget { parent }, impl { new SuFindBarPrivate }
{
    auto buttonCreator = [](QWidget* parent, QToolButton*& button, const QString& text, const QString& toolTip,
                            const QLatin1String& iconName, bool checkable)
    {
        button = new QToolButton { parent };
        button->setText(text);
        button->setToolTip(toolTip);
        button->setIcon(SuIcons::icon(iconName));
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setIconSize(IconSize);
        button->setFixedSize(ButtonSize);
        button->setCheckable(checkable);
        button->setAutoRaise(true);
        // A toolbar button must not take focus away from the pattern field when it is clicked:
        // the next keystroke still belongs to the find/replace text. Tab still reaches it.
        button->setFocusPolicy(Qt::TabFocus);
    };

    auto mainLayout = new QVBoxLayout { this };
    mainLayout->setSpacing(0);
    mainLayout->setObjectName("mainLayout");
    mainLayout->setContentsMargins(0, 0, 0, 0);

    impl->splitter = new QSplitter { this };
    impl->splitter->setObjectName("splitter");
    impl->splitter->setOrientation(Qt::Orientation::Horizontal);
    impl->splitter->setHandleWidth(0);
    impl->splitter->setChildrenCollapsible(false);
    auto fieldsPane = new QWidget { impl->splitter };
    fieldsPane->setObjectName("fieldsPane");
    auto fieldsLayout = new QFormLayout { fieldsPane };
    fieldsLayout->setObjectName("fieldsLayout");

    fieldsLayout->setLabelAlignment(Qt::AlignmentFlag::AlignCenter);
    fieldsLayout->setFormAlignment(Qt::AlignmentFlag::AlignLeft | Qt::AlignmentFlag::AlignVCenter);
    fieldsLayout->setContentsMargins(6, 6, 6, 6);

    buttonCreator(fieldsPane, impl->showReplaceButton, tr("Show Replace"), tr("Show replace"),
                  SuIconNames::ChevronRight, false);
    impl->showReplaceButton->setObjectName("showReplaceButton");
    fieldsLayout->setWidget(0, QFormLayout::ItemRole::LabelRole, impl->showReplaceButton);

    impl->findEdit = new QLineEdit { fieldsPane };
    impl->findEdit->setObjectName("findEdit");
    impl->findEdit->setAccessibleName(tr("Find"));
    impl->findEdit->setPlaceholderText(tr("Text to find"));
    impl->findEdit->setClearButtonEnabled(true);
    impl->findEdit->setMinimumWidth(150);
    fieldsLayout->setWidget(0, QFormLayout::ItemRole::FieldRole, impl->findEdit);

    impl->replaceEdit = new QLineEdit { fieldsPane };
    impl->replaceEdit->setObjectName("replaceEdit");
    impl->replaceEdit->setAccessibleName(tr("Replace with"));
    impl->replaceEdit->setPlaceholderText(tr("Replacement text"));
    impl->replaceEdit->setClearButtonEnabled(true);

    fieldsLayout->setWidget(1, QFormLayout::ItemRole::FieldRole, impl->replaceEdit);

    impl->splitter->addWidget(fieldsPane);

    auto actionsPane = new QWidget { impl->splitter };
    actionsPane->setObjectName("actionsPane");
    auto actionsLayout = new QVBoxLayout { actionsPane };
    actionsLayout->setObjectName("actionsLayout");
    actionsLayout->setContentsMargins(6, 6, 6, 6);

    impl->findFrame = new QFrame { actionsPane };
    impl->findFrame->setObjectName("findFrame");
    impl->findFrame->setFrameShape(QFrame::Shape::NoFrame);
    auto findLayout = new QHBoxLayout { impl->findFrame };
    findLayout->setSpacing(6);
    findLayout->setObjectName("findLayout");
    findLayout->setContentsMargins(0, 0, 0, 0);

    buttonCreator(impl->findFrame, impl->caseButton, tr("Match Case"), tr("Match case"), SuIconNames::CaseSensitive,
                  true);
    impl->caseButton->setObjectName("caseButton");

    findLayout->addWidget(impl->caseButton);

    buttonCreator(impl->findFrame, impl->wordsButton, tr("Whole Words"), tr("Whole words"), SuIconNames::WholeWord,
                  true);
    impl->wordsButton->setObjectName("wordsButton");

    findLayout->addWidget(impl->wordsButton);

    buttonCreator(impl->findFrame, impl->regexButton, tr("Regex"), tr("Use regular expression"), SuIconNames::Regex,
                  true);
    impl->regexButton->setObjectName("regexButton");

    findLayout->addWidget(impl->regexButton);

    auto spacer1 = new QSpacerItem(12, 20, QSizePolicy::Policy::Fixed, QSizePolicy::Policy::Minimum);

    findLayout->addItem(spacer1);

    buttonCreator(impl->findFrame, impl->previousButton, tr("Previous"), tr("Previous"), SuIconNames::ArrowUp, false);
    impl->previousButton->setObjectName("previousButton");

    findLayout->addWidget(impl->previousButton);

    buttonCreator(impl->findFrame, impl->nextButton, tr("Next"), tr("Next"), SuIconNames::ArrowDown, false);
    impl->nextButton->setObjectName("nextButton");

    findLayout->addWidget(impl->nextButton);

    auto spacer2 = new QSpacerItem(12, 20, QSizePolicy::Policy::Fixed, QSizePolicy::Policy::Minimum);

    findLayout->addItem(spacer2);

    impl->statusLabel = new QLabel { impl->findFrame };
    impl->statusLabel->setObjectName("statusLabel");
    impl->statusLabel->setMinimumWidth(90);
    impl->statusLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    findLayout->addWidget(impl->statusLabel);

    buttonCreator(impl->findFrame, impl->closeButton, tr("Close"), tr("Close"), SuIconNames::CloseSmall, false);
    impl->closeButton->setObjectName("closeButton");

    findLayout->addWidget(impl->closeButton);

    actionsLayout->addWidget(impl->findFrame);

    impl->replaceFrame = new QFrame { actionsPane };
    impl->replaceFrame->setObjectName("replaceFrame");
    impl->replaceFrame->setFrameShape(QFrame::Shape::NoFrame);
    auto replaceLayout = new QHBoxLayout { impl->replaceFrame };
    replaceLayout->setObjectName("replaceLayout");
    replaceLayout->setContentsMargins(0, 0, 0, 0);

    buttonCreator(impl->replaceFrame, impl->preserveCaseButton, tr("Preserve Case"), tr("Preserve case"),
                  SuIconNames::PreserveCase, true);
    impl->preserveCaseButton->setObjectName("preserveCaseButton");

    replaceLayout->addWidget(impl->preserveCaseButton);

    auto spacer3 = new QSpacerItem(12, 20, QSizePolicy::Policy::Fixed, QSizePolicy::Policy::Minimum);

    replaceLayout->addItem(spacer3);

    impl->replaceButton = new QToolButton { impl->replaceFrame };
    impl->replaceButton->setObjectName("replaceButton");
    impl->replaceButton->setText(tr("Replace"));
    impl->replaceButton->setToolTip(tr("Replace the selected match"));
    impl->replaceButton->setAutoRaise(true);
    impl->replaceButton->setFocusPolicy(Qt::TabFocus);

    replaceLayout->addWidget(impl->replaceButton);

    impl->replaceAllButton = new QToolButton { impl->replaceFrame };
    impl->replaceAllButton->setObjectName("replaceAllButton");
    impl->replaceAllButton->setText(tr("Replace All"));
    impl->replaceAllButton->setToolTip(tr("Replace all matches"));
    impl->replaceAllButton->setAutoRaise(true);
    impl->replaceAllButton->setFocusPolicy(Qt::TabFocus);

    replaceLayout->addWidget(impl->replaceAllButton);

    replaceLayout->addStretch(1);

    actionsLayout->addWidget(impl->replaceFrame);

    impl->splitter->addWidget(actionsPane);
    impl->splitter->setStretchFactor(0, 0);
    impl->splitter->setStretchFactor(1, 1);

    mainLayout->addWidget(impl->splitter);

    auto line = new QFrame { this };
    line->setObjectName("line");
    line->setFrameShape(QFrame::Shape::HLine);
    line->setFrameShadow(QFrame::Shadow::Sunken);

    mainLayout->addWidget(line);

    connect(impl->showReplaceButton, &QToolButton::clicked, this, [this](bool)
    {
        impl->setReplaceMode(!impl->replaceMode);
    });

    connect(impl->closeButton, &QToolButton::clicked, this, &SuFindBar::closeRequested);
    connect(impl->nextButton, &QToolButton::clicked, this, &SuFindBar::findNextRequested);
    connect(impl->previousButton, &QToolButton::clicked, this, &SuFindBar::findPreviousRequested);
    connect(impl->replaceButton, &QToolButton::clicked, this, &SuFindBar::replaceCurrentRequested);
    connect(impl->replaceAllButton, &QToolButton::clicked, this, &SuFindBar::replaceAllRequested);
    connect(impl->findEdit, &QLineEdit::textChanged, this, &SuFindBar::patternChanged);
    connect(impl->caseButton, &QToolButton::toggled, this, &SuFindBar::patternChanged);
    connect(impl->wordsButton, &QToolButton::toggled, this, &SuFindBar::patternChanged);
    connect(impl->regexButton, &QToolButton::toggled, this, &SuFindBar::patternChanged);
    connect(this, &SuFindBar::closeRequested, this, &QWidget::hide);

    updateButtonsState(!impl->findEdit->text().isEmpty());

    connect(impl->findEdit, &QLineEdit::textEdited, this, [this](const QString& text)
    {
        updateButtonsState(!text.isEmpty());
    });

    impl->findEdit->installEventFilter(this);
    impl->replaceEdit->installEventFilter(this);

    impl->setReplaceMode(false);
    hide();
}

SuFindBar::~SuFindBar()
{
    delete impl;
}

void SuFindBar::showFind()
{
    if (!isVisible())
    {
        impl->setReplaceMode(false);
        show();
    }

    // If Replace is already displayed, keep it displayed.

    focusFind();
}

void SuFindBar::showReplace()
{
    impl->setReplaceMode(true);
    show();
    focusFind();
}

void SuFindBar::focusFind()
{
    impl->findEdit->setFocus(Qt::ShortcutFocusReason);
    impl->findEdit->selectAll();
}

void SuFindBar::setFindText(const QString& text)
{
    impl->findEdit->setText(text);
}

void SuFindBar::setReplacementText(const QString& text)
{
    impl->replaceEdit->setText(text);
}

QString SuFindBar::findText() const
{
    return impl->findEdit->text();
}

QString SuFindBar::replacementText() const
{
    return impl->replaceEdit->text();
}

bool SuFindBar::caseSensitive() const
{
    return impl->caseButton->isChecked();
}

bool SuFindBar::wholeWords() const
{
    return impl->wordsButton->isChecked();
}

bool SuFindBar::regex() const
{
    return impl->regexButton->isChecked();
}

bool SuFindBar::preserveCase() const
{
    return impl->preserveCaseButton->isChecked();
}

void SuFindBar::setCaseSensitive(bool sensitive)
{
    impl->caseButton->setChecked(sensitive);
}

void SuFindBar::setWholeWords(bool wholeWords)
{
    impl->wordsButton->setChecked(wholeWords);
}

void SuFindBar::setRegex(bool regex)
{
    impl->regexButton->setChecked(regex);
}

void SuFindBar::setPreserveCase(bool preserve)
{
    impl->preserveCaseButton->setChecked(preserve);
}

void SuFindBar::setStatusText(const QString& text)
{
    impl->statusLabel->setText(text);
}

QString SuFindBar::statusText() const
{
    return impl->statusLabel->text();
}

void SuFindBar::setReplaceEnabled(bool enabled)
{
    impl->showReplaceButton->setVisible(enabled);

    if (!enabled)
    {
        impl->setReplaceMode(false);
    }
}

void SuFindBar::updateButtonsState(bool hasMatches)
{
    impl->previousButton->setEnabled(hasMatches);
    impl->nextButton->setEnabled(hasMatches);
    impl->replaceButton->setEnabled(hasMatches);
    impl->replaceAllButton->setEnabled(hasMatches);
}

void SuFindBar::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);

    if (impl->firstShown)
    {
        const int w = impl->splitter->width();
        if (w > 0)
        {
            impl->splitter->setSizes({ w / 3, w - w / 3 });
            impl->firstShown = false;
        }
    }
}

void SuFindBar::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape)
    {
        emit closeRequested();
        event->accept();
        return;
    }

    QWidget::keyPressEvent(event);
}

bool SuFindBar::eventFilter(QObject* watched, QEvent* event)
{
    if ((watched == impl->findEdit || watched == impl->replaceEdit) && event->type() == QEvent::KeyPress)
    {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape)
        {
            emit closeRequested();
            return true;
        }

        if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter)
        {
            if (keyEvent->modifiers().testFlag(Qt::ShiftModifier))
            {
                emit findPreviousRequested();
            }
            else
            {
                emit findNextRequested();
            }
            return true;
        }
    }

    return QWidget::eventFilter(watched, event);
}

void SuFindBar::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);

    if (event->type() == QEvent::LanguageChange)
    {
        retranslateUi();
    }
}

void SuFindBar::retranslateUi()
{
    if (!impl)
    {
        return;
    }

    impl->updateShowReplaceButton();

    if (impl->findEdit)
    {
        impl->findEdit->setAccessibleName(tr("Find"));
        impl->findEdit->setPlaceholderText(tr("Text to find"));
    }
    if (impl->replaceEdit)
    {
        impl->replaceEdit->setAccessibleName(tr("Replace with"));
        impl->replaceEdit->setPlaceholderText(tr("Replacement text"));
    }
    if (impl->caseButton)
    {
        impl->caseButton->setText(tr("Match Case"));
        impl->caseButton->setToolTip(tr("Match case"));
    }
    if (impl->wordsButton)
    {
        impl->wordsButton->setText(tr("Whole Words"));
        impl->wordsButton->setToolTip(tr("Whole words"));
    }
    if (impl->regexButton)
    {
        impl->regexButton->setText(tr("Regex"));
        impl->regexButton->setToolTip(tr("Use regular expression"));
    }
    if (impl->previousButton)
    {
        impl->previousButton->setText(tr("Previous"));
        impl->previousButton->setToolTip(tr("Previous"));
    }
    if (impl->nextButton)
    {
        impl->nextButton->setText(tr("Next"));
        impl->nextButton->setToolTip(tr("Next"));
    }
    if (impl->closeButton)
    {
        impl->closeButton->setText(tr("Close"));
        impl->closeButton->setToolTip(tr("Close"));
    }
    if (impl->preserveCaseButton)
    {
        impl->preserveCaseButton->setText(tr("Preserve Case"));
        impl->preserveCaseButton->setToolTip(tr("Preserve case"));
    }
    if (impl->replaceButton)
    {
        impl->replaceButton->setText(tr("Replace"));
        impl->replaceButton->setToolTip(tr("Replace the selected match"));
    }
    if (impl->replaceAllButton)
    {
        impl->replaceAllButton->setText(tr("Replace All"));
        impl->replaceAllButton->setToolTip(tr("Replace all matches"));
    }
}

// -----------------------------------------------------------------------------

void SuFindBarPrivate::setReplaceMode(bool replace)
{
    replaceMode = replace;
    replaceEdit->setVisible(replace);
    replaceFrame->setVisible(replace);
    updateShowReplaceButton();
}

void SuFindBarPrivate::updateShowReplaceButton()
{
    showReplaceButton->setIcon(replaceMode ? SuIcons::icon(SuIconNames::ChevronDown) :
                                             SuIcons::icon(SuIconNames::ChevronRight));
    showReplaceButton->setText(replaceMode ? SuFindBar::tr("Hide Replace") : SuFindBar::tr("Show Replace"));
    showReplaceButton->setToolTip(replaceMode ? SuFindBar::tr("Hide replace") : SuFindBar::tr("Show replace"));
}

QT_END_NAMESPACE
