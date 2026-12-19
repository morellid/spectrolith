add_executable(risintesi_test test_motore.cpp test_analizzatore.cpp)
target_link_libraries(risintesi_test PRIVATE risintesi_motore doctest::doctest)
target_compile_definitions(risintesi_test PRIVATE CARTELLA_ACCORDATURE="${CMAKE_CURRENT_SOURCE_DIR}/../../tunings")
add_test(NAME motore COMMAND risintesi_test)
