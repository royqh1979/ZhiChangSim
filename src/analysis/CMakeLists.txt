find_package(Qt5 5.12 REQUIRED COMPONENTS Core)

add_library(qds-analysis STATIC
    RunCoordinator.cpp
    RunCoordinator.h
)
add_library(QDS::Analysis ALIAS qds-analysis)
target_include_directories(qds-analysis PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qds-analysis PUBLIC QDS::Document Qt5::Core)
