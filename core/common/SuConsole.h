// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QcwView.h>

QT_BEGIN_NAMESPACE

class QAction;
class QTextDocument;
class SuFindBar;
class SuFindController;
class SuPlainTextViewer;
struct SuConsolePrivate;

/**
 * @class SuConsole
 * @brief A read-only, append-only output console with a find bar.
 *
 * @details The console is a view over a plain QTextDocument, not an editor: it has no file,
 * no save/dirty state and no language services, so it does not use SuDocument or SuTextEditor.
 * It composes SuPlainTextViewer (the text surface) with SuFindBar and SuFindController (the
 * find strip) and keeps the output at the bottom: an append follows the output only while the
 * reader is already there, so scrolling back through a running build is not interrupted.
 *
 * A producer (the build console, the run console) puts a subclass or a small wiring object on
 * top and calls append()/clear(); the console itself knows no
 * build or run service.
 */
class GUSU_EXPORT SuConsole : public QcwView
{
    Q_OBJECT

public:
    explicit SuConsole(QWidget* parent = nullptr);
    ~SuConsole() override;

    /**
     * @brief Builds the console widgets, its actions and its first translation.
     * @param withToolBar True for the console-owned Stop/Clear toolbar; false leaves it to
     *        the host, which is what the run console pages ask for.
     * @details Called by the view creator after construction, not by the constructor.
     *          setupUi() ends with the virtual retranslateUi(); a virtual called from a
     *          constructor dispatches to SuConsole's own override even when a subclass
     *          overrides it, so the subclass would never see its first translation. The
     *          same late call gives the subclass postSetupUi() a fully built console.
     * @note Call it once. A second call adds another layout and another set of actions.
     */
    void setupUi(bool withToolBar = true);

    /// Appends @p text at the end and follows it when the viewport was at the bottom.
    void append(const QString& text);

    /// Drops the whole output.
    void clear();

    QString text() const;

    /// The text surface, for a consumer that needs cursor/selection access.
    SuPlainTextViewer* viewer() const;

    /// The find strip, hidden until showFind().
    SuFindBar* findBar() const;

    SuFindController* findController() const;

    /// The top-right toolbar: Stop (producer-controlled) and Clear.
    QToolBar* topRightToolBar() const override;

    /// Enables Stop while the producer has something it can terminate.
    void setStopEnabled(bool enabled);
    bool isStopEnabled() const;

signals:
    /// The user pressed Stop; a producer that owns a process connects this to its cancel path.
    /// Clear needs no signal: it clears this console's output directly.
    void stopRequested();

public slots:
    /// Shows the find strip and focuses its pattern field; bound to Ctrl+F.
    void showFind();

protected:
    void retranslateUi() override;

    /**
     * @brief Subclass hook called by setupUi() once the shared widgets exist.
     * @details Runs before the first retranslateUi(), so a subclass adds its widgets or
     *          connections here rather than in its constructor.
     */
    virtual void postSetupUi();

private:
    void createActions();
    void applyViewerSettings();

private:
    SuConsolePrivate* impl;
};

QT_END_NAMESPACE
