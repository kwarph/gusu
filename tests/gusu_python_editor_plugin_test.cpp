// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Python editor plugin: file-type claim, view creation, syntax session, Outline and the
// lexical fallback above the tree-sitter cap.

#include "TestPluginPaths.h"
#include "SuDocumentSyntax.h"
#include "SuEditorService.h"
#include "SuEditorTheme.h"
#include "SuEditorViewTypes.h"
#include "SuFileTypeRegistry.h"
#include "SuFoldingController.h"
#include "SuOutlineProxyModel.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextStream>

#include <QcwPluginLoader.h>
#include <QcwTabFolder.h>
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

class TestWindow : public QcwWindow
{
public:
    QcwTabFolder* createSharedFolder() override
    {
        return new QcwTabFolder { this };
    }
};

bool writeFile(const QString& path, const QByteArray& content)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}

QColor colorAtText(QTextDocument* document, const QString& text)
{
    if (!document)
    {
        return {};
    }
    document->adjustSize();
    for (QTextBlock block = document->firstBlock(); block.isValid(); block = block.next())
    {
        const int position = block.text().indexOf(text);
        if (position < 0 || !block.layout())
        {
            continue;
        }
        for (const QTextLayout::FormatRange& range : block.layout()->formats())
        {
            if (position >= range.start && position < range.start + range.length &&
                range.format.foreground().style() != Qt::NoBrush)
            {
                return range.format.foreground().color();
            }
        }
        return {};
    }
    return {};
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    const QString dir = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(dir + QStringLiteral("/gsgenericeditor")), QStringLiteral("the generic editor loads"));
    check(loadGusuTestPlugin(dir + QStringLiteral("/gseditorservice")), QStringLiteral("the editor service loads"));
    check(loadGusuTestPlugin(dir + QStringLiteral("/gspythoneditor")), QStringLiteral("the Python editor loads"));
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("services start"));

    auto* registry = SuFileTypeRegistry::instance();
    check(registry->fileTypeForPath(QStringLiteral("/tmp/main.py")) == QStringLiteral("python"),
          QStringLiteral(".py is claimed as the python file type"));
    check(registry->fileTypeForPath(QStringLiteral("/tmp/types.pyi")) == QStringLiteral("python"),
          QStringLiteral(".pyi is claimed as the python file type"));
    check(registry->editorForPath(QStringLiteral("/tmp/main.py")) ==
              QString::fromLatin1(SuEditorViewTypes::PythonEditor),
          QStringLiteral(".py maps to gusu.SuPythonEditor"));

    QTemporaryDir directory;
    const QString source = directory.path() + QStringLiteral("/src/main.py");
    const QString text = QStringLiteral("# comment\n"
                                        "def add_bonus(score, bonus):\n"
                                        "    return score + bonus\n"
                                        "\n"
                                        "class Holder:\n"
                                        "    def value(self):\n"
                                        "        self.item = 1\n"
                                        "        return self.item\n"
                                        "\n"
                                        "if __name__ == \"__main__\":\n"
                                        "    print(add_bonus(1, 2))\n");
    check(writeFile(source, text.toUtf8()), QStringLiteral("the Python fixture is written"));

    TestWindow window;
    window.setId(QStringLiteral("python-editor-plugin-test"));
    window.setupUi();
    auto* service = SuServices::get<SuEditorService>();
    auto* editor = service ? service->openFile(&window, source) : nullptr;
    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("opening a .py file creates an editor"));
    if (!textEditor)
    {
        return 1;
    }
    check(QString::fromLatin1(textEditor->metaObject()->className()) == QStringLiteral("SuPythonEditor"),
          QStringLiteral("the created editor is SuPythonEditor"));
    check(textEditor->documentSyntax() != nullptr && textEditor->documentSyntax()->isAvailable(),
          QStringLiteral("the Python editor owns an available syntax session"));
    check(textEditor->documentSyntax()->language().id == QStringLiteral("python"),
          QStringLiteral("the syntax session uses the Python language data"));
    const SuEditorTheme theme = SuEditorTheme::fromPalette(textEditor->palette());
    check(colorAtText(textEditor->document(), QStringLiteral("def")) == theme.color(SuHighlightRole::Keyword),
          QStringLiteral("the Python editor highlights keywords"));
    check(colorAtText(textEditor->document(), QStringLiteral("add_bonus")) == theme.color(SuHighlightRole::Function),
          QStringLiteral("the Python editor highlights function definitions"));

    auto* outline = textEditor->outlineModel();
    check(outline != nullptr, QStringLiteral("the Python editor provides an Outline model"));
    if (outline)
    {
        outline->setActive(true);
        bool sawClass = false;
        bool sawFunction = false;
        for (int row = 0; row < outline->rowCount(); ++row)
        {
            const QString name = outline->index(row, 0).data(Qt::DisplayRole).toString();
            sawClass = sawClass || name == QStringLiteral("Holder");
            sawFunction = sawFunction || name == QStringLiteral("add_bonus");
        }
        check(sawClass && sawFunction, QStringLiteral("the syntax-tree Outline lists classes and functions"));
    }

    // Above the tree-sitter cap the session has no tree; the lexical fallback still colors the
    // visible blocks.
    QByteArray huge = "def large_fn():\n    pass\n";
    while (huge.size() < 140 * 1024)
    {
        huge.append(QByteArray(80, ' '));
        huge.append('\n');
    }
    const QString hugePath = directory.path() + QStringLiteral("/src/huge.py");
    check(writeFile(hugePath, huge), QStringLiteral("the oversized Python fixture is written"));
    auto* hugeEditor = service->openFile(&window, hugePath);
    auto* hugeText = qobject_cast<SuTextEditor*>(hugeEditor);
    check(hugeText != nullptr && hugeText->documentSyntax() != nullptr && hugeText->documentSyntax()->isSizeCapped() &&
              !hugeText->documentSyntax()->isAvailable(),
          QStringLiteral("a large Python file has a size-capped syntax session"));
    check(hugeText && hugeText->foldingController() && hugeText->foldingController()->isAvailable(),
          QStringLiteral("a large Python file falls back to indentation folding"));
    check(hugeText && colorAtText(hugeText->document(), QStringLiteral("def")) == theme.color(SuHighlightRole::Keyword),
          QStringLiteral("a large Python file uses the lexical fallback"));
    if (hugeText)
    {
        textEditor = hugeText;
    }

    return failures == 0 ? 0 : 1;
}
