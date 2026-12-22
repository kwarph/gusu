// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuLanguageIds.h"
#include "SuCppEditor.h"

#include "SuCppFilePair.h"
#include "SuCppSnapshotHighlighter.h"
#include "SuCppTreeSitter.h"
#include "SuDocument.h"
#include "SuCppHighlighter.h"
#include "SuDocumentSyntax.h"
#include "SuCppTreeSitterHighlighter.h"

#include "SuCppOutlineModel.h"
#include "SuCppOutlineProxyModel.h"
#include "SuEditorActionIds.h"
#include "SuCppEditorSettings.h"
#include "SuEditorService.h"
#include "SuEditorTheme.h"
#include "SuEditorThemeManager.h"
#include "SuLanguageService.h"
#include "SuLspEditorSupport.h"
#include "SuLspConversions.h"
#include "SuServices.h"
#include "SuTypeHierarchyTypes.h"
#include "SuTextViewer.h"
#include "SuViewportHighlighter.h"

#include <QcwLambdaCommandHandler.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QMessageBox>

#include <memory>

QT_BEGIN_NAMESPACE

SuCppEditor::SuCppEditor(QWidget* parent) :
    SuTextEditor { parent }
{
    mTheme = SuEditorTheme::fromPalette(palette());
    // The highlighter is installed after the document loads in installSyntaxForDocument().
    // Installing the lexical fallback here makes setPlainText() highlight every block once,
    // only for documentOpened() to replace that highlighter with tree-sitter immediately;
    // restoring many C++ tabs paid for both passes.

    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString(SuEditorThemeManager::ChangedTopic), this, [this](const QVariantMap&)
        {
            reloadTheme();
        });
    }

    auto* handler = new QcwLambdaCommandHandler { this };
    handler->onExecute([this](const QVariantMap&)
    {
        if (mSupport)
        {
            mSupport->goToDefinition();
        }
    });
    handler->onEnabled([this]()
    {
        auto* service = mSupport ? mSupport->languageService() : nullptr;
        return service != nullptr && service->isAvailable() && mSupport->isSynchronizing();
    });
    mDefinitionHandler = handler;

    auto* completionHandler = new QcwLambdaCommandHandler { this };
    completionHandler->onExecute([this](const QVariantMap&)
    {
        if (mSupport)
        {
            mSupport->triggerCompletion();
        }
    });
    completionHandler->onEnabled([this]()
    {
        auto* service = mSupport ? mSupport->languageService() : nullptr;
        return service != nullptr && service->isAvailable() && mSupport->isSynchronizing();
    });
    mCompletionHandler = completionHandler;

    auto* referencesHandler = new QcwLambdaCommandHandler { this };
    referencesHandler->onExecute([this](const QVariantMap&)
    {
        if (mSupport)
        {
            mSupport->findReferences();
        }
    });
    referencesHandler->onEnabled([this]()
    {
        auto* service = mSupport ? mSupport->languageService() : nullptr;
        return service != nullptr && service->isAvailable() && mSupport->isSynchronizing();
    });
    mReferencesHandler = referencesHandler;

    auto* typeHierarchyHandler = new QcwLambdaCommandHandler { this };
    typeHierarchyHandler->onExecute([this](const QVariantMap&)
    {
        requestTypeHierarchy();
    });
    typeHierarchyHandler->onEnabled([this]()
    {
        auto* service = mSupport ? mSupport->languageService() : nullptr;
        return service != nullptr && service->isAvailable() && mSupport->isSynchronizing();
    });
    mTypeHierarchyHandler = typeHierarchyHandler;

    auto* renameHandler = new QcwLambdaCommandHandler { this };
    renameHandler->onExecute([this](const QVariantMap&)
    {
        if (mSupport)
        {
            mSupport->renameSymbol();
        }
    });
    renameHandler->onEnabled([this]()
    {
        auto* service = mSupport ? mSupport->languageService() : nullptr;
        return service != nullptr && service->isAvailable() && mSupport->isSynchronizing();
    });
    mRenameHandler = renameHandler;

    auto* codeActionsHandler = new QcwLambdaCommandHandler { this };
    codeActionsHandler->onExecute([this](const QVariantMap&)
    {
        if (mSupport)
        {
            mSupport->showCodeActions();
        }
    });
    codeActionsHandler->onEnabled([this]()
    {
        auto* service = mSupport ? mSupport->languageService() : nullptr;
        return service != nullptr && service->isAvailable() && mSupport->isSynchronizing();
    });
    mCodeActionsHandler = codeActionsHandler;

    auto* formatHandler = new QcwLambdaCommandHandler { this };
    formatHandler->onExecute([this](const QVariantMap&)
    {
        if (!mSupport)
        {
            return;
        }

        // One menu entry covers both gestures: a selection is formatted in place, and an
        // empty selection formats the whole document.
        if (selectedText().isEmpty())
        {
            mSupport->formatDocument();
        }
        else
        {
            mSupport->formatSelection();
        }
    });
    formatHandler->onEnabled([this]()
    {
        auto* service = mSupport ? mSupport->languageService() : nullptr;
        return service != nullptr && service->isAvailable() && mSupport->isSynchronizing();
    });
    mFormatHandler = formatHandler;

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
}

