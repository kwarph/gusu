// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>

#include <array>

QT_BEGIN_NAMESPACE

/**
 * @struct SuIconNames
 * @brief Stable names of the codicons gusu uses, passed to @ref SuIcons::icon().
 *
 * @details The strings are the file names of the bundled codicon set
 * (`core/resources/icons/codicons/*.svg`), so any other icon of that set can be requested by
 * name as well; this struct only names the subset that gusu code depends on. Icons are part of
 * the UI contract: keep the names stable, and prefer adding a constant here over spelling the
 * string at the call site.
 *
 * @note The set is deliberately independent of the desktop icon theme: the same glyph is
 * available on Linux, Windows and macOS, and @ref SuIcons tints it from the palette.
 */
struct SuIconNames
{
    // --- Files and the project tree -----------------------------------------------------

    static constexpr QLatin1String File { "file" };
    static constexpr QLatin1String FileCode { "file-code" };
    static constexpr QLatin1String FileBinary { "file-binary" };
    static constexpr QLatin1String FileText { "file-text" };
    static constexpr QLatin1String FileMedia { "file-media" };
    static constexpr QLatin1String Folder { "folder" };
    static constexpr QLatin1String FolderOpened { "folder-opened" };
    static constexpr QLatin1String RootFolder { "root-folder" };
    static constexpr QLatin1String RootFolderOpened { "root-folder-opened" };
    static constexpr QLatin1String Files { "files" };
    static constexpr QLatin1String NewFile { "new-file" };
    static constexpr QLatin1String GoToFile { "go-to-file" };
    static constexpr QLatin1String Project { "project" };

    // --- Actions and chrome --------------------------------------------------------------

    static constexpr QLatin1String Add { "add" };
    static constexpr QLatin1String Remove { "remove" };
    static constexpr QLatin1String Close { "close" };
    static constexpr QLatin1String CloseSmall { "close-small" };
    static constexpr QLatin1String Save { "save" };
    static constexpr QLatin1String SaveAs { "save-as" };
    static constexpr QLatin1String SaveAll { "save-all" };
    static constexpr QLatin1String Undo { "discard" };
    static constexpr QLatin1String Redo { "redo" };
    static constexpr QLatin1String Cut { "screen-cut" };
    static constexpr QLatin1String Paste { "clippy" };
    static constexpr QLatin1String SelectAll { "list-selection" };
    static constexpr QLatin1String ArrowUp { "arrow-up" };
    static constexpr QLatin1String ArrowDown { "arrow-down" };
    static constexpr QLatin1String ArrowLeft { "arrow-left" };
    static constexpr QLatin1String ArrowRight { "arrow-right" };
    static constexpr QLatin1String ChevronLeft { "chevron-left" };
    static constexpr QLatin1String ChevronRight { "chevron-right" };
    static constexpr QLatin1String ChevronDown { "chevron-down" };
    static constexpr QLatin1String TriangleDown { "triangle-down" };
    static constexpr QLatin1String Check { "check" };
    static constexpr QLatin1String Edit { "edit" };
    static constexpr QLatin1String Rename { "rename" };
    static constexpr QLatin1String ReplaceAll { "replace-all" };
    static constexpr QLatin1String Clear { "clear-all" };
    static constexpr QLatin1String Refresh { "refresh" };
    static constexpr QLatin1String Filter { "filter" };
    static constexpr QLatin1String ExpandAll { "expand-all" };
    static constexpr QLatin1String CollapseAll { "collapse-all" };
    static constexpr QLatin1String CheckAll { "check-all" };
    static constexpr QLatin1String History { "history" };
    static constexpr QLatin1String Note { "note" };
    static constexpr QLatin1String Fold { "fold" };
    static constexpr QLatin1String Search { "search" };
    static constexpr QLatin1String References { "references" };
    static constexpr QLatin1String Wand { "wand" };
    static constexpr QLatin1String WordWrap { "word-wrap" };
    static constexpr QLatin1String Indent { "indent" };
    static constexpr QLatin1String Whitespace { "whitespace" };
    static constexpr QLatin1String SearchStop { "search-stop" };
    static constexpr QLatin1String Link { "link" };
    static constexpr QLatin1String Trash { "trash" };
    static constexpr QLatin1String Gear { "gear" };
    static constexpr QLatin1String Layout { "layout" };
    static constexpr QLatin1String Terminal { "terminal" };
    /// Vendored Teenyicons Vim outline (MIT); not part of the codicon set.
    static constexpr QLatin1String Vim { "vim" };
    static constexpr QLatin1String Output { "output" };
    static constexpr QLatin1String Build { "build" };
    static constexpr QLatin1String Copy { "copy" };
    static constexpr QLatin1String Export { "export" };
    static constexpr QLatin1String AdjustColumns { "arrow-both" };
    static constexpr QLatin1String MergeDuplicates { "merge" };

