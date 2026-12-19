// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// C/C++ tree-sitter highlighting: Qt/C++ macro normalization, consistent include strings,
// class forward declarations, and a distinct class-field role.

#include "SuCppTreeSitter.h"
#include "SuCppTreeSitterHighlighter.h"
#include "SuDocumentSyntax.h"
#include "SuEditorTheme.h"
#include "SuTreeSitterHighlighter.h"
#include "SuTreeSitterLanguage.h"
#include "SuSyntaxTree.h"

#include <QApplication>
#include <QFile>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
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

QColor colorAt(const QTextBlock& block, int position)
{
    if (!block.isValid() || !block.layout() || position < 0)
    {
        return {};
    }
    for (const QTextLayout::FormatRange& range : block.layout()->formats())
    {
        if (position >= range.start && position < range.start + range.length)
        {
            return range.format.foreground().color();
        }
    }
    return {};
}

QTextBlock blockContaining(const QTextDocument& document, const QString& needle)
{
    for (QTextBlock block = document.firstBlock(); block.isValid(); block = block.next())
    {
        if (block.text().contains(needle))
        {
            return block;
        }
    }
    return {};
}

void checkRole(const QTextDocument& document,
               const SuEditorTheme& theme,
               const QString& needle,
               const QString& token,
               SuHighlightRole role,
               const QString& message)
{
    const QTextBlock block = blockContaining(document, needle);
    const int position = block.isValid() ? block.text().indexOf(token) : -1;
    check(block.isValid() && position >= 0 && colorAt(block, position) == theme.color(role), message);
}

