// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVimMode.h"
#include "SuVimHost.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QWidget>
#include <QKeyEvent>
#include <QTextBlock>
#include <QTextDocument>
#include <QHash>
#include <QList>
#include <QPair>
#include <QString>
#include <QTextCursor>

QT_BEGIN_NAMESPACE

namespace
{

/// A count larger than the document cannot do useful work; bound it so a stuck key cannot
/// overflow the multiplication or spin for a long time.
constexpr int MaxCount = 100000;

QString withClipboardNewline(const QString& text, bool linewise)
{
    return linewise ? text + QLatin1Char { '\n' } : text;
}

} // namespace

class SuVimModePrivate
{
public:
    enum class Operator
    {
        None,
        Delete,
        Change,
        Yank
    };

    struct KeyStroke
    {
        int key { 0 };
        int modifiers { 0 };
        QString text;
    };

    struct Span
    {
        int start { -1 };
        int end { -1 };
        bool linewise { false };
        bool valid { false };
    };

public:
    explicit SuVimModePrivate(SuVimMode* interface);

    bool handleInsertKey(QKeyEvent* event);
    bool handleNormalKey(QKeyEvent* event);
    bool handleOperatorKey(QKeyEvent* event);
    bool handleVisualKey(QKeyEvent* event);
    bool handleReplaceKey(QKeyEvent* event);
    bool handleBlockKey(QKeyEvent* event);
    void startBlockVisual();
    void updateBlockSelection();
    void moveBlockTo(int position);
    void clearBlockSelection();
    void applyBlockOperator(Operator op);
    void startBlockInsert(bool append);
    void finishBlockInsert();
    void enterReplace();
    void leaveReplace();
    void startVisual(bool linewise);
    void updateVisualSelection();
    void finishVisual();
    void rememberVisualMarks();
    void reselectVisual();
    void moveVisualActive(int position);
    Span visualSelectionSpan() const;
    void applyVisualOperator(Operator op);

    void setMode(SuVimMode::Mode mode);
    void enterInsert();
    void leaveInsert();
    void beginInsertUndoSession();
    void endInsertUndoSession();
    void undoChange();
    void redoChange();

    QTextDocument* document() const;
    int documentEnd() const;
    QChar characterAt(int position) const;

    static bool isWordCharacter(QChar character);
    static int characterClass(QChar character);
    static int firstNonBlankColumn(const QTextBlock& block);

    int lineStartPosition(int position) const;
    int lineEndPosition(int position) const;
    int firstNonBlankPosition(int position) const;
    int wordForwardPosition(int position, int count) const;
    int wordBackwardPosition(int position, int count) const;
    int wordEndPosition(int position, int count) const;
    int verticalPosition(int position, int direction, int count, int wantedColumn) const;

    void setCursorPosition(int position, bool updateWantedColumn);
    void moveHorizontal(int direction);
    void moveVertical(int direction, int count);
    void moveToLineStart(bool firstNonBlank);
    void moveToLineEnd();
    void goToLine(int lineNumber);
    int takeCount();
    void updateWantedColumn();

    // --- registers ------------------------------------------------------------------------
    void startRegisterPending();
    bool handleRegisterKey(QKeyEvent* event);
    void clearRegisterSelection();
    QPair<QString, bool> registerForPut() const;
    void storeRegister(const QString& text, bool linewise, bool deleteOperation);

    // --- character search (f/t/F/T and ;/,) -------------------------------------------------
    bool handleFindKey(QKeyEvent* event);
    int findTarget(int kind, QChar target, int count, int from) const;
    void repeatFind(bool reverse);
    Span operatorFindSpan(int kind, QChar target, int count) const;

    // --- folds, brackets, indent and join ---------------------------------------------------
    int matchingBracketPosition(int from) const;
    void applyIndent(bool outdent, int count);
    void applyVisualIndent(bool outdent);
    void joinLines(int count);

    // --- operators and text objects -------------------------------------------------------
    void startOperator(Operator op);
    void finishOperator();
    void cancelOperator();
    Span operatorMotionSpan(QKeyEvent* event, int count) const;
    Span textObjectSpan(QChar object, bool inner, int position) const;
    Span currentLineSpan(int count) const;
    Span visualSpan() const;
    bool applyOperator(Operator op, const Span& span);
    void putRegister(bool after);
    void deleteCharacters(int count);
    void changeCharacters(int count);
    void startTextObject(Operator op, bool inner);

    // --- repeat ---------------------------------------------------------------------------
    void beginChange(QKeyEvent* event);
    void recordChange(QKeyEvent* event);
    void finishChange();
    void abortChange();
    void repeatLastChange();

    // --- macros ---------------------------------------------------------------------------
    enum class MacroAction
    {
        None,
        Record,
        Execute
    };

    void recordMacroKey(QKeyEvent* event);
    void stopMacro();
    bool handleMacroRegister(QKeyEvent* event);
    void executeMacro(QChar name, int repeat);

    // --- search and command line ----------------------------------------------------------
    void startCommandLine(QChar prefix);
    struct ExRange
    {
        int first { 1 };
        int last { 1 };
    };

    void executeEx(const QString& command);
    int documentLineCount() const;
    bool parseExAddress(const QString& text, int& position, int& line) const;
    bool parseExRange(const QString& text, int& position, ExRange& range) const;
    void executeSubstitute(const QString& command, const ExRange& range);
    void executeDeleteRange(const ExRange& range);
    void executeCopyMove(const ExRange& range, int destination, bool move);
    void executeGlobal(const QString& command, bool inverse, const ExRange& range);
    void executeNormal(const QString& command, const ExRange& range);
    void executeSearch(const QString& pattern, bool forward);
    void searchNext(bool sameDirection);
    void searchWordUnderCursor(bool forward, bool wholeWords = true);
    void jumpViewport(int where, int count);

    // --- marks and jump list ----------------------------------------------------------------
    bool handleSetMarkKey(QKeyEvent* event);
    bool handleJumpMarkKey(QKeyEvent* event);
    void jumpToPosition(int position, bool linewise);
    void recordJump(int position);
    void jumpBack();
    void jumpForward();

public:
    SuVimMode* owner;

    SuVimHost* host { nullptr };
    SuVimMode::Mode mode { SuVimMode::Mode::Normal };
    int count { 0 };
    bool hasCount { false };
    bool pendingG { false };
    /// The column a vertical motion returns to when lines differ in length; -1 recomputes it.
    int wantedColumn { -1 };

    Operator vimOperator { Operator::None };
    int operatorCount { 0 };
    bool textObjectPending { false };
    bool textObjectInner { true };

    bool pendingReplace { false };
    int replaceCount { 1 };

    QList<KeyStroke> recordedChange;
    QList<KeyStroke> lastChange;
    bool recordingChange { false };
    bool hasLastChange { false };
    bool replaying { false };

    MacroAction macroPending { MacroAction::None };
    QChar macroRegister;
    QChar lastMacro;
    QHash<QChar, QList<KeyStroke>> macros;
    QList<KeyStroke> macroRecording;
    bool recordingMacro { false };
    bool replayingMacro { false };
    int macroCount { 1 };
    int macroDepth { 0 };

    bool visualLinewise { false };
    bool visualTextObjectPending { false };
    int visualMarkStart { -1 };
    int visualMarkEnd { -1 };
    bool visualMarkLinewise { false };
    bool insertUndoActive { false };
    int insertUndoStart { 0 };
    int insertUndoEnd { 0 };
    int insertUndoCount { 0 };
    QString insertUndoStartText;
    QString insertUndoEndText;
    bool groupedRedoPending { false };
    int undoAnchor { -1 };
    int blockAnchorLine { 0 };
    int blockAnchorColumn { 0 };
    int blockActiveLine { 0 };
    int blockActiveColumn { 0 };
    bool blockInsert { false };
    int blockInsertColumn { 0 };
    int blockInsertFirstLine { 0 };
    int blockInsertLastLine { 0 };
    QString blockInsertOriginal;
    bool visualTextObjectInner { true };
    int visualAnchor { -1 };
    int visualActive { -1 };

    QString vimRegister;
    bool registerLinewise { false };
    bool registerValid { false };
    QString yankRegister;
    bool yankLinewise { false };
    QHash<QChar, QString> namedRegisters;
    QHash<QChar, bool> namedLinewise;
    QList<QPair<QString, bool>> deleteRing;
    bool registerPending { false };
    QChar registerName;

    bool findPending { false };
    int findKind { 0 };
    int findCount { 1 };
    QChar lastFindChar;
    int lastFindKind { -1 };
    bool operatorFindPending { false };
    int operatorFindKind { 0 };
    int operatorFindCount { 1 };

    bool pendingZ { false };
    int indentPending { 0 };
    int indentCount { 1 };

    QString lastSearch;
    bool lastSearchForward { true };
    bool lastSearchWholeWords { false };

    bool setMarkPending { false };
    bool jumpMarkPending { false };
    bool jumpMarkLinewise { true };
    QHash<QChar, int> marks;
    int previousJump { -1 };
    QList<int> jumpList;
    int jumpCurrent { -1 };
    int jumpIndex { 0 };
};

// -----------------------------------------------------------------------------

SuVimMode::SuVimMode(SuVimHost* host) :
    impl { new SuVimModePrivate { this } }
{
    impl->host = host;
    if (impl->host)
    {
        impl->host->vimStateChanged();
    }
}

SuVimMode::~SuVimMode()
{
    delete impl;
}

bool SuVimMode::handleKey(QKeyEvent* event)
{
    if (!impl->host || !impl->host->vimDocument() || event->type() != QEvent::KeyPress)
    {
        return false;
    }

    const bool redoChord = event->key() == Qt::Key_R && event->modifiers().testFlag(Qt::ControlModifier) &&
                           !event->modifiers().testFlag(Qt::ShiftModifier);
    if (!redoChord)
    {
        impl->groupedRedoPending = false;
    }

    if (impl->macroPending != SuVimModePrivate::MacroAction::None)
    {
        return impl->handleMacroRegister(event);
    }
    if (impl->registerPending)
    {
        return impl->handleRegisterKey(event);
    }
    if (impl->findPending)
    {
        return impl->handleFindKey(event);
    }
    if (impl->setMarkPending)
    {
        return impl->handleSetMarkKey(event);
    }
    if (impl->jumpMarkPending)
    {
        return impl->handleJumpMarkKey(event);
    }
    if (impl->recordingMacro && impl->mode == Mode::Normal && event->key() == Qt::Key_Q &&
        !event->modifiers().testFlag(Qt::ShiftModifier) && !impl->pendingReplace && !impl->pendingG)
    {
        impl->stopMacro();
        return true;
    }
    impl->recordMacroKey(event);

    switch (impl->mode)
    {
    case Mode::Insert:
        return impl->handleInsertKey(event);
    case Mode::Replace:
        return impl->handleReplaceKey(event);
    case Mode::OperatorPending:
        return impl->handleOperatorKey(event);
    case Mode::CommandLine:
        return false;
    case Mode::Visual:
    case Mode::VisualLine:
        return impl->handleVisualKey(event);
    case Mode::VisualBlock:
        return impl->handleBlockKey(event);
    case Mode::Normal:
        return impl->handleNormalKey(event);
    }
    return false;
}

SuVimMode::Mode SuVimMode::mode() const
{
    return impl->mode;
}

QString SuVimMode::modeLabel() const
{
    QString label;
    switch (impl->mode)
    {
    case Mode::Normal:
        label = QStringLiteral("NORMAL");
        break;
    case Mode::Insert:
        label = QStringLiteral("INSERT");
        break;
    case Mode::Replace:
        label = QStringLiteral("REPLACE");
        break;
    case Mode::Visual:
        label = QStringLiteral("VISUAL");
        break;
    case Mode::VisualLine:
        label = QStringLiteral("V-LINE");
        break;
    case Mode::VisualBlock:
        label = QStringLiteral("V-BLOCK");
        break;
    case Mode::OperatorPending:
        label = QStringLiteral("OPERATOR");
        break;
    case Mode::CommandLine:
        label = QStringLiteral("COMMAND");
        break;
    }
    if (impl->recordingMacro)
    {
        label += QStringLiteral(" REC @%1").arg(impl->macroRegister);
    }
    return label;
}

void SuVimMode::reset()
{
    if (!impl->host)
    {
        return;
    }

    impl->pendingG = false;
    impl->pendingReplace = false;
    impl->macroPending = SuVimModePrivate::MacroAction::None;
    impl->registerPending = false;
    impl->clearRegisterSelection();
    impl->findPending = false;
    impl->operatorFindPending = false;
    impl->pendingZ = false;
    impl->indentPending = 0;
    impl->setMarkPending = false;
    impl->jumpMarkPending = false;
    impl->count = 0;
    impl->hasCount = false;
    impl->vimOperator = SuVimModePrivate::Operator::None;
    impl->operatorCount = 0;
    impl->textObjectPending = false;
    impl->abortChange();
    impl->visualAnchor = -1;
    impl->visualActive = -1;
    impl->visualTextObjectPending = false;
    impl->wantedColumn = -1;
    if (impl->host)
    {
        QTextCursor cursor = impl->host->vimCursor();
        cursor.clearSelection();
        impl->host->vimSetCursor(cursor);
    }
    impl->setMode(Mode::Normal);
    impl->updateWantedColumn();
    impl->host->vimStateChanged();
}

void SuVimMode::submitCommandLine(QChar prefix, const QString& text)
{
    if (prefix == QLatin1Char { ':' })
    {
        impl->executeEx(text);
    }
    else
    {
        impl->executeSearch(text, prefix == QLatin1Char { '/' });
    }
    impl->setMode(Mode::Normal);
}

void SuVimMode::cancelCommandLine()
{
    impl->setMode(Mode::Normal);
}

// -----------------------------------------------------------------------------

SuVimModePrivate::SuVimModePrivate(SuVimMode* interface) :
    owner { interface }
{
}

bool SuVimModePrivate::handleInsertKey(QKeyEvent* event)
{
    const bool control = event->modifiers().testFlag(Qt::ControlModifier);
    if (recordingChange && !replaying)
    {
        // Record typed input and Esc; a global chord (Ctrl+S, ...) is not part of the insert
        // text and must not be replayed by `.`.
        if (event->key() == Qt::Key_Escape ||
            (control && event->key() == Qt::Key_BracketLeft && !event->modifiers().testFlag(Qt::ShiftModifier)) ||
            (!control && !event->modifiers().testFlag(Qt::AltModifier) &&
             !event->modifiers().testFlag(Qt::MetaModifier)))
        {
            recordChange(event);
        }
    }

    if (event->key() == Qt::Key_Escape ||
        (control && !event->modifiers().testFlag(Qt::ShiftModifier) && event->key() == Qt::Key_BracketLeft))
    {
        if (blockInsert)
        {
            finishBlockInsert();
        }
        leaveInsert();
        if (recordingChange && !replaying)
        {
            finishChange();
        }
        return true;
    }

    // Typing, completion, auto-pair and auto-indent keep their normal editor behavior.
    return false;
}

bool SuVimModePrivate::handleReplaceKey(QKeyEvent* event)
{
    const bool control = event->modifiers().testFlag(Qt::ControlModifier);
    if (event->key() == Qt::Key_Escape ||
        (control && !event->modifiers().testFlag(Qt::ShiftModifier) && event->key() == Qt::Key_BracketLeft))
    {
        if (recordingChange && !replaying)
        {
            recordChange(event);
        }
        leaveReplace();
        if (recordingChange && !replaying)
        {
            finishChange();
        }
        return true;
    }
    if (control || event->modifiers().testFlag(Qt::AltModifier) || event->modifiers().testFlag(Qt::MetaModifier))
    {
        return false;
    }

    if (recordingChange && !replaying)
    {
        recordChange(event);
    }

    switch (event->key())
    {
    case Qt::Key_Backspace:
        moveHorizontal(-1);
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    {
        QTextCursor cursor = host->vimCursor();
        const int position = cursor.position();
        cursor.insertText(QStringLiteral("\n"));
        setCursorPosition(position + 1, true);
        return true;
    }
    case Qt::Key_Delete:
    {
        QTextCursor cursor = host->vimCursor();
        const int position = cursor.position();
        if (position < lineEndPosition(position))
        {
            cursor.setPosition(position);
            cursor.setPosition(position + 1, QTextCursor::KeepAnchor);
            cursor.removeSelectedText();
            setCursorPosition(position, true);
        }
        return true;
    }
    case Qt::Key_Tab:
    {
        QTextCursor cursor = host->vimCursor();
        cursor.insertText(QStringLiteral("\t"));
        setCursorPosition(cursor.position(), true);
        return true;
    }
    case Qt::Key_Left:
        moveHorizontal(-1);
        return true;
    case Qt::Key_Right:
        moveHorizontal(1);
        return true;
    case Qt::Key_Up:
        moveVertical(-1, 1);
        return true;
    case Qt::Key_Down:
        moveVertical(1, 1);
        return true;
    case Qt::Key_Home:
        moveToLineStart(false);
        return true;
    case Qt::Key_End:
        moveToLineEnd();
        return true;
    default:
        break;
    }

    const QString text = event->text();
    if (text.isEmpty())
    {
        return true;
    }

    QTextCursor cursor = host->vimCursor();
    cursor.beginEditBlock();
    for (const QChar character : text)
    {
        const int position = cursor.position();
        if (position < lineEndPosition(position))
        {
            cursor.setPosition(position);
            cursor.setPosition(position + 1, QTextCursor::KeepAnchor);
        }
        else
        {
            cursor.setPosition(position);
        }
        cursor.insertText(QString(character));
    }
    cursor.endEditBlock();
    host->vimSetCursor(cursor);
    updateWantedColumn();
    return true;
}

