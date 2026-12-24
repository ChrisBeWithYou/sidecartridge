# Cross toolchain: aarch64 Linux, Debian multiarch layout (used inside the
# packaging/docker image). Libraries and headers for the target live in
# /usr/lib/aarch64-linux-gnu and /usr/include.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)
set(CMAKE_LIBRARY_ARCHITECTURE aarch64-linux-gnu)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)

# pkg-config must see only the target's .pc files.
set(ENV{PKG_CONFIG_LIBDIR} "/usr/lib/aarch64-linux-gnu/pkgconfig:/usr/share/pkgconfig")
set(ENV{PKG_CONFIG_PATH} "")

# Lets ctest run the aarch64 test binaries through qemu user emulation.
find_program(SC_QEMU_AARCH64 qemu-aarch64-static)
if(SC_QEMU_AARCH64)
  set(CMAKE_CROSSCOMPILING_EMULATOR ${SC_QEMU_AARCH64} -L /usr/aarch64-linux-gnu)
endif()
