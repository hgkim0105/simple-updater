include(FetchContent)
if(POLICY CMP0169)
  cmake_policy(SET CMP0169 OLD)
endif()

FetchContent_Declare(
  hdiffpatch
  GIT_REPOSITORY https://github.com/sisong/HDiffPatch.git
  GIT_TAG v5.1.3
)
FetchContent_GetProperties(hdiffpatch)
if(NOT hdiffpatch_POPULATED)
  FetchContent_Populate(hdiffpatch)
endif()

set(_HD ${hdiffpatch_SOURCE_DIR})

set(HDIFFPATCH_SOURCES
  ${_HD}/libHDiffPatch/HPatch/patch.c
  ${_HD}/libHDiffPatch/HPatchLite/hpatch_lite.c
  ${_HD}/libHDiffPatch/HDiff/private_diff/limit_mem_diff/adler_roll.c
  ${_HD}/libHDiffPatch/HDiff/private_diff/libdivsufsort/divsufsort.cpp
  ${_HD}/libHDiffPatch/HDiff/private_diff/libdivsufsort/divsufsort64.cpp
  ${_HD}/file_for_patch.c
  ${_HD}/hdiffz_import_patch.c
  ${_HD}/libHDiffPatch/HDiff/diff.cpp
  ${_HD}/libHDiffPatch/HDiff/private_diff/match_block.cpp
  ${_HD}/libHDiffPatch/HDiff/private_diff/bytes_rle.cpp
  ${_HD}/libHDiffPatch/HDiff/private_diff/suffix_string.cpp
  ${_HD}/libHDiffPatch/HDiff/private_diff/compress_detect.cpp
  ${_HD}/libHDiffPatch/HDiff/private_diff/limit_mem_diff/digest_matcher.cpp
  ${_HD}/libHDiffPatch/HDiff/private_diff/limit_mem_diff/stream_serialize.cpp
  ${_HD}/libHDiffPatch/HDiff/private_diff/window_diff/window_matcher.cpp
  ${_HD}/libHDiffPatch/HDiff/private_diff/window_diff/covers_range.cpp
  ${_HD}/dirDiffPatch/dir_diff/dir_diff_tools.cpp
)

add_library(hdiffpatch STATIC ${HDIFFPATCH_SOURCES})
target_include_directories(hdiffpatch PUBLIC ${_HD})
target_compile_definitions(hdiffpatch PUBLIC
  _IS_NEED_ALL_CompressPlugin=0
  _IS_NEED_DEFAULT_CompressPlugin=0
  _IS_NEED_ALL_ChecksumPlugin=0
  _IS_NEED_DEFAULT_ChecksumPlugin=0
  _IS_NEED_DIR_DIFF_PATCH=0
  _IS_NEED_BSDIFF=0
  _IS_NEED_VCDIFF=0
  _IS_USED_MULTITHREAD=0
  _IS_NEED_CACHE_OLD_BY_COVERS=1
  _IS_NEED_CACHE_OLD_ALL=1
)
set_target_properties(hdiffpatch PROPERTIES
  C_STANDARD 99
  CXX_STANDARD 11
  CXX_STANDARD_REQUIRED ON
)
if(NOT WIN32)
  target_compile_options(hdiffpatch PRIVATE -Wno-unused-parameter -Wno-sign-compare)
endif()
