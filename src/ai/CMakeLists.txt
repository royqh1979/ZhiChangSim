find_package(Qt5 5.12 REQUIRED COMPONENTS Core)

add_library(qds-ai STATIC
    AiDocumentService.cpp
    AiDocumentService.h
    AiJson.cpp
    AiJson.h
    McpServer.cpp
    McpServer.h
)
add_library(QDS::AI ALIAS qds-ai)
target_include_directories(qds-ai PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_BINARY_DIR}/src/app)
target_link_libraries(qds-ai PUBLIC QDS::Document QDS::Analysis QDS::DiagramRender Qt5::Core)

add_executable(zhichangsim-ai main.cpp)
target_link_libraries(zhichangsim-ai PRIVATE QDS::AI)
