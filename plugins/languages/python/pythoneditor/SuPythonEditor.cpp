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
#include "SuPythonTool.h"
#include "SuPythonTreeSitterHighlighter.h"
#include "SuPythonTreeSitter.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuTextTypes.h"
#include "SuTypeHierarchyTypes.h"
#include "SuTextViewer.h"
#include "SuViewportHighlighter.h"

#include <QcwLambdaCommandHandler.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>

#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QFileInfo>
#include <QMenu>
#include <QProcess>
#include <QStatusBar>
#include <QStringList>
#include <QTextBlock>
#include <QTextDocument>
#include <QToolBar>

#include <cstring>
#include <functional>
#include <memory>

#include <tree_sitter/api.h>

QT_BEGIN_NAMESPACE

namespace
{
bool isPythonStringPrefix(const QString& prefix)
{
    static const QStringList prefixes {
        QStringLiteral("r"),  QStringLiteral("u"),  QStringLiteral("b"),  QStringLiteral("f"),
        QStringLiteral("br"), QStringLiteral("rb"), QStringLiteral("fr"), QStringLiteral("rf"),
    };
    return prefixes.contains(prefix.toLower());
}

QString pythonStringInsertion(const QString& opening, int literalStart, int lineStart)
{
    if (opening.isEmpty() || opening.endsWith(QStringLiteral("\"\"\"")) || opening.endsWith(QStringLiteral("'''")))
    {
        return {};
    }
    const QChar quote = opening.at(opening.size() - 1);
    if (quote != QLatin1Char { '"' } && quote != QLatin1Char { '\'' })
    {
        return {};
    }
    const QString prefix = opening.left(opening.size() - 1);
    const QString indent(qMax(0, literalStart - lineStart), QLatin1Char { ' ' });
    return QString { quote } + QLatin1Char { '\\' } + QLatin1Char { '\n' } + indent + prefix + QString { quote };
}

QString
pythonTreeStringInsertion(const SuSyntaxTree& syntaxTree, const TSTree* parseTree, const QString& text, int position)
{
    const quint32 byte = syntaxTree.byteOffsetFromUtf16(position);
    TSNode node = ts_node_descendant_for_byte_range(ts_tree_root_node(parseTree), byte > 0 ? byte - 1 : 0, byte);
    bool insideInterpolation = false;
    while (!ts_node_is_null(node))
    {
        const char* type = ts_node_type(node);
        if (std::strcmp(type, "interpolation") == 0)
        {
            insideInterpolation = true;
        }
        if (std::strcmp(type, "string") == 0)
        {
            break;
        }
        node = ts_node_parent(node);
    }
    if (ts_node_is_null(node) || insideInterpolation)
    {
        return {};
    }

    TSNode startNode {};
    TSNode endNode {};
    for (uint32_t index = 0; index < ts_node_child_count(node); ++index)
    {
        TSNode child = ts_node_child(node, index);
        const char* type = ts_node_type(child);
        if (std::strcmp(type, "string_start") == 0)
        {
            startNode = child;
        }
        else if (std::strcmp(type, "string_end") == 0)
        {
            endNode = child;
        }
    }
    if (ts_node_is_null(startNode) || ts_node_is_null(endNode))
    {
        return {};
    }

    const quint32 openingEnd = ts_node_end_byte(startNode);
    const quint32 closingStart = ts_node_start_byte(endNode);
    if (byte < openingEnd || byte > closingStart)
    {
        return {};
    }

    const int literalStart = syntaxTree.utf16PositionFromByte(ts_node_start_byte(startNode));
    const int openingEndUtf16 = syntaxTree.utf16PositionFromByte(openingEnd);
    const QString opening = text.mid(literalStart, openingEndUtf16 - literalStart);
    const int lineStart = literalStart > 0 ? text.lastIndexOf(QLatin1Char { '\n' }, literalStart - 1) + 1 : 0;
    return pythonStringInsertion(opening, literalStart, lineStart);
}

QString pythonLexicalStringInsertion(const QString& text, int position)
{
    if (position < 0 || position > text.size())
    {
        return {};
    }
    const int lineStart = position == 0 ? 0 : text.lastIndexOf(QLatin1Char { '\n' }, position - 1) + 1;
    int index = lineStart;
    while (index < position)
    {
        const QChar character = text.at(index);
        if (character == QLatin1Char { '#' })
        {
            return {};
        }
        if (character != QLatin1Char { '\'' } && character != QLatin1Char { '"' })
        {
            ++index;
            continue;
        }

        const bool triple =
            index + 2 < text.size() && text.at(index + 1) == character && text.at(index + 2) == character;
        if (triple)
        {
            const int close = text.indexOf(QString(3, character), index + 3);
            if (close < 0 || close + 3 > position)
            {
                return {};
            }
            index = close + 3;
            continue;
        }

        int end = index + 1;
        bool closed = false;
        while (end < text.size())
        {
            const QChar current = text.at(end);
            if (current == QLatin1Char { '\\' })
            {
                end += 2;
                continue;
            }
            if (current == character)
            {
                closed = true;
                break;
            }
            ++end;
        }
        if (!closed)
        {
            return {};
        }
        if (end >= position)
        {
            int prefixStart = index;
            if (index - lineStart >= 2)
            {
                const QString two = text.mid(index - 2, 2).toLower();
                if (isPythonStringPrefix(two))
                {
                    prefixStart = index - 2;
                }
            }
            if (prefixStart == index && index > lineStart)
            {
                const QString one = text.mid(index - 1, 1).toLower();
                if (isPythonStringPrefix(one))
                {
                    prefixStart = index - 1;
                }
            }
            const QString opening = text.mid(prefixStart, index - prefixStart) + QString { character };
            return pythonStringInsertion(opening, prefixStart, lineStart);
        }
        index = end + 1;
    }
    return {};
}
} // namespace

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
    auto* formatHandler = new QcwLambdaCommandHandler { this };
    formatHandler->onExecute([this](const QVariantMap&)
    {
        formatDocumentWithFormatter();
    });
    formatHandler->onEnabled([this]()
    {
        // The external formatter does not depend on a language server being available.
        return !isSnapshot() && !isReadOnly() && !filePath().isEmpty();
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

void SuPythonEditor::formatDocumentWithFormatter()
{
    if (mFormatProcess)
    {
        if (QcwWindow* window = owningWindow())
        {
            window->statusBar()->showMessage(tr("A formatting request is already running."), 5000);
        }
        return;
    }

    const QString path = filePath();
    if (path.isEmpty() || isSnapshot())
    {
        return;
    }

    SuProject* project = nullptr;
    if (SuProjectManager* manager = SuProjectManager::instance())
    {
        project = manager->containingProject(path);
    }
    const QString projectDirectory = project ? project->location() : QFileInfo { path }.absolutePath();
    const SuInterpreterEntry interpreter = SuPythonExecution::resolveInterpreter(project, QString {}, projectDirectory);
    const SuPythonToolLocation location = SuPythonTool::locateFormatter(interpreter, projectDirectory);
    if (!location.isValid())
    {
        // Servers that advertise formatting still work when no Ruff/Black executable is found.
        if (mSupport && mSupport->languageService() && mSupport->languageService()->isAvailable() &&
            mSupport->isSynchronizing())
        {
            if (selectedText().isEmpty())
            {
                mSupport->formatDocument();
            }
            else
            {
                mSupport->formatSelection();
            }
            return;
        }
        if (QcwWindow* window = owningWindow())
        {
            window->statusBar()->showMessage(tr("No Python formatter is available. Install Ruff or Black."), 5000);
        }
        return;
    }

    const QString source = text();
    auto* process = new QProcess { this };
    mFormatProcess = process;
    process->setWorkingDirectory(projectDirectory);
    process->setProcessChannelMode(QProcess::SeparateChannels);
    connect(process, &QProcess::started, this, [process, source]()
    {
        process->write(source.toUtf8());
        process->closeWriteChannel();
    });
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, process, source](int exitCode, QProcess::ExitStatus exitStatus)
    {
        if (process != mFormatProcess)
        {
            return;
        }
        mFormatProcess = nullptr;
        const QByteArray errors = process->readAllStandardError().trimmed();
        const QByteArray output = process->readAllStandardOutput();
        process->deleteLater();

        if (exitStatus != QProcess::NormalExit || exitCode != 0)
        {
            if (QcwWindow* window = owningWindow())
            {
                const QString detail = !errors.isEmpty() ? QString::fromUtf8(errors) : tr("exit code %1").arg(exitCode);
                window->statusBar()->showMessage(tr("Python formatting failed: %1").arg(detail), 8000);
            }
            return;
        }
        if (text() != source)
        {
            if (QcwWindow* window = owningWindow())
            {
                window->statusBar()->showMessage(tr("The file changed while formatting was in flight."), 5000);
            }
            return;
        }

        const QString formatted = QString::fromUtf8(output);
        if (formatted == source)
        {
            return;
        }

        SuTextEdit edit;
        edit.range.start = SuTextPosition { 0, 0 };
        edit.range.end.line = source.count(QLatin1Char { '\n' });
        edit.range.end.character = source.size() - (source.lastIndexOf(QLatin1Char { '\n' }) + 1);
        edit.expected = source;
        edit.replacement = formatted;
        if (applyTextEdits({ edit }) == 0)
        {
            if (QcwWindow* window = owningWindow())
            {
                window->statusBar()->showMessage(tr("The formatted text could not be applied."), 5000);
            }
        }
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error)
    {
        if (process != mFormatProcess || error != QProcess::FailedToStart)
        {
            return;
        }
        mFormatProcess = nullptr;
        const QString message = process->errorString();
        process->deleteLater();
        if (QcwWindow* window = owningWindow())
        {
            window->statusBar()->showMessage(tr("The Python formatter could not start: %1").arg(message), 8000);
        }
    });

    QStringList arguments = location.arguments;
    arguments << QStringLiteral("--stdin-filename") << path << QStringLiteral("-");
    process->start(location.program, arguments);
}

QString SuPythonEditor::stringLineBreakInsertion(const QString& text, int position) const
{
    if (position < 0 || position > text.size())
    {
        return {};
    }

    const SuDocumentSyntax* syntax = documentSyntax();
    if (syntax && syntax->isAvailable())
    {
        const SuSyntaxTree* syntaxTree = syntax->tree();
        const TSTree* parseTree = syntaxTree ? syntaxTree->tree() : nullptr;
        if (syntaxTree && parseTree)
        {
            return pythonTreeStringInsertion(*syntaxTree, parseTree, text, position);
        }
    }

    if (QTextDocument* textDocument = document())
    {
        const QTextBlock current = textDocument->findBlock(position);
        if (current.isValid())
        {
            const QTextBlock previous = current.previous();
            if (previous.isValid() && previous.userState() > 0)
            {
                return {};
            }
        }
    }
    return pythonLexicalStringInsertion(text, position);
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
