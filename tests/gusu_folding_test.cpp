// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuFoldingController: tree-sitter fold ranges, block visibility, collapsed state across edits.

#include "SuDocumentSyntax.h"
#include "SuFoldingController.h"
#include "SuPlainTextViewer.h"
#include "SuTreeSitterLanguage.h"

#include <QApplication>
#include <QEventLoop>
#include <QFile>
#include <QPlainTextEdit>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>
#include <QTimer>
#include <QToolTip>
#include <QWidget>

#include <cstdio>

struct TSLanguage;
extern "C" const TSLanguage* tree_sitter_cpp(void);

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

SuTreeSitterLanguage cppLanguage(const QByteArray& folds)
{
    SuTreeSitterLanguage language;
    language.id = QStringLiteral("cpp");
    language.grammarFn = &tree_sitter_cpp;
    language.queries.insert(QStringLiteral("folds"), folds);
    language.lineCommentPrefix = QStringLiteral("//");
    language.foldFallback = SuTreeSitterLanguage::FoldFallback::Braces;
    language.foldPreprocessor = true;
    language.sizeLimit = -1;
    return language;
}

bool isVisible(const QTextDocument& document, int blockNumber)
{
    const QTextBlock block = document.findBlockByNumber(blockNumber);
    return block.isValid() && block.isVisible();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-folding-test"));

    QFile foldsFile { QStringLiteral(GUSU_CPP_FOLDS) };
    const bool foldsLoaded = foldsFile.open(QIODevice::ReadOnly);
    check(foldsLoaded, QStringLiteral("the curated folds query loads"));
    if (!foldsLoaded)
    {
        return 1;
    }
    const QByteArray folds = foldsFile.readAll();

    QTextDocument document;
    const QString source = QStringLiteral("int main()\n"
                                          "{\n"
                                          "    int a = 0;\n"
                                          "    if (a) {\n"
                                          "        a++;\n"
                                          "    }\n"
                                          "    return a;\n"
                                          "}\n");
    document.setPlainText(source);

    SuDocumentSyntax syntax { &document, cppLanguage(folds) };
    check(syntax.isAvailable(), QStringLiteral("the folding session is available"));
    SuFoldingController folding { &document, &syntax };
    check(folding.isAvailable(), QStringLiteral("the folding controller is available"));
    check(folding.ranges().size() >= 2, QStringLiteral("the function and the if block are foldable"));

    const SuFoldRange* function = folding.rangeStartingAt(1);
    check(function != nullptr, QStringLiteral("the function body starts a fold"));
    check(function != nullptr && function->endBlock == 7,
          QStringLiteral("the function fold reaches the closing brace"));
    const SuFoldRange* conditional = folding.rangeStartingAt(3);
    check(conditional != nullptr && conditional->endBlock == 5, QStringLiteral("the if body is a fold"));
    check(folding.rangeAt(4) == conditional, QStringLiteral("the innermost range at the if body is the if"));

    check(folding.markers().size() >= 2, QStringLiteral("the gutter gets one marker per foldable line"));

    // Fold the function: its first line stays visible, the body does not.
    folding.foldAt(1);
    check(isVisible(document, 1), QStringLiteral("the folded first line stays visible"));
    check(!isVisible(document, 2), QStringLiteral("the function body is hidden"));
    check(isVisible(document, 7), QStringLiteral("the closing brace stays visible"));
    check(folding.isCollapsed(*function), QStringLiteral("the function fold is recorded as collapsed"));
    check(folding.markers().first().collapsed, QStringLiteral("the marker reports the collapsed state"));

    folding.unfoldAt(1);
    check(isVisible(document, 2) && isVisible(document, 7), QStringLiteral("unfolding restores the body"));

    // The innermost range is what a cursor inside a nested block folds.
    folding.toggleAt(3);
    check(!isVisible(document, 4), QStringLiteral("the if body is hidden"));
    check(isVisible(document, 3) && isVisible(document, 5),
          QStringLiteral("the if line and its closing brace stay visible"));
    folding.unfoldPosition(source.indexOf(QStringLiteral("a++")));
    check(isVisible(document, 4), QStringLiteral("revealing a hidden position unfolds it"));

    // Nested folds: revealing a position in the inner block unfolds its ancestors too.
    folding.foldAt(1);
    folding.foldAt(3);
    folding.unfoldPosition(source.indexOf(QStringLiteral("a++")));
    check(isVisible(document, 2) && isVisible(document, 4),
          QStringLiteral("revealing a doubly folded position unfolds every ancestor"));

    // An edit after the folded construct keeps it folded: the state is keyed by its start.
    folding.foldAt(1);
    check(!isVisible(document, 2), QStringLiteral("the function is folded again"));
    QTextCursor cursor { &document };
    const QTextBlock startLine = document.findBlockByNumber(1);
    cursor.setPosition(startLine.position() + startLine.length() - 1);
    cursor.insertText(QStringLiteral(" // note"));
    check(!isVisible(document, 2), QStringLiteral("an edit after the fold start keeps the fold"));
    check(folding.ranges().size() >= 2, QStringLiteral("the ranges survive an edit"));

    folding.unfoldAll();
    check(isVisible(document, 2) && isVisible(document, 7), QStringLiteral("unfold all restores every block"));

    folding.foldAll();
    check(!isVisible(document, 2), QStringLiteral("fold all collapses the function body"));
    folding.unfoldAll();

    // A language without a folds query leaves folding unavailable rather than failing.
    SuTreeSitterLanguage withoutFolds = cppLanguage(QByteArray {});
    QTextDocument plainDocument;
    plainDocument.setPlainText(source);
    SuDocumentSyntax plainSyntax { &plainDocument, withoutFolds };
    SuFoldingController plainFolding { &plainDocument, &plainSyntax };
    check(!plainFolding.isAvailable(), QStringLiteral("a language without folds is not foldable"));
    check(plainFolding.ranges().isEmpty(), QStringLiteral("an unavailable controller has no ranges"));

    // The gutter reports a marker click; the editor owns what happens next.
    SuPlainTextViewer viewer;
    viewer.resize(400, 300);
    viewer.setDocument(&document);
    viewer.setLineNumbersVisible(true);
    viewer.setFoldMarkers({ SuFoldMarker { 0, false } });
    viewer.show();
    QCoreApplication::processEvents();

    int clickedBlock = -1;
    QObject::connect(&viewer, &SuTextViewer::foldMarkerClicked, &viewer, [&clickedBlock](int blockNumber)
    {
        clickedBlock = blockNumber;
    });
    if (QWidget* gutter = viewer.findChild<QWidget*>(QStringLiteral("suLineNumberArea")))
    {
        // The fold column is the rightmost part of the gutter, next to the text.
        const QPointF click { static_cast<qreal>(gutter->width()) - 4.0, 4.0 };
        QMouseEvent press { QEvent::MouseButtonPress, click, click, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier };
        QApplication::sendEvent(gutter, &press);
    }
    check(clickedBlock == 0, QStringLiteral("clicking the gutter fold column reports the block"));

    // A collapsed braced range gets an inline "..." after the opening brace; it toggles too.
    const QTextBlock braceLine = document.findBlockByNumber(1);
    const int braceOffset = braceLine.text().indexOf(QLatin1Char('{'));
    check(braceOffset >= 0, QStringLiteral("the folded line carries the opening brace"));
    viewer.setFoldMarkers({ SuFoldMarker { 1, true, braceLine.position() + braceOffset, 7 } });
    QCoreApplication::processEvents();

    QWidget* placeholder = viewer.viewportWidget()->findChild<QWidget*>(QStringLiteral("suFoldPlaceholder"));
    check(placeholder != nullptr && placeholder->isVisible(),
          QStringLiteral("a collapsed brace gets an inline fold affordance"));
    const QFontMetrics metrics { viewer.font() };
    const int lineHeight = qMax(metrics.height(), metrics.lineSpacing());
    const int placeholderHeight = placeholder ? placeholder->height() : -1;
    check(placeholder != nullptr && placeholderHeight >= metrics.height() - 1 && placeholderHeight <= lineHeight + 1,
          QStringLiteral("the inline fold affordance is one text line tall: %1 (height %2, line %3)")
              .arg(placeholderHeight)
              .arg(metrics.height())
              .arg(lineHeight));
    check(placeholder != nullptr && placeholder->width() > metrics.horizontalAdvance(QStringLiteral("...")),
          QStringLiteral("the inline fold affordance has horizontal padding"));
    QString previewTip;
    if (placeholder)
    {
        const QPoint local { 4, 4 };
        QHelpEvent helpEvent { QEvent::ToolTip, local, placeholder->mapToGlobal(local) };
        QApplication::sendEvent(placeholder, &helpEvent);
        previewTip = QToolTip::text();
        QToolTip::hideText();
    }
    check(previewTip.contains(QStringLiteral("int a = 0;")),
          QStringLiteral("the inline fold affordance previews the hidden lines"));

    clickedBlock = -1;
    if (placeholder)
    {
        const QPointF center { placeholder->width() / 2.0, placeholder->height() / 2.0 };
        QMouseEvent press { QEvent::MouseButtonPress, center, center, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier };
        QApplication::sendEvent(placeholder, &press);
    }
    check(clickedBlock == 1, QStringLiteral("clicking the inline fold affordance reports the block"));

    // Consecutive line comments fold as one paragraph when there are at least three lines.
    {
        QTextDocument lineCommentDocument;
        lineCommentDocument.setPlainText(QStringLiteral("// one\n"
                                                        "// two\n"
                                                        "// three\n"
                                                        "// four\n"
                                                        "int main() { return 0; }\n"));
        SuDocumentSyntax lineCommentSyntax { &lineCommentDocument, cppLanguage(folds) };
        SuFoldingController lineCommentFolding { &lineCommentDocument, &lineCommentSyntax };
        const SuFoldRange* paragraph = lineCommentFolding.rangeStartingAt(0);
        check(paragraph != nullptr && paragraph->endBlock == 3 && !paragraph->keepLastLine,
              QStringLiteral("four consecutive line comments are one paragraph fold"));
        if (paragraph)
        {
            lineCommentFolding.foldAt(0);
            check(isVisible(lineCommentDocument, 0) && !isVisible(lineCommentDocument, 1) &&
                      !isVisible(lineCommentDocument, 2) && !isVisible(lineCommentDocument, 3) &&
                      isVisible(lineCommentDocument, 4),
                  QStringLiteral("a folded comment paragraph keeps only its first line"));
        }

        QTextDocument twoLineDocument;
        twoLineDocument.setPlainText(QStringLiteral("// one\n"
                                                    "// two\n"
                                                    "int main() { return 0; }\n"));
        SuDocumentSyntax twoLineSyntax { &twoLineDocument, cppLanguage(folds) };
        SuFoldingController twoLineFolding { &twoLineDocument, &twoLineSyntax };
        check(twoLineFolding.rangeStartingAt(0) == nullptr,
              QStringLiteral("two consecutive line comments are below the fold threshold"));

        QTextDocument separatedDocument;
        separatedDocument.setPlainText(QStringLiteral("// one\n"
                                                      "// two\n"
                                                      "\n"
                                                      "// three\n"
                                                      "// four\n"
                                                      "// five\n"
                                                      "int main() { return 0; }\n"));
        SuDocumentSyntax separatedSyntax { &separatedDocument, cppLanguage(folds) };
        SuFoldingController separatedFolding { &separatedDocument, &separatedSyntax };
        check(separatedFolding.rangeStartingAt(0) == nullptr &&
                  separatedFolding.rangeStartingAt(3) != nullptr,
              QStringLiteral("a blank line starts a new comment paragraph"));
    }

    // Comment-only folding must leave code folds untouched, and vice versa.
    {
        QTextDocument mixedDocument;
        mixedDocument.setPlainText(QStringLiteral("// one\n"
                                                  "// two\n"
                                                  "// three\n"
                                                  "int main()\n"
                                                  "{\n"
                                                  "    return 0;\n"
                                                  "}\n"));
        SuDocumentSyntax mixedSyntax { &mixedDocument, cppLanguage(folds) };
        SuFoldingController mixedFolding { &mixedDocument, &mixedSyntax };
        check(mixedFolding.foldAt(4) != nullptr, QStringLiteral("the code body is folded first"));
        check(!isVisible(mixedDocument, 5), QStringLiteral("the code body is hidden"));

        mixedFolding.foldComments();
        check(!isVisible(mixedDocument, 1) && !isVisible(mixedDocument, 2),
              QStringLiteral("Fold All Comments hides the comment paragraph"));
        check(!isVisible(mixedDocument, 5), QStringLiteral("Fold All Comments leaves the code fold alone"));

        mixedFolding.unfoldComments();
        check(isVisible(mixedDocument, 1) && isVisible(mixedDocument, 2),
              QStringLiteral("Unfold All Comments restores the comment paragraph"));
        check(!isVisible(mixedDocument, 5), QStringLiteral("Unfold All Comments leaves the code fold alone"));
        check(mixedFolding.hasCollapsedComments() == false && mixedFolding.hasCollapsed(),
              QStringLiteral("comment fold state is tracked separately"));
    }

    // Comments and namespaces use the same inline affordance: a construct without a brace on
    // its first line anchors the box at the end of that line, a braced one after its brace.
    {
        QTextDocument commentDocument;
        commentDocument.setPlainText(QStringLiteral("/*\n"
                                                    " * hidden comment line one\n"
                                                    " * hidden comment line two\n"
                                                    " */\n"
                                                    "int main() { return 0; }\n"));
        SuDocumentSyntax commentSyntax { &commentDocument, cppLanguage(folds) };
        SuFoldingController commentFolding { &commentDocument, &commentSyntax };
        const SuFoldRange* commentRange = commentFolding.rangeStartingAt(0);
        check(commentRange != nullptr && commentRange->endBlock == 3 && commentRange->isComment,
              QStringLiteral("the multi-line block comment is a foldable comment"));
        commentFolding.foldAt(0);
        check(isVisible(commentDocument, 0) && !isVisible(commentDocument, 1) &&
                  !isVisible(commentDocument, 2) && isVisible(commentDocument, 3),
              QStringLiteral("folding the comment hides its inner lines and keeps both ends"));

        SuPlainTextViewer commentViewer;
        commentViewer.resize(400, 200);
        commentViewer.setDocument(&commentDocument);
        commentViewer.show();
        QCoreApplication::processEvents();
        commentViewer.setFoldMarkers(commentFolding.markers());
        QCoreApplication::processEvents();

        auto* commentPlaceholder =
            commentViewer.viewportWidget()->findChild<QWidget*>(QStringLiteral("suFoldPlaceholder"));
        check(commentPlaceholder != nullptr && commentPlaceholder->isVisible(),
              QStringLiteral("a collapsed comment gets an inline fold affordance"));
        auto* commentEdit = qobject_cast<QPlainTextEdit*>(commentViewer.inputWidget());
        QTextCursor commentLineEnd { &commentDocument };
        commentLineEnd.setPosition(commentDocument.findBlockByNumber(0).position() +
                                   commentDocument.findBlockByNumber(0).length() - 1);
        const QRect commentEndCaret = commentEdit ? commentEdit->cursorRect(commentLineEnd) : QRect {};
        check(commentPlaceholder != nullptr && commentEndCaret.isValid() &&
                  commentPlaceholder->y() == commentEndCaret.top() &&
                  commentPlaceholder->x() == commentEndCaret.left() + 2,
              QStringLiteral("the comment's inline affordance sits at the end of its first line"));

        QString commentTip;
        if (commentPlaceholder)
        {
            const QPoint local { 4, 4 };
            QHelpEvent helpEvent { QEvent::ToolTip, local, commentPlaceholder->mapToGlobal(local) };
            QApplication::sendEvent(commentPlaceholder, &helpEvent);
            commentTip = QToolTip::text();
            QToolTip::hideText();
        }
        check(commentTip.contains(QStringLiteral("hidden comment line one")),
              QStringLiteral("hovering the comment's inline affordance previews the hidden text"));

        int commentClickedBlock = -1;
        QObject::connect(&commentViewer, &SuTextViewer::foldMarkerClicked, &commentViewer,
                         [&commentClickedBlock](int blockNumber) { commentClickedBlock = blockNumber; });
        if (commentPlaceholder)
        {
            const QPointF center { commentPlaceholder->width() / 2.0, commentPlaceholder->height() / 2.0 };
            QMouseEvent press { QEvent::MouseButtonPress, center, center, Qt::LeftButton, Qt::LeftButton,
                                Qt::NoModifier };
            QApplication::sendEvent(commentPlaceholder, &press);
        }
        check(commentClickedBlock == 0,
              QStringLiteral("clicking the comment's inline affordance reports the block"));
    }

    {
        QTextDocument namespaceDocument;
        namespaceDocument.setPlainText(QStringLiteral("namespace demo {\n"
                                                      "    int hidden = 1;\n"
                                                      "    int alsoHidden = 2;\n"
                                                      "}\n"));
        SuDocumentSyntax namespaceSyntax { &namespaceDocument, cppLanguage(folds) };
        SuFoldingController namespaceFolding { &namespaceDocument, &namespaceSyntax };
        const SuFoldRange* namespaceRange = namespaceFolding.rangeStartingAt(0);
        check(namespaceRange != nullptr && namespaceRange->endBlock == 3,
              QStringLiteral("the namespace body is foldable"));
        namespaceFolding.foldAt(0);
        check(isVisible(namespaceDocument, 0) && !isVisible(namespaceDocument, 1) &&
                  isVisible(namespaceDocument, 3),
              QStringLiteral("folding the namespace hides its body and keeps both ends"));

        SuPlainTextViewer namespaceViewer;
        namespaceViewer.resize(400, 200);
        namespaceViewer.setDocument(&namespaceDocument);
        namespaceViewer.show();
        QCoreApplication::processEvents();
        namespaceViewer.setFoldMarkers(namespaceFolding.markers());
        QCoreApplication::processEvents();

        auto* namespacePlaceholder =
            namespaceViewer.viewportWidget()->findChild<QWidget*>(QStringLiteral("suFoldPlaceholder"));
        check(namespacePlaceholder != nullptr && namespacePlaceholder->isVisible(),
              QStringLiteral("a collapsed namespace gets an inline fold affordance"));
        auto* namespaceEdit = qobject_cast<QPlainTextEdit*>(namespaceViewer.inputWidget());
        const QTextBlock namespaceLine = namespaceDocument.findBlockByNumber(0);
        const int namespaceBrace = namespaceLine.text().indexOf(QLatin1Char('{'));
        QTextCursor braceCaret { &namespaceDocument };
        braceCaret.setPosition(namespaceLine.position() + namespaceBrace + 1);
        const QRect braceRect = namespaceEdit ? namespaceEdit->cursorRect(braceCaret) : QRect {};
        check(namespacePlaceholder != nullptr && namespaceBrace > 0 && braceRect.isValid() &&
                  namespacePlaceholder->y() == braceRect.top() &&
                  namespacePlaceholder->x() == braceRect.left() + 2,
              QStringLiteral("the namespace's inline affordance sits after its opening brace"));

        QString namespaceTip;
        if (namespacePlaceholder)
        {
            const QPoint local { 4, 4 };
            QHelpEvent helpEvent { QEvent::ToolTip, local, namespacePlaceholder->mapToGlobal(local) };
            QApplication::sendEvent(namespacePlaceholder, &helpEvent);
            namespaceTip = QToolTip::text();
            QToolTip::hideText();
        }
        check(namespaceTip.contains(QStringLiteral("int hidden = 1;")),
              QStringLiteral("hovering the namespace's inline affordance previews the body"));
    }

    // A shell statement can contain a `${...}` expansion before its real statement end. The
    // inline box belongs after the whole first line (`then` here), not after that inner brace.
    {
        QTextDocument shellDocument;
        shellDocument.setPlainText(QStringLiteral("if [ -n \"${GUSU_DIR:-}\" ]; then\n"
                                                  "    echo hidden\n"
                                                  "fi\n"));
        SuPlainTextViewer shellViewer;
        shellViewer.resize(480, 200);
        shellViewer.setDocument(&shellDocument);
        shellViewer.show();
        QCoreApplication::processEvents();
        shellViewer.setFoldMarkers({ SuFoldMarker { 0, true, 0, 2 } });
        QCoreApplication::processEvents();

        auto* shellPlaceholder =
            shellViewer.viewportWidget()->findChild<QWidget*>(QStringLiteral("suFoldPlaceholder"));
        check(shellPlaceholder != nullptr && shellPlaceholder->isVisible(),
              QStringLiteral("a collapsed shell condition gets an inline fold affordance"));
        auto* shellEdit = qobject_cast<QPlainTextEdit*>(shellViewer.inputWidget());
        const QTextBlock shellLine = shellDocument.findBlockByNumber(0);
        QTextCursor shellLineEnd { &shellDocument };
        shellLineEnd.setPosition(shellLine.position() + shellLine.length() - 1);
        const QRect shellEndCaret = shellEdit ? shellEdit->cursorRect(shellLineEnd) : QRect {};
        check(shellPlaceholder != nullptr && shellEndCaret.isValid() &&
                  shellPlaceholder->y() == shellEndCaret.top() &&
                  shellPlaceholder->x() == shellEndCaret.left() + 2,
              QStringLiteral("the shell inline affordance sits at the end of the first line, after then"));
    }

    // Fold rebuilds are deferred so the folds query is not on the key-press path. Any read
    // flushes the pending pass immediately; otherwise it runs on its own after a short pause.
    // The document gets the plain-text layout a real editor installs: without a layout Qt does
    // not deliver contentsChange for cursor edits, and the session would never see them.
    {
        QTextDocument burstDocument;
        burstDocument.setPlainText(QStringLiteral("int f()\n{\n    int a = 0;\n}\n"));
        burstDocument.setDocumentLayout(new QPlainTextDocumentLayout { &burstDocument });
        SuDocumentSyntax burstSyntax { &burstDocument, cppLanguage(folds) };
        SuFoldingController burstFolding { &burstDocument, &burstSyntax };

        int changes = 0;
        QObject::connect(&burstFolding, &SuFoldingController::changed, &burstFolding,
                         [&changes]() { ++changes; });

        QTextCursor cursor { &burstDocument };
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QStringLiteral("void g()\n{\n    int b = 0;\n}\n"));
        check(changes == 0, QStringLiteral("an edit defers the folds query"));
        check(burstFolding.ranges().size() >= 2, QStringLiteral("reading the ranges flushes the pending rebuild"));
        check(changes > 0, QStringLiteral("the flush reports the rebuilt ranges"));

        const int beforePause = changes;
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QStringLiteral("\nvoid h()\n{\n    int c = 0;\n}\n"));
        check(changes == beforePause, QStringLiteral("a second edit is deferred as well"));
        QEventLoop loop;
        QTimer::singleShot(300, &loop, &QEventLoop::quit);
        loop.exec();
        check(changes > beforePause, QStringLiteral("the deferred rebuild runs after the typing pause"));
        check(burstFolding.ranges().size() >= 3, QStringLiteral("the deferred rebuild picked up the new function"));
    }

    // Above the syntax cap there is no tree; C++ uses the brace/comment fallback so large
    // files keep a fold gutter.
    {
        QTextDocument cappedDocument;
        cappedDocument.setDocumentLayout(new QPlainTextDocumentLayout { &cappedDocument });
        cappedDocument.setPlainText(source);
        SuTreeSitterLanguage cappedLanguage = cppLanguage(folds);
        cappedLanguage.sizeLimit = 32;
        SuDocumentSyntax cappedSyntax { &cappedDocument, cappedLanguage };
        check(cappedSyntax.isSizeCapped() && !cappedSyntax.isAvailable(),
              QStringLiteral("the small cap marks the session as size-capped"));
        SuFoldingController cappedFolding { &cappedDocument, &cappedSyntax };
        check(cappedFolding.isAvailable(), QStringLiteral("a size-capped document has fallback folds"));
        QEventLoop indentationWake;
        QTimer::singleShot(5000, &indentationWake, &QEventLoop::quit);
        QObject::connect(&cappedFolding, &SuFoldingController::changed, &indentationWake, &QEventLoop::quit);
        indentationWake.exec();
        const SuFoldRange* body = cappedFolding.rangeStartingAt(1);
        const SuFoldRange* nested = cappedFolding.rangeStartingAt(3);
        check(body != nullptr && body->endBlock == 7 && body->keepLastLine && !body->isComment,
              QStringLiteral("the brace fallback folds the function body and keeps its closing brace"));
        check(nested != nullptr && nested->endBlock == 5 && nested->keepLastLine,
              QStringLiteral("the nested if body is a fold"));
        cappedFolding.foldAt(1);
        check(isVisible(cappedDocument, 1) && !isVisible(cappedDocument, 2) &&
                  !isVisible(cappedDocument, 6) && isVisible(cappedDocument, 7),
              QStringLiteral("the brace fold hides the body and keeps the closing brace"));

        // Comments, block comments and preprocessor conditionals fold without a tree too.
        QTextDocument fallbackDocument;
        fallbackDocument.setDocumentLayout(new QPlainTextDocumentLayout { &fallbackDocument });
        fallbackDocument.setPlainText(QStringLiteral("// one\n"
                                                     "// two\n"
                                                     "// three\n"
                                                     "/* a\n"
                                                     " * b\n"
                                                     " */\n"
                                                     "#if DEBUG\n"
                                                     "int x;\n"
                                                     "#endif\n"));
        SuDocumentSyntax fallbackSyntax { &fallbackDocument, cappedLanguage };
        SuFoldingController fallbackFolding { &fallbackDocument, &fallbackSyntax };
        QEventLoop fallbackWake;
        QTimer::singleShot(5000, &fallbackWake, &QEventLoop::quit);
        QObject::connect(&fallbackFolding, &SuFoldingController::changed, &fallbackWake, &QEventLoop::quit);
        fallbackWake.exec();
        const SuFoldRange* lineCommentRange = fallbackFolding.rangeStartingAt(0);
        check(lineCommentRange != nullptr && lineCommentRange->endBlock == 2 && !lineCommentRange->keepLastLine &&
                  lineCommentRange->isComment,
              QStringLiteral("a line-comment paragraph folds with its whole body hidden"));
        const SuFoldRange* blockCommentRange = fallbackFolding.rangeStartingAt(3);
        check(blockCommentRange != nullptr && blockCommentRange->endBlock == 5 && blockCommentRange->keepLastLine &&
                  blockCommentRange->isComment,
              QStringLiteral("a block comment folds and keeps its closing line"));
        const SuFoldRange* preprocessorRange = fallbackFolding.rangeStartingAt(6);
        check(preprocessorRange != nullptr && preprocessorRange->endBlock == 8 && preprocessorRange->keepLastLine,
              QStringLiteral("a preprocessor conditional folds from #if to its #endif"));
        check(fallbackFolding.rangeStartingAt(7) == nullptr,
              QStringLiteral("a preprocessor body statement is not its own fold"));

        // Indentation fallback (YAML and other indentation formats): an outer key's fold must
        // reach the last descendant line, not stop at its first child.
        QTextDocument indentDocument;
        indentDocument.setDocumentLayout(new QPlainTextDocumentLayout { &indentDocument });
        indentDocument.setPlainText(QStringLiteral("root:\n"
                                                   "  child:\n"
                                                   "    first\n"
                                                   "    second\n"
                                                   "next: 1\n"));
        SuTreeSitterLanguage indentLanguage = cappedLanguage;
        indentLanguage.foldFallback = SuTreeSitterLanguage::FoldFallback::Indentation;
        indentLanguage.lineCommentPrefix = QStringLiteral("#");
        SuDocumentSyntax indentSyntax { &indentDocument, indentLanguage };
        SuFoldingController indentFolding { &indentDocument, &indentSyntax };
        QEventLoop indentWake;
        QTimer::singleShot(5000, &indentWake, &QEventLoop::quit);
        QObject::connect(&indentFolding, &SuFoldingController::changed, &indentWake, &QEventLoop::quit);
        indentWake.exec();
        const SuFoldRange* outerRange = indentFolding.rangeStartingAt(0);
        const SuFoldRange* childRange = indentFolding.rangeStartingAt(1);
        check(outerRange != nullptr && outerRange->endBlock == 3 && !outerRange->keepLastLine,
              QStringLiteral("an indented outer fold reaches the last descendant line"));
        check(childRange != nullptr && childRange->endBlock == 3,
              QStringLiteral("an indented inner fold reaches the last descendant line"));
        indentFolding.foldAt(0);
        check(isVisible(indentDocument, 0) && !isVisible(indentDocument, 1) &&
                  !isVisible(indentDocument, 3) && isVisible(indentDocument, 4),
              QStringLiteral("folding the outer indentation range hides every descendant"));
    }

    return failures == 0 ? 0 : 1;
}