    // --- Run, build and debug ------------------------------------------------------------

    static constexpr QLatin1String Play { "play" };
    static constexpr QLatin1String RunAll { "run-all" };
    static constexpr QLatin1String Stop { "debug-stop" };
    /// Filled dot: process/state indicator (Run console tabs).
    static constexpr QLatin1String CircleFilled { "circle-filled" };
    static constexpr QLatin1String Beaker { "beaker" };
    static constexpr QLatin1String Debug { "debug" };
    static constexpr QLatin1String DebugContinue { "debug-continue" };
    static constexpr QLatin1String DebugPause { "debug-pause" };
    static constexpr QLatin1String DebugRestart { "debug-restart" };
    static constexpr QLatin1String StepOver { "debug-step-over" };
    static constexpr QLatin1String StepInto { "debug-step-into" };
    static constexpr QLatin1String StepOut { "debug-step-out" };
    static constexpr QLatin1String StackFrame { "debug-stackframe" };

    // --- Breakpoints ---------------------------------------------------------------------

    static constexpr QLatin1String Breakpoint { "circle-filled" };
    static constexpr QLatin1String BreakpointConditional { "debug-breakpoint-conditional" };
    static constexpr QLatin1String BreakpointLog { "debug-breakpoint-log" };
    static constexpr QLatin1String BreakpointData { "debug-breakpoint-data" };
    static constexpr QLatin1String BreakpointFunction { "debug-breakpoint-function" };
    static constexpr QLatin1String BreakpointUnsupported { "debug-breakpoint-unsupported" };

    // --- Version control -----------------------------------------------------------------

    static constexpr QLatin1String GitBranch { "git-branch" };
    static constexpr QLatin1String GitCommit { "git-commit" };
    static constexpr QLatin1String GitCompare { "git-compare" };
    static constexpr QLatin1String GitMerge { "git-merge" };
    static constexpr QLatin1String GitFetch { "git-fetch" };
    static constexpr QLatin1String RepoPull { "repo-pull" };
    static constexpr QLatin1String RepoPush { "repo-push" };
    static constexpr QLatin1String GitStash { "git-stash" };
    static constexpr QLatin1String GitStashPop { "git-stash-pop" };
    static constexpr QLatin1String Tag { "tag" };
    static constexpr QLatin1String Diff { "diff" };

    // --- Outline symbols -----------------------------------------------------------------

    static constexpr QLatin1String SymbolNamespace { "symbol-namespace" };
    static constexpr QLatin1String SymbolClass { "symbol-class" };
    static constexpr QLatin1String SymbolStruct { "symbol-structure" };
    static constexpr QLatin1String SymbolEnum { "symbol-enum" };
    static constexpr QLatin1String SymbolEnumMember { "symbol-enum-member" };
    static constexpr QLatin1String SymbolMethod { "symbol-method" };
    static constexpr QLatin1String SymbolVariable { "symbol-variable" };
    static constexpr QLatin1String SymbolField { "symbol-field" };
    static constexpr QLatin1String SymbolConstant { "symbol-constant" };
    static constexpr QLatin1String SymbolProperty { "symbol-property" };
    static constexpr QLatin1String SymbolInterface { "symbol-interface" };
    static constexpr QLatin1String SymbolKeyword { "symbol-keyword" };
    static constexpr QLatin1String SymbolMisc { "symbol-misc" };
    static constexpr QLatin1String SymbolFile { "symbol-file" };
    static constexpr QLatin1String SymbolParameter { "symbol-parameter" };

    // --- Member access (Outline filters) -------------------------------------------------

    static constexpr QLatin1String AccessPrivate { "lock" };
    static constexpr QLatin1String AccessProtected { "shield" };
    static constexpr QLatin1String AccessPublic { "unlock" };

    // --- Diagnostics ---------------------------------------------------------------------

    static constexpr QLatin1String SeverityError { "error-compact" };
    static constexpr QLatin1String SeverityWarning { "warning-compact" };
    static constexpr QLatin1String SeverityInfo { "info" };
    static constexpr QLatin1String SeverityNote { "note" };

    // --- View and perspective icons ------------------------------------------------------

