set(TARGET gsvariablesview)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    SuVariablesModel.cpp
    SuVariablesModel.h
    SuVariablesView.cpp
    SuVariablesView.h
    SuVariablesViewCreator.cpp
    SuVariablesViewCreator.h
    gsvariablesview.json
)