SuCppEditor::~SuCppEditor()
{
    if (mSupport)
    {
        QObject::disconnect(mSupport, nullptr, this, nullptr);
        delete mSupport;
        mSupport = nullptr;
    }
}

void SuCppEditor::populateContextMenu(QMenu* menu)
{
    SuTextEditor::populateContextMenu(menu);
    if (!menu)
    {
        return;
    }

    // A view's context menu shows the same binding the window's command action uses, so a user
    // scheme overridden on the Keys page is never contradicted by a hardcoded default here.
    // Without an owning window (a standalone editor), the declared default is the fallback.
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
    addCommand(mRenameAction, mRenameHandler, QString(SuEditorActionIds::Rename),
               QKeySequence { QStringLiteral("F2") }, false);
    addCommand(mCodeActionsAction, mCodeActionsHandler, QString(SuEditorActionIds::CodeActions),
               QKeySequence { QStringLiteral("Ctrl+.") });
    menu->addSeparator();
    addCommand(mFormatAction, mFormatHandler, QString(SuEditorActionIds::Format),
               QKeySequence { QStringLiteral("Ctrl+Shift+I") }, false);
}

void SuCppEditor::retranslateUi()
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
}

void SuCppEditor::requestTypeHierarchy()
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

QHash<QString, QcwCommandHandler*> SuCppEditor::commandHandlers() const
{
    QHash<QString, QcwCommandHandler*> handlers = SuTextEditor::commandHandlers();
    if (mDefinitionHandler)
    {
        handlers.insert(QString(SuEditorActionIds::GoToDefinition), mDefinitionHandler);
    }
    if (mCompletionHandler)
    {
        handlers.insert(QString(SuEditorActionIds::Completion), mCompletionHandler);
    }
    if (mReferencesHandler)
    {
        handlers.insert(QString(SuEditorActionIds::FindReferences), mReferencesHandler);
    }
    if (mTypeHierarchyHandler)
    {
        handlers.insert(QString(SuEditorActionIds::TypeHierarchy), mTypeHierarchyHandler);
    }
    if (mRenameHandler)
    {
        handlers.insert(QString(SuEditorActionIds::Rename), mRenameHandler);
    }
    if (mCodeActionsHandler)
    {
        handlers.insert(QString(SuEditorActionIds::CodeActions), mCodeActionsHandler);
    }
    if (mFormatHandler)
    {
        handlers.insert(QString(SuEditorActionIds::Format), mFormatHandler);
    }
    return handlers;
}

bool SuCppEditor::canOpenCounterpart() const
{
    return !SuCppFilePair::counterpart(filePath()).isEmpty();
}

bool SuCppEditor::openCounterpart()
{
    const QString target = SuCppFilePair::counterpart(filePath());
    if (target.isEmpty())
    {
        return false;
    }

    auto* service = SuServices::get<SuEditorService>();
    return service && service->openFile(this, target);
}

void SuCppEditor::setLanguageContextPath(const QString& path)
{
    mLanguageContextPath = path;
}

void SuCppEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)

    if (!mSupport)
    {
        mSupport = new SuLspEditorSupport { textDocument(), textViewer(), this };
        QObject::connect(mSupport, &SuLspEditorSupport::formattingFinished, this, [this](bool applied, bool changed)
        {
            onFormattingFinished(applied, changed);
        });
        QObject::connect(mSupport, &SuLspEditorSupport::occurrencesReady, this,
                         [this](const QList<SuDocumentHighlight>& highlights)
        {
            setSemanticOccurrences(highlights);
        });
    }

    auto* languageService = SuServices::get<SuLanguageService>(QString { SuLanguageIds::Cpp });
    mSupport->setContextPath(mLanguageContextPath);
    mSupport->setLanguageService(languageService);
    // A semantic occurrence is file-local and comes from documentHighlight; without a language
    // service the base editor keeps its language-agnostic lexical scan.
    setOccurrenceMode(languageService ? SuTextEditor::SuOccurrenceMode::Semantic :
                                        SuTextEditor::SuOccurrenceMode::Lexical);
    mSupport->documentOpened();
    installSyntaxForDocument();
}

void SuCppEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)

    // A historical snapshot is read-only and deliberately not attached to a language service:
    // its pseudo path is not a workspace file. Syntax highlighting and the fold preview are
    // still local, so install them the same way as a live document.
    setOccurrenceMode(SuTextEditor::SuOccurrenceMode::Lexical);
    installSyntaxForDocument();
}

void SuCppEditor::installSyntaxForDocument()
{
    // openPath()/openSnapshot() load the new text before calling this hook, so the session
    // parses the file that is actually shown. Replacing it here also re-evaluates the size cap
    // per opened file.
    delete mHighlighter;
    mHighlighter = nullptr;
    setDocumentSyntax(std::make_unique<SuDocumentSyntax>(document(), suCppTreeSitterLanguage()));
    installHighlighter();

    // The folded-code tooltip is a snapshot with hidden blocks, so it reuses the engine
    // directly instead of the live highlighter (whose hidden blocks may not be laid out yet).
    textViewer()->setFoldPreviewHighlighter([](const QString& text)
    {
        return suCppHighlightSnapshot(text);
    });
}

void SuCppEditor::documentSaved(const QString& path)
{
    Q_UNUSED(path)

    if (mSupport)
    {
        mSupport->documentSaved();
    }
    if (mSavingAfterFormat || mFormatSavePending || !mSupport || !mSupport->isSynchronizing())
    {
        return;
    }
    if (!SuCppEditorSettings::formatOnSave())
    {
        return;
    }

    // Formatting is asynchronous, so the first save has already written the buffer. When the
    // formatter returns changes, save once more (after marking the document dirty again). The
    // guard above keeps that second save from starting another format request.
    mFormatSavePending = mSupport->formatDocument();
}

void SuCppEditor::onFormattingFinished(bool applied, bool changed)
{
    if (!mFormatSavePending)
    {
        return;
    }
    mFormatSavePending = false;
    if (!applied || !changed || mSavingAfterFormat)
    {
        return;
    }

    mSavingAfterFormat = true;
    QString error;
    if (!saveDocument(&error) && !error.isEmpty())
    {
        QMessageBox::warning(this, tr("Save File"), error);
    }
    mSavingAfterFormat = false;
}

void SuCppEditor::documentPathChanged(const QString& oldPath, const QString& newPath)
{
    if (mSupport)
    {
        mSupport->documentPathChanged(oldPath, newPath);
    }
}

void SuCppEditor::changeEvent(QEvent* event)
{
    SuTextEditor::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        reloadTheme();
    }
}

void SuCppEditor::showEvent(QShowEvent* event)
{
    SuTextEditor::showEvent(event);
    if (mThemeDirty && mHighlighter)
    {
        mHighlighter->setTheme(mTheme);
    }
    mThemeDirty = false;
}

void SuCppEditor::reloadTheme()
{
    // Use the UI palette: the viewer palette is overwritten by the editor theme and would keep
    // a previously pinned dark theme after "Follow the UI theme" is re-enabled.
    mTheme = SuEditorTheme::fromPalette(QApplication::palette());
    if (auto* viewer = textViewer())
    {
        viewer->setEditorTheme(mTheme);
    }
    if (mHighlighter)
    {
        // Re-highlighting is the expensive part and a hidden tab does not paint, so defer it
        // until the editor is shown. A theme switch then costs the visible editor, not every
        // open file.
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
}

void SuCppEditor::installHighlighter()
{
    delete mViewportHighlighter;
    mViewportHighlighter = nullptr;
    delete mHighlighter;
    mHighlighter = nullptr;

    bool largeDocument = false;
    if (auto* syntax = documentSyntax(); syntax && syntax->isAvailable())
    {
        auto* candidate = new SuCppTreeSitterHighlighter { document(), syntax };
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
        mHighlighter = new SuCppHighlighter { document() };
        auto* syntax = documentSyntax();
        largeDocument =
            (syntax && syntax->isSizeCapped()) || document()->characterCount() > SuSyntaxTreeDefaultSizeLimit;
    }

    if (largeDocument)
    {
        // Above the tree-sitter cap the lexical fallback still walks every block to keep the
        // multi-line comment state, but only visible blocks get format ranges. A foreground
        // full formatting pass over a 200k-line file made opening it look frozen.
        mViewportHighlighter = new SuViewportHighlighter { mHighlighter, textViewer(), this };
        mViewportHighlighter->updateRangeNow();
    }

    mHighlighter->setTheme(mTheme);
    mThemeDirty = false;
}

SuOutlineProxyModel* SuCppEditor::createOutlineModel()
{
    auto* proxy = new SuCppOutlineProxyModel { this };
    auto* symbols = new SuCppOutlineModel { this, proxy };
    proxy->setSourceModel(symbols);
    proxy->setSymbolModel(symbols);
    return proxy;
}

QT_END_NAMESPACE
