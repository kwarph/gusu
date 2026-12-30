// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonEditor.h"

#include "SuDocument.h"
#include "SuDocumentSyntax.h"
#include "SuEditorActionIds.h"
#include "SuEditorThemeManager.h"
#include "SuHighlighter.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuLspEditorSupport.h"
#include "SuLspConversions.h"
#include "SuPythonHighlighter.h"
#include "SuPythonExecution.h"
#include "SuPythonOutlineModel.h"
#include "SuPythonOutlineProxyModel.h"
#include "SuPythonSnapshotHighlighter.h"
#include "SuPythonTreeSitterHighlighter.h"
#include "SuPythonTreeSitter.h"
#include "SuServices.h"
#include "SuTypeHierarchyTypes.h"
#include "SuTextViewer.h"
#include "SuViewportHighlighter.h"

#include <QcwLambdaCommandHandler.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>

#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QMenu>
#include <QStatusBar>
#include <QToolBar>

#include <functional>
#include <memory>

QT_BEGIN_NAMESPACE

SuPythonEditor::SuPythonEditor(QWidget* parent) :
    SuTextEditor { parent }
{
    mTheme = SuEditorTheme::fromPalette(palette());

    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString(SuEditorThemeManager::ChangedTopic), this, [this](const QVariantMap&)
        {
            reloadTheme();
        });
    }

    const auto makeHandler = [this](const std::function<void()>& action)
    {
        auto* handler = new QcwLambdaCommandHandler { this };
        handler->onExecute([action](const QVariantMap&)
        {
            action();
        });
        handler->onEnabled([this]()
        {
            auto* service = mSupport ? mSupport->languageService() : nullptr;
            return service != nullptr && service->isAvailable() && mSupport->isSynchronizing();
        });
        return handler;
    };

    mDefinitionHandler = makeHandler([this]()
    {
        mSupport->goToDefinition();
    });
    mCompletionHandler = makeHandler([this]()
    {
        mSupport->triggerCompletion();
    });
    mReferencesHandler = makeHandler([this]()
    {
        mSupport->findReferences();
    });
    mTypeHierarchyHandler = makeHandler([this]()
    {
        requestTypeHierarchy();
    });
    mRenameHandler = makeHandler([this]()
    {
        mSupport->renameSymbol();
    });
    mCodeActionsHandler = makeHandler([this]()
    {
        mSupport->showCodeActions();
    });
    mFormatHandler = makeHandler([this]()
    {
        if (selectedText().isEmpty())
        {
            mSupport->formatDocument();
        }
        else
        {
            mSupport->formatSelection();
        }
    });

    const auto makeAction = [this](QcwCommandHandler* handler, const QString& text)
    {
        auto* action = new QAction { text, this };
        if (handler)
        {
            QObject::connect(action, &QAction::triggered, handler, [handler]()
            {
                handler->execute({});
            });
        }
        return action;
    };

    mDefinitionAction = makeAction(mDefinitionHandler, tr("Go to Definition"));
    mReferencesAction = makeAction(mReferencesHandler, tr("Find References"));
    mTypeHierarchyAction = makeAction(mTypeHierarchyHandler, tr("Open Type Hierarchy"));
    mCompletionAction = makeAction(mCompletionHandler, tr("Complete Symbol"));
    mRenameAction = makeAction(mRenameHandler, tr("Rename Symbol..."));
    mCodeActionsAction = makeAction(mCodeActionsHandler, tr("Code Actions..."));
    mFormatAction = makeAction(mFormatHandler, tr("Format"));

    mRunAction = new QAction { tr("Run Current File"), this };
    mRunAction->setObjectName(QStringLiteral("pythonEditorRun"));
    mRunAction->setIcon(SuIcons::icon(SuIconNames::Play));
    mRunAction->setStatusTip(tr("Run the current Python file with the selected interpreter"));
    mDebugAction = new QAction { tr("Debug Current File"), this };
    mDebugAction->setObjectName(QStringLiteral("pythonEditorDebug"));
    mDebugAction->setIcon(SuIcons::icon(SuIconNames::Debug));
    mDebugAction->setStatusTip(tr("Debug the current Python file with the selected interpreter"));
    QObject::connect(mRunAction, &QAction::triggered, this, [this]()
    {
        runCurrentFile(false);
    });
    QObject::connect(mDebugAction, &QAction::triggered, this, [this]()
    {
        runCurrentFile(true);
    });

    mRunToolBar = new QToolBar { this };
    mRunToolBar->setObjectName(QStringLiteral("pythonEditorRunToolBar"));
    mRunToolBar->setIconSize(QSize(16, 16));
    mRunToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mRunToolBar->setMovable(false);
    mRunToolBar->setFloatable(false);
    mRunToolBar->addAction(mRunAction);
    mRunToolBar->addAction(mDebugAction);
    mRunToolBar->setVisible(false);
}

