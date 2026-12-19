set(TARGET gsprocessesview)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    gsprocessesview.json
    SuProcessesModel.cpp
    SuProcessesModel.h
    SuProcessesView.cpp
    SuProcessesView.h
    SuProcessesViewCreator.cpp
    SuProcessesViewCreator.h
)
