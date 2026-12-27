# Cross-compiles for 64-bit Windows with llvm-mingw. Set LLVM_MINGW to its folder.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
set(T $ENV{LLVM_MINGW}/bin/x86_64-w64-mingw32)
set(CMAKE_C_COMPILER ${T}-clang)
set(CMAKE_CXX_COMPILER ${T}-clang++)
set(CMAKE_RC_COMPILER ${T}-windres)
set(CMAKE_FIND_ROOT_PATH $ENV{LLVM_MINGW}/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
# link the C++ runtime in, so users need no extra DLLs
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "-static")
