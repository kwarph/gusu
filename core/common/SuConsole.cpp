// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuConsole.h"

#include "SuEditorSettings.h"
#include "SuFindBar.h"
#include "SuFindController.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuIcons.h"
#include "SuToolBar.h"
#include "SuPlainTextViewer.h"

#include <QAction>
#include <QIcon>
#include <QMenu>
#include <QTextCursor>
#include <QToolBar>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>

#include <QcwTopicService.h>

QT_BEGIN_NAMESPACE

struct SuConsolePrivate
{
    ~SuConsolePrivate()
    {
        // The viewer's edit borrows the document and must go before it; the controller talks
        // to both. Delete them in the old order instead of leaning on the console's child
        // deletion order, which only happens to match it today.
        delete findController;
        findController = nullptr;
        delete viewer;
        viewer = nullptr;
        delete document;
        document = nullptr;
    }

    QTextDocument* document { nullptr };
    SuPlainTextViewer* viewer { nullptr };
    SuFindBar* findBar { nullptr };
    SuFindController* findController { nullptr };
    QToolBar* toolBar { nullptr };
    QAction* findAction { nullptr };
    QAction* findNextAction { nullptr };
    QAction* findPreviousAction { nullptr };
    QAction* stopAction { nullptr };
    QAction* clearAction { nullptr };
    QAction* wordWrapAction { nullptr };
    bool withToolBar { true };
};

// -----------------------------------------------------------------------------

SuConsole::SuConsole(QWidget* parent) :
    QcwView { parent }, impl { new SuConsolePrivate }
{
    // Widgets belong to setupUi(): it also runs the virtual retranslateUi(), which must not
    // be called while the object is still under construction.
}

SuConsole::~SuConsole()
{
    delete impl;
    impl = nullptr;
}

void SuConsole::setupUi(bool withToolBar)
{
    impl->withToolBar = withToolBar;

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    impl->findBar = new SuFindBar { this };
    impl->findBar->hide();
    layout->addWidget(impl->findBar);

    impl->viewer = new SuPlainTextViewer { this };
    impl->viewer->setReadOnly(true);
    layout->addWidget(impl->viewer, 1);

    impl->findController = new SuFindController { impl->viewer, impl->findBar, this };

    // The viewer borrows the document and must go before it; the destructor deletes them in
    // that order even though both are children of this view.
    impl->document = new QTextDocument { this };
    impl->viewer->setDocument(impl->document);

    // The console is an output surface, not an editor: it follows the editor font, tab width and
    // word-wrap choice (not line numbers or the overview ruler) so output aligns with code, and
    // it follows later changes through the same app-level topic the editors listen to.
    applyViewerSettings();
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString(SuEditorSettings::ChangedTopic), this, [this](const QVariantMap&)
        {
            applyViewerSettings();
        });
    }

    createActions();

    postSetupUi();

    retranslateUi();
}

void SuConsole::applyViewerSettings()
{
    if (!impl->viewer)
    {
        return;
    }
    const SuEditorSettings settings = SuEditorSettings::load();
    settings.applyTo(impl->viewer);
    impl->viewer->setWordWrap(settings.wordWrap);
}

void SuConsole::append(const QString& text)
{
    if (text.isEmpty() || !impl->document)
    {
        return;
    }

    const bool follow = impl->viewer && impl->viewer->isScrolledToBottom();

    QTextCursor cursor { impl->document };
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(text);

    if (follow && impl->viewer)
    {
        // The last line's geometry is only final after the edit's layout pass.
        QTimer::singleShot(0, impl->viewer, [viewer = impl->viewer]()
        {
            viewer->scrollToBottom();
        });
    }
}

void SuConsole::clear()
{
    if (!impl->document)
    {
        return;
    }

    impl->document->clear();
    if (impl->viewer)
    {
        impl->viewer->scrollToBottom();
    }
}

QString SuConsole::text() const
{
    return impl->document ? impl->document->toPlainText() : QString {};
}

SuPlainTextViewer* SuConsole::viewer() const
{
    return impl->viewer;
}

SuFindBar* SuConsole::findBar() const
{
    return impl->findBar;
}

SuFindController* SuConsole::findController() const
{
    return impl->findController;
}

void SuConsole::showFind()
{
    if (impl->findController)
    {
        impl->findController->showFind();
    }
}

QToolBar* SuConsole::topRightToolBar() const
{
    return impl->toolBar;
}

void SuConsole::setStopEnabled(bool enabled)
{
    if (impl->stopAction)
    {
        impl->stopAction->setEnabled(enabled);
    }
}

bool SuConsole::isStopEnabled() const
{
    return impl->stopAction && impl->stopAction->isEnabled();
}

