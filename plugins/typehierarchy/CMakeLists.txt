set(TARGET gstypehierarchyview)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    gstypehierarchyview.json
    SuTypeHierarchyModel.cpp
    SuTypeHierarchyModel.h
    SuTypeHierarchyView.cpp
    SuTypeHierarchyView.h
    SuTypeHierarchyViewCreator.cpp
    SuTypeHierarchyViewCreator.h
)
