set(TARGET gsvcshistoryview)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    SuVcsCommitFilesModel.cpp
    SuVcsCommitFilesModel.h
    SuVcsHistoryModel.cpp
    SuVcsHistoryModel.h
    SuVcsHistoryView.cpp
    SuVcsHistoryView.h
    SuVcsHistoryViewCreator.cpp
    SuVcsHistoryViewCreator.h
    gsvcshistoryview.json
)
