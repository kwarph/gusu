// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuSyntaxTree: full parse, UTF-16/UTF-8 mapping and incremental edits.

#include "SuSyntaxTree.h"

#include <QCoreApplication>
#include <QTextStream>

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
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-syntax-tree-test"));

    SuSyntaxTree tree { tree_sitter_cpp() };
    check(tree.isAvailable(), QStringLiteral("the C++ language is available"));
    check(tree.tree() == nullptr, QStringLiteral("there is no tree before the first parse"));

    SuSyntaxTree withoutLanguage { nullptr };
    check(!withoutLanguage.isAvailable(), QStringLiteral("a null language leaves the tree unavailable"));

    const QString smallSource = QStringLiteral("int main() { return 0; }\n");
    SuSyntaxTree capped { tree_sitter_cpp() };
    check(!capped.reset(smallSource, 8), QStringLiteral("a document over the byte cap is rejected"));
    check(capped.tree() == nullptr, QStringLiteral("a rejected document has no tree"));
    check(capped.reset(smallSource, 1 << 20), QStringLiteral("the same tree parses again under the cap"));

    const QString source = QStringLiteral("// 中文😀\nint main() { return 0; }\n");
    check(tree.reset(source), QStringLiteral("the first full parse succeeds"));
    check(tree.tree() != nullptr, QStringLiteral("the tree exists after the first parse"));

    const int chineseStart = source.indexOf(QStringLiteral("中文"));
    const int emojiStart = source.indexOf(QStringLiteral("😀"));
    const int intStart = source.indexOf(QStringLiteral("int main"));
    check(tree.utf16PositionFromByte(tree.byteOffsetFromUtf16(chineseStart)) == chineseStart,
          QStringLiteral("a Chinese position survives the UTF-16/UTF-8 round trip"));
    check(tree.utf16PositionFromByte(tree.byteOffsetFromUtf16(emojiStart)) == emojiStart,
          QStringLiteral("an emoji position survives the UTF-16/UTF-8 round trip"));
    check(tree.utf16PositionFromByte(tree.byteOffsetFromUtf16(intStart)) == intStart,
          QStringLiteral("the second line start survives the round trip"));

    const QString inserted = QStringLiteral("#define VALUE 7\n");
    const QString afterInsert = source.left(intStart) + inserted + source.mid(intStart);
    const SuSyntaxTree::EditResult insertResult = tree.applyEdit(intStart, 0, inserted, afterInsert);
    check(!insertResult.fullReparse, QStringLiteral("an insertion applies an incremental edit"));
    check(tree.tree() != nullptr, QStringLiteral("the tree exists after an insertion"));
    check(tree.utf16PositionFromByte(tree.byteOffsetFromUtf16(intStart + inserted.size())) ==
              intStart + inserted.size(),
          QStringLiteral("the new line start maps after insertion"));

    const QString removedText = QStringLiteral("#define VALUE 7\n");
    const int removePosition = afterInsert.indexOf(removedText);
    const QString afterRemove = afterInsert.left(removePosition) + afterInsert.mid(removePosition + removedText.size());
    const SuSyntaxTree::EditResult removeResult = tree.applyEdit(removePosition, removedText.size(), {}, afterRemove);
    check(!removeResult.fullReparse, QStringLiteral("a deletion applies an incremental edit"));
    check(tree.utf16PositionFromByte(tree.byteOffsetFromUtf16(intStart)) == intStart,
          QStringLiteral("the original line start maps after deletion"));

    return failures == 0 ? 0 : 1;
}
