add_executable(spectrolith_test test_motore.cpp test_analizzatore.cpp)
target_link_libraries(spectrolith_test PRIVATE spectrolith_motore doctest::doctest)
target_compile_definitions(spectrolith_test PRIVATE CARTELLA_ACCORDATURE="${CMAKE_CURRENT_SOURCE_DIR}/accordature")
add_test(NAME motore COMMAND spectrolith_test)
