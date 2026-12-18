if(NOT WIN32)
    return()
endif()

install(TARGETS zhichangsim zhichangsim-ai
    RUNTIME DESTINATION ".")
install(FILES
    "${CMAKE_SOURCE_DIR}/LICENSE"
    "${CMAKE_SOURCE_DIR}/packaging/README.md"
    DESTINATION ".")
install(FILES "${CMAKE_SOURCE_DIR}/skills/zhichangsim-modeling/SKILL.md"
    DESTINATION "skills/zhichangsim-modeling")
install(DIRECTORY "${CMAKE_SOURCE_DIR}/examples/" DESTINATION "examples"
    FILES_MATCHING PATTERN "*.qds" PATTERN "*.csv" PATTERN "README.md")
if(NOT QDS_GENERATED_DOCUMENTATION_DIR)
    set(QDS_GENERATED_DOCUMENTATION_DIR "${CMAKE_BINARY_DIR}/docs")
endif()
install(DIRECTORY "${QDS_GENERATED_DOCUMENTATION_DIR}/" DESTINATION "docs")