void SuVimModePrivate::enterReplace()
{
    if (!host || host->vimReadOnly())
    {
        return;
    }
    beginInsertUndoSession();
    QTextCursor cursor = host->vimCursor();
    cursor.clearSelection();
    host->vimSetCursor(cursor);
    setMode(SuVimMode::Mode::Replace);
}

void SuVimModePrivate::leaveReplace()
{
    if (!host)
    {
        return;
    }
    QTextCursor cursor = host->vimCursor();
    cursor.clearSelection();
    const QTextBlock block = cursor.block();
    if (cursor.position() > block.position())
    {
        cursor.movePosition(QTextCursor::Left);
        host->vimSetCursor(cursor);
    }
    endInsertUndoSession();
    setMode(SuVimMode::Mode::Normal);
}

bool SuVimModePrivate::handleNormalKey(QKeyEvent* event)
{
    const Qt::KeyboardModifiers modifiers = event->modifiers();
    const int key = event->key();

    if (key == Qt::Key_Escape)
    {
        owner->reset();
        return true;
    }
    if (key == Qt::Key_BracketLeft && modifiers.testFlag(Qt::ControlModifier) &&
        !modifiers.testFlag(Qt::ShiftModifier) && !modifiers.testFlag(Qt::AltModifier))
    {
        owner->reset();
        return true;
    }

    if (modifiers.testFlag(Qt::AltModifier) || modifiers.testFlag(Qt::MetaModifier))
    {
        return false;
    }

    if (key == Qt::Key_V && modifiers.testFlag(Qt::ControlModifier) && !modifiers.testFlag(Qt::ShiftModifier) &&
        !modifiers.testFlag(Qt::AltModifier))
    {
        startBlockVisual();
        return true;
    }

    if (modifiers.testFlag(Qt::ControlModifier))
    {
        const bool shift = modifiers.testFlag(Qt::ShiftModifier);
        if (!shift)
        {
            if (key == Qt::Key_D)
            {
                host->vimScrollHalfPage(true);
                return true;
            }
            if (key == Qt::Key_U)
            {
                host->vimScrollHalfPage(false);
                return true;
            }
            if (key == Qt::Key_F)
            {
                host->vimScrollPage(true);
                return true;
            }
            if (key == Qt::Key_B)
            {
                host->vimScrollPage(false);
                return true;
            }
            if (key == Qt::Key_E)
            {
                host->vimScrollLine(true);
                return true;
            }
            if (key == Qt::Key_Y)
            {
                host->vimScrollLine(false);
                return true;
            }
            if (key == Qt::Key_O)
            {
                jumpBack();
                return true;
            }
            if (key == Qt::Key_I)
            {
                jumpForward();
                return true;
            }
        }

        if (key == Qt::Key_R && !shift)
        {
            redoChange();
            return true;
        }

        // Ctrl+Shift+D is gusu's duplicate-line command and is not a Vim binding, so it keeps
        // its editor behavior.
        return false;
    }

    if (pendingReplace)
    {
        pendingReplace = false;
        const QString text = event->text();
        if (key == Qt::Key_Escape || text.isEmpty() || host->vimReadOnly())
        {
            abortChange();
            return true;
        }

        const int start = host->vimCursor().position();
        const int end = qMin(lineEndPosition(start), start + qMax(1, replaceCount));
        if (end > start)
        {
            undoAnchor = start;
            QTextCursor cursor { document() };
            cursor.beginEditBlock();
            cursor.setPosition(start);
            cursor.setPosition(end, QTextCursor::KeepAnchor);
            cursor.insertText(QString(end - start, text.at(0)));
            cursor.endEditBlock();
            setCursorPosition(start, true);
            recordChange(event);
            finishChange();
        }
        else
        {
            abortChange();
        }

        return true;
    }

    if (indentPending != 0)
    {
        const int direction = indentPending;
        indentPending = 0;
        if ((direction > 0 && key == Qt::Key_Greater) || (direction < 0 && key == Qt::Key_Less))
        {
            if (recordingChange && !replaying)
            {
                recordChange(event);
            }
            applyIndent(direction < 0, indentCount);
        }
        else
        {
            abortChange();
        }
        return true;
    }

    if (pendingZ)
    {
        pendingZ = false;
        if (key == Qt::Key_A && !modifiers.testFlag(Qt::ShiftModifier))
        {
            host->vimToggleFold();
        }
        else if (key == Qt::Key_R && modifiers.testFlag(Qt::ShiftModifier))
        {
            host->vimUnfoldAll();
        }
        else if (key == Qt::Key_M && modifiers.testFlag(Qt::ShiftModifier))
        {
            host->vimFoldAll();
        }
        else if (key == Qt::Key_Z && !modifiers.testFlag(Qt::ShiftModifier))
        {
            host->vimScrollCursor(1);
        }
        else if (key == Qt::Key_T && modifiers.testFlag(Qt::ShiftModifier))
        {
            host->vimScrollCursor(0);
        }
        else if (key == Qt::Key_B && modifiers.testFlag(Qt::ShiftModifier))
        {
            host->vimScrollCursor(2);
        }
        return true;
    }

    if (pendingG)
    {
        const int count = takeCount();
        pendingG = false;
        if (key == Qt::Key_G && !modifiers.testFlag(Qt::ShiftModifier))
        {
            goToLine(count > 0 ? count : 1);
        }
        else if (key == Qt::Key_Asterisk || key == Qt::Key_NumberSign)
        {
            searchWordUnderCursor(key == Qt::Key_Asterisk, false);
        }
        else if (key == Qt::Key_V && modifiers.testFlag(Qt::ShiftModifier))
        {
            reselectVisual();
        }
        else
        {
            host->vimStateChanged();
        }
        return true;
    }

    if (key == Qt::Key_G)
    {
        if (modifiers.testFlag(Qt::ShiftModifier))
        {
            const int count = takeCount();
            goToLine(count > 0 ? count : -1);
        }
        else
        {
            pendingG = true;
            host->vimStateChanged();
        }
        return true;
    }

    if (key >= Qt::Key_1 && key <= Qt::Key_9)
    {
        count = qMin(MaxCount, count * 10 + (key - Qt::Key_0));
        hasCount = true;
        host->vimStateChanged();
        return true;
    }

    if (key == Qt::Key_0)
    {
        if (hasCount)
        {
            count = qMin(MaxCount, count * 10);
            host->vimStateChanged();
            return true;
        }
        takeCount();
        moveToLineStart(false);
        return true;
    }

    const bool shift = modifiers.testFlag(Qt::ShiftModifier);
    switch (key)
    {
    case Qt::Key_H:
        if (shift)
        {
            jumpViewport(0, qMax(1, takeCount()));
            return true;
        }
        for (int index = 0, count = qMax(1, takeCount()); index < count; ++index)
        {
            moveHorizontal(-1);
        }
        return true;
    case Qt::Key_M:
        if (shift)
        {
            jumpViewport(1, qMax(1, takeCount()));
            return true;
        }
        setMarkPending = true;
        return true;
    case Qt::Key_L:
        if (shift)
        {
            jumpViewport(2, qMax(1, takeCount()));
            return true;
        }
        for (int index = 0, count = qMax(1, takeCount()); index < count; ++index)
        {
            moveHorizontal(1);
        }
        return true;
    case Qt::Key_Space:
        for (int index = 0, count = qMax(1, takeCount()); index < count; ++index)
        {
            moveHorizontal(1);
        }
        return true;
    case Qt::Key_J:
        if (shift)
        {
            beginChange(event);
            const int count = hasCount ? qMax(1, takeCount()) : 2;
            joinLines(count);
            finishChange();
            return true;
        }
        moveVertical(1, qMax(1, takeCount()));
        return true;
    case Qt::Key_K:
        if (shift)
        {
            return true;
        }
        moveVertical(-1, qMax(1, takeCount()));
        return true;
    case Qt::Key_AsciiCircum:
        takeCount();
        moveToLineStart(true);
        return true;
    case Qt::Key_Dollar:
        takeCount();
        moveToLineEnd();
        return true;
    case Qt::Key_W:
        if (shift)
        {
            return true;
        }
        {
            const int count = qMax(1, takeCount());
            setCursorPosition(wordForwardPosition(host->vimCursor().position(), count), true);
        }
        return true;
    case Qt::Key_B:
        if (shift)
        {
            return true;
        }
        {
            const int count = qMax(1, takeCount());
            setCursorPosition(wordBackwardPosition(host->vimCursor().position(), count), true);
        }
        return true;
    case Qt::Key_E:
        if (shift)
        {
            return true;
        }
        {
            const int count = qMax(1, takeCount());
            setCursorPosition(wordEndPosition(host->vimCursor().position(), count), true);
        }
        return true;
    case Qt::Key_I:
        beginChange(event);
        takeCount();
        if (shift)
        {
            setCursorPosition(firstNonBlankPosition(host->vimCursor().position()), true);
        }
        enterInsert();
        if (mode != SuVimMode::Mode::Insert)
        {
            abortChange();
        }
        return true;
    case Qt::Key_A:
        beginChange(event);
        takeCount();
        if (shift)
        {
            const QTextBlock block = host->vimCursor().block();
            setCursorPosition(block.position() + block.text().size(), true);
        }
        else
        {
            QTextCursor cursor = host->vimCursor();
            const QTextBlock block = cursor.block();
            const int lineEnd = block.position() + block.text().size();
            if (cursor.position() < lineEnd)
            {
                setCursorPosition(cursor.position() + 1, true);
            }
        }
        enterInsert();
        if (mode != SuVimMode::Mode::Insert)
        {
            abortChange();
        }
        return true;
    case Qt::Key_O:
        beginChange(event);
        takeCount();
        if (!host->vimReadOnly())
        {
            beginInsertUndoSession();
            host->vimOpenLine(shift);
            enterInsert();
        }
        if (mode != SuVimMode::Mode::Insert)
        {
            abortChange();
        }
        return true;
    case Qt::Key_D:
    case Qt::Key_C:
    case Qt::Key_Y:
        if (shift)
        {
            if (key == Qt::Key_D)
            {
                beginChange(event);
                applyOperator(Operator::Delete, Span { host->vimCursor().position(),
                                                       lineEndPosition(host->vimCursor().position()), false, true });
                finishChange();
            }
            else if (key == Qt::Key_C)
            {
                beginChange(event);
                applyOperator(Operator::Change, Span { host->vimCursor().position(),
                                                       lineEndPosition(host->vimCursor().position()), false, true });
                if (mode == SuVimMode::Mode::Insert)
                {
                    // The insert session is part of the same change; Esc finishes it.
                }
                else
                {
                    abortChange();
                }
            }
            else
            {
                applyOperator(Operator::Yank, currentLineSpan(1));
            }
            return true;
        }
        if (key == Qt::Key_D || key == Qt::Key_C)
        {
            beginChange(event);
        }
        else
        {
            abortChange();
        }
        startOperator(key == Qt::Key_D ? Operator::Delete : (key == Qt::Key_C ? Operator::Change : Operator::Yank));
        if (mode != SuVimMode::Mode::OperatorPending)
        {
            abortChange();
        }
        return true;
    case Qt::Key_X:
        beginChange(event);
        if (shift)
        {
            const QTextCursor cursor = host->vimCursor();
            const int start = qMax(lineStartPosition(cursor.position()), cursor.position() - qMax(1, takeCount()));
            applyOperator(Operator::Delete, Span { start, cursor.position(), false, start < cursor.position() });
        }
        else
        {
            deleteCharacters(qMax(1, takeCount()));
        }
        finishChange();
        return true;
    case Qt::Key_S:
        beginChange(event);
        if (shift)
        {
            applyOperator(Operator::Change, currentLineSpan(1));
        }
        else
        {
            changeCharacters(qMax(1, takeCount()));
        }
        if (mode != SuVimMode::Mode::Insert)
        {
            abortChange();
        }
        return true;
    case Qt::Key_P:
        beginChange(event);
        takeCount();
        putRegister(!shift);
        finishChange();
        return true;
    case Qt::Key_R:
        if (shift)
        {
            beginChange(event);
            enterReplace();
            if (mode != SuVimMode::Mode::Replace)
            {
                abortChange();
            }
            return true;
        }
        beginChange(event);
        replaceCount = qMax(1, takeCount());
        pendingReplace = true;
        return true;
    case Qt::Key_Period:
        repeatLastChange();
        return true;
    case Qt::Key_Q:
        if (shift)
        {
            return true;
        }
        macroPending = MacroAction::Record;
        host->vimStateChanged();
        return true;
    case Qt::Key_At:
        macroCount = qMax(1, takeCount());
        macroPending = MacroAction::Execute;
        host->vimStateChanged();
        return true;
    case Qt::Key_U:
        takeCount();
        undoChange();
        return true;
    case Qt::Key_Colon:
        takeCount();
        startCommandLine(QLatin1Char { ':' });
        return true;
    case Qt::Key_Slash:
        takeCount();
        startCommandLine(QLatin1Char { '/' });
        return true;
    case Qt::Key_Question:
        takeCount();
        startCommandLine(QLatin1Char { '?' });
        return true;
    case Qt::Key_N:
        takeCount();
        searchNext(!shift);
        return true;
    case Qt::Key_Asterisk:
        searchWordUnderCursor(true);
        return true;
    case Qt::Key_NumberSign:
        searchWordUnderCursor(false);
        return true;
    case Qt::Key_Apostrophe:
        jumpMarkPending = true;
        jumpMarkLinewise = true;
        return true;
    case Qt::Key_QuoteLeft:
        jumpMarkPending = true;
        jumpMarkLinewise = false;
        return true;
    case Qt::Key_V:
        takeCount();
        abortChange();
        startVisual(shift);
        return true;
    case Qt::Key_QuoteDbl:
        startRegisterPending();
        return true;
    case Qt::Key_F:
        findKind = shift ? 2 : 0;
        findCount = qMax(1, takeCount());
        findPending = true;
        return true;
    case Qt::Key_T:
        findKind = shift ? 3 : 1;
        findCount = qMax(1, takeCount());
        findPending = true;
        return true;
    case Qt::Key_Semicolon:
        repeatFind(false);
        return true;
    case Qt::Key_Comma:
        repeatFind(true);
        return true;
    case Qt::Key_Percent:
    {
        const int target = matchingBracketPosition(host->vimCursor().position());
        if (target >= 0)
        {
            setCursorPosition(target, true);
        }
        return true;
    }
    case Qt::Key_Greater:
        if (shift)
        {
            beginChange(event);
            indentPending = 1;
            indentCount = qMax(1, takeCount());
            return true;
        }
        return true;
    case Qt::Key_Less:
        if (shift)
        {
            beginChange(event);
            indentPending = -1;
            indentCount = qMax(1, takeCount());
            return true;
        }
        return true;
    case Qt::Key_Z:
        if (shift)
        {
            return true;
        }
        pendingZ = true;
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    {
        moveVertical(1, qMax(1, takeCount()));
        const QTextBlock block = host->vimCursor().block();
        setCursorPosition(firstNonBlankPosition(block.position()), true);
        return true;
    }
    case Qt::Key_Backspace:
        moveHorizontal(-1);
        return true;
    case Qt::Key_Left:
        moveHorizontal(-1);
        return true;
    case Qt::Key_Right:
        moveHorizontal(1);
        return true;
    case Qt::Key_Up:
        moveVertical(-1, 1);
        return true;
    case Qt::Key_Down:
        moveVertical(1, 1);
        return true;
    case Qt::Key_Home:
        moveToLineStart(false);
        return true;
    case Qt::Key_End:
        moveToLineEnd();
        return true;
    case Qt::Key_Delete:
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
    case Qt::Key_Insert:
        // Consumed so an unused key never reaches the editor as text in Normal mode.
        return true;
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
        return false;
    default:
        // Any other printable key is a Vim command. Swallowing it
        // is what keeps Normal mode from typing the character into the document.
        return !event->text().isEmpty();
    }
}

