find_package(Qt5 5.12 REQUIRED COMPONENTS Gui)

add_library(qds-diagram-render STATIC
    DiagramPalette.h
    DiagramRenderer.cpp
    DiagramRenderer.h
)
add_library(QDS::DiagramRender ALIAS qds-diagram-render)
target_include_directories(qds-diagram-render PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qds-diagram-render PUBLIC QDS::Core Qt5::Gui)
