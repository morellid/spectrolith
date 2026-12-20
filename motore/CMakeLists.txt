add_library(spectrolith_motore STATIC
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
target_include_directories(spectrolith_motore PUBLIC include)
target_compile_features(spectrolith_motore PUBLIC cxx_std_17)
target_compile_definitions(spectrolith_motore PRIVATE SPECTROLITH_VERSIONE="${PROJECT_VERSION}")
target_link_libraries(spectrolith_motore PRIVATE nlohmann_json::nlohmann_json)
if(MSVC)
  target_compile_options(spectrolith_motore PRIVATE /W4)
else()
  target_compile_options(spectrolith_motore PRIVATE -Wall -Wextra -Wpedantic)
endif()
