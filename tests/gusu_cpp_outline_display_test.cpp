// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The C/C++ Outline row text: name first, then the type or the signature clangd's detail
// gives us. The cases are the detail spellings real clangd returns.

#include "SuCppOutlineDisplay.h"

#include <QTextStream>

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

struct Case
{
    int kind;
    const char* name;
    const char* detail;
    const char* expected;
};
} // namespace

int main()
{
    const Case cases[] = {
        // Types and namespaces: the icon carries the kind, the row is the name.
        { 3, "demo", "", "demo" },
        { 5, "Widget", "class", "Widget" },
        { 5, "Point", "struct", "Point" },
        { 5, "Width", "type alias", "Width" },
        { 10, "Color", "enum", "Color" },
        { 10, "Red", "Color", "Red" },

        // Constructors and destructors have no return type to show.
        { 9, "Widget", "()", "Widget()" },
        { 9, "Widget", "(int)", "Widget(int)" },
        { 9, "~Widget", "", "~Widget()" },

        // Functions: parameters move next to the name, qualifiers stay there, return type last.
        { 6, "width", "int () const", "width() const : int" },
        { 6, "raw", "int &()", "raw() : int &" },
        { 6, "setWidth", "void (int)", "setWidth(int) : void" },
        { 6, "run", "void (int, char) const", "run(int, char) const : void" },
        { 6, "refQualified", "void () &&", "refQualified() && : void" },
        { 12, "noexceptFn", "void () noexcept", "noexceptFn() noexcept : void" },
        { 6, "make", "std::function<void (int)> ()", "make() : std::function<void (int)>" },

        // Operators: a conversion operator writes no return type, the others do.
        { 6, "operator[]", "int &(int)", "operator[](int) : int &" },
        { 12, "operator bool", "bool () const", "operator bool() const" },
        { 12, "operator new", "void *(unsigned long)", "operator new(unsigned long) : void *" },

        // Data: "name : type", including pointers, arrays and function pointers.
        { 8, "owner", "Extra *", "owner : Extra *" },
        { 8, "text", "const char *", "text : const char *" },
        { 8, "values", "int[4]", "values : int[4]" },
        { 8, "callback", "void (*)(int)", "callback : void (*)(int)" },
        { 8, "names", "vector<int>", "names : vector<int>" },
        { 7, "Count", "const int", "Count : const int" },
        { 13, "global", "int", "global : int" },
        { 14, "kLimit", "const int", "kLimit : const int" },

        // A symbol without a detail stays a bare name.
        { 6, "helper", "", "helper" },
    };

    for (const Case& item : cases)
    {
        const QString actual =
            SuCppOutlineDisplay::text(item.kind, QString::fromUtf8(item.name), QString::fromUtf8(item.detail));
        const QString expected = QString::fromUtf8(item.expected);
        check(actual == expected,
              QStringLiteral("%1(%2) -> %3").arg(QString::fromUtf8(item.name), QString::fromUtf8(item.detail), actual));
    }

    return failures == 0 ? 0 : 1;
}