SuPythonEditor::~SuPythonEditor()
{
    if (mSupport)
    {
        QObject::disconnect(mSupport, nullptr, this, nullptr);
        delete mSupport;
        mSupport = nullptr;
    }
    delete mViewportHighlighter;
    mViewportHighlighter = nullptr;
    delete mHighlighter;
    mHighlighter = nullptr;
}

QToolBar* SuPythonEditor::topRightToolBar() const
{
    return mRunToolBar;
}

bool SuPythonEditor::runCurrentFile(bool debug)
{
    QString error;
    const bool started = SuPythonExecution::runEditorFile(this, this, debug, &error);
    if (!started && !error.isEmpty())
    {
        if (QcwWindow* window = owningWindow())
        {
            window->statusBar()->showMessage(error, 5000);
        }
        return false;
    }
    if (started && debug)
    {
        if (QcwWindow* window = owningWindow())
        {
            window->statusBar()->showMessage(tr("Starting debugger..."), 5000);
        }
    }
    return started;
}

void SuPythonEditor::setLanguageContextPath(const QString& path)
{
    mLanguageContextPath = path;
}

void SuPythonEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)
    mRunAction->setEnabled(!isSnapshot());
    mDebugAction->setEnabled(!isSnapshot());

    if (!mSupport)
    {
        mSupport = new SuLspEditorSupport { textDocument(), textViewer(), this };
        QObject::connect(mSupport, &SuLspEditorSupport::occurrencesReady, this,
                         [this](const QList<SuDocumentHighlight>& highlights)
        {
            setSemanticOccurrences(highlights);
        });
    }

    auto* languageService = SuServices::get<SuLanguageService>(QString { SuLanguageIds::Python });
    mSupport->setContextPath(mLanguageContextPath);
    mSupport->setLanguageService(languageService);
    setOccurrenceMode(languageService ? SuTextEditor::SuOccurrenceMode::Semantic :
                                        SuTextEditor::SuOccurrenceMode::Lexical);
    mSupport->documentOpened();
    installSyntaxForDocument();
}

void SuPythonEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)
    mRunAction->setEnabled(false);
    mDebugAction->setEnabled(false);

    // A historical snapshot is read-only and deliberately not attached to a language service.
    setOccurrenceMode(SuTextEditor::SuOccurrenceMode::Lexical);
    installSyntaxForDocument();
}

void SuPythonEditor::installSyntaxForDocument()
{
    delete mViewportHighlighter;
    mViewportHighlighter = nullptr;
    delete mHighlighter;
    mHighlighter = nullptr;
    setDocumentSyntax(std::make_unique<SuDocumentSyntax>(document(), suPythonTreeSitterLanguage()));
    installHighlighter();

    if (auto* viewer = textViewer())
    {
        viewer->setFoldPreviewHighlighter([](const QString& text)
        {
            return suPythonHighlightSnapshot(text);
        });
    }
}

