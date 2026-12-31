# Compila los fragmentos de prueba por el mismo camino que el juego: el CMakeLists.txt de
# Biznaga, con las opciones del código traducido de WiiCompiled. Lo usa scripts/probar_pagina4k.sh.
cmake_minimum_required(VERSION 3.25)
project(banco CXX)
include("${MKW_TRANSLATED_SHARD_MANIFEST}")
set(R "${CMAKE_SOURCE_DIR}")
set(MKW_TRANSLATED_PCH "${R}/include/guest_abi/guest_abi_pch.h")
function(mkw_configure_translated_target t)
  target_include_directories(${t} PRIVATE "${R}/include" "${R}/src")
  target_compile_definitions(${t} PRIVATE TARGET_PC MKW_TRANSLATED_GUEST_REGION=${MKW_TRANSLATED_GUEST_REGION})
  target_compile_options(${t} PRIVATE -O2 -fno-fast-math -ffp-contract=off -fno-slp-vectorize -w "SHELL:-mllvm -hot-cold-split=true")
  set_target_properties(${t} PROPERTIES CXX_STANDARD 17)
endfunction()
# Solo los fragmentos van a ARM64; lo demás no se compila.
function(mkw_apply_baseline_arch t)
  target_compile_options(${t} PRIVATE "SHELL:${BANCO_ARM}")  # SHELL: no quita las repetidas
endfunction()
add_executable(WiiCompiled EXCLUDE_FROM_ALL "${BANCO}/base.cpp")
add_subdirectory("${BIZNAGA}" biznaga)
