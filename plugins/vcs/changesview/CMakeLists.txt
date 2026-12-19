set(TARGET gsvcschangesview)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    SuVcsChangesView.cpp
    SuVcsChangesView.h
    SuVcsChangesViewCreator.cpp
    SuVcsChangesViewCreator.h
    gsvcschangesview.json
)