void SuPythonEditor::installHighlighter()
{
    delete mViewportHighlighter;
    mViewportHighlighter = nullptr;
    delete mHighlighter;
    mHighlighter = nullptr;

    bool largeDocument = false;
    auto* syntax = documentSyntax();
    if (syntax && syntax->isAvailable())
    {
        auto* candidate = new SuPythonTreeSitterHighlighter { document(), syntax };
        if (candidate->isAvailable())
        {
            mHighlighter = candidate;
        }
        else
        {
            delete candidate;
        }
    }

    if (!mHighlighter)
    {
        mHighlighter = new SuPythonHighlighter { document() };
        largeDocument =
            (syntax && syntax->isSizeCapped()) || document()->characterCount() > SuSyntaxTreeDefaultSizeLimit;
    }

    if (largeDocument)
    {
        // Above the tree-sitter cap the lexical fallback still walks every block to keep the
        // multi-line comment/raw-string state correct, but only visible blocks get formats.
        mViewportHighlighter = new SuViewportHighlighter { mHighlighter, textViewer(), this };
        mViewportHighlighter->updateRangeNow();
    }

    mHighlighter->setTheme(mTheme);
    mThemeDirty = false;
}

void SuPythonEditor::reloadTheme()
{
    mTheme = SuEditorTheme::fromPalette(QApplication::palette());
    if (auto* viewer = textViewer())
    {
        viewer->setEditorTheme(mTheme);
    }
    if (!mHighlighter)
    {
        return;
    }
    if (isVisible())
    {
        mHighlighter->setTheme(mTheme);
        mThemeDirty = false;
    }
    else
    {
        mThemeDirty = true;
    }
}

void SuPythonEditor::changeEvent(QEvent* event)
{
    SuTextEditor::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        reloadTheme();
    }
}

void SuPythonEditor::showEvent(QShowEvent* event)
{
    SuTextEditor::showEvent(event);
    if (mThemeDirty && mHighlighter)
    {
        mHighlighter->setTheme(mTheme);
    }
    mThemeDirty = false;
}

SuOutlineProxyModel* SuPythonEditor::createOutlineModel()
{
    auto* proxy = new SuPythonOutlineProxyModel { this };
    auto* symbols = new SuPythonOutlineModel { this, proxy };
    proxy->setSourceModel(symbols);
    proxy->setSymbolModel(symbols);
    proxy->setEditor(this);
    return proxy;
}

void SuPythonEditor::populateContextMenu(QMenu* menu)
{
    SuTextEditor::populateContextMenu(menu);
    if (!menu)
    {
        return;
    }

    mRunAction->setEnabled(!isSnapshot());
    mDebugAction->setEnabled(!isSnapshot());
    if (!menu->actions().isEmpty())
    {
        QAction* first = menu->actions().constFirst();
        menu->insertAction(first, mDebugAction);
        menu->insertAction(mDebugAction, mRunAction);
        menu->insertSeparator(first);
    }
    else
    {
        menu->addAction(mRunAction);
        menu->addAction(mDebugAction);
    }

    const auto effectiveShortcut = [this](const QString& commandId, const QKeySequence& fallback)
    {
        QcwWindow* window = owningWindow();
        QAction* commandAction = window ? window->commandAction(commandId) : nullptr;
        return commandAction ? commandAction->shortcut() : fallback;
    };

    const auto addCommand = [menu, this, &effectiveShortcut](QAction* action, QcwCommandHandler* handler,
                                                             const QString& commandId, const QKeySequence& fallback,
                                                             bool allowReadOnly = true)
    {
        if (!action || !handler)
        {
            return;
        }

        action->setShortcut(effectiveShortcut(commandId, fallback));
        action->setShortcutContext(Qt::WidgetShortcut);
        action->setEnabled(handler->isEnabled() && (allowReadOnly || !textDocument()->isReadOnly()));
        menu->addAction(action);
    };

    menu->addSeparator();
    addCommand(mDefinitionAction, mDefinitionHandler, QString(SuEditorActionIds::GoToDefinition),
               QKeySequence { QStringLiteral("F12") });
    addCommand(mReferencesAction, mReferencesHandler, QString(SuEditorActionIds::FindReferences),
               QKeySequence { QStringLiteral("Shift+F12") });
    addCommand(mTypeHierarchyAction, mTypeHierarchyHandler, QString(SuEditorActionIds::TypeHierarchy),
               QKeySequence { Qt::Key_F4 });
    addCommand(mCompletionAction, mCompletionHandler, QString(SuEditorActionIds::Completion),
               QKeySequence { QStringLiteral("Ctrl+Space") });
    addCommand(mRenameAction, mRenameHandler, QString(SuEditorActionIds::Rename), QKeySequence { QStringLiteral("F2") },
               false);
    addCommand(mCodeActionsAction, mCodeActionsHandler, QString(SuEditorActionIds::CodeActions),
               QKeySequence { QStringLiteral("Ctrl+.") });
    menu->addSeparator();
    addCommand(mFormatAction, mFormatHandler, QString(SuEditorActionIds::Format),
               QKeySequence { QStringLiteral("Ctrl+Shift+I") }, false);
}