bool SuVimModePrivate::handleOperatorKey(QKeyEvent* event)
{
    if (recordingChange && !replaying)
    {
        recordChange(event);
    }

    const int key = event->key();
    if (key == Qt::Key_Escape)
    {
        abortChange();
        cancelOperator();
        return true;
    }
    if (event->modifiers().testFlag(Qt::ControlModifier) || event->modifiers().testFlag(Qt::AltModifier))
    {
        abortChange();
        cancelOperator();
        return false;
    }

    if (textObjectPending)
    {
        const Operator op = vimOperator;
        const QChar object = event->text().isEmpty() ? QChar {} : event->text().at(0);
        const Span span = textObjectSpan(object, textObjectInner, host->vimCursor().position());
        if (span.valid)
        {
            applyOperator(op, span);
            if (op != Operator::Change || mode != SuVimMode::Mode::Insert)
            {
                finishChange();
            }
        }
        else
        {
            abortChange();
        }
        finishOperator();
        return true;
    }

    if (key == Qt::Key_Percent)
    {
        const Operator op = vimOperator;
        const int start = host->vimCursor().position();
        const int target = matchingBracketPosition(start);
        if (target >= 0)
        {
            const Span span { qMin(start, target), qMax(start, target) + 1, false, true };
            applyOperator(op, span);
            if (op != Operator::Change || mode != SuVimMode::Mode::Insert)
            {
                finishChange();
            }
        }
        else
        {
            abortChange();
        }
        finishOperator();
        return true;
    }

    if (operatorFindPending)
    {
        const Operator op = vimOperator;
        const QChar target = event->text().isEmpty() ? QChar {} : event->text().at(0);
        const Span span = operatorFindSpan(operatorFindKind, target, operatorFindCount);
        if (span.valid)
        {
            applyOperator(op, span);
            if (op != Operator::Change || mode != SuVimMode::Mode::Insert)
            {
                finishChange();
            }
        }
        else
        {
            abortChange();
        }
        operatorFindPending = false;
        finishOperator();
        return true;
    }

    if (key == Qt::Key_F || key == Qt::Key_T)
    {
        operatorFindKind = (key == Qt::Key_F ? (event->modifiers().testFlag(Qt::ShiftModifier) ? 2 : 0) :
                                               (event->modifiers().testFlag(Qt::ShiftModifier) ? 3 : 1));
        operatorFindCount = qMax(1, takeCount()) * qMax(1, operatorCount);
        operatorFindPending = true;
        return true;
    }
    if (key == Qt::Key_Semicolon || key == Qt::Key_Comma)
    {
        if (lastFindKind < 0)
        {
            abortChange();
            finishOperator();
            return true;
        }
        int kind = lastFindKind;
        if (key == Qt::Key_Comma)
        {
            kind = kind == 0 ? 2 : (kind == 2 ? 0 : (kind == 1 ? 3 : 1));
        }
        const int count = qMax(1, takeCount()) * qMax(1, operatorCount);
        const Span span = operatorFindSpan(kind, lastFindChar, count);
        if (span.valid)
        {
            applyOperator(vimOperator, span);
            if (vimOperator != Operator::Change || mode != SuVimMode::Mode::Insert)
            {
                finishChange();
            }
        }
        else
        {
            abortChange();
        }
        finishOperator();
        return true;
    }

    if (key >= Qt::Key_1 && key <= Qt::Key_9)
    {
        count = qMin(MaxCount, count * 10 + (key - Qt::Key_0));
        hasCount = true;
        host->vimStateChanged();
        return true;
    }
    if (key == Qt::Key_0 && hasCount)
    {
        count = qMin(MaxCount, count * 10);
        return true;
    }

    if (pendingG)
    {
        pendingG = false;
        const Operator op = vimOperator;
        if (key == Qt::Key_G)
        {
            const QTextBlock current = host->vimCursor().block();
            const QTextBlock first = document()->firstBlock();
            Span span;
            span.start = first.position();
            span.end = current.position() + current.length();
            span.linewise = true;
            span.valid = true;
            applyOperator(op, span);
            if (op != Operator::Change || mode != SuVimMode::Mode::Insert)
            {
                finishChange();
            }
        }
        else
        {
            abortChange();
        }
        finishOperator();
        return true;
    }
    if (key == Qt::Key_G && !event->modifiers().testFlag(Qt::ShiftModifier))
    {
        pendingG = true;
        return true;
    }

    if (key == Qt::Key_I && !event->modifiers().testFlag(Qt::ShiftModifier))
    {
        textObjectPending = true;
        textObjectInner = true;
        return true;
    }
    if (key == Qt::Key_A && !event->modifiers().testFlag(Qt::ShiftModifier))
    {
        textObjectPending = true;
        textObjectInner = false;
        return true;
    }

    if ((key == Qt::Key_D && vimOperator == Operator::Delete) ||
        (key == Qt::Key_C && vimOperator == Operator::Change) || (key == Qt::Key_Y && vimOperator == Operator::Yank))
    {
        const Operator op = vimOperator;
        applyOperator(op, currentLineSpan(operatorCount));
        if (op != Operator::Change || mode != SuVimMode::Mode::Insert)
        {
            finishChange();
        }
        finishOperator();
        return true;
    }

    const Operator op = vimOperator;
    const int motionCount = qMax(1, takeCount()) * qMax(1, operatorCount);
    // cw is Vim's special case: it changes to the end of the word, not through the trailing
    // whitespace that dw would consume.
    const Span span = (op == Operator::Change && key == Qt::Key_W && !event->modifiers().testFlag(Qt::ShiftModifier)) ?
                          Span { host->vimCursor().position(),
                                 qMin(lineEndPosition(host->vimCursor().position()),
                                      wordEndPosition(host->vimCursor().position(), motionCount) + 1),
                                 false, true } :
                          operatorMotionSpan(event, motionCount);
    if (span.valid)
    {
        applyOperator(op, span);
        if (op != Operator::Change || mode != SuVimMode::Mode::Insert)
        {
            finishChange();
        }
    }
    else
    {
        abortChange();
    }
    finishOperator();
    return true;
}

bool SuVimModePrivate::handleVisualKey(QKeyEvent* event)
{
    if (!host)
    {
        return false;
    }

    const int key = event->key();
    const Qt::KeyboardModifiers modifiers = event->modifiers();
    if (key == Qt::Key_Escape)
    {
        finishVisual();
        return true;
    }
    if (key == Qt::Key_BracketLeft && modifiers.testFlag(Qt::ControlModifier) &&
        !modifiers.testFlag(Qt::ShiftModifier) && !modifiers.testFlag(Qt::AltModifier))
    {
        finishVisual();
        return true;
    }
    if (modifiers.testFlag(Qt::AltModifier) || modifiers.testFlag(Qt::MetaModifier) ||
        modifiers.testFlag(Qt::ControlModifier))
    {
        return false;
    }

    if (pendingG)
    {
        pendingG = false;
        if (key == Qt::Key_G && !modifiers.testFlag(Qt::ShiftModifier))
        {
            visualActive = firstNonBlankPosition(document()->firstBlock().position());
            wantedColumn = 0;
            updateVisualSelection();
        }
        else
        {
            host->vimStateChanged();
        }
        return true;
    }
    if (key == Qt::Key_G)
    {
        if (modifiers.testFlag(Qt::ShiftModifier))
        {
            const QTextBlock last = document()->lastBlock();
            visualActive = firstNonBlankPosition(last.position());
            wantedColumn = 0;
            updateVisualSelection();
        }
        else
        {
            pendingG = true;
            host->vimStateChanged();
        }
        return true;
    }

    if (key >= Qt::Key_1 && key <= Qt::Key_9)
    {
        count = qMin(MaxCount, count * 10 + (key - Qt::Key_0));
        hasCount = true;
        host->vimStateChanged();
        return true;
    }
    if (key == Qt::Key_0 && hasCount)
    {
        count = qMin(MaxCount, count * 10);
        return true;
    }

    if (visualTextObjectPending)
    {
        const QChar object = event->text().isEmpty() ? QChar {} : event->text().at(0);
        const Span span = textObjectSpan(object, visualTextObjectInner, visualActive);
        if (span.valid)
        {
            visualAnchor = span.start;
            visualActive = span.end - 1;
            wantedColumn = 0;
            updateVisualSelection();
        }
        visualTextObjectPending = false;
        return true;
    }

    const bool shift = modifiers.testFlag(Qt::ShiftModifier);
    switch (key)
    {
    case Qt::Key_QuoteDbl:
        startRegisterPending();
        return true;
    case Qt::Key_F:
        findKind = shift ? 2 : 0;
        findCount = qMax(1, takeCount());
        findPending = true;
        return true;
    case Qt::Key_T:
        findKind = shift ? 3 : 1;
        findCount = qMax(1, takeCount());
        findPending = true;
        return true;
    case Qt::Key_Semicolon:
        repeatFind(false);
        return true;
    case Qt::Key_Comma:
        repeatFind(true);
        return true;
    case Qt::Key_Percent:
    {
        const int target = matchingBracketPosition(visualActive);
        if (target >= 0)
        {
            visualActive = target;
            updateVisualSelection();
        }
        return true;
    }
    case Qt::Key_Greater:
        if (shift)
        {
            applyVisualIndent(false);
            return true;
        }
        return true;
    case Qt::Key_Less:
        if (shift)
        {
            applyVisualIndent(true);
            return true;
        }
        return true;
    case Qt::Key_O:
        qSwap(visualAnchor, visualActive);
        updateVisualSelection();
        return true;
    case Qt::Key_V:
        if (shift != visualLinewise)
        {
            visualLinewise = shift;
            setMode(shift ? SuVimMode::Mode::VisualLine : SuVimMode::Mode::Visual);
            updateVisualSelection();
        }
        else
        {
            finishVisual();
        }
        return true;
    case Qt::Key_H:
        moveVisualActive(qMax(lineStartPosition(visualActive), visualActive - qMax(1, takeCount())));
        return true;
    case Qt::Key_L:
    {
        const int lineEnd = lineEndPosition(visualActive);
        const int last = qMax(lineStartPosition(visualActive), lineEnd - 1);
        moveVisualActive(qMin(last, visualActive + qMax(1, takeCount())));
        return true;
    }
    case Qt::Key_Space:
    {
        const int lineStart = lineStartPosition(visualActive);
        const int last = qMax(lineStart, lineEndPosition(visualActive) - 1);
        moveVisualActive(qMin(last, visualActive + qMax(1, takeCount())));
        return true;
    }
    case Qt::Key_J:
    {
        const int wanted = wantedColumn >= 0 ? wantedColumn : visualActive - lineStartPosition(visualActive);
        moveVisualActive(verticalPosition(visualActive, 1, qMax(1, takeCount()), wanted));
        wantedColumn = wanted;
        return true;
    }
    case Qt::Key_K:
    {
        const int wanted = wantedColumn >= 0 ? wantedColumn : visualActive - lineStartPosition(visualActive);
        moveVisualActive(verticalPosition(visualActive, -1, qMax(1, takeCount()), wanted));
        wantedColumn = wanted;
        return true;
    }
    case Qt::Key_AsciiCircum:
        takeCount();
        moveVisualActive(firstNonBlankPosition(visualActive));
        return true;
    case Qt::Key_Dollar:
        takeCount();
        moveVisualActive(qMax(lineStartPosition(visualActive), lineEndPosition(visualActive) - 1));
        return true;
    case Qt::Key_W:
        moveVisualActive(wordForwardPosition(visualActive, qMax(1, takeCount())));
        return true;
    case Qt::Key_B:
        moveVisualActive(wordBackwardPosition(visualActive, qMax(1, takeCount())));
        return true;
    case Qt::Key_E:
        moveVisualActive(wordEndPosition(visualActive, qMax(1, takeCount())));
        return true;
    case Qt::Key_I:
        visualTextObjectPending = true;
        visualTextObjectInner = true;
        return true;
    case Qt::Key_A:
        visualTextObjectPending = true;
        visualTextObjectInner = false;
        return true;
    case Qt::Key_D:
    case Qt::Key_X:
        applyVisualOperator(Operator::Delete);
        return true;
    case Qt::Key_C:
        applyVisualOperator(Operator::Change);
        return true;
    case Qt::Key_Y:
        applyVisualOperator(Operator::Yank);
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    {
        const int wanted = wantedColumn >= 0 ? wantedColumn : visualActive - lineStartPosition(visualActive);
        moveVisualActive(verticalPosition(visualActive, 1, qMax(1, takeCount()), wanted));
        wantedColumn = wanted;
        return true;
    }
    case Qt::Key_Backspace:
    case Qt::Key_Left:
        moveVisualActive(qMax(lineStartPosition(visualActive), visualActive - 1));
        return true;
    case Qt::Key_Right:
        moveVisualActive(
            qMin(qMax(lineStartPosition(visualActive), lineEndPosition(visualActive) - 1), visualActive + 1));
        return true;
    case Qt::Key_Up:
        wantedColumn = wantedColumn >= 0 ? wantedColumn : visualActive - lineStartPosition(visualActive);
        moveVisualActive(verticalPosition(visualActive, -1, 1, wantedColumn));
        return true;
    case Qt::Key_Down:
        wantedColumn = wantedColumn >= 0 ? wantedColumn : visualActive - lineStartPosition(visualActive);
        moveVisualActive(verticalPosition(visualActive, 1, 1, wantedColumn));
        return true;
    case Qt::Key_Home:
        moveVisualActive(lineStartPosition(visualActive));
        return true;
    case Qt::Key_End:
        moveVisualActive(qMax(lineStartPosition(visualActive), lineEndPosition(visualActive) - 1));
        return true;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        return true;
    default:
        return !event->text().isEmpty();
    }
}

bool SuVimModePrivate::handleBlockKey(QKeyEvent* event)
{
    const int key = event->key();
    const Qt::KeyboardModifiers modifiers = event->modifiers();
    if (key == Qt::Key_Escape || (key == Qt::Key_BracketLeft && modifiers.testFlag(Qt::ControlModifier) &&
                                  !modifiers.testFlag(Qt::ShiftModifier)))
    {
        const QTextBlock block = document()->findBlockByNumber(blockActiveLine);
        const int position = block.position() + qMin(blockActiveColumn, block.text().size());
        clearBlockSelection();
        setMode(SuVimMode::Mode::Normal);
        setCursorPosition(position, true);
        return true;
    }
    if (modifiers.testFlag(Qt::AltModifier) || modifiers.testFlag(Qt::MetaModifier) ||
        modifiers.testFlag(Qt::ControlModifier))
    {
        return false;
    }

    if (pendingG)
    {
        pendingG = false;
        if (key == Qt::Key_G && !modifiers.testFlag(Qt::ShiftModifier))
        {
            blockActiveLine = 0;
            blockActiveColumn = 0;
            updateBlockSelection();
        }
        return true;
    }
    if (key == Qt::Key_G)
    {
        if (modifiers.testFlag(Qt::ShiftModifier))
        {
            blockActiveLine = document()->blockCount() - 1;
            blockActiveColumn = 0;
            updateBlockSelection();
        }
        else
        {
            pendingG = true;
        }
        return true;
    }
    if (key >= Qt::Key_1 && key <= Qt::Key_9)
    {
        count = qMin(MaxCount, count * 10 + (key - Qt::Key_0));
        hasCount = true;
        return true;
    }
    if (key == Qt::Key_0 && hasCount)
    {
        count = qMin(MaxCount, count * 10);
        return true;
    }

    const int count = qMax(1, takeCount());
    const QTextBlock activeBlock = document()->findBlockByNumber(blockActiveLine);
    const int activeLength = activeBlock.text().size();
    switch (key)
    {
    case Qt::Key_H:
    case Qt::Key_Left:
        blockActiveColumn = qMax(0, blockActiveColumn - count);
        wantedColumn = blockActiveColumn;
        updateBlockSelection();
        return true;
    case Qt::Key_L:
    case Qt::Key_Right:
        blockActiveColumn = qMin(qMax(0, activeLength - 1), blockActiveColumn + count);
        wantedColumn = blockActiveColumn;
        updateBlockSelection();
        return true;
    case Qt::Key_J:
    case Qt::Key_Down:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        wantedColumn = wantedColumn >= 0 ? wantedColumn : blockActiveColumn;
        blockActiveLine = qMin(document()->blockCount() - 1, blockActiveLine + count);
        {
            const QTextBlock block = document()->findBlockByNumber(blockActiveLine);
            blockActiveColumn = qMin(wantedColumn, block.text().size());
        }
        updateBlockSelection();
        return true;
    case Qt::Key_K:
    case Qt::Key_Up:
        wantedColumn = wantedColumn >= 0 ? wantedColumn : blockActiveColumn;
        blockActiveLine = qMax(0, blockActiveLine - count);
        {
            const QTextBlock block = document()->findBlockByNumber(blockActiveLine);
            blockActiveColumn = qMin(wantedColumn, block.text().size());
        }
        updateBlockSelection();
        return true;
    case Qt::Key_0:
        blockActiveColumn = 0;
        updateBlockSelection();
        return true;
    case Qt::Key_AsciiCircum:
    case Qt::Key_Home:
        blockActiveColumn = firstNonBlankPosition(activeBlock.position()) - activeBlock.position();
        updateBlockSelection();
        return true;
    case Qt::Key_Dollar:
    case Qt::Key_End:
        blockActiveColumn = qMax(0, activeLength - 1);
        updateBlockSelection();
        return true;
    case Qt::Key_W:
        moveBlockTo(wordForwardPosition(activeBlock.position() + blockActiveColumn, count));
        return true;
    case Qt::Key_B:
        moveBlockTo(wordBackwardPosition(activeBlock.position() + blockActiveColumn, count));
        return true;
    case Qt::Key_E:
        moveBlockTo(wordEndPosition(activeBlock.position() + blockActiveColumn, count));
        return true;
    case Qt::Key_O:
        qSwap(blockAnchorLine, blockActiveLine);
        qSwap(blockAnchorColumn, blockActiveColumn);
        updateBlockSelection();
        return true;
    case Qt::Key_I:
        startBlockInsert(false);
        return true;
    case Qt::Key_A:
        startBlockInsert(true);
        return true;
    case Qt::Key_D:
    case Qt::Key_X:
    case Qt::Key_Delete:
        applyBlockOperator(Operator::Delete);
        return true;
    case Qt::Key_C:
        applyBlockOperator(Operator::Change);
        return true;
    case Qt::Key_Y:
        applyBlockOperator(Operator::Yank);
        return true;
    case Qt::Key_Greater:
        if (modifiers.testFlag(Qt::ShiftModifier))
        {
            const int firstLine = qMin(blockAnchorLine, blockActiveLine);
            const int lastLine = qMax(blockAnchorLine, blockActiveLine);
            const QTextBlock first = document()->findBlockByNumber(firstLine);
            const QTextBlock last = document()->findBlockByNumber(lastLine);
            QTextCursor cursor { document() };
            cursor.setPosition(first.position());
            cursor.setPosition(last.position() + last.text().size(), QTextCursor::KeepAnchor);
            host->vimSetCursor(cursor);
            host->vimIndentSelection(false);
            clearBlockSelection();
            setMode(SuVimMode::Mode::Normal);
            setCursorPosition(firstNonBlankPosition(first.position()), true);
            return true;
        }
        return true;
    case Qt::Key_Less:
        if (modifiers.testFlag(Qt::ShiftModifier))
        {
            const int firstLine = qMin(blockAnchorLine, blockActiveLine);
            const int lastLine = qMax(blockAnchorLine, blockActiveLine);
            const QTextBlock first = document()->findBlockByNumber(firstLine);
            const QTextBlock last = document()->findBlockByNumber(lastLine);
            QTextCursor cursor { document() };
            cursor.setPosition(first.position());
            cursor.setPosition(last.position() + last.text().size(), QTextCursor::KeepAnchor);
            host->vimSetCursor(cursor);
            host->vimIndentSelection(true);
            clearBlockSelection();
            setMode(SuVimMode::Mode::Normal);
            setCursorPosition(firstNonBlankPosition(first.position()), true);
            return true;
        }
        return true;
    default:
        return true;
    }
}

