# afu-lang: a language pack from a translated release (assets/languages/README.md).
add_executable(afu-lang lang_main.cpp)
target_link_libraries(afu-lang PRIVATE afu-dos afu-game)
