// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include <memory>

QT_BEGIN_NAMESPACE

class SuSyntaxTree;

/**
 * @enum SuCppOutlineAccess
 * @brief The access of a class/struct member at one document position.
 */
enum class SuCppOutlineAccess
{
    Unknown,
    Public,
    Protected,
    Private
};

/**
 * @struct SuCppOutlineClass
 * @brief A class/struct/union declaration found in Outline metadata text.
 */
struct SuCppOutlineClass
{
    QString name;
    int start { -1 };
    int kind { 0 };
};

/**
 * @struct SuCppOutlineMacro
 * @brief One preprocessor definition contributed to the C/C++ Outline.
 */
struct SuCppOutlineMacro
{
    QString name;
    int position { -1 };
    int rangeStart { -1 };
    int rangeEnd { -1 };
    int highlightEnd { -1 };
};

/**
 * @class SuCppOutlineMetadata
 * @brief C++ access-specifier and macro metadata derived from the tree-sitter syntax tree.
 *
 * @details clangd's documentSymbol carries neither access control nor macros. This class parses
 * the current document text once (the same tree-sitter grammar as the highlighter) and answers:
 * the access at a UTF-16 document position, and the top-level `#define` names. The model only
 * consumes the answers; it never touches tree-sitter types.
 */
class SuCppOutlineMetadata
{
public:
    /// Parses @p text with a tree it owns; used for include headers, which have no editor.
    explicit SuCppOutlineMetadata(const QString& text);

    /**
     * @brief Reads a tree that was parsed from @p text by someone else.
     * @details The current document borrows its editor's SuDocumentSyntax tree, so the Outline
     * does not parse it a second time. The tree is never owned and must outlive this object;
     * the caller is responsible for passing a tree that still matches @p text.
     */
    SuCppOutlineMetadata(const SuSyntaxTree* tree, const QString& text);
    ~SuCppOutlineMetadata();

    bool isAvailable() const;

    /// The text this metadata was built from (the include walk reads it).
    const QString& text() const;

    /// The access at @p utf16Position, found through the tree-sitter class node.
    SuCppOutlineAccess accessAt(int utf16Position) const;

    /// The access at @p utf16Position inside the class whose declaration starts at
    /// @p classStart. This scans the class body by brace depth, so it also works when a
    /// namespace/export macro makes the tree-sitter parse place the class inside an ERROR node.
    /// @p classKind is the LSP SymbolKind (class 5, struct 23, interface 11).
    SuCppOutlineAccess accessAt(int utf16Position, int classStart, int classKind) const;

    /// Class/struct/union declarations in document order. Names are unqualified; a qualified
    /// lookup uses the last component.
    const QList<SuCppOutlineClass>& classes() const;

    /// The access of @p memberName in @p classInfo, found by scanning the class body. Used for
    /// out-of-line definitions such as `void Widget::show()`.
    SuCppOutlineAccess accessForMember(const SuCppOutlineClass& classInfo, const QString& memberName) const;

    const QList<SuCppOutlineMacro>& macros() const;

    /// A stable fingerprint of the macros; access is folded in by the model per symbol.
    QString fingerprint() const;

private:
    void collect();

    std::unique_ptr<SuSyntaxTree> mOwned;
    const SuSyntaxTree* mTree { nullptr };
    QString mText;
    QByteArray mSource;
    QList<SuCppOutlineClass> mClasses;
    QList<SuCppOutlineMacro> mMacros;
};

QT_END_NAMESPACE
