set(TARGET gssearchresultsview)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    SuSearchResultsModel.cpp
    SuSearchResultsModel.h
    SuSearchResultsView.cpp
    SuSearchResultsView.h
    SuSearchResultsViewCreator.cpp
    SuSearchResultsViewCreator.h
    gssearchresultsview.json
)