void SuVimModePrivate::rememberVisualMarks()
{
    if (visualAnchor < 0 || visualActive < 0)
    {
        return;
    }
    visualMarkStart = qMin(visualAnchor, visualActive);
    visualMarkEnd = qMax(visualAnchor, visualActive);
    visualMarkLinewise = visualLinewise;
}

void SuVimModePrivate::reselectVisual()
{
    if (!host || visualMarkStart < 0 || visualMarkEnd < 0)
    {
        return;
    }
    visualAnchor = qBound(0, visualMarkStart, documentEnd());
    visualActive = qBound(0, visualMarkEnd, documentEnd());
    visualLinewise = visualMarkLinewise;
    visualTextObjectPending = false;
    wantedColumn = visualActive - lineStartPosition(visualActive);
    setMode(visualLinewise ? SuVimMode::Mode::VisualLine : SuVimMode::Mode::Visual);
    wantedColumn = visualActive - lineStartPosition(visualActive);
    updateVisualSelection();
}

void SuVimModePrivate::startBlockVisual()
{
    if (!host)
    {
        return;
    }
    const QTextCursor cursor = host->vimCursor();
    blockAnchorLine = cursor.blockNumber();
    blockAnchorColumn = cursor.positionInBlock();
    blockActiveLine = blockAnchorLine;
    blockActiveColumn = blockAnchorColumn;
    wantedColumn = blockAnchorColumn;
    setMode(SuVimMode::Mode::VisualBlock);
    updateBlockSelection();
}

void SuVimModePrivate::updateBlockSelection()
{
    if (!host)
    {
        return;
    }
    host->vimSetBlockSelection(blockAnchorLine, blockAnchorColumn, blockActiveLine, blockActiveColumn);
    const QTextBlock block = document()->findBlockByNumber(blockActiveLine);
    const int position = block.position() + qMin(blockActiveColumn, block.text().size());
    setCursorPosition(position, true);
}

void SuVimModePrivate::clearBlockSelection()
{
    if (host)
    {
        host->vimClearBlockSelection();
    }
}

void SuVimModePrivate::applyBlockOperator(Operator op)
{
    QTextDocument* doc = document();
    if (!doc || !host)
    {
        return;
    }
    if (op != Operator::Yank && host->vimReadOnly())
    {
        host->vimMessage(QStringLiteral("E45: 'readonly' option is set"));
        return;
    }

    const int firstLine = qMin(blockAnchorLine, blockActiveLine);
    const int lastLine = qMax(blockAnchorLine, blockActiveLine);
    const int firstColumn = qMin(blockAnchorColumn, blockActiveColumn);
    const int lastColumn = qMax(blockAnchorColumn, blockActiveColumn);

    QStringList chunks;
    for (int line = firstLine; line <= lastLine; ++line)
    {
        const QTextBlock block = doc->findBlockByNumber(line);
        const int length = block.text().size();
        const int start = qMin(firstColumn, length);
        const int end = qMin(lastColumn + 1, length);
        chunks.append(end > start ? block.text().mid(start, end - start) : QString());
    }
    const QString text = chunks.join(QLatin1Char { '\n' });

    if (op == Operator::Yank)
    {
        storeRegister(text, false, false);
        clearBlockSelection();
        setMode(SuVimMode::Mode::Normal);
        const QTextBlock block = doc->findBlockByNumber(firstLine);
        setCursorPosition(block.position() + qMin(firstColumn, block.text().size()), true);
        return;
    }

    if (op != Operator::Yank)
    {
        const QTextBlock anchorBlock = doc->findBlockByNumber(firstLine);
        undoAnchor = anchorBlock.position() + qMin(firstColumn, anchorBlock.text().size());
    }
    if (op == Operator::Change)
    {
        beginInsertUndoSession();
    }
    QTextCursor edit { doc };
    edit.beginEditBlock();
    for (int line = lastLine; line >= firstLine; --line)
    {
        const QTextBlock block = doc->findBlockByNumber(line);
        const int length = block.text().size();
        const int start = qMin(firstColumn, length);
        const int end = qMin(lastColumn + 1, length);
        if (end <= start)
        {
            continue;
        }
        edit.setPosition(block.position() + start);
        edit.setPosition(block.position() + end, QTextCursor::KeepAnchor);
        edit.removeSelectedText();
    }
    edit.endEditBlock();
    storeRegister(text, false, op != Operator::Yank);

    const QTextBlock firstBlock = doc->findBlockByNumber(firstLine);
    const int caret = firstBlock.position() + qMin(firstColumn, firstBlock.text().size());
    clearBlockSelection();
    if (op == Operator::Change)
    {
        blockInsert = true;
        blockInsertColumn = qMin(firstColumn, firstBlock.text().size());
        blockInsertFirstLine = firstLine;
        blockInsertLastLine = lastLine;
        blockInsertOriginal = firstBlock.text();
        setCursorPosition(caret, true);
        enterInsert();
    }
    else
    {
        setMode(SuVimMode::Mode::Normal);
        setCursorPosition(caret, true);
    }
}

void SuVimModePrivate::startBlockInsert(bool append)
{
    if (!host || host->vimReadOnly())
    {
        return;
    }
    const int firstLine = qMin(blockAnchorLine, blockActiveLine);
    const int lastLine = qMax(blockAnchorLine, blockActiveLine);
    const int firstColumn = qMin(blockAnchorColumn, blockActiveColumn);
    const int lastColumn = qMax(blockAnchorColumn, blockActiveColumn);
    const QTextBlock firstBlock = document()->findBlockByNumber(firstLine);
    const int column =
        append ? qMin(lastColumn + 1, firstBlock.text().size()) : qMin(firstColumn, firstBlock.text().size());

    blockInsert = true;
    blockInsertColumn = column;
    blockInsertFirstLine = firstLine;
    blockInsertLastLine = lastLine;
    blockInsertOriginal = firstBlock.text();
    clearBlockSelection();
    setCursorPosition(firstBlock.position() + column, true);
    enterInsert();
}

void SuVimModePrivate::finishBlockInsert()
{
    if (!blockInsert)
    {
        return;
    }
    blockInsert = false;
    QTextDocument* doc = document();
    if (!doc || !host)
    {
        return;
    }
    const QTextBlock firstBlock = doc->findBlockByNumber(blockInsertFirstLine);
    if (!firstBlock.isValid())
    {
        return;
    }
    const QString current = firstBlock.text();
    QString inserted;
    if (current.size() > blockInsertOriginal.size())
    {
        inserted = current.mid(blockInsertColumn, current.size() - blockInsertOriginal.size());
    }

    if (!inserted.isEmpty())
    {
        QTextCursor edit { doc };
        edit.beginEditBlock();
        for (int line = blockInsertFirstLine + 1; line <= blockInsertLastLine; ++line)
        {
            const QTextBlock block = doc->findBlockByNumber(line);
            if (!block.isValid())
            {
                break;
            }
            edit.setPosition(block.position() + qMin(blockInsertColumn, block.text().size()));
            edit.insertText(inserted);
        }
        edit.endEditBlock();
    }
    const QTextBlock finalBlock = doc->findBlockByNumber(blockInsertFirstLine);
    const int caret = finalBlock.position() + qMin(blockInsertColumn + inserted.size(), finalBlock.text().size());
    setCursorPosition(caret, true);
}

void SuVimModePrivate::moveBlockTo(int position)
{
    const QTextBlock block = document()->findBlock(position);
    if (!block.isValid())
    {
        return;
    }
    blockActiveLine = block.blockNumber();
    blockActiveColumn = qBound(0, position - block.position(), block.text().size());
    updateBlockSelection();
}

void SuVimModePrivate::startVisual(bool linewise)
{
    if (!host)
    {
        return;
    }
    const QTextCursor cursor = host->vimCursor();
    visualAnchor = cursor.position();
    visualActive = cursor.position();
    visualLinewise = linewise;
    visualTextObjectPending = false;
    wantedColumn = cursor.positionInBlock();
    setMode(linewise ? SuVimMode::Mode::VisualLine : SuVimMode::Mode::Visual);
    wantedColumn = cursor.positionInBlock();
    updateVisualSelection();
}

void SuVimModePrivate::updateVisualSelection()
{
    if (!host || visualAnchor < 0 || visualActive < 0)
    {
        return;
    }
    QTextDocument* doc = document();
    if (!doc)
    {
        return;
    }

    const int first = qMin(visualAnchor, visualActive);
    const int last = qMax(visualAnchor, visualActive);
    int start = first;
    int end = last;
    if (visualLinewise)
    {
        const QTextBlock firstBlock = doc->findBlock(first);
        const QTextBlock lastBlock = doc->findBlock(last);
        start = firstBlock.position();
        end = qMin(doc->characterCount() - 1, lastBlock.position() + lastBlock.length());
    }
    else
    {
        end = qMin(lineEndPosition(last), last + 1);
    }

    QTextCursor cursor { doc };
    cursor.setPosition(qBound(0, start, documentEnd()));
    cursor.setPosition(qBound(0, end, documentEnd()), QTextCursor::KeepAnchor);
    host->vimSetCursor(cursor);
}

void SuVimModePrivate::finishVisual()
{
    if (!host)
    {
        return;
    }
    rememberVisualMarks();
    QTextCursor cursor = host->vimCursor();
    cursor.clearSelection();
    cursor.setPosition(qBound(0, visualActive >= 0 ? visualActive : cursor.position(), documentEnd()));
    host->vimSetCursor(cursor);
    visualAnchor = -1;
    visualActive = -1;
    visualTextObjectPending = false;
    setMode(SuVimMode::Mode::Normal);
}

void SuVimModePrivate::moveVisualActive(int position)
{
    visualActive = qBound(0, position, documentEnd());
    wantedColumn = visualActive - lineStartPosition(visualActive);
    updateVisualSelection();
}

SuVimModePrivate::Span SuVimModePrivate::visualSelectionSpan() const
{
    if (visualAnchor < 0 || visualActive < 0)
    {
        return {};
    }
    QTextDocument* doc = document();
    if (!doc)
    {
        return {};
    }
    const int first = qMin(visualAnchor, visualActive);
    const int last = qMax(visualAnchor, visualActive);
    if (visualLinewise)
    {
        const QTextBlock firstBlock = doc->findBlock(first);
        const QTextBlock lastBlock = doc->findBlock(last);
        return Span { firstBlock.position(), qMin(doc->characterCount() - 1, lastBlock.position() + lastBlock.length()),
                      true, true };
    }
    const int start = first;
    const int end = qMin(lineEndPosition(last), last + 1);
    return Span { start, end, false, end > start };
}

void SuVimModePrivate::applyVisualOperator(Operator op)
{
    const Span span = visualSelectionSpan();
    rememberVisualMarks();
    visualAnchor = -1;
    visualActive = -1;
    visualTextObjectPending = false;
    if (span.valid)
    {
        applyOperator(op, span);
    }
    if (mode != SuVimMode::Mode::Insert)
    {
        setMode(SuVimMode::Mode::Normal);
    }
}

void SuVimModePrivate::setMode(SuVimMode::Mode theMode)
{
    if (mode == theMode)
    {
        return;
    }

    mode = theMode;
    pendingG = false;
    count = 0;
    hasCount = false;
    if (mode == SuVimMode::Mode::Normal)
    {
        updateWantedColumn();
    }
    else
    {
        wantedColumn = -1;
    }
    if (host)
    {
        host->vimStateChanged();
    }
}

void SuVimModePrivate::beginInsertUndoSession()
{
    if (insertUndoActive)
    {
        return;
    }
    if (host)
    {
        undoAnchor = host->vimCursor().position();
    }
    insertUndoStart = host ? host->vimUndoSteps() : 0;
    insertUndoStartText = document() ? document()->toPlainText() : QString();
    insertUndoActive = true;
    groupedRedoPending = false;
}

void SuVimModePrivate::endInsertUndoSession()
{
    if (!insertUndoActive)
    {
        return;
    }
    insertUndoActive = false;
    insertUndoEnd = host ? host->vimUndoSteps() : insertUndoStart;
    insertUndoCount = qMax(0, insertUndoEnd - insertUndoStart);
    insertUndoEndText = document() ? document()->toPlainText() : QString();
}

void SuVimModePrivate::undoChange()
{
    if (!host)
    {
        return;
    }
    const int current = host->vimUndoSteps();
    if (insertUndoCount > 0 && current == insertUndoEnd)
    {
        groupedRedoPending = true;
        int guard = 0;
        do
        {
            host->vimUndo();
            ++guard;
        } while (document() && document()->toPlainText() != insertUndoStartText &&
                 host->vimUndoSteps() > insertUndoStart && guard <= insertUndoCount + 4);
        insertUndoCount = 0;
    }
    else
    {
        host->vimUndo();
        insertUndoCount = 0;
        groupedRedoPending = false;
    }
    if (undoAnchor >= 0 && document())
    {
        setCursorPosition(qBound(0, undoAnchor, documentEnd()), true);
    }
    undoAnchor = -1;
}

void SuVimModePrivate::redoChange()
{
    if (!host)
    {
        return;
    }
    if (groupedRedoPending)
    {
        groupedRedoPending = false;
        int guard = 0;
        do
        {
            host->vimRedo();
            ++guard;
        } while (document() && document()->toPlainText() != insertUndoEndText && host->vimUndoSteps() < insertUndoEnd &&
                 guard <= insertUndoCount + 4);
        return;
    }
    host->vimRedo();
}

void SuVimModePrivate::enterInsert()
{
    if (!host || host->vimReadOnly())
    {
        return;
    }

    beginInsertUndoSession();
    QTextCursor cursor = host->vimCursor();
    cursor.clearSelection();
    host->vimSetCursor(cursor);
    setMode(SuVimMode::Mode::Insert);
}

void SuVimModePrivate::leaveInsert()
{
    if (!host)
    {
        return;
    }

    // Vim leaves Insert with the caret on the last inserted character, not after it.
    QTextCursor cursor = host->vimCursor();
    cursor.clearSelection();
    const QTextBlock block = cursor.block();
    if (cursor.position() > block.position())
    {
        cursor.movePosition(QTextCursor::Left);
        host->vimSetCursor(cursor);
    }
    endInsertUndoSession();
    setMode(SuVimMode::Mode::Normal);
}

QTextDocument* SuVimModePrivate::document() const
{
    return host ? host->vimDocument() : nullptr;
}

int SuVimModePrivate::documentEnd() const
{
    QTextDocument* doc = document();
    return doc ? qMax(0, doc->characterCount() - 1) : 0;
}

QChar SuVimModePrivate::characterAt(int position) const
{
    QTextDocument* doc = document();
    if (!doc || position < 0 || position >= doc->characterCount())
    {
        return {};
    }
    return doc->characterAt(position);
}

bool SuVimModePrivate::isWordCharacter(QChar character)
{
    return character.isLetterOrNumber() || character == QLatin1Char { '_' };
}

