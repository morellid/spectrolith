add_library(risintesi_motore STATIC
  src/analizzatore.cpp
  src/accordatura.cpp
  src/lingua.cpp
  src/motore.cpp
  src/parametri.cpp
  src/percorsi.cpp
  src/sdif.cpp
  src/sessione.cpp
  src/wav.cpp
)
target_include_directories(risintesi_motore PUBLIC include)
target_compile_features(risintesi_motore PUBLIC cxx_std_17)
target_compile_definitions(risintesi_motore PRIVATE RISINTESI_VERSIONE="${PROJECT_VERSION}")
target_link_libraries(risintesi_motore PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(risintesi_motore PRIVATE /W4)
else()
  target_compile_options(risintesi_motore PRIVATE -Wall -Wextra -Wpedantic)
endif()
