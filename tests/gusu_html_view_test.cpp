// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The litehtml-backed HTML view: layout and painting through QPainter, CJK wrapping, local
// images, text selection/copy, anchor scrolling and link activation. Runs offscreen.

#include "SuHtmlView.h"
#include "SuMarkdownRenderer.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QImage>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QPixmap>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTextLayout>
#include <QTextLine>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QWheelEvent>

#include <functional>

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

bool waitFor(const std::function<bool()>& condition, int timeoutMs = 3000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    return condition();
}

void clickAt(QWidget* target, const QPointF& position, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    QMouseEvent press { QEvent::MouseButtonPress, position, position, Qt::LeftButton, Qt::LeftButton, modifiers };
    QMouseEvent release { QEvent::MouseButtonRelease, position, position, Qt::LeftButton, Qt::NoButton, modifiers };
    QApplication::sendEvent(target, &press);
    QApplication::sendEvent(target, &release);
}

void doubleClickAt(QWidget* target, const QPointF& position, Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    QMouseEvent doubleClick { QEvent::MouseButtonDblClick, position, position, Qt::LeftButton, Qt::LeftButton,
                              modifiers };
    QMouseEvent release { QEvent::MouseButtonRelease, position, position, Qt::LeftButton, Qt::NoButton, modifiers };
    QApplication::sendEvent(target, &doubleClick);
    QApplication::sendEvent(target, &release);
}

