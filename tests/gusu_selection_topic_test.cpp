// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The text editor publishes the window-scope selection topic, updates it on edits and clears
// it with an empty payload when the editor stops being current.

#include "SuSearchTypes.h"
#include "SuSelectionKeys.h"
#include "SuTextEditor.h"

#include <QApplication>
#include <QFile>
#include <QTemporaryDir>
#include <QTextStream>
#include <QVariantMap>

#include <QcwTabFolder.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

class TestWindow : public QcwWindow
{
public:
    QcwTabFolder* createSharedFolder() override
    {
        return new QcwTabFolder { this };
    }
};
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-selection-topic-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString firstPath = directory.path() + QStringLiteral("/a.cpp");
    const QString secondPath = directory.path() + QStringLiteral("/b.cpp");
    check(writeFile(firstPath, QByteArray { "int main() { return 0; }\n" }),
          QStringLiteral("the first fixture is written"));
    check(writeFile(secondPath, QByteArray { "int other;\n" }), QStringLiteral("the second fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("selection-topic-test"));
    window.setupUi();
    window.show();

    auto* first = new SuTextEditor;
    auto* second = new SuTextEditor;
    auto* folder = window.sharedFolder();
    check(folder != nullptr, QStringLiteral("the window has a shared folder"));
    if (!folder)
    {
        return 1;
    }

    folder->addTab(first, QStringLiteral("a.cpp"), QIcon {});
    folder->addTab(second, QStringLiteral("b.cpp"), QIcon {});
    folder->setCurrentIndex(0);
    QCoreApplication::processEvents();

    auto* topics = window.topicService();
    check(topics != nullptr, QStringLiteral("the window has a topic service"));
    if (!topics)
    {
        return 1;
    }

    int activations = 0;
    QString activationPath;
    topics->subscribe(QString(SuSelectionKeys::CurrentEditorTopic), &window,
                      [&activations, &activationPath](const QVariantMap& published)
    {
        ++activations;
        activationPath = published.value(QString(SuSelectionKeys::Path)).toString();
    });

    first->openPath(firstPath);
    QCoreApplication::processEvents();
    QVariantMap payload = topics->current(QString(SuSelectionKeys::SelectionTopic));
    check(window.currentView() == first, QStringLiteral("the first editor is the current view"));
    check(payload.value(QString(SuSelectionKeys::Kind)).toString() == QString(SuSelectionKeys::TextKind),
          QStringLiteral("the topic carries the text kind"));
    check(payload.value(QString(SuSelectionKeys::Path)).toString() == firstPath,
          QStringLiteral("the topic carries the current path"));
    const int revision = payload.value(QString(SuSelectionKeys::Revision)).toInt();

    check(activations > 0 && activationPath == firstPath,
          QStringLiteral("becoming current publishes the current-editor activation"));
    const int activationsAfterOpen = activations;

    first->revealPosition(4);
    QCoreApplication::processEvents();
    payload = topics->current(QString(SuSelectionKeys::SelectionTopic));
    check(payload.value(QString(SuSelectionKeys::Position)).toInt() == 4,
          QStringLiteral("moving the cursor updates the position"));
    check(activations == activationsAfterOpen,
          QStringLiteral("a cursor move does not republish the current-editor activation"));
    check(payload.value(QString(SuSelectionKeys::Revision)).toInt() == revision,
          QStringLiteral("a cursor move keeps the document revision"));

    // The Search Results panel publishes the hits of the file the current editor shows; the
    // editor paints them under one owner and drops them when the payload names another file.
    QVariantList searchRanges;
    searchRanges.append(QVariant { QVariantList { 1, 1, 1, 4 } });
    QVariantMap searchPayload;
    searchPayload.insert(QString(SuSearchTopics::Path), firstPath);
    searchPayload.insert(QString(SuSearchTopics::Ranges), searchRanges);
    topics->publish(QString(SuSearchTopics::Matches), searchPayload);
    QCoreApplication::processEvents();
    auto* searchViewer = first->findChild<SuTextViewer*>();
    check(searchViewer != nullptr && !searchViewer->decorations(QStringLiteral("search/results")).isEmpty(),
          QStringLiteral("the editor paints the search hits of the current file"));
    if (searchViewer)
    {
        searchPayload.insert(QString(SuSearchTopics::Path), secondPath);
        topics->publish(QString(SuSearchTopics::Matches), searchPayload);
        QCoreApplication::processEvents();
        check(searchViewer->decorations(QStringLiteral("search/results")).isEmpty(),
              QStringLiteral("a payload for another file clears the search hits"));
    }

    first->document()->setPlainText(QStringLiteral("int changed;\n"));
    QCoreApplication::processEvents();
    payload = topics->current(QString(SuSelectionKeys::SelectionTopic));
    check(payload.value(QString(SuSelectionKeys::Revision)).toInt() > revision,
          QStringLiteral("an edit advances the revision"));

    // The navigation topic is the seam the window's Back/Forward history listens to: a reveal
    // announces the caret's new 1-based line and column, a plain cursor move does not.
    const QVariantMap navigation = topics->current(QString(SuSelectionKeys::NavigationTopic));
    check(navigation.value(QString(SuSelectionKeys::Path)).toString() == firstPath,
          QStringLiteral("a navigation publishes the file it moved in"));
    check(navigation.value(QString(SuSelectionKeys::Line)).toInt() == 1,
          QStringLiteral("a navigation publishes the 1-based line"));
    check(navigation.value(QString(SuSelectionKeys::Column)).toInt() == 5,
          QStringLiteral("a navigation publishes the 1-based column"));

    // The takeoff is published before the caret moves; the window records it so Back returns
    // to where the jump started, including a same-file jump.
    const QVariantMap navigationStart = topics->current(QString(SuSelectionKeys::NavigationStartTopic));
    check(navigationStart.value(QString(SuSelectionKeys::Path)).toString() == firstPath &&
              navigationStart.value(QString(SuSelectionKeys::Line)).toInt() == 1 &&
              navigationStart.value(QString(SuSelectionKeys::Column)).toInt() == 1,
          QStringLiteral("a navigation announces the 1-based takeoff before the arrival"));

    // A range navigation records the start of the selected hit, not the caret at its end.
    first->revealRange(4, 10);
    QCoreApplication::processEvents();
    const QVariantMap rangeNavigation = topics->current(QString(SuSelectionKeys::NavigationTopic));
    check(rangeNavigation.value(QString(SuSelectionKeys::Path)).toString() == firstPath &&
              rangeNavigation.value(QString(SuSelectionKeys::Line)).toInt() == 1 &&
              rangeNavigation.value(QString(SuSelectionKeys::Column)).toInt() == 5,
          QStringLiteral("a range navigation records the start of the selected hit"));

    auto* firstViewer = first->findChild<SuTextViewer*>();
    check(firstViewer != nullptr, QStringLiteral("the first editor has a viewer"));
    if (firstViewer)
    {
        QTextCursor plainMove = firstViewer->textCursor();
        plainMove.setPosition(2);
        firstViewer->setTextCursor(plainMove);
        QCoreApplication::processEvents();
        const QVariantMap afterPlainMove = topics->current(QString(SuSelectionKeys::NavigationTopic));
        check(afterPlainMove.value(QString(SuSelectionKeys::Column)).toInt() == 5,
              QStringLiteral("a plain cursor move does not publish a navigation"));
    }

    // A search hit is anchored to the text, not to a fixed character offset: inserting a line
    // above it must move both the decoration and the ruler mark with the matched word. This is
    // the regression behind the "search highlight stays while the text above it grows" report.
    {
        QVariantList driftRanges;
        driftRanges.append(QVariant { QVariantList { 1, 1, 1, 4 } });
        QVariantMap driftPayload;
        driftPayload.insert(QString(SuSearchTopics::Path), firstPath);
        driftPayload.insert(QString(SuSearchTopics::Ranges), driftRanges);
        topics->publish(QString(SuSearchTopics::Matches), driftPayload);
        QCoreApplication::processEvents();

        auto* driftViewer = first->findChild<SuTextViewer*>();
        check(driftViewer != nullptr, QStringLiteral("the drift check has a viewer"));
        if (driftViewer)
        {
            QTextCursor insert { first->document() };
            insert.movePosition(QTextCursor::Start);
            insert.insertText(QStringLiteral("// shifted\n"));
            QCoreApplication::processEvents();

            const QList<SuTextDecoration> shifted = driftViewer->decorations(QStringLiteral("search/results"));
            check(shifted.size() == 1 && shifted.first().start == 11 && shifted.first().length == 3 &&
                      first->document()->toPlainText().mid(shifted.first().start, shifted.first().length) ==
                          QStringLiteral("int"),
                  QStringLiteral("an insertion above a search hit moves the decoration with the text"));

            const QList<SuOverviewMark> shiftedMarks = driftViewer->overviewMarks(QStringLiteral("search/results"));
            check(shiftedMarks.size() == 1 && shiftedMarks.first().block == 1,
                  QStringLiteral("an insertion above a search hit moves its ruler mark to the new line"));
        }
    }

    // A multi-edit block reaches the viewer as one coalesced contentsChange range. A search hit
    // that starts inside that range must not be collapsed to the range's left edge while a hit
    // ending at its right edge keeps that edge: that stretched the last hit over the whole block
    // (Rename from Find References with several references in one file).
    {
        const QString renamePath = directory.path() + QStringLiteral("/rename.cpp");
        check(writeFile(renamePath, QByteArray { "int alpha;\nint beta;\nvoid f() {\n  use(alpha);\n  gap();\n"
                                                 "  use(alpha);\n}\n" }),
              QStringLiteral("the rename fixture is written"));

        auto* renameEditor = new SuTextEditor;
        folder->addTab(renameEditor, QStringLiteral("rename.cpp"), QIcon {});
        folder->setCurrentIndex(folder->indexOf(renameEditor));
        renameEditor->openPath(renamePath);
        QCoreApplication::processEvents();

        QVariantList renameRanges;
        renameRanges.append(QVariant { QVariantList { 1, 5, 1, 10 } });
        renameRanges.append(QVariant { QVariantList { 4, 7, 4, 12 } });
        renameRanges.append(QVariant { QVariantList { 6, 7, 6, 12 } });
        QVariantMap renamePayload;
        renamePayload.insert(QString(SuSearchTopics::Path), renamePath);
        renamePayload.insert(QString(SuSearchTopics::Ranges), renameRanges);
        topics->publish(QString(SuSearchTopics::Matches), renamePayload);
        QCoreApplication::processEvents();

        auto* renameViewer = renameEditor->findChild<SuTextViewer*>();
        check(renameViewer && renameViewer->decorations(QStringLiteral("search/results")).size() == 3,
              QStringLiteral("the rename fixture shows three search hits"));

        QList<SuTextEdit> renameEdits;
        for (int line : { 0, 3, 5 })
        {
            SuTextEdit edit;
            edit.range = { { line, 6 }, { line, 11 } };
            if (line == 0)
            {
                edit.range = { { line, 4 }, { line, 9 } };
            }
            edit.expected = QStringLiteral("alpha");
            edit.replacement = QStringLiteral("x");
            renameEdits.append(edit);
        }
        check(renameEditor->applyTextEdits(renameEdits) == 3, QStringLiteral("the rename edits apply as one block"));
        QCoreApplication::processEvents();
        check(renameEditor->text().contains(QStringLiteral("int x;")) &&
                  renameEditor->text().contains(QStringLiteral("use(x);")),
              QStringLiteral("all three occurrences are renamed"));

        if (renameViewer)
        {
            const QList<SuTextDecoration> after = renameViewer->decorations(QStringLiteral("search/results"));
            check(after.isEmpty(),
                  QStringLiteral("a coalesced edit block drops the stale search hits instead of stretching one"));
            check(renameViewer->overviewMarks(QStringLiteral("search/results")).isEmpty(),
                  QStringLiteral("a coalesced edit block drops the ruler marks of the edited hits"));
        }

        folder->removeTab(folder->indexOf(renameEditor));
        delete renameEditor;
        folder->setCurrentIndex(0);
        QCoreApplication::processEvents();
    }

    folder->setCurrentIndex(1);
    QCoreApplication::processEvents();
    second->openPath(secondPath);
    QCoreApplication::processEvents();
    payload = topics->current(QString(SuSelectionKeys::SelectionTopic));
    check(payload.value(QString(SuSelectionKeys::Path)).toString() == secondPath,
          QStringLiteral("switching editors replaces the subject"));
    check(activations > activationsAfterOpen && activationPath == secondPath,
          QStringLiteral("switching editors publishes the new current editor"));

    first->hide();
    QCoreApplication::processEvents();
    payload = topics->current(QString(SuSelectionKeys::SelectionTopic));
    check(payload.value(QString(SuSelectionKeys::Path)).toString() == secondPath,
          QStringLiteral("hiding a non-current editor does not clobber the current subject"));

    folder->setCurrentIndex(0);
    QCoreApplication::processEvents();
    first->show();
    QCoreApplication::processEvents();
    payload = topics->current(QString(SuSelectionKeys::SelectionTopic));
    check(payload.value(QString(SuSelectionKeys::Path)).toString() == firstPath,
          QStringLiteral("returning to the first editor restores its subject"));
    check(activationPath == firstPath, QStringLiteral("returning to the first editor publishes its activation again"));

    folder->removeTab(folder->indexOf(first));
    QCoreApplication::processEvents();
    payload = topics->current(QString(SuSelectionKeys::SelectionTopic));
    check(window.currentView() != first, QStringLiteral("the removed editor is no longer current"));
    check(payload.value(QString(SuSelectionKeys::Path)).toString() != firstPath,
          QStringLiteral("removing the current editor does not leave its stale subject"));
    delete first;
    QCoreApplication::processEvents();
    payload = topics->current(QString(SuSelectionKeys::SelectionTopic));
    check(payload.value(QString(SuSelectionKeys::Path)).toString() != firstPath,
          QStringLiteral("destroying the editor does not leave its stale subject"));

    folder->removeTab(folder->indexOf(second));
    delete second;
    return failures == 0 ? 0 : 1;
}