void SuConsole::retranslateUi()
{
    QcwView::retranslateUi();

    if (impl->stopAction)
    {
        impl->stopAction->setText(tr("Stop"));
        impl->stopAction->setToolTip(tr("Stop the running process"));
        impl->stopAction->setStatusTip(tr("Terminate the process currently writing to this console"));
    }
    if (impl->clearAction)
    {
        impl->clearAction->setText(tr("Clear"));
        impl->clearAction->setToolTip(tr("Clear the console"));
        impl->clearAction->setStatusTip(tr("Remove all text from this console; a running process keeps running"));
    }
    if (impl->wordWrapAction)
    {
        impl->wordWrapAction->setText(tr("Word Wrap"));
        impl->wordWrapAction->setToolTip(tr("Wrap long lines at the viewport width"));
        impl->wordWrapAction->setStatusTip(tr("Wrap console output in the current view"));
    }
    if (impl->findAction)
    {
        impl->findAction->setText(tr("&Find..."));
    }
    if (impl->findNextAction)
    {
        impl->findNextAction->setText(tr("Find &Next"));
    }
    if (impl->findPreviousAction)
    {
        impl->findPreviousAction->setText(tr("Find &Previous"));
    }
    if (impl->toolBar)
    {
        impl->toolBar->setAccessibleName(tr("Console toolbar"));
    }
}

void SuConsole::postSetupUi()
{
}

void SuConsole::createActions()
{
    if (impl->withToolBar)
    {
        impl->toolBar = new SuToolBar { this };
        impl->toolBar->setObjectName(QStringLiteral("consoleToolBar"));
        impl->toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
        impl->toolBar->setMovable(false);
        impl->toolBar->setFloatable(false);
        impl->toolBar->setAccessibleName(tr("Console toolbar"));

        impl->stopAction = new QAction { tr("Stop"), this };
        impl->stopAction->setObjectName(QStringLiteral("consoleStop"));
        impl->stopAction->setIcon(SuIcons::icon(SuIconNames::Stop));
        impl->stopAction->setEnabled(false);
        connect(impl->stopAction, &QAction::triggered, this, [this]()
        {
            emit stopRequested();
        });
        impl->toolBar->addAction(impl->stopAction);

        impl->clearAction = new QAction { tr("Clear"), this };
        impl->clearAction->setObjectName(QStringLiteral("consoleClear"));
        impl->clearAction->setIcon(SuIcons::icon(SuIconNames::Clear));
        connect(impl->clearAction, &QAction::triggered, this, &SuConsole::clear);
        impl->toolBar->addAction(impl->clearAction);

        impl->toolBar->addSeparator();
        impl->wordWrapAction = SuEditorSettings::createWordWrapAction(this);
        impl->wordWrapAction->setObjectName(QStringLiteral("consoleWordWrap"));
        impl->toolBar->addAction(impl->wordWrapAction);
    }

    impl->findAction = new QAction { tr("&Find..."), this };
    impl->findAction->setObjectName(QStringLiteral("consoleFind"));
    impl->findAction->setShortcut(QKeySequence::Find);
    impl->findAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(impl->findAction, &QAction::triggered, this, &SuConsole::showFind);
    addAction(impl->findAction);
    contextMenu()->addAction(impl->findAction);
    if (impl->withToolBar)
    {
        contextMenu()->addSeparator();
        contextMenu()->addAction(impl->stopAction);
        contextMenu()->addAction(impl->clearAction);
    }

    impl->findNextAction = new QAction { tr("Find &Next"), this };
    impl->findNextAction->setObjectName(QStringLiteral("consoleFindNext"));
    impl->findNextAction->setShortcut(QKeySequence::FindNext);
    impl->findNextAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(impl->findNextAction, &QAction::triggered, impl->findController, &SuFindController::findNext);
    addAction(impl->findNextAction);

    impl->findPreviousAction = new QAction { tr("Find &Previous"), this };
    impl->findPreviousAction->setObjectName(QStringLiteral("consoleFindPrevious"));
    impl->findPreviousAction->setShortcut(QKeySequence::FindPrevious);
    impl->findPreviousAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(impl->findPreviousAction, &QAction::triggered, impl->findController, &SuFindController::findPrevious);
    addAction(impl->findPreviousAction);

    // The text surface owns the standard right-click menu; the console injects its own
    // actions into it so right-clicking the output offers Find/Stop/Clear as well as the
    // clipboard entries.
    connect(impl->viewer, &SuTextViewer::contextMenuAboutToShow, this, [this](QMenu* menu)
    {
        if (!menu)
        {
            return;
        }
        menu->addSeparator();
        if (impl->findAction)
        {
            menu->addAction(impl->findAction);
        }
        if (impl->withToolBar && impl->stopAction && impl->clearAction)
        {
            menu->addAction(impl->stopAction);
            menu->addAction(impl->clearAction);
        }
    });
}

QT_END_NAMESPACE
