; Curated XML highlighting for the XML grammar. Predicate-free queries keep the engine portable.

(Comment) @comment

(CDSect
  (CData) @string)

(PI (PITarget) @keyword)
(XmlModelPI "xml-model" @keyword)
(StyleSheetPI "xml-stylesheet" @keyword)

(doctypedecl "DOCTYPE" @keyword)
(doctypedecl (Name) @type)
(elementdecl "ELEMENT" @keyword)
(elementdecl (Name) @type)
(AttlistDecl "ATTLIST" @keyword)
(AttlistDecl (Name) @type)
(GEDecl "ENTITY" @keyword)
(PEDecl "ENTITY" @keyword)
(NotationDecl "NOTATION" @keyword)

(STag (Name) @type)
(ETag (Name) @type)
(EmptyElemTag (Name) @type)

(Attribute (Name) @property)
(Attribute (AttValue) @string)
(PseudoAtt (Name) @property)
(PseudoAtt (PseudoAttValue) @string)
(AttDef (Name) @property)
(DefaultDecl (AttValue) @string)

(EntityValue) @string
(EntityRef) @constant
(CharRef) @constant
(PEReference) @constant

(VersionNum) @number
(EncName) @string

[
  "PUBLIC"
  "SYSTEM"
  "EMPTY"
  "ANY"
  "NDATA"
  "#PCDATA"
  "#REQUIRED"
  "#IMPLIED"
  "#FIXED"
] @keyword
