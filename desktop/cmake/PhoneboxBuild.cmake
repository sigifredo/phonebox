# ---------------------------------------------------------------
# Define una prueba de Qt Test.
# Uso: phonebox_add_test(nombre SOURCES a.cpp b.cpp [INCLUDES dir...] [LIBS lib...])
# ---------------------------------------------------------------
function(phonebox_add_test NAME)
    cmake_parse_arguments(ARG "" "" "SOURCES;INCLUDES;LIBS" ${ARGN})

    add_executable(${NAME} ${ARG_SOURCES})
    target_include_directories(${NAME} PRIVATE ${ARG_INCLUDES})
    target_link_libraries(${NAME} PRIVATE Qt6::Test ${ARG_LIBS})
    set_target_properties(${NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests)

    add_test(NAME ${NAME} COMMAND ${NAME})
endfunction()