QString sampleDocument()
{
    return QStringLiteral(R"HTML(<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>Spin</title>
<style>
body { margin: 0; font-family: sans-serif; font-size: 16px; color: #111111; background: #ffffff; }
h1 { font-size: 28px; }
a { color: #0969da; }
pre { background: #f6f8fa; padding: 8px; }
table { border-collapse: collapse; }
td, th { border: 1px solid #d0d7de; padding: 4px 8px; }
</style></head>
<body>
<h1 id="top">标题 Heading</h1>
<p>中文段落 with <a id="sample-link" href="https://example.com/page">a link</a> and <code>inline</code>。</p>
<table><tr><th>列</th><th>值</th></tr><tr><td>中文</td><td>42</td></tr></table>
<pre><code>int main() { return 0; }
second line</code></pre>
<ul><li class="task-list-item"><input type="checkbox" disabled checked> done</li></ul>
<img src="dot.png" alt="dot" width="64" height="80">
<div style="height: 900px">tail</div>
<h2 id="target">目标 Target</h2>
</body></html>)HTML");
}

QString longChineseParagraph()
{
    QString text;
    for (int i = 0; i < 200; ++i)
    {
        text += QStringLiteral("中文换行测试");
    }
    return QStringLiteral("<html><body style=\"margin:0\"><p style=\"margin:0;font-size:16px\">%1</p></body></html>")
        .arg(text);
}
} // namespace

int main(int argc, char** argv)
{
    QTemporaryDir configDir;
    qputenv("XDG_CONFIG_HOME", configDir.path().toUtf8());
    QApplication app { argc, argv };

    QTemporaryDir fixtureDir;
    const QString imagePath = fixtureDir.path() + QStringLiteral("/dot.png");
    QImage dot { 64, 200, QImage::Format_ARGB32_Premultiplied };
    dot.fill(QColor { 220, 40, 40 });
    check(dot.save(imagePath), QStringLiteral("image fixture is written"));

    SuHtmlView view;
    view.resize(480, 320);
    view.show();
    QCoreApplication::processEvents();
    check(view.viewport()->width() > 0, QStringLiteral("viewport has a width before loading"));

    view.setBaseUrl(QUrl::fromLocalFile(fixtureDir.path() + QStringLiteral("/")));
    view.setHtml(sampleDocument());
    QCoreApplication::processEvents();

    check(view.title() == QStringLiteral("Spin"), QStringLiteral("the document title is read"));
    check(view.verticalScrollBar()->maximum() > 0, QStringLiteral("tall content gets a vertical scroll range"));

    QPixmap shot = view.viewport()->grab();
    const QImage shotImage = shot.toImage();
    int darkPixels = 0;
    for (int y = 0; y < shotImage.height(); ++y)
    {
        for (int x = 0; x < shotImage.width(); ++x)
        {
            const QColor color = shotImage.pixelColor(x, y);
            if (color.red() < 100 && color.green() < 100 && color.blue() < 100)
            {
                ++darkPixels;
            }
        }
    }
    check(darkPixels > 0, QStringLiteral("painting produces visible text pixels"));
    if (const QString snapshotPath = qEnvironmentVariable("GUSU_HTML_VIEW_SNAPSHOT"); !snapshotPath.isEmpty())
    {
        QDir().mkpath(QFileInfo { snapshotPath }.absolutePath());
        check(shot.save(snapshotPath), QStringLiteral("snapshot image is written to %1").arg(snapshotPath));
    }

    view.selectAll();
    const QString selected = view.selectedText();
    check(selected.contains(QStringLiteral("中文段落")), QStringLiteral("selectAll exposes the CJK paragraph text"));
    check(selected.contains(QStringLiteral("目标 Target")), QStringLiteral("selectAll exposes the trailing heading"));
    check(!selected.contains(QStringLiteral("<h1")), QStringLiteral("selection is plain text, not markup"));

    QApplication::clipboard()->clear();
    view.setFocus();
    QKeyEvent copyEvent { QEvent::KeyPress, Qt::Key_C, Qt::ControlModifier };
    QApplication::sendEvent(&view, &copyEvent);
    check(QApplication::clipboard()->text().contains(QStringLiteral("中文段落")),
          QStringLiteral("Ctrl+C copies the selected text"));
    view.clearSelection();
    check(view.selectedText().isEmpty(), QStringLiteral("clearSelection empties the selection"));

    QAction* copyAction = view.findChild<QAction*>(QStringLiteral("htmlViewCopyAction"));
    QAction* selectAllAction = view.findChild<QAction*>(QStringLiteral("htmlViewSelectAllAction"));
    QAction* findAction = view.findChild<QAction*>(QStringLiteral("htmlViewFindAction"));
    QAction* zoomInAction = view.findChild<QAction*>(QStringLiteral("htmlViewZoomInAction"));
    QAction* zoomOutAction = view.findChild<QAction*>(QStringLiteral("htmlViewZoomOutAction"));
    QAction* zoomResetAction = view.findChild<QAction*>(QStringLiteral("htmlViewZoomResetAction"));
    check(copyAction && selectAllAction && findAction && zoomInAction && zoomOutAction && zoomResetAction,
          QStringLiteral("the preview owns its Copy, Select All, Find and Zoom actions"));
    check(copyAction && copyAction->shortcut() == QKeySequence(QKeySequence::Copy),
          QStringLiteral("the preview Copy action carries the Copy shortcut"));
    check(selectAllAction && selectAllAction->shortcut() == QKeySequence(QKeySequence::SelectAll),
          QStringLiteral("the preview Select All action carries the Select All shortcut"));
    check(findAction && findAction->shortcut() == QKeySequence(QKeySequence::Find),
          QStringLiteral("the preview Find action carries the Find shortcut"));
    check(zoomInAction &&
              zoomInAction->shortcuts().contains(QKeySequence { Qt::CTRL | Qt::Key_Plus }) &&
              zoomInAction->shortcuts().contains(QKeySequence { Qt::CTRL | Qt::Key_Equal }),
          QStringLiteral("the preview Zoom In action carries both zoom-in shortcuts"));
    check(zoomOutAction && zoomOutAction->shortcut() == QKeySequence { Qt::CTRL | Qt::Key_Minus },
          QStringLiteral("the preview Zoom Out action carries the zoom-out shortcut"));
    check(zoomResetAction && zoomResetAction->shortcut() == QKeySequence { Qt::CTRL | Qt::Key_0 },
          QStringLiteral("the preview Reset Zoom action carries the reset shortcut"));

    view.setFocus();
    QKeyEvent selectAllOverride { QEvent::ShortcutOverride, Qt::Key_A, Qt::ControlModifier };
    selectAllOverride.ignore();
    QApplication::sendEvent(&view, &selectAllOverride);
    check(selectAllOverride.isAccepted(),
          QStringLiteral("Ctrl+A is claimed by the preview instead of the source editor"));
    QKeyEvent selectAllKey { QEvent::KeyPress, Qt::Key_A, Qt::ControlModifier };
    QApplication::sendEvent(&view, &selectAllKey);
    check(view.selectedText().contains(QStringLiteral("中文段落")),
          QStringLiteral("Ctrl+A selects the rendered preview text"));
    view.clearSelection();

    bool findRequested = false;
    QObject::connect(&view, &SuHtmlView::findRequested, &view, [&findRequested]()
    {
        findRequested = true;
    });
    QKeyEvent findOverride { QEvent::ShortcutOverride, Qt::Key_F, Qt::ControlModifier };
    findOverride.ignore();
    QApplication::sendEvent(&view, &findOverride);
    check(findOverride.isAccepted(), QStringLiteral("Ctrl+F is claimed by the preview"));
    QKeyEvent findKey { QEvent::KeyPress, Qt::Key_F, Qt::ControlModifier };
    QApplication::sendEvent(&view, &findKey);
    check(findRequested, QStringLiteral("Ctrl+F asks the preview to show its Find action"));
    findRequested = false;
    if (findAction)
    {
        findAction->trigger();
    }
    check(findRequested, QStringLiteral("the preview Find action is wired to findRequested"));

    bool menuHasCopy = false;
    bool menuHasSelectAll = false;
    bool menuHasFind = false;
    bool menuHasZoomIn = false;
    bool menuHasZoomOut = false;
    bool menuHasZoomReset = false;
    QTimer::singleShot(50, &view, [&]()
    {
        auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
        if (!menu)
        {
            return;
        }
        for (QAction* action : menu->actions())
        {
            menuHasCopy = menuHasCopy || action == copyAction;
            menuHasSelectAll = menuHasSelectAll || action == selectAllAction;
            menuHasFind = menuHasFind || action == findAction;
            menuHasZoomIn = menuHasZoomIn || action == zoomInAction;
            menuHasZoomOut = menuHasZoomOut || action == zoomOutAction;
            menuHasZoomReset = menuHasZoomReset || action == zoomResetAction;
        }
        menu->close();
    });
    QContextMenuEvent contextMenu { QContextMenuEvent::Mouse, QPoint(2, 2),
                                    view.viewport()->mapToGlobal(QPoint(2, 2)) };
    QApplication::sendEvent(view.viewport(), &contextMenu);
    check(menuHasCopy && menuHasSelectAll && menuHasFind && menuHasZoomIn && menuHasZoomOut && menuHasZoomReset,
          QStringLiteral("the preview context menu uses the shared text and zoom actions"));

    view.setZoomPercent(100);
    QKeyEvent zoomInOverride { QEvent::ShortcutOverride, Qt::Key_Plus, Qt::ControlModifier };
    zoomInOverride.ignore();
    QApplication::sendEvent(&view, &zoomInOverride);
    check(zoomInOverride.isAccepted(), QStringLiteral("Ctrl++ is claimed by the preview"));
    QKeyEvent zoomInKey { QEvent::KeyPress, Qt::Key_Plus, Qt::ControlModifier };
    QApplication::sendEvent(&view, &zoomInKey);
    check(view.zoomPercent() == 110, QStringLiteral("Ctrl++ zooms the preview in"));
    QKeyEvent zoomOutKey { QEvent::KeyPress, Qt::Key_Minus, Qt::ControlModifier };
    QApplication::sendEvent(&view, &zoomOutKey);
    check(view.zoomPercent() == 100, QStringLiteral("Ctrl+- zooms the preview out"));
    view.setZoomPercent(150);
    QKeyEvent zoomResetKey { QEvent::KeyPress, Qt::Key_0, Qt::ControlModifier };
    QApplication::sendEvent(&view, &zoomResetKey);
    check(view.zoomPercent() == 100, QStringLiteral("Ctrl+0 resets the preview zoom"));
    QWheelEvent zoomInWheel { QPointF { 20, 20 }, QPointF { 20, 20 }, QPoint { 0, 0 },   QPoint { 0, 120 },
                              Qt::NoButton,       Qt::ControlModifier, Qt::NoScrollPhase, false };
    QApplication::sendEvent(view.viewport(), &zoomInWheel);
    check(view.zoomPercent() == 110, QStringLiteral("Ctrl+wheel zooms the preview in"));
    QWheelEvent zoomOutWheel { QPointF { 20, 20 }, QPointF { 20, 20 }, QPoint { 0, 0 },   QPoint { 0, -120 },
                               Qt::NoButton,       Qt::ControlModifier, Qt::NoScrollPhase, false };
    QApplication::sendEvent(view.viewport(), &zoomOutWheel);
    check(view.zoomPercent() == 100, QStringLiteral("Ctrl+wheel zooms the preview out"));
    view.setZoomPercent(1000);
    check(view.zoomPercent() == 300, QStringLiteral("preview zoom clamps to its maximum"));
    view.setZoomPercent(1);
    check(view.zoomPercent() == 50, QStringLiteral("preview zoom clamps to its minimum"));
    view.setZoomPercent(100);

    view.verticalScrollBar()->setValue(0);
    const int maximumAtNormalZoom = view.verticalScrollBar()->maximum();
    view.setZoomPercent(200);
    QCoreApplication::processEvents();
    check(view.zoomPercent() == 200 && view.verticalScrollBar()->maximum() > maximumAtNormalZoom,
          QStringLiteral("preview zoom scales the rendered layout and scroll range"));
    view.setZoomPercent(100);

    const QString plain = view.plainText();
    check(plain.contains(QStringLiteral("中文段落")) && plain.contains(QStringLiteral("目标 Target")),
          QStringLiteral("plainText exposes the rendered document text"));

    view.verticalScrollBar()->setValue(0);
    const int targetMatches = view.findMatches(QRegularExpression(QStringLiteral("Target")));
    check(targetMatches == 1 && view.findMatchCount() == 1, QStringLiteral("findMatches counts rendered text"));
    check(view.setCurrentFindMatch(0) && view.currentFindMatch() == 0,
          QStringLiteral("setCurrentFindMatch selects the first match"));
    QCoreApplication::processEvents();
    check(view.verticalScrollBar()->value() > 0, QStringLiteral("selecting a match scrolls it into view"));
    view.clearFindMatches();
    check(view.findMatchCount() == 0 && view.currentFindMatch() == -1,
          QStringLiteral("clearFindMatches resets the search state"));
    view.verticalScrollBar()->setValue(0);
    QApplication::setWheelScrollLines(3);
    QWheelEvent highResolutionWheel { QPointF { 20, 20 }, QPointF { 20, 20 }, QPoint { 0, 0 },   QPoint { 0, -30 },
                                      Qt::NoButton,       Qt::NoModifier,     Qt::NoScrollPhase, false };
    QApplication::sendEvent(view.viewport(), &highResolutionWheel);
    QCoreApplication::processEvents();
    check(view.verticalScrollBar()->value() > 0,
          QStringLiteral("a fractional high-resolution wheel delta still scrolls"));
    view.verticalScrollBar()->setValue(0);
    QWheelEvent mixedDeltas { QPointF { 20, 20 }, QPointF { 20, 20 }, QPoint { 0, 5 },   QPoint { 0, -120 },
                              Qt::NoButton,       Qt::NoModifier,     Qt::NoScrollPhase, false };
    QApplication::sendEvent(view.viewport(), &mixedDeltas);
    QCoreApplication::processEvents();
    check(view.verticalScrollBar()->value() >= 120,
          QStringLiteral("angleDelta wins over the tiny pixelDelta of a smooth-scroll device"));
    view.verticalScrollBar()->setValue(0);

    check(view.scrollToAnchor(QStringLiteral("target")), QStringLiteral("an id anchor is found"));
    QCoreApplication::processEvents();
    check(view.verticalScrollBar()->value() > 0, QStringLiteral("scrollToAnchor scrolls the view"));
    const int anchorAtNormalZoom = view.verticalScrollBar()->value();
    view.setZoomPercent(200);
    check(view.scrollToAnchor(QStringLiteral("target")), QStringLiteral("an id anchor is found at zoom"));
    check(view.verticalScrollBar()->value() > anchorAtNormalZoom,
          QStringLiteral("scrollToAnchor scales with preview zoom"));
    view.setZoomPercent(100);
    view.verticalScrollBar()->setValue(0);
    QCoreApplication::processEvents();

    // CJK: a paragraph with no spaces must wrap at the viewport width instead of becoming one
    // enormous line.
    SuHtmlView cjkView;
    cjkView.resize(300, 120);
    cjkView.show();
    cjkView.setHtml(longChineseParagraph());
    QCoreApplication::processEvents();
    check(cjkView.verticalScrollBar()->maximum() > 0,
          QStringLiteral("a long CJK paragraph wraps and creates a scroll range"));

    // A primary font that does not cover CJK makes Qt shape "A、" with a fallback font whose
    // ascent is larger than the primary metrics. QPainter's rectangle-aligned drawText used that
    // ascent for the baseline, while litehtml laid the line out with the primary metrics; the
    // whole run was pushed down and clipped by the placement rectangle. The view must keep the
    // primary baseline (and paint the fallback glyphs outside the line box).
    {
        QFont primary = QApplication::font();
        primary.setPixelSize(48);
        const auto fallbackShiftsBaseline = [](const QFont& font)
        {
            QTextLayout layout { QStringLiteral("A、"), font };
            layout.beginLayout();
            const QTextLine line = layout.createLine();
            layout.endLayout();
            return line.ascent() > QFontMetrics { font }.ascent() + 2.0;
        };
        if (!fallbackShiftsBaseline(primary))
        {
            const QStringList candidates { QStringLiteral("DejaVu Sans"), QStringLiteral("Liberation Sans"),
                                           QStringLiteral("Ubuntu"), QStringLiteral("Adwaita Sans"),
                                           QStringLiteral("Noto Sans") };
            for (const QString& family : candidates)
            {
                if (!QFontDatabase::hasFamily(family))
                {
                    continue;
                }
                QFont candidate { family };
                candidate.setPixelSize(48);
                if (fallbackShiftsBaseline(candidate))
                {
                    primary = candidate;
                    break;
                }
            }
        }
        if (!fallbackShiftsBaseline(primary))
        {
            QTextStream { stdout } << "skip: no installed font has a CJK fallback with a taller ascent\n";
        }
        else
        {
            const auto topInkRow = [&primary](const QString& text)
            {
                SuHtmlView baselineView;
                baselineView.resize(400, 200);
                baselineView.setDefaultFont(primary);
                baselineView.setDocumentStyleSheet(QStringLiteral(
                    "body{margin:0;padding:0;color:#000000;background-color:#ffffff;font-family:sans-serif;}"
                    "p{margin:0;padding:0;font-size:48px;line-height:normal;}"));
                baselineView.setHtml(QStringLiteral("<html><body><p>%1</p></body></html>").arg(text));
                baselineView.show();
                QCoreApplication::processEvents();
                const QImage image = baselineView.viewport()->grab().toImage();
                for (int y = 0; y < image.height(); ++y)
                {
                    for (int x = 0; x < image.width(); ++x)
                    {
                        if (qGray(image.pixel(x, y)) < 128)
                        {
                            return y;
                        }
                    }
                }
                return -1;
            };
            const int latinTop = topInkRow(QStringLiteral("A"));
            const int mixedTop = topInkRow(QStringLiteral("A、"));
            check(latinTop >= 0 && mixedTop >= 0, QStringLiteral("the fallback baseline probes paint ink"));
            check(qAbs(latinTop - mixedTop) <= 1,
                  QStringLiteral("a mixed-script run keeps the primary-font baseline (latin top %1, mixed top %2)")
                      .arg(latinTop)
                      .arg(mixedTop));
        }
    }

    // A local image reports its decoded size to the layout engine.
    SuHtmlView imageView;
    imageView.resize(300, 100);
    imageView.show();
    imageView.setBaseUrl(QUrl::fromLocalFile(fixtureDir.path() + QStringLiteral("/")));
    imageView.setHtml(QStringLiteral("<html><body style=\"margin:0\"><img src=\"dot.png\"></body></html>"));
    QCoreApplication::processEvents();
    check(imageView.verticalScrollBar()->maximum() > 0,
          QStringLiteral("a local image contributes its height to the layout"));

    // A remote image must not be fetched; it lays out as an empty replacement.
    SuHtmlView remoteImageView;
    remoteImageView.resize(300, 100);
    remoteImageView.show();
    remoteImageView.setHtml(QStringLiteral(
        "<html><body style=\"margin:0\"><img src=\"http://127.0.0.1:1/never-loaded.png\"></body></html>"));
    QCoreApplication::processEvents();
    check(remoteImageView.verticalScrollBar()->maximum() == 0,
          QStringLiteral("remote images are not loaded and do not produce content height"));

    // A block link is at a known position, so a synthetic click can verify linkClicked().
    SuHtmlView linkView;
    linkView.resize(300, 160);
    linkView.show();
    QString activated;
    QObject::connect(&linkView, &SuHtmlView::linkClicked, &linkView, [&activated](const QUrl& url)
    {
        activated = url.toString();
    });
    linkView.setHtml(QStringLiteral("<html><body style=\"margin:0\"><a href=\"https://example.com/page\" "
                                    "style=\"display:block;width:200px;height:40px\">link</a></body></html>"));
    QCoreApplication::processEvents();
    QMouseEvent press { QEvent::MouseButtonPress, QPointF { 20, 20 }, QPointF { 20, 20 },
                        Qt::LeftButton,           Qt::LeftButton,     Qt::NoModifier };
    QMouseEvent release {
        QEvent::MouseButtonRelease, QPointF { 20, 20 }, QPointF { 20, 20 }, Qt::LeftButton, Qt::NoButton, Qt::NoModifier
    };
    QApplication::sendEvent(linkView.viewport(), &press);
    QApplication::sendEvent(linkView.viewport(), &release);
    waitFor([&activated]()
    {
        return !activated.isEmpty();
    });
    check(activated.contains(QStringLiteral("example.com/page")),
          QStringLiteral("clicking an anchor emits linkClicked with the resolved URL"));

    // Hit testing uses the zoomed document geometry: at 200% this point is inside the link in
    // CSS pixels, while the same device point would be outside it at 100%.
    SuHtmlView zoomLinkView;
    zoomLinkView.resize(500, 200);
    zoomLinkView.show();
    QString zoomedActivated;
    QObject::connect(&zoomLinkView, &SuHtmlView::linkClicked, &zoomLinkView, [&zoomedActivated](const QUrl& url)
    {
        zoomedActivated = url.toString();
    });
    zoomLinkView.setHtml(QStringLiteral("<html><body style=\"margin:0\"><a href=\"https://example.com/zoomed\" "
                                        "style=\"display:block;width:200px;height:40px\">link</a></body></html>"));
    QCoreApplication::processEvents();
    zoomLinkView.setZoomPercent(200);
    QCoreApplication::processEvents();
    clickAt(zoomLinkView.viewport(), QPointF { 220, 60 });
    waitFor([&zoomedActivated]()
    {
        return !zoomedActivated.isEmpty();
    });
    check(zoomedActivated.contains(QStringLiteral("example.com/zoomed")),
          QStringLiteral("clicking a zoomed link uses the scaled hit-test geometry"));

    // Whole-word search is evaluated on the rendered text index.
    SuHtmlView wordView;
    wordView.resize(300, 120);
    wordView.show();
    wordView.setHtml(QStringLiteral("<html><body><p>cat concatenate cat</p></body></html>"));
    QCoreApplication::processEvents();
    check(wordView.findMatches(QRegularExpression(QStringLiteral("cat")), false) == 3,
          QStringLiteral("literal search finds substrings"));
    check(wordView.findMatches(QRegularExpression(QStringLiteral("cat")), true) == 2,
          QStringLiteral("whole-word search excludes substring matches"));

    // Double click selects the word under the cursor; the conventional third click selects the
    // whole visual line instead of clearing the word Qt's second click selected.
    SuHtmlView selectionView;
    selectionView.resize(400, 160);
    selectionView.show();
    selectionView.setHtml(QStringLiteral(
        "<html><head><style>body{margin:0;font-family:monospace;font-size:16px;line-height:24px}"
        "p{margin:0}</style></head><body>"
        "<p>alpha beta gamma</p><p>second line delta</p></body></html>"));
    QCoreApplication::processEvents();
    const QPointF firstLineClick { 10, 10 };
    clickAt(selectionView.viewport(), firstLineClick);
    doubleClickAt(selectionView.viewport(), firstLineClick);
    check(selectionView.selectedText() == QStringLiteral("alpha"),
          QStringLiteral("double click selects the word under the cursor"));
    clickAt(selectionView.viewport(), firstLineClick);
    check(selectionView.selectedText() == QStringLiteral("alpha beta gamma"),
          QStringLiteral("a third click selects the whole line"));
    const QPointF secondLineClick { 10, 34 };
    clickAt(selectionView.viewport(), secondLineClick);
    doubleClickAt(selectionView.viewport(), secondLineClick);
    clickAt(selectionView.viewport(), secondLineClick);
    check(selectionView.selectedText() == QStringLiteral("second line delta"),
          QStringLiteral("the line selection follows the clicked line"));

    // Image activation: a standalone image emits imageClicked; a linked image follows the link
    // on a normal click and opens the image with Ctrl.
    SuHtmlView imageClickView;
    imageClickView.resize(300, 150);
    imageClickView.show();
    imageClickView.setBaseUrl(QUrl::fromLocalFile(fixtureDir.path() + QStringLiteral("/")));
    QString clickedImage;
    QObject::connect(&imageClickView, &SuHtmlView::imageClicked, &imageClickView, [&clickedImage](const QUrl& url)
    {
        clickedImage = url.toLocalFile();
    });
    imageClickView.setHtml(QStringLiteral("<html><body style=\"margin:0\"><p style=\"margin:0\"><img src=\"dot.png\" "
                                          "width=\"100\" height=\"60\"></p></body></html>"));
    QCoreApplication::processEvents();
    clickAt(imageClickView.viewport(), QPointF { 20, 20 });
    waitFor([&clickedImage]()
    {
        return !clickedImage.isEmpty();
    });
    check(clickedImage == imagePath,
          QStringLiteral("clicking a local image emits imageClicked with the resolved file URL"));

    SuHtmlView linkedImageView;
    linkedImageView.resize(300, 150);
    linkedImageView.show();
    linkedImageView.setBaseUrl(QUrl::fromLocalFile(fixtureDir.path() + QStringLiteral("/")));
    QString linkedImage;
    QString openedLink;
    QObject::connect(&linkedImageView, &SuHtmlView::imageClicked, &linkedImageView, [&linkedImage](const QUrl& url)
    {
        linkedImage = url.toLocalFile();
    });
    QObject::connect(&linkedImageView, &SuHtmlView::linkClicked, &linkedImageView, [&openedLink](const QUrl& url)
    {
        openedLink = url.toString();
    });
    linkedImageView.setHtml(QStringLiteral(
        "<html><body style=\"margin:0\"><p style=\"margin:0\"><a href=\"https://example.com\"><img src=\"dot.png\" "
        "width=\"100\" height=\"60\"></a></p></body></html>"));
    QCoreApplication::processEvents();
    clickAt(linkedImageView.viewport(), QPointF { 20, 20 });
    waitFor([&openedLink]()
    {
        return !openedLink.isEmpty();
    });
    check(openedLink.contains(QStringLiteral("example.com")) && linkedImage.isEmpty(),
          QStringLiteral("a linked image follows the link on a normal click"));
    openedLink.clear();
    clickAt(linkedImageView.viewport(), QPointF { 20, 20 }, Qt::ControlModifier);
    waitFor([&linkedImage]()
    {
        return !linkedImage.isEmpty();
    });
    check(linkedImage == imagePath && openedLink.isEmpty(),
          QStringLiteral("Ctrl+click on a linked image opens the image instead of the link"));

    // A horizontally overflowing pre scrolls inside litehtml without moving the page scrollbar.
    SuHtmlView scrollView;
    scrollView.resize(320, 200);
    scrollView.show();
    QString longLine;
    for (int i = 0; i < 40; ++i)
    {
        longLine += QStringLiteral("0123456789");
    }
    scrollView.setHtml(
        QStringLiteral("<html><head><style>body{margin:0} "
                       "pre{margin:0;padding:0;white-space:pre;overflow-x:auto;overflow-y:hidden;}"
                       "</style></head><body><pre>%1</pre><div style=\"height:700px\"></div></body></html>")
            .arg(longLine));
    QCoreApplication::processEvents();
    const QImage beforeScroll = scrollView.viewport()->grab().toImage();
    QWheelEvent horizontalWheel { QPointF { 50, 10 }, QPointF { 50, 10 }, QPoint { 0, 0 },   QPoint { 0, -120 },
                                  Qt::NoButton,       Qt::ShiftModifier,  Qt::NoScrollPhase, false };
    QApplication::sendEvent(scrollView.viewport(), &horizontalWheel);
    QCoreApplication::processEvents();
    const QImage afterScroll = scrollView.viewport()->grab().toImage();
    check(beforeScroll != afterScroll, QStringLiteral("Shift+wheel scrolls a horizontally overflowing code block"));
    check(scrollView.verticalScrollBar()->value() == 0,
          QStringLiteral("an inner horizontal scroll does not move the page scrollbar"));

    // A vertically overflowing pre consumes the wheel first and then chains to the page.
    SuHtmlView verticalScrollView;
    verticalScrollView.resize(320, 200);
    verticalScrollView.show();
    QString manyLines;
    for (int i = 0; i < 12; ++i)
    {
        manyLines += QStringLiteral("line %1\n").arg(i);
    }
    verticalScrollView.setHtml(
        QStringLiteral("<html><head><style>body{margin:0} "
                       "pre{margin:0;padding:0;max-height:60px;white-space:pre;overflow-y:auto;overflow-x:auto;}"
                       "</style></head><body><pre>%1</pre><div style=\"height:700px\"></div></body></html>")
            .arg(manyLines));
    QCoreApplication::processEvents();
    const QImage beforeVerticalScroll = verticalScrollView.viewport()->grab().toImage();
    QWheelEvent verticalWheel { QPointF { 50, 10 }, QPointF { 50, 10 }, QPoint { 0, 0 },   QPoint { 0, -120 },
                                Qt::NoButton,       Qt::NoModifier,     Qt::NoScrollPhase, false };
    QApplication::sendEvent(verticalScrollView.viewport(), &verticalWheel);
    QCoreApplication::processEvents();
    const QImage afterVerticalScroll = verticalScrollView.viewport()->grab().toImage();
    check(beforeVerticalScroll != afterVerticalScroll,
          QStringLiteral("the wheel scrolls a vertically overflowing code block internally"));
    check(verticalScrollView.verticalScrollBar()->value() == 0,
          QStringLiteral("an inner vertical scroll does not move the page scrollbar while it has range"));
    for (int i = 0; i < 4; ++i)
    {
        QApplication::sendEvent(verticalScrollView.viewport(), &verticalWheel);
        QCoreApplication::processEvents();
    }
    check(verticalScrollView.verticalScrollBar()->value() > 0,
          QStringLiteral("wheel scrolling chains to the page at the end of the inner code scroll"));

    // Wrapped inline code in a baseline-aligned table cell must keep its background on every text
    // line. litehtml records one background box per line; shifting the whole inline element per
    // line box used to move all fragments repeatedly, leaving the backgrounds below the text.
    SuHtmlView inlineCodeView;
    inlineCodeView.resize(320, 240);
    inlineCodeView.show();
    inlineCodeView.setDocumentStyleSheet(QStringLiteral(
        "body{margin:0;color:#000000;font-family:sans-serif;font-size:16px;line-height:1.6;overflow-wrap:anywhere;}"
        "table{width:260px;table-layout:fixed;border-collapse:collapse;margin:0;}"
        "th,td{padding:6px 13px;border:1px solid #c0c0c0;overflow-wrap:anywhere;}"
        "th:first-child,td:first-child{width:30%;}"
        "code{padding:2px 4px;border-radius:4px;background-color:#eeeeee;font-family:monospace;font-size:87.5%;}"));
    inlineCodeView.setHtml(QStringLiteral("<html><body><table><thead><tr><th></th><th></th></tr></thead><tbody><tr>"
                                          "<td><code>docs/markdown-editor-design.md</code></td>"
                                          "<td>Some wrapped description text in the second column.</td>"
                                          "</tr></tbody></table></body></html>"));
    QCoreApplication::processEvents();
    const QImage inlineCodeImage = inlineCodeView.viewport()->grab().toImage();
    int inlineTextRows = 0;
    int inlineBackedRows = 0;
    for (int y = 0; y < inlineCodeImage.height(); ++y)
    {
        int darkPixels = 0;
        int backgroundPixels = 0;
        for (int x = 0; x < 100; ++x)
        {
            const QRgb pixel = inlineCodeImage.pixel(x, y);
            if (qRed(pixel) < 100 && qGreen(pixel) < 100 && qBlue(pixel) < 100)
            {
                ++darkPixels;
            }
            if (qRed(pixel) == 238 && qGreen(pixel) == 238 && qBlue(pixel) == 238)
            {
                ++backgroundPixels;
            }
        }
        if (darkPixels >= 3)
        {
            ++inlineTextRows;
            if (backgroundPixels >= 3)
            {
                ++inlineBackedRows;
            }
        }
    }
    check(inlineTextRows >= 3 && inlineBackedRows == inlineTextRows,
          QStringLiteral("wrapped inline-code backgrounds stay on every table text line"));

    // md4c -> HTML -> litehtml end to end, with the same renderer the Markdown plugin uses.
    SuHtmlView markdownView;
    markdownView.resize(400, 300);
    markdownView.show();
    const QString markdown = QStringLiteral("# 标题 Title\n\n"
                                            "A paragraph with **bold** and `code`.\n\n"
                                            "- [x] done\n\n"
                                            "```cpp\nint main() {}\n```\n");
    markdownView.setHtml(SuMarkdownRenderer::toHtml(markdown));
    QCoreApplication::processEvents();
    markdownView.selectAll();
    const QString renderedText = markdownView.selectedText();
    check(renderedText.contains(QStringLiteral("标题 Title")),
          QStringLiteral("Markdown headings render through the pipeline"));
    check(renderedText.contains(QStringLiteral("bold")),
          QStringLiteral("Markdown emphasis renders through the pipeline"));
    check(renderedText.contains(QStringLiteral("int main()")),
          QStringLiteral("Markdown fenced code renders through the pipeline"));
    check(!renderedText.contains(QStringLiteral("# 标题")),
          QStringLiteral("Markdown source markers are not shown as text"));

    QTextStream { failures == 0 ? stdout : stderr }
        << (failures == 0 ? "All HTML view checks passed.\n" : "HTML view checks failed.\n");
    return failures == 0 ? 0 : 1;
}