int SuVimModePrivate::characterClass(QChar character)
{
    if (character.isNull() || character.isSpace() || character == QChar(0x2029))
    {
        return 0;
    }
    return isWordCharacter(character) ? 1 : 2;
}

int SuVimModePrivate::firstNonBlankColumn(const QTextBlock& block)
{
    const QString text = block.text();
    int column = 0;
    while (column < text.size() && text.at(column).isSpace())
    {
        ++column;
    }
    return column;
}

int SuVimModePrivate::lineStartPosition(int position) const
{
    QTextDocument* doc = document();
    return doc ? doc->findBlock(qBound(0, position, documentEnd())).position() : 0;
}

int SuVimModePrivate::lineEndPosition(int position) const
{
    QTextDocument* doc = document();
    if (!doc)
    {
        return 0;
    }
    const QTextBlock block = doc->findBlock(qBound(0, position, documentEnd()));
    return block.isValid() ? block.position() + block.text().size() : 0;
}

int SuVimModePrivate::firstNonBlankPosition(int position) const
{
    QTextDocument* doc = document();
    if (!doc)
    {
        return 0;
    }
    const QTextBlock block = doc->findBlock(qBound(0, position, documentEnd()));
    return block.isValid() ? block.position() + firstNonBlankColumn(block) : 0;
}

int SuVimModePrivate::wordForwardPosition(int position, int count) const
{
    const int end = documentEnd();
    int current = qBound(0, position, end);
    for (int step = 0; step < count && current < end; ++step)
    {
        const int startClass = characterClass(characterAt(current));
        if (startClass != 0)
        {
            while (current < end && characterClass(characterAt(current)) == startClass)
            {
                ++current;
            }
        }
        while (current < end && characterClass(characterAt(current)) == 0)
        {
            ++current;
        }
    }
    return current;
}

int SuVimModePrivate::wordBackwardPosition(int position, int count) const
{
    int current = qBound(0, position, documentEnd());
    for (int step = 0; step < count && current > 0; ++step)
    {
        --current;
        while (current > 0 && characterClass(characterAt(current)) == 0)
        {
            --current;
        }
        const int wordClass = characterClass(characterAt(current));
        if (wordClass != 0)
        {
            while (current > 0 && characterClass(characterAt(current - 1)) == wordClass)
            {
                --current;
            }
        }
    }
    return current;
}

int SuVimModePrivate::wordEndPosition(int position, int count) const
{
    const int end = documentEnd();
    int current = qBound(0, position, end);
    for (int step = 0; step < count && current < end; ++step)
    {
        ++current;
        while (current < end && characterClass(characterAt(current)) == 0)
        {
            ++current;
        }
        const int wordClass = characterClass(characterAt(current));
        if (wordClass != 0)
        {
            while (current < end && characterClass(characterAt(current + 1)) == wordClass)
            {
                ++current;
            }
        }
    }
    return current;
}

int SuVimModePrivate::verticalPosition(int position, int direction, int count, int wantedColumn) const
{
    if (!host)
    {
        return position;
    }

    QTextBlock block = document()->findBlock(qBound(0, position, documentEnd()));
    for (int index = 0; index < count; ++index)
    {
        QTextBlock target = direction > 0 ? block.next() : block.previous();
        while (target.isValid() && !target.isVisible())
        {
            target = direction > 0 ? target.next() : target.previous();
        }
        if (!target.isValid())
        {
            break;
        }
        block = target;
    }
    if (!block.isValid())
    {
        return position;
    }

    const QString text = block.text();
    const int lastColumn = text.isEmpty() ? 0 : text.size() - 1;
    return block.position() + qMin(wantedColumn, lastColumn);
}

void SuVimModePrivate::setCursorPosition(int position, bool updateWanted)
{
    if (!host)
    {
        return;
    }

    QTextCursor cursor = host->vimCursor();
    cursor.setPosition(qBound(0, position, documentEnd()));
    cursor.clearSelection();
    host->vimSetCursor(cursor);
    if (updateWanted)
    {
        wantedColumn = cursor.positionInBlock();
    }
}

void SuVimModePrivate::moveHorizontal(int direction)
{
    const QTextCursor current = host->vimCursor();
    const QTextBlock block = current.block();
    const QString text = block.text();
    const int lastColumn = text.isEmpty() ? 0 : text.size() - 1;
    int column = qBound(0, current.positionInBlock(), lastColumn);
    column = direction < 0 ? qMax(0, column - 1) : qMin(lastColumn, column + 1);
    setCursorPosition(block.position() + column, true);
}

void SuVimModePrivate::moveVertical(int direction, int count)
{
    if (!host)
    {
        return;
    }
    const QTextCursor current = host->vimCursor();
    const int wanted = wantedColumn >= 0 ? wantedColumn : current.positionInBlock();
    setCursorPosition(verticalPosition(current.position(), direction, count, wanted), false);
    wantedColumn = wanted;
}

void SuVimModePrivate::moveToLineStart(bool firstNonBlank)
{
    const int position = host->vimCursor().position();
    setCursorPosition(firstNonBlank ? firstNonBlankPosition(position) : lineStartPosition(position), true);
}

void SuVimModePrivate::moveToLineEnd()
{
    const int position = host->vimCursor().position();
    const QTextBlock block = document()->findBlock(position);
    const int lastColumn = block.text().isEmpty() ? 0 : block.text().size() - 1;
    setCursorPosition(block.position() + lastColumn, true);
}

void SuVimModePrivate::goToLine(int lineNumber)
{
    QTextDocument* doc = document();
    if (!doc)
    {
        return;
    }
    const int lastNumber = qMax(0, doc->blockCount() - 1);
    const int targetNumber = lineNumber < 0 ? lastNumber : qBound(0, lineNumber - 1, lastNumber);
    const QTextBlock target = doc->findBlockByNumber(targetNumber);
    if (target.isValid())
    {
        const int position = target.position() + firstNonBlankColumn(target);
        const int current = host->vimCursor().position();
        if (position != current)
        {
            recordJump(current);
            previousJump = current;
            jumpCurrent = position;
        }
        setCursorPosition(position, true);
    }
}

int SuVimModePrivate::takeCount()
{
    const int cnt = hasCount ? qBound(1, count, MaxCount) : 0;
    count = 0;
    hasCount = false;
    return cnt;
}

void SuVimModePrivate::updateWantedColumn()
{
    if (!host)
    {
        return;
    }
    const QTextCursor cursor = host->vimCursor();
    wantedColumn = cursor.block().isValid() ? cursor.positionInBlock() : -1;
}

// -----------------------------------------------------------------------------
// Operators, text objects, registers
// -----------------------------------------------------------------------------

void SuVimModePrivate::startOperator(Operator op)
{
    if (!host)
    {
        return;
    }
    if (op != Operator::Yank && host->vimReadOnly())
    {
        return;
    }
    vimOperator = op;
    operatorCount = qMax(1, takeCount());
    textObjectPending = false;
    operatorFindPending = false;
    pendingG = false;
    setMode(SuVimMode::Mode::OperatorPending);
}

void SuVimModePrivate::finishOperator()
{
    vimOperator = Operator::None;
    operatorCount = 0;
    textObjectPending = false;
    operatorFindPending = false;
    pendingG = false;
    count = 0;
    hasCount = false;
    if (mode == SuVimMode::Mode::OperatorPending)
    {
        setMode(SuVimMode::Mode::Normal);
    }
}

void SuVimModePrivate::cancelOperator()
{
    finishOperator();
}

SuVimModePrivate::Span SuVimModePrivate::currentLineSpan(int count) const
{
    QTextDocument* doc = document();
    if (!doc)
    {
        return {};
    }
    const QTextBlock current = host->vimCursor().block();
    QTextBlock last = current;
    for (int index = 1; index < count; ++index)
    {
        if (!last.next().isValid())
        {
            break;
        }
        last = last.next();
    }
    return Span { current.position(), last.position() + last.length(), true, true };
}

SuVimModePrivate::Span SuVimModePrivate::operatorMotionSpan(QKeyEvent* event, int count) const
{
    QTextDocument* doc = document();
    if (!doc || !host)
    {
        return {};
    }

    const QTextCursor cursor = host->vimCursor();
    const int start = cursor.position();
    const int key = event->key();
    const QTextBlock block = cursor.block();

    switch (key)
    {
    case Qt::Key_H:
        return Span { qMax(lineStartPosition(start), start - count), start, false, start > lineStartPosition(start) };
    case Qt::Key_L:
        return Span { start, qMin(lineEndPosition(start), start + count), false, lineEndPosition(start) > start };
    case Qt::Key_W:
        return Span { start, wordForwardPosition(start, count), false, true };
    case Qt::Key_B:
        return Span { wordBackwardPosition(start, count), start, false, true };
    case Qt::Key_E:
        return Span { start, qMin(lineEndPosition(start), wordEndPosition(start, count) + 1), false, true };
    case Qt::Key_0:
        return Span { lineStartPosition(start), start, false, start > lineStartPosition(start) };
    case Qt::Key_AsciiCircum:
    {
        const int column = firstNonBlankPosition(start);
        return Span { column, start, false, start > column };
    }
    case Qt::Key_Dollar:
        return Span { start, lineEndPosition(start), false, lineEndPosition(start) > start };
    case Qt::Key_J:
    case Qt::Key_K:
    {
        QTextBlock target = block;
        for (int index = 0; index < count; ++index)
        {
            QTextBlock next = key == Qt::Key_J ? target.next() : target.previous();
            while (next.isValid() && !next.isVisible())
            {
                next = key == Qt::Key_J ? next.next() : next.previous();
            }
            if (!next.isValid())
            {
                break;
            }
            target = next;
        }
        if (target == block)
        {
            return {};
        }
        const int first = qMin(block.position(), target.position());
        const int last = qMax(block.position(), target.position());
        const QTextBlock lastBlock = doc->findBlock(last);
        return Span { first, lastBlock.position() + lastBlock.length(), true, true };
    }
    case Qt::Key_G:
        if (event->modifiers().testFlag(Qt::ShiftModifier))
        {
            const QTextBlock last = doc->lastBlock();
            return Span { block.position(), last.position() + last.length(), true, true };
        }
        return {};
    default:
        return {};
    }
}

SuVimModePrivate::Span SuVimModePrivate::textObjectSpan(QChar object, bool inner, int position) const
{
    QTextDocument* doc = document();
    if (!doc || !host)
    {
        return {};
    }

    const int lineStart = lineStartPosition(position);
    const int lineEnd = lineEndPosition(position);

    if (object == QLatin1Char { 'w' })
    {
        int start = position;
        if (start >= lineEnd)
        {
            start = qMax(lineStart, lineEnd - 1);
        }
        int wordClass = characterClass(characterAt(start));
        if (wordClass == 0)
        {
            while (start < lineEnd && characterClass(characterAt(start)) == 0)
            {
                ++start;
            }
            wordClass = characterClass(characterAt(start));
        }
        if (wordClass == 0)
        {
            return {};
        }
        int end = start;
        while (start > lineStart && characterClass(characterAt(start - 1)) == wordClass)
        {
            --start;
        }
        while (end + 1 < lineEnd && characterClass(characterAt(end + 1)) == wordClass)
        {
            ++end;
        }
        ++end;
        if (!inner)
        {
            while (end < lineEnd && characterAt(end).isSpace())
            {
                ++end;
            }
            if (end == start)
            {
                while (start > lineStart && characterAt(start - 1).isSpace())
                {
                    --start;
                }
            }
        }
        return Span { start, end, false, end > start };
    }

    if (object == QLatin1Char { '(' } || object == QLatin1Char { ')' } || object == QLatin1Char { 'b' })
    {
        return [&]() -> Span
        {
            int depth = 0;
            int open = -1;
            for (int index = position; index >= 0; --index)
            {
                const QChar character = characterAt(index);
                if (character == QLatin1Char { ')' })
                {
                    ++depth;
                }
                else if (character == QLatin1Char { '(' })
                {
                    if (depth == 0)
                    {
                        open = index;
                        break;
                    }
                    --depth;
                }
            }
            if (open < 0)
            {
                return {};
            }
            depth = 0;
            for (int index = open + 1; index < doc->characterCount(); ++index)
            {
                const QChar character = characterAt(index);
                if (character == QLatin1Char { '(' })
                {
                    ++depth;
                }
                else if (character == QLatin1Char { ')' })
                {
                    if (depth == 0)
                    {
                        return inner ? Span { open + 1, index, false, index > open + 1 } :
                                       Span { open, index + 1, false, true };
                    }
                    --depth;
                }
            }
            return {};
        }();
    }

    if (object == QLatin1Char { '[' } || object == QLatin1Char { ']' })
    {
        return [&]() -> Span
        {
            int depth = 0;
            int open = -1;
            for (int index = position; index >= 0; --index)
            {
                const QChar character = characterAt(index);
                if (character == QLatin1Char { ']' })
                {
                    ++depth;
                }
                else if (character == QLatin1Char { '[' })
                {
                    if (depth == 0)
                    {
                        open = index;
                        break;
                    }
                    --depth;
                }
            }
            if (open < 0)
            {
                return {};
            }
            depth = 0;
            for (int index = open + 1; index < doc->characterCount(); ++index)
            {
                const QChar character = characterAt(index);
                if (character == QLatin1Char { '[' })
                {
                    ++depth;
                }
                else if (character == QLatin1Char { ']' })
                {
                    if (depth == 0)
                    {
                        return inner ? Span { open + 1, index, false, index > open + 1 } :
                                       Span { open, index + 1, false, true };
                    }
                    --depth;
                }
            }
            return {};
        }();
    }

    if (object == QLatin1Char { '{' } || object == QLatin1Char { '}' })
    {
        return [&]() -> Span
        {
            int depth = 0;
            int open = -1;
            for (int index = position; index >= 0; --index)
            {
                const QChar character = characterAt(index);
                if (character == QLatin1Char { '}' })
                {
                    ++depth;
                }
                else if (character == QLatin1Char { '{' })
                {
                    if (depth == 0)
                    {
                        open = index;
                        break;
                    }
                    --depth;
                }
            }
            if (open < 0)
            {
                return {};
            }
            depth = 0;
            for (int index = open + 1; index < doc->characterCount(); ++index)
            {
                const QChar character = characterAt(index);
                if (character == QLatin1Char { '{' })
                {
                    ++depth;
                }
                else if (character == QLatin1Char { '}' })
                {
                    if (depth == 0)
                    {
                        return inner ? Span { open + 1, index, false, index > open + 1 } :
                                       Span { open, index + 1, false, true };
                    }
                    --depth;
                }
            }
            return {};
        }();
    }

    if (object == QLatin1Char { '"' } || object == QLatin1Char { '\'' })
    {
        const QString line = doc->toPlainText().mid(lineStart, lineEnd - lineStart);
        const int column = position - lineStart;
        QList<int> quotes;
        for (int index = 0; index < line.size(); ++index)
        {
            if (line.at(index) != object)
            {
                continue;
            }
            int backslashes = 0;
            for (int before = index - 1; before >= 0 && line.at(before) == QLatin1Char { '\\' }; --before)
            {
                ++backslashes;
            }
            if (backslashes % 2 == 0)
            {
                quotes.append(index);
            }
        }
        for (int index = 0; index + 1 < quotes.size(); index += 2)
        {
            const int open = quotes.at(index);
            const int close = quotes.at(index + 1);
            if (column >= open && column <= close)
            {
                return inner ? Span { lineStart + open + 1, lineStart + close, false, close > open + 1 } :
                               Span { lineStart + open, lineStart + close + 1, false, true };
            }
        }
        return {};
    }

    return {};
}

bool SuVimModePrivate::applyOperator(Operator op, const Span& span)
{
    QTextDocument* doc = document();
    if (!doc || !host || !span.valid || span.start < 0 || span.end < span.start)
    {
        return false;
    }
    if (op != Operator::Yank && host->vimReadOnly())
    {
        host->vimMessage(QStringLiteral("E45: 'readonly' option is set"));
        return false;
    }

    const int start = qBound(0, span.start, documentEnd());
    const int end = qBound(start, span.end, doc->characterCount() - 1);
    const QString plain = doc->toPlainText();
    const int contentEnd = span.linewise && end > start && plain.at(end - 1) == QLatin1Char { '\n' } ? end - 1 : end;
    const QString text = plain.mid(start, qMax(0, contentEnd - start));
    if (op == Operator::Yank)
    {
        storeRegister(text, span.linewise, false);
        setCursorPosition(start, true);
        return true;
    }

    if (op != Operator::Yank)
    {
        undoAnchor = start;
    }
    if (op == Operator::Change)
    {
        beginInsertUndoSession();
    }
    QTextCursor cursor { doc };
    cursor.beginEditBlock();
    cursor.setPosition(start);
    cursor.setPosition(span.linewise && op == Operator::Delete ? end : contentEnd, QTextCursor::KeepAnchor);
    if (cursor.hasSelection())
    {
        cursor.removeSelectedText();
    }
    cursor.endEditBlock();
    storeRegister(text, span.linewise, op != Operator::Yank);

    if (op == Operator::Change)
    {
        setCursorPosition(start, true);
        enterInsert();
    }
    else
    {
        setCursorPosition(start, true);
        if (span.linewise)
        {
            const QTextBlock block = host->vimCursor().block();
            if (block.text().isEmpty() && block.position() == doc->characterCount() - 1 && block.previous().isValid())
            {
                // Deleting the last line leaves the cursor in the document's trailing empty
                // block; Vim puts it on the previous line so p/O behave as expected.
                setCursorPosition(block.previous().position(), true);
            }
        }
    }
    return true;
}

