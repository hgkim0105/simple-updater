include(FetchContent)

FetchContent_Declare(
  blake3
  GIT_REPOSITORY https://github.com/BLAKE3-team/BLAKE3.git
  GIT_TAG 1.8.2
)
FetchContent_MakeAvailable(blake3)

add_library(blake3_c STATIC
  ${blake3_SOURCE_DIR}/c/blake3.c
  ${blake3_SOURCE_DIR}/c/blake3_dispatch.c
  ${blake3_SOURCE_DIR}/c/blake3_portable.c
)
target_include_directories(blake3_c PUBLIC ${blake3_SOURCE_DIR}/c)

set(UPDATER_PROC "${CMAKE_SYSTEM_PROCESSOR}")
string(TOLOWER "${UPDATER_PROC}" UPDATER_PROC)

if(UPDATER_PROC MATCHES "amd64|x86_64")
  if(MSVC)
    target_sources(blake3_c PRIVATE
      ${blake3_SOURCE_DIR}/c/blake3_avx2_x86-64_windows_msvc.asm
      ${blake3_SOURCE_DIR}/c/blake3_avx512_x86-64_windows_msvc.asm
      ${blake3_SOURCE_DIR}/c/blake3_sse2_x86-64_windows_msvc.asm
      ${blake3_SOURCE_DIR}/c/blake3_sse41_x86-64_windows_msvc.asm
    )
  elseif(WIN32)
    target_sources(blake3_c PRIVATE
      ${blake3_SOURCE_DIR}/c/blake3_avx2_x86-64_windows_gnu.S
      ${blake3_SOURCE_DIR}/c/blake3_avx512_x86-64_windows_gnu.S
      ${blake3_SOURCE_DIR}/c/blake3_sse2_x86-64_windows_gnu.S
      ${blake3_SOURCE_DIR}/c/blake3_sse41_x86-64_windows_gnu.S
    )
  else()
    target_sources(blake3_c PRIVATE
      ${blake3_SOURCE_DIR}/c/blake3_avx2_x86-64_unix.S
      ${blake3_SOURCE_DIR}/c/blake3_avx512_x86-64_unix.S
      ${blake3_SOURCE_DIR}/c/blake3_sse2_x86-64_unix.S
      ${blake3_SOURCE_DIR}/c/blake3_sse41_x86-64_unix.S
    )
  endif()
elseif(UPDATER_PROC MATCHES "arm64|aarch64")
  target_sources(blake3_c PRIVATE ${blake3_SOURCE_DIR}/c/blake3_neon.c)
  target_compile_definitions(blake3_c PRIVATE BLAKE3_USE_NEON=1)
else()
  target_compile_definitions(blake3_c PRIVATE
    BLAKE3_NO_SSE2
    BLAKE3_NO_SSE41
    BLAKE3_NO_AVX2
    BLAKE3_NO_AVX512
    BLAKE3_USE_NEON=0
  )
endif()

set_target_properties(blake3_c PROPERTIES C_STANDARD 99 C_EXTENSIONS OFF)