void SuPythonEditor::retranslateUi()
{
    SuTextEditor::retranslateUi();

    if (mDefinitionAction)
    {
        mDefinitionAction->setText(tr("Go to Definition"));
    }
    if (mReferencesAction)
    {
        mReferencesAction->setText(tr("Find References"));
    }
    if (mTypeHierarchyAction)
    {
        mTypeHierarchyAction->setText(tr("Open Type Hierarchy"));
    }
    if (mCompletionAction)
    {
        mCompletionAction->setText(tr("Complete Symbol"));
    }
    if (mRenameAction)
    {
        mRenameAction->setText(tr("Rename Symbol..."));
    }
    if (mCodeActionsAction)
    {
        mCodeActionsAction->setText(tr("Code Actions..."));
    }
    if (mFormatAction)
    {
        mFormatAction->setText(tr("Format"));
    }
    if (mRunAction)
    {
        mRunAction->setText(tr("Run Current File"));
        mRunAction->setStatusTip(tr("Run the current Python file with the selected interpreter"));
    }
    if (mDebugAction)
    {
        mDebugAction->setText(tr("Debug Current File"));
        mDebugAction->setStatusTip(tr("Debug the current Python file with the selected interpreter"));
    }
}

void SuPythonEditor::requestTypeHierarchy()
{
    if (!mSupport || !mSupport->languageService() || !mSupport->languageService()->isAvailable() ||
        !mSupport->isSynchronizing())
    {
        return;
    }

    const QString path = filePath();
    if (path.isEmpty())
    {
        return;
    }
    auto* window = owningWindow();
    if (!window)
    {
        return;
    }

    const int offset = textViewer() ? textViewer()->textCursor().position() : 0;
    const SuTextPosition position =
        SuLspConversions::textPosition(textDocument() ? textDocument()->document() : nullptr, offset);

    QVariantMap payload;
    payload.insert(QString(SuTypeHierarchyTypes::Path), path);
    payload.insert(QString(SuTypeHierarchyTypes::Line), position.line);
    payload.insert(QString(SuTypeHierarchyTypes::Character), position.character);
    window->revealViewOfType(QString(SuTypeHierarchyTypes::View));
    if (auto* topics = window->topicService())
    {
        topics->publish(QString(SuTypeHierarchyTypes::RequestTopic), payload);
    }
}

QHash<QString, QcwCommandHandler*> SuPythonEditor::commandHandlers() const
{
    QHash<QString, QcwCommandHandler*> handlers = SuTextEditor::commandHandlers();
    const auto add = [&handlers](QcwCommandHandler* handler, QLatin1String id)
    {
        if (handler)
        {
            handlers.insert(QString(id), handler);
        }
    };
    add(mDefinitionHandler, SuEditorActionIds::GoToDefinition);
    add(mCompletionHandler, SuEditorActionIds::Completion);
    add(mReferencesHandler, SuEditorActionIds::FindReferences);
    add(mTypeHierarchyHandler, SuEditorActionIds::TypeHierarchy);
    add(mRenameHandler, SuEditorActionIds::Rename);
    add(mCodeActionsHandler, SuEditorActionIds::CodeActions);
    add(mFormatHandler, SuEditorActionIds::Format);
    return handlers;
}

QT_END_NAMESPACE
