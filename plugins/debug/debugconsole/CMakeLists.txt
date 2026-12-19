set(TARGET gsdebugconsole)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    SuDebugConsoleView.cpp
    SuDebugConsoleView.h
    SuDebugConsoleViewCreator.cpp
    SuDebugConsoleViewCreator.h
    gsdebugconsole.json
)
