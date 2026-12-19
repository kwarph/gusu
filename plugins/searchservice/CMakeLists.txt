set(TARGET gssearchservice)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    SuFindInFilesController.cpp
    SuFindInFilesController.h
    SuFindInFilesDialog.cpp
    SuFindInFilesDialog.h
    SuFindInFilesEngine.cpp
    SuFindInFilesEngine.h
    SuFindInFilesServiceImpl.cpp
    SuFindInFilesServiceImpl.h
    SuSearchResultsServiceImpl.cpp
    SuSearchResultsServiceImpl.h
    SuSearchServiceProvider.cpp
    SuSearchServiceProvider.h
    SuSearchWindow.h
    gssearchservice.json
)

target_link_libraries(gssearchservice PRIVATE Qt6::Concurrent)