    static constexpr QLatin1String ViewProject { "files" };
    static constexpr QLatin1String ViewOutline { "list-tree" };
    static constexpr QLatin1String ViewProblems { "warning" };
    static constexpr QLatin1String ViewSearch { "search" };
    static constexpr QLatin1String ViewChanges { "git-branch-changes" };
    static constexpr QLatin1String ViewExecutables { "run-all" };
    static constexpr QLatin1String ViewBuildConsole { "output" };
    static constexpr QLatin1String ViewRunConsole { "play" };
    static constexpr QLatin1String ViewProcesses { "server-process" };
    static constexpr QLatin1String ViewLanguageServers { "server" };
    static constexpr QLatin1String ViewDebug { "debug-alt" };
    static constexpr QLatin1String ViewTypeHierarchy { "type-hierarchy" };
    static constexpr QLatin1String TypeHierarchySuper { "type-hierarchy-super" };
    static constexpr QLatin1String TypeHierarchySub { "type-hierarchy-sub" };
    static constexpr QLatin1String ViewMarkdown { "markdown" };
    static constexpr QLatin1String MarkdownEditor { "code" };
    static constexpr QLatin1String MarkdownPreview { "open-preview" };
    static constexpr QLatin1String MarkdownSplit { "split-horizontal" };
    static constexpr QLatin1String PreviewSource { "code" };
    static constexpr QLatin1String PreviewRendered { "open-preview" };
    static constexpr QLatin1String PreviewSplit { "split-horizontal" };
    static constexpr QLatin1String HelpManual { "book" };
    static constexpr QLatin1String HelpAbout { "info" };
    static constexpr QLatin1String HelpAboutPlugins { "extensions" };
    static constexpr QLatin1String ViewVariables { "symbol-variable" };
    static constexpr QLatin1String ViewRegisters { "chip" };
    static constexpr QLatin1String ViewBreakpoints { "circle-filled" };
    static constexpr QLatin1String ViewDebugConsole { "debug-console" };
    static constexpr QLatin1String Perspective { "layout" };

    // --- Search and Replace icons --------------------------------------------------------
    static constexpr QLatin1String CaseSensitive { "case-sensitive" };
    static constexpr QLatin1String PreserveCase { "preserve-case" };
    static constexpr QLatin1String WholeWord { "whole-word" };
    static constexpr QLatin1String Regex { "regex" };

    /// Every name above; used by the icon tests to verify the bundle actually ships them.
    static constexpr auto All = std::array {
        File,
        FileCode,
        FileBinary,
        FileText,
        FileMedia,
        Folder,
        FolderOpened,
        RootFolder,
        RootFolderOpened,
        Files,
        Project,
        Add,
        Remove,
        Close,
        CloseSmall,
        Save,
        SaveAs,
        SaveAll,
        Undo,
        Redo,
        Cut,
        Paste,
        SelectAll,
        ArrowUp,
        ArrowDown,
        ArrowLeft,
        ArrowRight,
        ChevronLeft,
        ChevronRight,
        ChevronDown,
        TriangleDown,
        Check,
        Edit,
        Rename,
        ReplaceAll,
        Clear,
        Refresh,
        Filter,
        ExpandAll,
        CollapseAll,
        CheckAll,
        History,
        Note,
        Fold,
        Search,
        SearchStop,
        Link,
        Trash,
        Gear,
        Layout,
        Terminal,
        Output,
        Build,
        Copy,
        Export,
        AdjustColumns,
        MergeDuplicates,
        Play,
        RunAll,
        Stop,
        Beaker,
        CircleFilled,
        Debug,
        DebugContinue,
        DebugPause,
        DebugRestart,
        StepOver,
        StepInto,
        StepOut,
        StackFrame,
        Breakpoint,
        BreakpointConditional,
        BreakpointLog,
        BreakpointData,
        BreakpointFunction,
        BreakpointUnsupported,
        GitBranch,
        GitCommit,
        GitCompare,
        GitMerge,
        GitFetch,
        RepoPull,
        RepoPush,
        GitStash,
        GitStashPop,
        Tag,
        Diff,
        SymbolNamespace,
        SymbolClass,
        SymbolStruct,
        SymbolEnum,
        SymbolEnumMember,
        SymbolMethod,
        SymbolVariable,
        SymbolField,
        SymbolConstant,
        SymbolProperty,
        SymbolInterface,
        SymbolKeyword,
        SymbolMisc,
        SymbolFile,
        SymbolParameter,
        AccessPrivate,
        AccessProtected,
        AccessPublic,
        ViewProject,
        ViewOutline,
        ViewProblems,
        ViewSearch,
        ViewChanges,
        ViewExecutables,
        ViewBuildConsole,
        ViewRunConsole,
        ViewProcesses,
        ViewLanguageServers,
        ViewDebug,
        ViewTypeHierarchy,
        TypeHierarchySuper,
        TypeHierarchySub,
        ViewMarkdown,
        MarkdownEditor,
        MarkdownPreview,
        MarkdownSplit,
        PreviewSource,
        PreviewRendered,
        PreviewSplit,
        HelpManual,
        HelpAbout,
        HelpAboutPlugins,
        ViewVariables,
        ViewRegisters,
        ViewBreakpoints,
        ViewDebugConsole,
        Perspective,
        SeverityError,
        SeverityWarning,
        SeverityInfo,
        SeverityNote,
        CaseSensitive,
        PreserveCase,
        WholeWord,
        Regex,
    };
};

QT_END_NAMESPACE