void SuVimModePrivate::startRegisterPending()
{
    registerPending = true;
}

bool SuVimModePrivate::handleRegisterKey(QKeyEvent* event)
{
    registerPending = false;
    if (event->key() == Qt::Key_Escape || event->text().isEmpty())
    {
        clearRegisterSelection();
        return true;
    }

    const QChar name = event->text().at(0);
    if (!name.isLetterOrNumber() && name != QLatin1Char { '_' } && name != QLatin1Char { '+' } &&
        name != QLatin1Char { '-' } && name != QLatin1Char { '*' })
    {
        clearRegisterSelection();
        return true;
    }
    registerName = name;
    if (recordingMacro)
    {
        recordMacroKey(event);
    }
    host->vimStateChanged();
    return true;
}

void SuVimModePrivate::clearRegisterSelection()
{
    registerName = QChar {};
}

void SuVimModePrivate::storeRegister(const QString& text, bool linewise, bool deleteOperation)
{
    const QChar name = registerName;
    clearRegisterSelection();

    // The black-hole vimRegister consumes the text without touching the unnamed vimRegister, the
    // numbered history or the clipboard.
    if (name == QLatin1Char { '_' })
    {
        return;
    }

    vimRegister = text;
    registerLinewise = linewise;
    registerValid = true;
    if (deleteOperation)
    {
        deleteRing.prepend(qMakePair(text, linewise));
        while (deleteRing.size() > 9)
        {
            deleteRing.removeLast();
        }
    }
    else
    {
        yankRegister = text;
        yankLinewise = linewise;
    }

    if (!name.isNull())
    {
        if (name == QLatin1Char { '+' } || name == QLatin1Char { '*' })
        {
            // The unnamed vimRegister already mirrors the clipboard policy; nothing else to do.
        }
        else if (name.isDigit())
        {
            // "0 is the yank vimRegister; the delete ring already holds the newest entry as "1.
        }
        else
        {
            const QChar slot = name.toLower();
            QString stored = text;
            bool storedLinewise = linewise;
            if (name.isUpper())
            {
                const QString previous = namedRegisters.value(slot);
                const bool previousLinewise = namedLinewise.value(slot, false);
                storedLinewise = previousLinewise || linewise;
                stored = previous;
                if (!stored.isEmpty() && storedLinewise)
                {
                    stored += QLatin1Char { '\n' };
                }
                stored += text;
            }
            namedRegisters.insert(slot, stored);
            namedLinewise.insert(slot, storedLinewise);
        }
    }

    if (QClipboard* clipboard = QGuiApplication::clipboard())
    {
        clipboard->setText(withClipboardNewline(text, linewise));
    }
}

QPair<QString, bool> SuVimModePrivate::registerForPut() const
{
    if (registerName.isNull())
    {
        return { vimRegister, registerLinewise };
    }

    const QChar name = registerName;
    if (name == QLatin1Char { '_' })
    {
        return {};
    }
    if (name == QLatin1Char { '+' } || name == QLatin1Char { '*' })
    {
        if (QClipboard* clipboard = QGuiApplication::clipboard())
        {
            QString text = clipboard->text();
            bool linewise = text.endsWith(QLatin1Char { '\n' });
            if (linewise)
            {
                text.chop(1);
            }
            return { text, linewise };
        }
        return {};
    }
    if (name == QLatin1Char { '0' })
    {
        return { yankRegister, yankLinewise };
    }
    if (name.isDigit())
    {
        const int index = name.digitValue() - 1;
        if (index >= 0 && index < deleteRing.size())
        {
            return deleteRing.at(index);
        }
        return {};
    }
    const QChar slot = name.toLower();
    return { namedRegisters.value(slot), namedLinewise.value(slot, false) };
}

void SuVimModePrivate::putRegister(bool after)
{
    if (!host || host->vimReadOnly() || (registerName.isNull() && !registerValid))
    {
        clearRegisterSelection();
        return;
    }

    undoAnchor = host->vimCursor().position();
    const QPair<QString, bool> selected = registerForPut();
    clearRegisterSelection();
    const QString text = selected.first;
    if (text.isEmpty())
    {
        return;
    }
    const bool linewise = selected.second;

    QTextDocument* doc = document();
    QTextCursor cursor { doc };
    cursor.beginEditBlock();
    int caret = host->vimCursor().position();
    if (linewise)
    {
        const QTextBlock block = doc->findBlock(caret);
        if (after)
        {
            const int lineEnd = block.position() + block.text().size();
            cursor.setPosition(lineEnd);
            cursor.insertText(QStringLiteral("\n") + text);
            caret = lineEnd + 1;
        }
        else
        {
            const int lineStart = block.position();
            cursor.setPosition(lineStart);
            cursor.insertText(text + QLatin1Char { '\n' });
            caret = lineStart;
        }
    }
    else
    {
        const int lineEnd = lineEndPosition(caret);
        const int position = after ? qMin(lineEnd, caret + 1) : caret;
        cursor.setPosition(position);
        cursor.insertText(text);
        caret = position + qMax(0, text.size() - 1);
    }
    cursor.endEditBlock();
    setCursorPosition(caret, true);
}

void SuVimModePrivate::deleteCharacters(int count)
{
    const int start = host->vimCursor().position();
    const int end = qMin(lineEndPosition(start), start + count);
    if (end > start)
    {
        applyOperator(Operator::Delete, Span { start, end, false, true });
    }
}

void SuVimModePrivate::changeCharacters(int count)
{
    const int start = host->vimCursor().position();
    const int end = qMin(lineEndPosition(start), start + count);
    if (end > start)
    {
        applyOperator(Operator::Change, Span { start, end, false, true });
    }
}

// -----------------------------------------------------------------------------
// Folds, brackets, indent and join
// -----------------------------------------------------------------------------

int SuVimModePrivate::matchingBracketPosition(int from) const
{
    QTextDocument* doc = document();
    if (!doc)
    {
        return -1;
    }
    static const QString opens = QStringLiteral("([{");
    static const QString closes = QStringLiteral(")]}");
    const int documentEnd = doc->characterCount() - 1;

    int position = qBound(0, from, documentEnd);
    QChar character = characterAt(position);
    int openIndex = opens.indexOf(character);
    int closeIndex = closes.indexOf(character);
    if (openIndex < 0 && closeIndex < 0)
    {
        const int lineEnd = lineEndPosition(position);
        int found = -1;
        for (int index = position; index < lineEnd; ++index)
        {
            const QChar candidate = characterAt(index);
            if (opens.contains(candidate) || closes.contains(candidate))
            {
                found = index;
                break;
            }
        }
        if (found < 0)
        {
            return -1;
        }
        position = found;
        character = characterAt(position);
        openIndex = opens.indexOf(character);
        closeIndex = closes.indexOf(character);
    }

    const bool forward = openIndex >= 0;
    const QChar open = forward ? opens.at(openIndex) : opens.at(closeIndex);
    const QChar close = forward ? closes.at(openIndex) : closes.at(closeIndex);
    int depth = 0;
    if (forward)
    {
        for (int index = position; index <= documentEnd; ++index)
        {
            const QChar candidate = characterAt(index);
            if (candidate == open)
            {
                ++depth;
            }
            else if (candidate == close)
            {
                --depth;
                if (depth == 0)
                {
                    return index;
                }
            }
        }
    }
    else
    {
        for (int index = position; index >= 0; --index)
        {
            const QChar candidate = characterAt(index);
            if (candidate == close)
            {
                ++depth;
            }
            else if (candidate == open)
            {
                --depth;
                if (depth == 0)
                {
                    return index;
                }
            }
        }
    }
    return -1;
}

void SuVimModePrivate::applyIndent(bool outdent, int count)
{
    if (!host || host->vimReadOnly())
    {
        abortChange();
        return;
    }
    QTextBlock first = host->vimCursor().block();
    QTextBlock last = first;
    for (int index = 1; index < qMax(1, count) && last.isValid(); ++index)
    {
        last = last.next();
    }
    if (!first.isValid() || !last.isValid())
    {
        abortChange();
        return;
    }

    undoAnchor = first.position();
    QTextCursor cursor { document() };
    cursor.setPosition(first.position());
    cursor.setPosition(last.position() + last.text().size(), QTextCursor::KeepAnchor);
    host->vimSetCursor(cursor);
    host->vimIndentSelection(outdent);
    setCursorPosition(firstNonBlankPosition(first.position()), true);
    finishChange();
}

void SuVimModePrivate::applyVisualIndent(bool outdent)
{
    if (!host)
    {
        return;
    }
    const int first = qMin(visualAnchor, visualActive);
    const int last = qMax(visualAnchor, visualActive);
    const int firstLine = lineStartPosition(first);
    const QTextBlock lastBlock = document()->findBlock(last);
    QTextCursor cursor { document() };
    cursor.setPosition(firstLine);
    cursor.setPosition(lastBlock.position() + lastBlock.text().size(), QTextCursor::KeepAnchor);
    host->vimSetCursor(cursor);
    host->vimIndentSelection(outdent);
    visualAnchor = -1;
    visualActive = -1;
    visualTextObjectPending = false;
    setMode(SuVimMode::Mode::Normal);
    setCursorPosition(firstNonBlankPosition(firstLine), true);
}

void SuVimModePrivate::joinLines(int count)
{
    if (!host || host->vimReadOnly() || count < 2)
    {
        return;
    }
    QTextBlock first = host->vimCursor().block();
    QTextBlock last = first;
    for (int index = 1; index < count && last.isValid(); ++index)
    {
        last = last.next();
    }
    if (!first.isValid() || !last.isValid() || first == last)
    {
        return;
    }

    QString joined = first.text();
    while (joined.endsWith(QLatin1Char { ' ' }))
    {
        joined.chop(1);
    }
    for (QTextBlock block = first.next(); block.isValid(); block = block.next())
    {
        const QString part = block.text().trimmed();
        if (!part.isEmpty())
        {
            if (!joined.isEmpty() && !joined.endsWith(QLatin1Char { ' ' }))
            {
                joined += QLatin1Char { ' ' };
            }
            joined += part;
        }
        if (block == last)
        {
            break;
        }
    }

    undoAnchor = first.position();
    QTextCursor cursor { document() };
    cursor.beginEditBlock();
    cursor.setPosition(first.position());
    cursor.setPosition(last.position() + last.text().size(), QTextCursor::KeepAnchor);
    cursor.insertText(joined);
    cursor.endEditBlock();
    setCursorPosition(first.position() + qMax(0, joined.size() - 1), true);
}

// -----------------------------------------------------------------------------
// Character search
// -----------------------------------------------------------------------------

bool SuVimModePrivate::handleFindKey(QKeyEvent* event)
{
    findPending = false;
    if (event->key() == Qt::Key_Escape || event->text().isEmpty())
    {
        return true;
    }
    if (recordingMacro && !replayingMacro)
    {
        recordMacroKey(event);
    }

    const QChar target = event->text().at(0);
    const bool visual = mode == SuVimMode::Mode::Visual || mode == SuVimMode::Mode::VisualLine;
    const int from = visual ? visualActive : host->vimCursor().position();
    const int position = findTarget(findKind, target, findCount, from);
    if (position < 0)
    {
        return true;
    }

    lastFindChar = target;
    lastFindKind = findKind;
    if (visual)
    {
        visualActive = position;
        updateVisualSelection();
    }
    else
    {
        setCursorPosition(position, true);
    }
    return true;
}

int SuVimModePrivate::findTarget(int kind, QChar target, int count, int from) const
{
    const int lineStart = lineStartPosition(from);
    const int lineEnd = lineEndPosition(from);
    int position = from;
    for (int step = 0; step < count; ++step)
    {
        int found = -1;
        if (kind == 0 || kind == 1)
        {
            for (int index = position + 1; index < lineEnd; ++index)
            {
                if (characterAt(index) == target)
                {
                    found = index;
                    break;
                }
            }
        }
        else
        {
            for (int index = position - 1; index >= lineStart; --index)
            {
                if (characterAt(index) == target)
                {
                    found = index;
                    break;
                }
            }
        }
        if (found < 0)
        {
            return -1;
        }
        position = found;
    }
    if (kind == 1)
    {
        return position - 1;
    }
    if (kind == 3)
    {
        return position + 1;
    }
    return position;
}

void SuVimModePrivate::repeatFind(bool reverse)
{
    const int count = qMax(1, takeCount());
    if (lastFindKind < 0)
    {
        return;
    }
    int kind = lastFindKind;
    if (reverse)
    {
        kind = kind == 0 ? 2 : (kind == 2 ? 0 : (kind == 1 ? 3 : 1));
    }
    const bool visual = mode == SuVimMode::Mode::Visual || mode == SuVimMode::Mode::VisualLine;
    const int from = visual ? visualActive : host->vimCursor().position();
    const int position = findTarget(kind, lastFindChar, count, from);
    if (position < 0)
    {
        return;
    }
    lastFindKind = kind;
    if (visual)
    {
        visualActive = position;
        updateVisualSelection();
    }
    else
    {
        setCursorPosition(position, true);
    }
}

SuVimModePrivate::Span SuVimModePrivate::operatorFindSpan(int kind, QChar target, int count) const
{
    const int start = host->vimCursor().position();
    const int position = findTarget(kind, target, count, start);
    if (position < 0)
    {
        return {};
    }
    switch (kind)
    {
    case 0:
        return Span { start, position + 1, false, position >= start };
    case 1:
        // findTarget already returns the character before the target for `t`.
        return Span { start, position + 1, false, position + 1 > start };
    case 2:
        return Span { position, start, false, position < start };
    case 3:
        // ... and the character after the target for `T`.
        return Span { position, start, false, position < start };
    default:
        return {};
    }
}

// -----------------------------------------------------------------------------
// Macros
// -----------------------------------------------------------------------------

void SuVimModePrivate::recordMacroKey(QKeyEvent* event)
{
    if (!recordingMacro || replayingMacro || replaying || !event)
    {
        return;
    }
    // ':' / '/' / '?' open the command line, whose QLineEdit keys do not pass through this
    // state machine; recording the opener would leave a half-command in the macro.
    if (mode == SuVimMode::Mode::Normal &&
        (event->key() == Qt::Key_Colon || event->key() == Qt::Key_Slash || event->key() == Qt::Key_Question))
    {
        return;
    }
    macroRecording.append(KeyStroke { event->key(), static_cast<int>(event->modifiers()), event->text() });
}

void SuVimModePrivate::stopMacro()
{
    if (!recordingMacro)
    {
        return;
    }
    if (!macroRecording.isEmpty())
    {
        macros.insert(macroRegister, macroRecording);
        lastMacro = macroRegister;
    }
    recordingMacro = false;
    macroRecording.clear();
    macroRegister = QChar {};
    host->vimStateChanged();
}

bool SuVimModePrivate::handleMacroRegister(QKeyEvent* event)
{
    const MacroAction action = macroPending;
    macroPending = MacroAction::None;
    registerPending = false;
    clearRegisterSelection();
    findPending = false;
    operatorFindPending = false;
    pendingZ = false;
    indentPending = 0;
    setMarkPending = false;
    jumpMarkPending = false;
    if (event->key() == Qt::Key_Escape)
    {
        host->vimStateChanged();
        return true;
    }

    QChar name = event->text().isEmpty() ? QChar {} : event->text().at(0).toLower();
    if (action == MacroAction::Execute && name == QLatin1Char { '@' })
    {
        name = lastMacro;
    }
    if (name < QLatin1Char { 'a' } || name > QLatin1Char { 'z' })
    {
        host->vimStateChanged();
        return true;
    }

    if (action == MacroAction::Record)
    {
        recordingMacro = true;
        macroRegister = name;
        macroRecording.clear();
        lastMacro = name;
    }
    else
    {
        // The @name command itself is part of an outer recording; its expansion is not.
        if (recordingMacro)
        {
            recordMacroKey(event);
        }
        executeMacro(name, macroCount);
    }
    host->vimStateChanged();
    return true;
}

void SuVimModePrivate::executeMacro(QChar name, int repeat)
{
    if (!host)
    {
        return;
    }
    const auto found = macros.constFind(name);
    if (found == macros.constEnd() || found.value().isEmpty() || macroDepth > 100)
    {
        return;
    }
    QWidget* input = host->vimInputWidget();
    if (!input)
    {
        return;
    }

    const QList<KeyStroke> keys = found.value();
    ++macroDepth;
    const bool wasReplaying = replayingMacro;
    replayingMacro = true;
    for (int iteration = 0; iteration < qMax(1, repeat); ++iteration)
    {
        for (const KeyStroke& stroke : keys)
        {
            QKeyEvent event { QEvent::KeyPress, stroke.key, Qt::KeyboardModifiers(stroke.modifiers), stroke.text };
            QCoreApplication::sendEvent(input, &event);
        }
    }
    replayingMacro = wasReplaying;
    --macroDepth;
}

