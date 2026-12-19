// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuTextEditor.h"

#include <QCursor>
#include <QHash>
#include <QString>

#include <memory>
#include <optional>

QT_BEGIN_NAMESPACE

class QTimer;
class QcwCommandHandler;
class SuCmakeFileModel;
class SuCmakeOutlineModel;
class SuCmakeOutlineProxyModel;
class SuHighlighter;
class SuOutlineProxyModel;

/**
 * @class SuCmakeEditor
 * @brief The CMake build-file editor: the shared text editor plus CMake syntax and Outline.
 *
 * @details There is no CMake language service in this tree, so the editor attaches only the
 * document syntax session (highlighting and folding) and an Outline model. The same plugin also
 * provides the project build-file synchronizer; this class only triggers a background configure
 * after a save (docs/project-cmake-sync-design.md §8).
 */
class SuCmakeEditor : public SuTextEditor
{
    Q_OBJECT
public:
    explicit SuCmakeEditor(QWidget* parent = nullptr);
    ~SuCmakeEditor() override;

protected:
    void documentOpened(const QString& path) override;
    void documentSnapshotOpened(const QString& path) override;
    void documentSaved(const QString& path) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    SuOutlineProxyModel* createOutlineModel() override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void toggleLineComment() override;
    void toggleEndOfLineComment() override;
    bool supportsBlockComments() const override
    {
        return false;
    }
    SuTextEditor::StringLineBreakMode stringLineBreakMode() const override
    {
        return SuTextEditor::StringLineBreakMode::None;
    }

public:
    QHash<QString, QcwCommandHandler*> commandHandlers() const override;

    /// The parsed file model of the current document, reused while the text is unchanged.
    const SuCmakeFileModel& parsedFileModel() const;

    /**
     * @brief Opens the file that a reference at UTF-16 @p offset points at.
     * @details The resolver accepts literal source/header arguments of `add_executable`,
     * `add_library` and `target_sources`, the directory of `add_subdirectory` (opens its
     * `CMakeLists.txt`) and the path of `include`. Variables and generator expressions are not
     * expanded, so a reference containing `${...}` or `$<...>` is ignored, as is anything that
     * does not exist on disk. Ctrl+click and Edit > Go to Definition both call this.
     * @return False when the offset is not on a reference (the click keeps its normal meaning).
     */
    bool openLinkAt(int offset);

private:
    struct Link
    {
        QString path;
        int start { 0 };
        int end { 0 };
    };

    std::optional<Link> linkAt(int offset) const;
    void updateLinkHover(int offset, bool controlPressed);
    void clearLinkHover();

    void installSyntaxForDocument();
    void installHighlighter();
    void reloadTheme();
    void refreshOutline();
    void scheduleConfigure(const QString& path);
    void runConfigure();

    SuHighlighter* mHighlighter { nullptr };
    SuEditorTheme mTheme;
    bool mThemeDirty { false };
    SuCmakeOutlineModel* mOutlineModel { nullptr };
    SuCmakeOutlineProxyModel* mOutlineProxy { nullptr };
    mutable std::unique_ptr<SuCmakeFileModel> mFileModel;
    mutable int mFileModelRevision { -1 };
    QTimer* mOutlineTimer { nullptr };
    QTimer* mConfigureTimer { nullptr };
    QString mConfigurePath;
    QcwCommandHandler* mDefinitionHandler { nullptr };
    QCursor mLinkHoverCursor;
    bool mLinkHoverActive { false };
    int mLinkHoverStart { -1 };
    int mLinkHoverEnd { -1 };
};

QT_END_NAMESPACE
