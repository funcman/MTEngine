add_executable(mt_sprotoc main.cpp)
target_compile_features(mt_sprotoc PRIVATE cxx_std_17)
target_compile_options(mt_sprotoc PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(mt_sprotoc PRIVATE sproto)