// -----------------------------------------------------------------------------
// Repeat the last change
// -----------------------------------------------------------------------------

void SuVimModePrivate::beginChange(QKeyEvent* event)
{
    if (replaying || !event)
    {
        return;
    }
    recordedChange.clear();
    recordingChange = true;
    recordChange(event);
}

void SuVimModePrivate::recordChange(QKeyEvent* event)
{
    if (!recordingChange || replaying || !event)
    {
        return;
    }
    recordedChange.append(KeyStroke { event->key(), static_cast<int>(event->modifiers()), event->text() });
}

void SuVimModePrivate::finishChange()
{
    if (!recordingChange || replaying)
    {
        return;
    }
    if (!recordedChange.isEmpty())
    {
        lastChange = recordedChange;
        hasLastChange = true;
    }
    recordingChange = false;
    recordedChange.clear();
}

void SuVimModePrivate::abortChange()
{
    recordingChange = false;
    recordedChange.clear();
}

void SuVimModePrivate::repeatLastChange()
{
    const int repeat = qMax(1, takeCount());
    if (!host || replaying || !hasLastChange || lastChange.isEmpty())
    {
        return;
    }
    QWidget* input = host->vimInputWidget();
    if (!input)
    {
        return;
    }

    // Replay the recorded key events through the normal editor path, so auto-pair,
    // auto-indent and the Vim state machine behave exactly as they did for the original
    // change. Recording is suppressed while replaying to keep the last change stable.
    replaying = true;
    for (int iteration = 0; iteration < repeat; ++iteration)
    {
        for (const KeyStroke& stroke : lastChange)
        {
            QKeyEvent event { QEvent::KeyPress, stroke.key, Qt::KeyboardModifiers(stroke.modifiers), stroke.text };
            QCoreApplication::sendEvent(input, &event);
        }
    }
    replaying = false;
}

// -----------------------------------------------------------------------------
// Search and command line
// -----------------------------------------------------------------------------

void SuVimModePrivate::startCommandLine(QChar prefix)
{
    if (!host)
    {
        return;
    }
    abortChange();
    mode = SuVimMode::Mode::CommandLine;
    host->vimShowCommandLine(prefix);
    host->vimStateChanged();
}

void SuVimModePrivate::executeSearch(const QString& pattern, bool forward)
{
    QString search = pattern;
    if (search.isEmpty())
    {
        search = lastSearch;
    }
    if (search.isEmpty())
    {
        host->vimMessage(QStringLiteral("E35: No previous regular expression"));
        return;
    }

    lastSearch = search;
    lastSearchForward = forward;
    lastSearchWholeWords = false;
    const int origin = host->vimCursor().position();
    if (!host->vimSearch(search, forward, false))
    {
        host->vimMessage(QStringLiteral("E486: Pattern not found: %1").arg(search));
        return;
    }
    if (host->vimCursor().position() != origin)
    {
        recordJump(origin);
        previousJump = origin;
        jumpCurrent = host->vimCursor().position();
    }
}

bool SuVimModePrivate::handleSetMarkKey(QKeyEvent* event)
{
    setMarkPending = false;
    if (event->key() == Qt::Key_Escape || event->text().isEmpty())
    {
        return true;
    }
    const QChar name = event->text().at(0);
    if (name < QLatin1Char { 'a' } || name > QLatin1Char { 'z' })
    {
        return true;
    }
    marks.insert(name, host->vimCursor().position());
    if (recordingMacro && !replayingMacro)
    {
        recordMacroKey(event);
    }
    return true;
}

bool SuVimModePrivate::handleJumpMarkKey(QKeyEvent* event)
{
    const bool linewise = jumpMarkLinewise;
    jumpMarkPending = false;
    if (event->key() == Qt::Key_Escape || event->text().isEmpty())
    {
        return true;
    }
    const QChar name = event->text().at(0);
    if (name == QLatin1Char { '\'' } || name == QLatin1Char { '`' })
    {
        if (recordingMacro && !replayingMacro)
        {
            recordMacroKey(event);
        }
        if (previousJump >= 0)
        {
            jumpToPosition(previousJump, linewise);
        }
        return true;
    }
    const auto found = marks.constFind(name);
    if (found == marks.constEnd())
    {
        host->vimMessage(QStringLiteral("E20: Mark not set"));
        return true;
    }
    if (recordingMacro && !replayingMacro)
    {
        recordMacroKey(event);
    }
    jumpToPosition(found.value(), linewise);
    return true;
}

void SuVimModePrivate::jumpToPosition(int position, bool linewise)
{
    if (!host || position < 0)
    {
        return;
    }
    const int current = host->vimCursor().position();
    int target = qBound(0, position, documentEnd());
    if (linewise)
    {
        target = firstNonBlankPosition(document()->findBlock(target).position());
    }
    if (target != current)
    {
        recordJump(current);
        previousJump = current;
        jumpCurrent = target;
    }
    setCursorPosition(target, true);
}

void SuVimModePrivate::recordJump(int position)
{
    if (jumpIndex < jumpList.size())
    {
        jumpList = jumpList.mid(0, jumpIndex);
    }
    jumpList.append(position);
    jumpIndex = jumpList.size();
}

void SuVimModePrivate::jumpBack()
{
    if (jumpIndex <= 0 || jumpList.isEmpty())
    {
        return;
    }
    --jumpIndex;
    const int position = qBound(0, jumpIndex < jumpList.size() ? jumpList.at(jumpIndex) : jumpCurrent, documentEnd());
    setCursorPosition(position, true);
}

void SuVimModePrivate::jumpForward()
{
    if (jumpIndex >= jumpList.size())
    {
        return;
    }
    ++jumpIndex;
    const int position = qBound(0, jumpIndex < jumpList.size() ? jumpList.at(jumpIndex) : jumpCurrent, documentEnd());
    setCursorPosition(position, true);
}

void SuVimModePrivate::jumpViewport(int where, int count)
{
    if (!host)
    {
        return;
    }
    int line = host->vimViewportLine(where);
    if (line < 0)
    {
        return;
    }
    if (where == 0)
    {
        line += qMax(0, count - 1);
    }
    else if (where == 2)
    {
        line -= qMax(0, count - 1);
    }
    line = qBound(0, line, document()->blockCount() - 1);
    const QTextBlock block = document()->findBlockByNumber(line);
    if (block.isValid())
    {
        jumpToPosition(block.position() + firstNonBlankColumn(block), true);
    }
}

void SuVimModePrivate::searchWordUnderCursor(bool forward, bool wholeWords)
{
    if (!host)
    {
        return;
    }
    const int count = qMax(1, takeCount());
    const QTextCursor currentCursor = host->vimCursor();
    const int position = currentCursor.hasSelection() ? currentCursor.selectionStart() : currentCursor.position();
    int start = position;
    int end = position;
    QTextDocument* doc = document();
    if (!doc || !isWordCharacter(characterAt(position)))
    {
        host->vimMessage(QStringLiteral("E348: No string under cursor"));
        return;
    }
    while (start > 0 && isWordCharacter(characterAt(start - 1)))
    {
        --start;
    }
    const int lineEnd = lineEndPosition(position);
    while (end < lineEnd && isWordCharacter(characterAt(end)))
    {
        ++end;
    }
    const QString word = doc->toPlainText().mid(start, end - start);
    if (word.isEmpty())
    {
        host->vimMessage(QStringLiteral("E348: No string under cursor"));
        return;
    }

    QTextCursor cursor { doc };
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    host->vimSetCursor(cursor);

    lastSearch = word;
    lastSearchForward = forward;
    lastSearchWholeWords = wholeWords;
    for (int iteration = 0; iteration < count; ++iteration)
    {
        if (!host->vimSearch(word, forward, wholeWords))
        {
            host->vimMessage(QStringLiteral("E486: Pattern not found: %1").arg(word));
            return;
        }
    }
    if (host->vimCursor().position() != position)
    {
        recordJump(position);
        previousJump = position;
        jumpCurrent = host->vimCursor().position();
    }
}

void SuVimModePrivate::searchNext(bool sameDirection)
{
    if (lastSearch.isEmpty())
    {
        host->vimMessage(QStringLiteral("E35: No previous regular expression"));
        return;
    }
    const bool forward = sameDirection ? lastSearchForward : !lastSearchForward;
    const int origin = host->vimCursor().position();
    if (!host->vimSearch(lastSearch, forward, lastSearchWholeWords))
    {
        host->vimMessage(QStringLiteral("E486: Pattern not found: %1").arg(lastSearch));
        return;
    }
    if (host->vimCursor().position() != origin)
    {
        recordJump(origin);
        previousJump = origin;
        jumpCurrent = host->vimCursor().position();
    }
}

void SuVimModePrivate::executeEx(const QString& command)
{
    QString text = command.trimmed();
    if (text.isEmpty())
    {
        return;
    }
    if (text.startsWith(QLatin1Char { ':' }))
    {
        text.remove(0, 1);
    }

    if (text == QStringLiteral("w"))
    {
        QString error;
        if (!host->vimSave(&error))
        {
            host->vimMessage(error.isEmpty() ? QStringLiteral("E212: Can't open file for writing") : error);
        }
        return;
    }
    if (text.startsWith(QLatin1String { "w " }) || text.startsWith(QLatin1String { "saveas " }) ||
        text.startsWith(QLatin1String { "sav " }))
    {
        const int prefixLength =
            text.startsWith(QLatin1Char { 'w' }) ? 2 : (text.startsWith(QLatin1String { "saveas" }) ? 7 : 4);
        const QString path = text.mid(prefixLength).trimmed();
        QString error;
        if (path.isEmpty() || !host->vimSaveAs(path, &error))
        {
            host->vimMessage(error.isEmpty() ? QStringLiteral("E212: Can't open file for writing") : error);
        }
        return;
    }
    if (text == QStringLiteral("q") || text == QStringLiteral("q!"))
    {
        host->vimRequestClose();
        return;
    }
    if (text == QStringLiteral("wq") || text == QStringLiteral("x"))
    {
        QString error;
        if (!host->vimSave(&error))
        {
            host->vimMessage(error.isEmpty() ? QStringLiteral("E212: Can't open file for writing") : error);
            return;
        }
        host->vimRequestClose();
        return;
    }
    if (text == QStringLiteral("e") || text == QStringLiteral("e!"))
    {
        QString error;
        if (!host->vimReload(text.endsWith(QLatin1Char { '!' }), &error))
        {
            host->vimMessage(error.isEmpty() ? QStringLiteral("E37: No write since last change") : error);
        }
        return;
    }
    if (text.startsWith(QLatin1String { "e " }) || text.startsWith(QLatin1String { "e! " }) ||
        text.startsWith(QLatin1String { "edit " }) || text.startsWith(QLatin1String { "edit! " }))
    {
        const bool force = text.startsWith(QLatin1String { "e! " }) || text.startsWith(QLatin1String { "edit! " });
        const int prefixLength = text.startsWith(QLatin1String { "edit" }) ? (force ? 6 : 5) : (force ? 3 : 2);
        const QString path = text.mid(prefixLength).trimmed();
        QString error;
        if (path.isEmpty() || !host->vimEditFile(path, force, &error))
        {
            host->vimMessage(error.isEmpty() ? QStringLiteral("E484: Can't open file") : error);
        }
        return;
    }
    if (text == QStringLiteral("noh") || text == QStringLiteral("nohlsearch"))
    {
        host->vimClearSearch();
        return;
    }
    if (text == QStringLiteral("$"))
    {
        goToLine(-1);
        return;
    }
    if (text == QStringLiteral("."))
    {
        return;
    }

    int position = 0;
    ExRange range;
    if (!parseExRange(text, position, range))
    {
        host->vimMessage(QStringLiteral("E492: Not an editor command: %1").arg(text));
        return;
    }
    const QString rest = text.mid(position).trimmed();
    if (rest.isEmpty())
    {
        goToLine(range.first);
        return;
    }

    if (rest.startsWith(QLatin1Char { 's' }))
    {
        executeSubstitute(rest, range);
        return;
    }
    if (rest.startsWith(QLatin1Char { 'g' }) || rest.startsWith(QLatin1String { "global" }) ||
        rest.startsWith(QLatin1Char { 'v' }) || rest.startsWith(QLatin1String { "vglobal" }))
    {
        const bool inverse = rest.startsWith(QLatin1Char { 'v' });
        const bool hasAddress =
            !text.isEmpty() && (text.at(0) == QLatin1Char { '%' } || text.at(0) == QLatin1Char { '.' } ||
                                text.at(0) == QLatin1Char { '$' } || text.at(0) == QLatin1Char { '+' } ||
                                text.at(0) == QLatin1Char { '-' } || text.at(0).isDigit());
        if (!hasAddress)
        {
            range.first = 1;
            range.last = documentLineCount();
        }
        executeGlobal(rest, inverse, range);
        return;
    }
    if (rest.startsWith(QLatin1String { "normal" }))
    {
        executeNormal(rest, range);
        return;
    }
    if (rest == QStringLiteral("d") || rest == QStringLiteral("delete"))
    {
        executeDeleteRange(range);
        return;
    }
    if (rest.startsWith(QLatin1Char { 't' }) || rest.startsWith(QLatin1String { "copy" }) ||
        rest.startsWith(QLatin1Char { 'm' }) || rest.startsWith(QLatin1String { "move" }))
    {
        const bool move = rest.startsWith(QLatin1Char { 'm' }) || rest.startsWith(QLatin1String { "move" });
        const int commandLength =
            rest.startsWith(QLatin1String { "copy" }) ? 4 : (rest.startsWith(QLatin1String { "move" }) ? 4 : 1);
        int destinationPosition = commandLength;
        int destination = host->vimCursor().blockNumber() + 1;
        parseExAddress(rest, destinationPosition, destination);
        executeCopyMove(range, destination, move);
        return;
    }

    host->vimMessage(QStringLiteral("E492: Not an editor command: %1").arg(text));
}

int SuVimModePrivate::documentLineCount() const
{
    QTextDocument* doc = document();
    if (!doc)
    {
        return 0;
    }
    int count = doc->blockCount();
    if (count > 1 && doc->toPlainText().endsWith(QLatin1Char { '\n' }))
    {
        --count;
    }
    return count;
}

bool SuVimModePrivate::parseExAddress(const QString& text, int& position, int& line) const
{
    QTextDocument* doc = document();
    if (!doc)
    {
        return false;
    }
    while (position < text.size() && text.at(position).isSpace())
    {
        ++position;
    }
    if (position >= text.size())
    {
        return false;
    }

    const QChar character = text.at(position);
    if (character == QLatin1Char { '.' })
    {
        line = host->vimCursor().blockNumber() + 1;
        ++position;
    }
    else if (character == QLatin1Char { '$' })
    {
        line = documentLineCount();
        ++position;
    }
    else if (character == QLatin1Char { '\'' } && position + 1 < text.size() &&
             (text.at(position + 1) == QLatin1Char { '<' } || text.at(position + 1) == QLatin1Char { '>' }))
    {
        const bool start = text.at(position + 1) == QLatin1Char { '<' };
        const int mark = start ? visualMarkStart : visualMarkEnd;
        if (mark < 0)
        {
            return false;
        }
        const QTextBlock block = doc->findBlock(mark);
        if (!block.isValid())
        {
            return false;
        }
        line = block.blockNumber() + 1;
        position += 2;
    }
    else if (character.isDigit())
    {
        int value = 0;
        while (position < text.size() && text.at(position).isDigit())
        {
            value = value * 10 + text.at(position).digitValue();
            ++position;
        }
        line = value;
    }
    else if (character == QLatin1Char { '+' } || character == QLatin1Char { '-' })
    {
        line = host->vimCursor().blockNumber() + 1;
        const bool negative = character == QLatin1Char { '-' };
        ++position;
        int value = 1;
        if (position < text.size() && text.at(position).isDigit())
        {
            value = 0;
            while (position < text.size() && text.at(position).isDigit())
            {
                value = value * 10 + text.at(position).digitValue();
                ++position;
            }
        }
        line += negative ? -value : value;
    }
    else
    {
        return false;
    }

    // Optional relative offset, e.g. :.+2 or :5-1.
    while (position < text.size())
    {
        const QChar offset = text.at(position);
        if (offset != QLatin1Char { '+' } && offset != QLatin1Char { '-' })
        {
            break;
        }
        ++position;
        int value = 1;
        if (position < text.size() && text.at(position).isDigit())
        {
            value = 0;
            while (position < text.size() && text.at(position).isDigit())
            {
                value = value * 10 + text.at(position).digitValue();
                ++position;
            }
        }
        line += offset == QLatin1Char { '+' } ? value : -value;
    }
    line = qBound(0, line, documentLineCount());
    return true;
}

