set(TARGET gsbreakpointsview)

gusu_add_view_plugin(${TARGET}
    PluginInfo.h
    SuBreakpointsModel.cpp
    SuBreakpointsModel.h
    SuBreakPointsView.cpp
    SuBreakPointsViewCreator.cpp
    SuBreakPointsViewCreator.h
    SuBreakPointsView.h
    gsbreakpointsview.json
)
