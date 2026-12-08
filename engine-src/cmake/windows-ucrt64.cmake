# Native Windows GCC build; use with MSYS2 UCRT64's cmake/gcc/g++/ninja.
# No Linux sysroot or cross compiler is required on the Windows machine.
# Keep CMAKE_SYSTEM_NAME inferred from the host so CMake can run native probes.
set(CMAKE_SYSTEM_PROCESSOR AMD64)
set(CMAKE_C_COMPILER gcc)
set(CMAKE_CXX_COMPILER g++)
set(CMAKE_RC_COMPILER windres)
add_compile_definitions(NTDDI_VERSION=0x0A000000 _WIN32_WINNT=0x0A00 WINVER=0x0A00)