bool SuVimModePrivate::parseExRange(const QString& text, int& position, ExRange& range) const
{
    QTextDocument* doc = document();
    if (!doc)
    {
        return false;
    }
    position = 0;
    const int current = host->vimCursor().blockNumber() + 1;
    if (text.startsWith(QLatin1Char { '%' }))
    {
        range.first = 1;
        range.last = documentLineCount();
        position = 1;
        return true;
    }

    int first = current;
    int consumed = 0;
    if (!parseExAddress(text, consumed, first))
    {
        range.first = current;
        range.last = current;
        return true;
    }
    int last = first;
    position = consumed;
    if (position < text.size() &&
        (text.at(position) == QLatin1Char { ',' } || text.at(position) == QLatin1Char { ';' }))
    {
        ++position;
        int second = first;
        int secondConsumed = position;
        if (parseExAddress(text, secondConsumed, second))
        {
            last = second;
            position = secondConsumed;
        }
    }
    const int lineCount = documentLineCount();
    range.first = qBound(1, qMin(first, last), lineCount);
    range.last = qBound(1, qMax(first, last), lineCount);
    return true;
}

void SuVimModePrivate::executeSubstitute(const QString& command, const ExRange& range)
{
    QString spec = command;
    if (!spec.startsWith(QLatin1Char { 's' }) || spec.size() < 2)
    {
        host->vimMessage(QStringLiteral("E492: Not an editor command: %1").arg(command));
        return;
    }

    const QChar delimiter = spec.at(1);
    QStringList parts;
    QString current;
    bool escaped = false;
    for (int index = 2; index < spec.size(); ++index)
    {
        const QChar character = spec.at(index);
        if (escaped)
        {
            if (character == delimiter)
            {
                current.append(character);
            }
            else
            {
                current.append(QLatin1Char { '\\' });
                current.append(character);
            }
            escaped = false;
        }
        else if (character == QLatin1Char { '\\' })
        {
            escaped = true;
        }
        else if (character == delimiter)
        {
            parts.append(current);
            current.clear();
        }
        else
        {
            current.append(character);
        }
    }
    parts.append(current);
    if (parts.size() < 2)
    {
        host->vimMessage(QStringLiteral("E492: Not an editor command: %1").arg(command));
        return;
    }

    const QString pattern = parts.at(0);
    const QString replacement = parts.at(1);
    const QString flags = parts.size() > 2 ? parts.at(2) : QString {};
    const bool globalOnLine = flags.contains(QLatin1Char { 'g' });
    if (pattern.isEmpty())
    {
        host->vimMessage(QStringLiteral("E35: No previous regular expression"));
        return;
    }
    if (host->vimReadOnly())
    {
        host->vimMessage(QStringLiteral("E45: 'readonly' option is set"));
        return;
    }

    QRegularExpression::PatternOptions options;
    if (flags.contains(QLatin1Char { 'i' }))
    {
        options |= QRegularExpression::CaseInsensitiveOption;
    }
    QRegularExpression expression { pattern, options };
    if (!expression.isValid())
    {
        host->vimMessage(QStringLiteral("E54: Unmatched regular expression: %1").arg(pattern));
        return;
    }

    QTextDocument* doc = document();
    QStringList lines = doc->toPlainText().split(QLatin1Char { '\n' }, Qt::KeepEmptyParts);
    int substitutions = 0;

    const auto expandReplacement = [&replacement](const QRegularExpressionMatch& match) -> QString
    {
        QString result;
        for (int index = 0; index < replacement.size(); ++index)
        {
            const QChar character = replacement.at(index);
            if (character == QLatin1Char { '&' })
            {
                result += match.captured(0);
            }
            else if (character == QLatin1Char { '\\' } && index + 1 < replacement.size())
            {
                const QChar next = replacement.at(index + 1);
                if (next.isDigit())
                {
                    result += match.captured(next.digitValue());
                    ++index;
                }
                else if (next == QLatin1Char { '\\' })
                {
                    result += QLatin1Char { '\\' };
                    ++index;
                }
                else if (next == QLatin1Char { 'n' })
                {
                    result += QLatin1Char { '\n' };
                    ++index;
                }
                else
                {
                    result += next;
                    ++index;
                }
            }
            else
            {
                result += character;
            }
        }
        return result;
    };

    for (int line = range.first; line <= range.last && line <= lines.size(); ++line)
    {
        const QString original = lines.at(line - 1);
        QString updated;
        int lastEnd = 0;
        int lineSubstitutions = 0;
        QRegularExpressionMatchIterator matches = expression.globalMatch(original);
        while (matches.hasNext())
        {
            const QRegularExpressionMatch match = matches.next();
            updated += original.mid(lastEnd, match.capturedStart() - lastEnd);
            updated += expandReplacement(match);
            lastEnd = match.capturedEnd();
            ++lineSubstitutions;
            if (!globalOnLine)
            {
                break;
            }
        }
        if (lineSubstitutions == 0)
        {
            continue;
        }
        updated += original.mid(lastEnd);
        lines[line - 1] = updated;
        substitutions += lineSubstitutions;
    }

    if (substitutions == 0)
    {
        host->vimMessage(QStringLiteral("E486: Pattern not found: %1").arg(pattern));
        return;
    }

    QTextCursor cursor { doc };
    cursor.beginEditBlock();
    cursor.select(QTextCursor::Document);
    cursor.insertText(lines.join(QLatin1Char { '\n' }));
    cursor.endEditBlock();
    const QTextBlock block = doc->findBlockByNumber(range.first - 1);
    setCursorPosition(block.position(), true);
    host->vimMessage(QStringLiteral("%1 substitution(s)").arg(substitutions));
}

void SuVimModePrivate::executeDeleteRange(const ExRange& range)
{
    QTextDocument* doc = document();
    if (!doc || !host)
    {
        return;
    }
    if (host->vimReadOnly())
    {
        host->vimMessage(QStringLiteral("E45: 'readonly' option is set"));
        return;
    }
    const QTextBlock first = doc->findBlockByNumber(range.first - 1);
    const QTextBlock last = doc->findBlockByNumber(range.last - 1);
    if (!first.isValid() || !last.isValid())
    {
        return;
    }
    const Span span { first.position(), last.position() + last.length(), true, true };
    applyOperator(Operator::Delete, span);
}

void SuVimModePrivate::executeNormal(const QString& command, const ExRange& range)
{
    QTextDocument* doc = document();
    if (!doc || !host)
    {
        return;
    }
    if (host->vimReadOnly())
    {
        host->vimMessage(QStringLiteral("E45: 'readonly' option is set"));
        return;
    }

    int position = command.startsWith(QLatin1String { "normal!" }) ? 7 : 6;
    while (position < command.size() && command.at(position).isSpace())
    {
        ++position;
    }
    const QString keys = command.mid(position).trimmed();
    if (keys.isEmpty())
    {
        return;
    }

    QStringList lines = doc->toPlainText().split(QLatin1Char { '\n' }, Qt::KeepEmptyParts);
    const int lineCount = qMin(range.last, documentLineCount());

    if (keys.startsWith(QLatin1String { ">>" }) || keys.startsWith(QLatin1String { "<<" }))
    {
        const QTextBlock first = doc->findBlockByNumber(range.first - 1);
        const QTextBlock last = doc->findBlockByNumber(lineCount - 1);
        if (!first.isValid() || !last.isValid())
        {
            return;
        }
        QTextCursor cursor { doc };
        cursor.setPosition(first.position());
        cursor.setPosition(last.position() + last.text().size(), QTextCursor::KeepAnchor);
        host->vimSetCursor(cursor);
        host->vimIndentSelection(keys.startsWith(QLatin1String { "<<" }));
        return;
    }

    if (keys == QStringLiteral("dd"))
    {
        for (int line = lineCount; line >= range.first; --line)
        {
            lines.removeAt(line - 1);
        }
    }
    else if (keys == QStringLiteral("x"))
    {
        for (int line = range.first; line <= lineCount; ++line)
        {
            QString text = lines.at(line - 1);
            int column = 0;
            while (column < text.size() && text.at(column).isSpace())
            {
                ++column;
            }
            if (column < text.size())
            {
                text.remove(column, 1);
                lines[line - 1] = text;
            }
        }
    }
    else if (keys.startsWith(QLatin1Char { 'A' }))
    {
        const QString suffix = keys.mid(1);
        for (int line = range.first; line <= lineCount; ++line)
        {
            lines[line - 1] += suffix;
        }
    }
    else if (keys.startsWith(QLatin1Char { 'I' }))
    {
        const QString prefix = keys.mid(1);
        for (int line = range.first; line <= lineCount; ++line)
        {
            const QString text = lines.at(line - 1);
            int column = 0;
            while (column < text.size() && text.at(column).isSpace())
            {
                ++column;
            }
            lines[line - 1] = text.left(column) + prefix + text.mid(column);
        }
    }
    else
    {
        host->vimMessage(QStringLiteral("E492: Not an editor command: %1").arg(command));
        return;
    }

    QTextCursor cursor { doc };
    cursor.beginEditBlock();
    cursor.select(QTextCursor::Document);
    cursor.insertText(lines.join(QLatin1Char { '\n' }));
    cursor.endEditBlock();
    const QTextBlock block = doc->findBlockByNumber(qBound(0, range.first - 1, doc->blockCount() - 1));
    setCursorPosition(block.position(), true);
}

void SuVimModePrivate::executeGlobal(const QString& command, bool inverse, const ExRange& range)
{
    QTextDocument* doc = document();
    if (!doc || !host)
    {
        return;
    }
    if (host->vimReadOnly())
    {
        host->vimMessage(QStringLiteral("E45: 'readonly' option is set"));
        return;
    }

    int position = 0;
    if (command.startsWith(QLatin1String { "global" }))
    {
        position = 6;
    }
    else if (command.startsWith(QLatin1String { "vglobal" }))
    {
        position = 7;
    }
    else
    {
        position = 1;
    }
    while (position < command.size() && command.at(position).isSpace())
    {
        ++position;
    }
    if (position >= command.size())
    {
        host->vimMessage(QStringLiteral("E492: Not an editor command: %1").arg(command));
        return;
    }

    const QChar delimiter = command.at(position);
    ++position;
    QString pattern;
    bool escaped = false;
    while (position < command.size())
    {
        const QChar character = command.at(position);
        if (escaped)
        {
            if (character == delimiter)
            {
                pattern.append(character);
            }
            else
            {
                pattern.append(QLatin1Char { '\\' });
                pattern.append(character);
            }
            escaped = false;
        }
        else if (character == QLatin1Char { '\\' })
        {
            escaped = true;
        }
        else if (character == delimiter)
        {
            break;
        }
        else
        {
            pattern.append(character);
        }
        ++position;
    }
    if (position >= command.size() || pattern.isEmpty())
    {
        host->vimMessage(QStringLiteral("E492: Not an editor command: %1").arg(command));
        return;
    }
    const QString subcommand = command.mid(position + 1).trimmed();
    if (subcommand.isEmpty())
    {
        host->vimMessage(QStringLiteral("E492: Not an editor command: %1").arg(command));
        return;
    }

    QRegularExpression expression { pattern };
    if (!expression.isValid())
    {
        host->vimMessage(QStringLiteral("E54: Unmatched regular expression: %1").arg(pattern));
        return;
    }

    QStringList lines = doc->toPlainText().split(QLatin1Char { '\n' }, Qt::KeepEmptyParts);
    const int lineCount = qMin(range.last, documentLineCount());
    QList<int> matchingLines;
    for (int line = range.first; line <= lineCount && line <= lines.size(); ++line)
    {
        const bool matches = expression.match(lines.at(line - 1)).hasMatch();
        if (matches != inverse)
        {
            matchingLines.append(line - 1);
        }
    }
    if (matchingLines.isEmpty())
    {
        host->vimMessage(QStringLiteral("E486: Pattern not found: %1").arg(pattern));
        return;
    }

    int substitutions = 0;
    if (subcommand == QStringLiteral("d") || subcommand == QStringLiteral("delete"))
    {
        for (int index = matchingLines.size() - 1; index >= 0; --index)
        {
            lines.removeAt(matchingLines.at(index));
        }
    }
    else if (subcommand.startsWith(QLatin1Char { 's' }) && subcommand.size() > 1)
    {
        const QChar subDelimiter = subcommand.at(1);
        QStringList parts;
        QString current;
        bool subEscaped = false;
        for (int index = 2; index < subcommand.size(); ++index)
        {
            const QChar character = subcommand.at(index);
            if (subEscaped)
            {
                if (character == subDelimiter)
                {
                    current.append(character);
                }
                else
                {
                    current.append(QLatin1Char { '\\' });
                    current.append(character);
                }
                subEscaped = false;
            }
            else if (character == QLatin1Char { '\\' })
            {
                subEscaped = true;
            }
            else if (character == subDelimiter)
            {
                parts.append(current);
                current.clear();
            }
            else
            {
                current.append(character);
            }
        }
        parts.append(current);
        if (parts.size() < 2)
        {
            host->vimMessage(QStringLiteral("E492: Not an editor command: %1").arg(command));
            return;
        }
        const QString subPattern = parts.at(0);
        const QString replacement = parts.at(1);
        const QString flags = parts.size() > 2 ? parts.at(2) : QString {};
        QRegularExpression::PatternOptions options;
        if (flags.contains(QLatin1Char { 'i' }))
        {
            options |= QRegularExpression::CaseInsensitiveOption;
        }
        QRegularExpression subExpression { subPattern, options };
        if (!subExpression.isValid())
        {
            host->vimMessage(QStringLiteral("E54: Unmatched regular expression: %1").arg(subPattern));
            return;
        }
        const bool globalOnLine = flags.contains(QLatin1Char { 'g' });

        const auto expand = [&replacement](const QRegularExpressionMatch& match) -> QString
        {
            QString result;
            for (int index = 0; index < replacement.size(); ++index)
            {
                const QChar character = replacement.at(index);
                if (character == QLatin1Char { '&' })
                {
                    result += match.captured(0);
                }
                else if (character == QLatin1Char { '\\' } && index + 1 < replacement.size() &&
                         replacement.at(index + 1).isDigit())
                {
                    result += match.captured(replacement.at(index + 1).digitValue());
                    ++index;
                }
                else
                {
                    result += character;
                }
            }
            return result;
        };

        for (int index = 0; index < matchingLines.size(); ++index)
        {
            const int line = matchingLines.at(index);
            const QString original = lines.at(line);
            QString updated;
            int lastEnd = 0;
            int lineCount = 0;
            QRegularExpressionMatchIterator matches = subExpression.globalMatch(original);
            while (matches.hasNext())
            {
                const QRegularExpressionMatch match = matches.next();
                updated += original.mid(lastEnd, match.capturedStart() - lastEnd);
                updated += expand(match);
                lastEnd = match.capturedEnd();
                ++lineCount;
                if (!globalOnLine)
                {
                    break;
                }
            }
            if (lineCount > 0)
            {
                updated += original.mid(lastEnd);
                lines[line] = updated;
                substitutions += lineCount;
            }
        }
        if (substitutions == 0)
        {
            host->vimMessage(QStringLiteral("E486: Pattern not found: %1").arg(subPattern));
            return;
        }
    }
    else
    {
        host->vimMessage(QStringLiteral("E492: Not an editor command: %1").arg(command));
        return;
    }

    QTextCursor cursor { doc };
    cursor.beginEditBlock();
    cursor.select(QTextCursor::Document);
    cursor.insertText(lines.join(QLatin1Char { '\n' }));
    cursor.endEditBlock();
    const int targetLine = qBound(0, matchingLines.first(), doc->blockCount() - 1);
    const QTextBlock block = doc->findBlockByNumber(targetLine);
    setCursorPosition(block.position(), true);
}

void SuVimModePrivate::executeCopyMove(const ExRange& range, int destination, bool move)
{
    QTextDocument* doc = document();
    if (!doc || !host)
    {
        return;
    }
    if (host->vimReadOnly())
    {
        host->vimMessage(QStringLiteral("E45: 'readonly' option is set"));
        return;
    }
    if (move && destination >= range.first && destination <= range.last)
    {
        host->vimMessage(QStringLiteral("E134: Cannot move a range into itself"));
        return;
    }

    QStringList lines = doc->toPlainText().split(QLatin1Char { '\n' }, Qt::KeepEmptyParts);
    const int lineCount = documentLineCount();
    const int count = range.last - range.first + 1;
    QStringList selected = lines.mid(range.first - 1, count);
    if (selected.isEmpty())
    {
        return;
    }
    int insertAt = qBound(0, destination, lineCount);
    if (move)
    {
        lines.erase(lines.begin() + range.first - 1, lines.begin() + range.first - 1 + count);
        if (destination > range.last)
        {
            insertAt -= count;
        }
    }
    insertAt = qBound(0, insertAt, lineCount);
    for (int index = selected.size() - 1; index >= 0; --index)
    {
        lines.insert(insertAt, selected.at(index));
    }

    QTextCursor cursor { doc };
    cursor.beginEditBlock();
    cursor.select(QTextCursor::Document);
    cursor.insertText(lines.join(QLatin1Char { '\n' }));
    cursor.endEditBlock();
    const QTextBlock block = doc->findBlockByNumber(qBound(0, insertAt, doc->blockCount() - 1));
    setCursorPosition(block.position(), true);
}

QT_END_NAMESPACE