/// Like checkRole(), for a token that occurs more than once on the line. @p occurrence is
/// 0-based; the constructor definition `Foo::Foo(...)` needs both the class qualifier and the
/// constructor name checked separately.
void checkRoleAt(const QTextDocument& document,
                 const SuEditorTheme& theme,
                 const QString& needle,
                 const QString& token,
                 int occurrence,
                 SuHighlightRole role,
                 const QString& message)
{
    const QTextBlock block = blockContaining(document, needle);
    int position = block.isValid() ? block.text().indexOf(token) : -1;
    for (int index = 0; index < occurrence && position >= 0; ++index)
    {
        position = block.text().indexOf(token, position + token.size());
    }
    check(block.isValid() && position >= 0 && colorAt(block, position) == theme.color(role), message);
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-cpp-tree-sitter-highlighter-test"));

    const QString source = QStringLiteral("#include \"SuGlobal.h\"\n"
                                          "#include <QObject>\n"
                                          "\n"
                                          "QT_BEGIN_NAMESPACE\n"
                                          "\n"
                                          "class QTextDocument;\n"
                                          "class SuDocumentPrivate;\n"
                                          "\n"
                                          "class GUSU_EXPORT Foo : public QObject {\n"
                                          "    Q_OBJECT\n"
                                          "public:\n"
                                          "    QString mName;\n"
                                          "    int mCount;\n"
                                          "    FooPrivate* impl;\n"
                                          "\n"
                                          "    void run();\n"
                                          "    int value() const { this->run(); return this->mCount; }\n"
                                          "signals:\n"
                                          "    void changed();\n"
                                          "public slots:\n"
                                          "    void slot();\n"
                                          "\n"
                                          "    ~Foo() override;\n"
                                          "private:\n"
                                          "    static constexpr int kValue = 1;\n"
                                          "};\n"
                                          "\n"
                                          "QT_END_NAMESPACE\n"
                                          "static int helper(int value) { return value; }\n"
                                          "\n"
                                          "Foo::Foo(QObject* parent) : QObject(parent) {}\n"
                                          "Foo::~Foo() {}\n"
                                          "void Foo::run() {} \n");

    QTextDocument document;
    document.setPlainText(source);

    QFile queryFile { QStringLiteral(GUSU_CPP_HIGHLIGHTS) };
    check(queryFile.open(QIODevice::ReadOnly), QStringLiteral("the curated highlights query loads"));
    check(static_cast<bool>(suCppTreeSitterLanguage().sourceNormalizer),
          QStringLiteral("the shipped C++ language descriptor installs the normalizer"));
    if (!queryFile.isOpen())
    {
        return 1;
    }

    SuTreeSitterLanguage language;
    language.id = QStringLiteral("cpp");
    language.grammarFn = &tree_sitter_cpp;
    language.queries.insert(QStringLiteral("highlights"), queryFile.readAll());
    language.sourceNormalizer = &suCppSourceNormalizer;
    language.captureRoles.insert(QStringLiteral("variable.builtin"), SuHighlightRole::Builtin);
    language.refineCaptureRoles = true;

    SuDocumentSyntax syntax { &document, language };
    SuSyntaxTree direct { tree_sitter_cpp(), &suCppSourceNormalizer };
    check(direct.reset(source), QStringLiteral("the direct syntax tree parses"));
    check(!direct.normalizedRanges().isEmpty(), QStringLiteral("the direct normalizer rewrote structural macros"));
    check(syntax.isAvailable(), QStringLiteral("the document syntax session is available"));
    check(syntax.query(QStringLiteral("highlights")) != nullptr, QStringLiteral("the highlights query compiles"));
    check(syntax.tree() && !syntax.tree()->normalizedRanges().isEmpty(),
          QStringLiteral("the C++ normalizer rewrote structural macros"));
    SuCppTreeSitterHighlighter highlighter { &document, &syntax };
    check(highlighter.isAvailable(), QStringLiteral("the tree-sitter highlighter is available"));
    const SuEditorTheme theme = SuEditorTheme::light();
    highlighter.setTheme(theme);
    highlighter.rehighlight();
    document.adjustSize();

    checkRole(document, theme, QStringLiteral("SuGlobal.h"), QStringLiteral("\"SuGlobal.h\""), SuHighlightRole::String,
              QStringLiteral("a quoted include path is a string"));
    checkRole(document, theme, QStringLiteral("<QObject>"), QStringLiteral("<QObject>"), SuHighlightRole::String,
              QStringLiteral("an angle-bracket include path has the same string role"));

    checkRole(document, theme, QStringLiteral("QT_BEGIN_NAMESPACE"), QStringLiteral("QT_BEGIN_NAMESPACE"),
              SuHighlightRole::Macro, QStringLiteral("QT_BEGIN_NAMESPACE is a macro"));
    checkRole(document, theme, QStringLiteral("QT_END_NAMESPACE"), QStringLiteral("QT_END_NAMESPACE"),
              SuHighlightRole::Macro, QStringLiteral("QT_END_NAMESPACE has the same macro role"));

    checkRole(document, theme, QStringLiteral("class QTextDocument;"), QStringLiteral("QTextDocument"),
              SuHighlightRole::Type, QStringLiteral("the first forward-declared class is a type"));
    checkRole(document, theme, QStringLiteral("class SuDocumentPrivate;"), QStringLiteral("SuDocumentPrivate"),
              SuHighlightRole::Type, QStringLiteral("the second forward-declared class is a type"));

    checkRole(document, theme, QStringLiteral("GUSU_EXPORT"), QStringLiteral("GUSU_EXPORT"), SuHighlightRole::Macro,
              QStringLiteral("GUSU_EXPORT is a macro"));
    checkRole(document, theme, QStringLiteral("Q_OBJECT"), QStringLiteral("Q_OBJECT"), SuHighlightRole::Macro,
              QStringLiteral("Q_OBJECT is a macro"));
    checkRole(document, theme, QStringLiteral("signals:"), QStringLiteral("signals:"), SuHighlightRole::Macro,
              QStringLiteral("a Qt signals: section is a macro"));

    checkRole(document, theme, QStringLiteral("class GUSU_EXPORT Foo"), QStringLiteral("Foo"), SuHighlightRole::Type,
              QStringLiteral("the class name is a type"));
    checkRole(document, theme, QStringLiteral("public QObject"), QStringLiteral("QObject"), SuHighlightRole::Type,
              QStringLiteral("the base class is a type"));

    checkRole(document, theme, QStringLiteral("QString mName"), QStringLiteral("mName"), SuHighlightRole::Field,
              QStringLiteral("a data member declaration is a field"));
    checkRole(document, theme, QStringLiteral("int mCount"), QStringLiteral("mCount"), SuHighlightRole::Field,
              QStringLiteral("a primitive data member is a field"));
    checkRole(document, theme, QStringLiteral("FooPrivate* impl"), QStringLiteral("impl"), SuHighlightRole::Field,
              QStringLiteral("a pointer data member is a field"));
    checkRole(document, theme, QStringLiteral("static constexpr int kValue"), QStringLiteral("kValue"),
              SuHighlightRole::Field, QStringLiteral("a static data member is a field"));
    checkRole(document, theme, QStringLiteral("void run();"), QStringLiteral("run"), SuHighlightRole::Function,
              QStringLiteral("a member function stays a function"));
    checkRole(document, theme, QStringLiteral("void changed();"), QStringLiteral("changed"), SuHighlightRole::Function,
              QStringLiteral("a signal handler stays a function"));
    checkRole(document, theme, QStringLiteral("this->mCount"), QStringLiteral("mCount"), SuHighlightRole::Field,
              QStringLiteral("a field access through this is a field"));
    checkRole(document, theme, QStringLiteral("this->run();"), QStringLiteral("run"), SuHighlightRole::Function,
              QStringLiteral("a member call colors only the method name"));
    checkRole(document, theme, QStringLiteral("static int helper"), QStringLiteral("helper"), SuHighlightRole::Function,
              QStringLiteral("a free function declaration is a function"));
    checkRoleAt(document, theme, QStringLiteral("Foo::Foo(QObject* parent)"), QStringLiteral("Foo"), 0,
                SuHighlightRole::Type, QStringLiteral("a constructor's class qualifier is a type"));
    checkRoleAt(document, theme, QStringLiteral("Foo::Foo(QObject* parent)"), QStringLiteral("Foo"), 1,
                SuHighlightRole::Function, QStringLiteral("the constructor name stays a function"));
    checkRoleAt(document, theme, QStringLiteral("void Foo::run() {}"), QStringLiteral("Foo"), 0, SuHighlightRole::Type,
                QStringLiteral("a method's class qualifier is a type"));
    checkRole(document, theme, QStringLiteral("void Foo::run() {}"), QStringLiteral("run"), SuHighlightRole::Function,
              QStringLiteral("the method name stays a function"));
    checkRole(document, theme, QStringLiteral("~Foo() override"), QStringLiteral("~Foo"), SuHighlightRole::Function,
              QStringLiteral("a declared destructor is a function"));
    checkRoleAt(document, theme, QStringLiteral("Foo::~Foo() {}"), QStringLiteral("Foo"), 0, SuHighlightRole::Type,
                QStringLiteral("a destructor definition's class qualifier is a type"));
    checkRole(document, theme, QStringLiteral("Foo::~Foo() {}"), QStringLiteral("~Foo"), SuHighlightRole::Function,
              QStringLiteral("an out-of-class destructor name is a function"));
    checkRole(document, theme, QStringLiteral("public slots:"), QStringLiteral("slots:"), SuHighlightRole::Macro,
              QStringLiteral("an access section's slots: is a macro"));
    checkRole(document, theme, QStringLiteral("void slot();"), QStringLiteral("slot"), SuHighlightRole::Function,
              QStringLiteral("a slot function stays a function"));

    QByteArray mirror = QByteArrayLiteral(
        "GUSU_EXPORT Q_OBJECT Q_GADGET Q_NAMESPACE Q_NAMESPACE_EXPORT QT_BEGIN_NAMESPACE QT_END_NAMESPACE\n"
        "Q_SIGNALS: Q_SLOTS: signals: slots: public slots: private signals: Q_SIGNAL Q_SLOT Q_INVOKABLE\n"
        "Q_REQUIRED_RESULT Q_DECL_OVERRIDE Q_DECL_FINAL Q_DECL_EXPORT Q_DECL_IMPORT Q_EMIT emit\n");
    const int mirrorSize = mirror.size();
    const auto normalizerRanges = suCppSourceNormalizer(mirror);
    check(mirror.size() == mirrorSize, QStringLiteral("the C++ normalizer preserves the byte length"));
    check(!normalizerRanges.isEmpty(), QStringLiteral("the C++ normalizer reports its rewritten tokens"));

    check(document.toPlainText() == source, QStringLiteral("normalization and highlighting do not change the text"));
    check(!document.isUndoAvailable(), QStringLiteral("highlighting does not enter the undo stack"));

    // An edit goes through the normalizer again: the new class parses, its member is a field,
    // and undo restores the previous tree.
    QTextCursor cursor { &document };
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(QStringLiteral("\nclass Bar { int mValue; };\n"));
    document.adjustSize();
    checkRole(document, theme, QStringLiteral("int mValue"), QStringLiteral("mValue"), SuHighlightRole::Field,
              QStringLiteral("an inserted class member is highlighted as a field"));
    check(syntax.generation() > 0, QStringLiteral("the session generation advances through the normalizer"));
    document.undo();
    document.adjustSize();
    check(document.toPlainText() == source, QStringLiteral("undo restores the original text"));
    check(syntax.tree() && !syntax.tree()->normalizedRanges().isEmpty(),
          QStringLiteral("undo rewrites the structural macros again"));
    checkRole(document, theme, QStringLiteral("QT_BEGIN_NAMESPACE"), QStringLiteral("QT_BEGIN_NAMESPACE"),
              SuHighlightRole::Macro, QStringLiteral("undo restores the normalized highlighting"));

    // Qt's export macro must not turn a class definition into a function definition. Before the
    // normalizer handled Q_CORE_EXPORT, `class Q_CORE_EXPORT QString { friend class
    // ::tst_QString; }` parsed the class name as a function name and the friend keywords as
    // identifiers, so all five tokens in the screenshot below had the wrong roles.
    const QString qtSource =
        QStringLiteral("constexpr QChar QAnyStringView::front() const\n"
                       "{\n"
                       "    return visit([] (auto that) { return QAnyStringView::toQChar(that.front()); });\n"
                       "}\n"
                       "using QStringPrivate = QArrayDataPointer<char16_t>;\n"
                       "class Q_CORE_EXPORT QString\n"
                       "{\n"
                       "    typedef QTypedArrayData<char16_t> Data;\n"
                       "    friend class ::tst_QString;\n"
                       "};\n");
    QTextDocument qtDocument;
    qtDocument.setPlainText(qtSource);
    SuDocumentSyntax qtSyntax { &qtDocument, language };
    check(qtSyntax.isAvailable(), QStringLiteral("the Qt header snippet parses"));
    SuCppTreeSitterHighlighter qtHighlighter { &qtDocument, &qtSyntax };
    check(qtHighlighter.isAvailable(), QStringLiteral("the Qt header snippet highlighter is available"));
    qtHighlighter.setTheme(theme);
    qtHighlighter.rehighlight();
    qtDocument.adjustSize();

    checkRole(qtDocument, theme, QStringLiteral("return visit"), QStringLiteral("QAnyStringView"),
              SuHighlightRole::Type, QStringLiteral("a class qualifier before :: is a type, not a namespace"));
    checkRole(qtDocument, theme, QStringLiteral("using QStringPrivate"), QStringLiteral("QStringPrivate"),
              SuHighlightRole::Type, QStringLiteral("an alias name is a type"));
    checkRole(qtDocument, theme, QStringLiteral("class Q_CORE_EXPORT"), QStringLiteral("Q_CORE_EXPORT"),
              SuHighlightRole::Macro, QStringLiteral("Q_CORE_EXPORT is a macro"));
    checkRole(qtDocument, theme, QStringLiteral("class Q_CORE_EXPORT"), QStringLiteral("QString"),
              SuHighlightRole::Type, QStringLiteral("the class name after an export macro is a type"));
    checkRole(qtDocument, theme, QStringLiteral("friend class"), QStringLiteral("friend"), SuHighlightRole::Keyword,
              QStringLiteral("friend in a friend declaration is a keyword"));
    checkRole(qtDocument, theme, QStringLiteral("friend class"), QStringLiteral("class"), SuHighlightRole::Keyword,
              QStringLiteral("class in a friend declaration is a keyword"));
    checkRole(qtDocument, theme, QStringLiteral("friend class"), QStringLiteral("tst_QString"), SuHighlightRole::Type,
              QStringLiteral("the friend class name is a type"));

    return failures == 0 ? 0 : 1;
}
