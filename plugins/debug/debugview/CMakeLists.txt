set(TARGET gsdebugview)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    SuDebugModel.cpp
    SuDebugModel.h
    SuDebugView.cpp
    SuDebugView.h
    SuDebugViewCreator.cpp
    SuDebugViewCreator.h
    gsdebugview.json
)
