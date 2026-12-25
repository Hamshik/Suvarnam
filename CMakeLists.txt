cmake_minimum_required(VERSION 3.15)
project(suvarnam_compiler LANGUAGES C CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 1. Standard Settings
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 17)

# LLVM's dependencies
find_package(PkgConfig REQUIRED)
pkg_check_modules(zstd REQUIRED libzstd)
add_library(zstd::libzstd_shared INTERFACE IMPORTED)
set_target_properties(zstd::libzstd_shared PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${zstd_INCLUDE_DIRS}"
    INTERFACE_LINK_LIBRARIES "${zstd_LIBRARIES}"
)

# 2. Locate LLVM 22
list(APPEND CMAKE_PREFIX_PATH "/usr/lib/llvm-22/lib/cmake/llvm")
find_package(LLVM REQUIRED CONFIG)

message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION}")
message(STATUS "Using LLVMConfig.cmake from: ${LLVM_DIR}")

# 3. Locate Tools
find_package(BISON 3.8 REQUIRED)
find_package(FLEX 2.6 REQUIRED)
find_package(Python3 COMPONENTS Interpreter REQUIRED)

# ==============================================================================
# 4. Generate the GNU Bison parser
# ==============================================================================
set(PARSER_GRAMMAR "${CMAKE_CURRENT_BINARY_DIR}/parser.generated.yy")
set(PARSER_CC "${CMAKE_CURRENT_BINARY_DIR}/ParserGenerated.cpp")
set(PARSER_HEADER "${CMAKE_CURRENT_BINARY_DIR}/ParserGenerated.h")

file(GLOB GRAMMAR_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/parser/parser.yy"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/parser/rules/*.inc"
)

add_custom_command(
    OUTPUT "${PARSER_GRAMMAR}"
    COMMAND Python3::Interpreter
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/assemble_bison_grammar.py"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/parser/parser.yy"
        "${PARSER_GRAMMAR}"
    DEPENDS ${GRAMMAR_FILES}
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/assemble_bison_grammar.py"
    COMMENT "Assembling modular Bison grammar"
    VERBATIM
)

BISON_TARGET(SuvarnamParser "${PARSER_GRAMMAR}" "${PARSER_CC}"
    DEFINES_FILE "${PARSER_HEADER}"
)

# ==============================================================================
# 5. Generate the GNU Flex lexer
# ==============================================================================
FLEX_TARGET(SuvarnamLexer
    "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/lexer/lexer.l"
    "${CMAKE_CURRENT_BINARY_DIR}/ScannerGenerated.cpp"
)
ADD_FLEX_BISON_DEPENDENCY(SuvarnamLexer SuvarnamParser)

# ==============================================================================
# 6. Define Executable
# ==============================================================================
file(GLOB_RECURSE ALL_SOURCES CONFIGURE_DEPENDS
    "src/*.cpp"
)

list(REMOVE_ITEM ALL_SOURCES)

add_executable(suvarnam
    ${ALL_SOURCES}
    ${BISON_SuvarnamParser_OUTPUTS}
    ${FLEX_SuvarnamLexer_OUTPUTS}
)

# ==============================================================================
# 7. Include Directories
# ==============================================================================
target_include_directories(suvarnam PRIVATE
    include
    ${CMAKE_CURRENT_BINARY_DIR}
    include/backend
    include/middle-end
    include/frontend
)

target_include_directories(suvarnam SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS})
target_include_directories(suvarnam PRIVATE ${FLEX_INCLUDE_DIRS})
target_compile_definitions(suvarnam PRIVATE ${LLVM_DEFINITIONS})

# 9. Map LLVM Components
llvm_map_components_to_libnames(llvm_libs 
    core 
    analysis 
    native 
    bitreader 
    bitwriter 
    support 
    irreader
)

# 10. Linking
target_link_libraries(suvarnam PRIVATE ${llvm_libs} zstd::libzstd_shared)

# Set runtime output directory
set_target_properties(suvarnam PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
