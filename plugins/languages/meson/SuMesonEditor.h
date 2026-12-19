// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditorTheme.h"
#include "SuTextEditor.h"

#include <QCursor>
#include <QHash>
#include <QString>

#include <optional>

QT_BEGIN_NAMESPACE

class QcwCommandHandler;
class SuHighlighter;

/**
 * @class SuMesonEditor
 * @brief The Meson build-file editor: the shared text editor plus Meson syntax/folding.
 *
 * @details There is no Meson language service in this tree. The editor attaches only the
 * document syntax session (tree-sitter highlighting and folds) and follows the Editor theme
 * topic. The Meson build-file synchronizer is a separate concern and is registered by the same
 * language plugin.
 */
class SuMesonEditor : public SuTextEditor
{
    Q_OBJECT
public:
    explicit SuMesonEditor(QWidget* parent = nullptr);
    ~SuMesonEditor() override;

    /**
     * @brief Opens the literal file/directory path at UTF-16 @p offset.
     * @details A string argument that resolves relative to meson.build is opened; a directory
     * opens its meson.build. Meson interpolation is not expanded. Ctrl+click calls this.
     */
    bool openLinkAt(int offset);

    QHash<QString, QcwCommandHandler*> commandHandlers() const override;

protected:
    void documentOpened(const QString& path) override;
    void documentSnapshotOpened(const QString& path) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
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
    bool eventFilter(QObject* watched, QEvent* event) override;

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

    SuHighlighter* mHighlighter { nullptr };
    SuEditorTheme mTheme;
    bool mThemeDirty { false };
    QCursor mLinkHoverCursor;
    bool mLinkHoverActive { false };
    int mLinkHoverStart { -1 };
    int mLinkHoverEnd { -1 };
    QcwCommandHandler* mDefinitionHandler { nullptr };
};

QT_END_NAMESPACE
