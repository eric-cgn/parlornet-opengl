# ParlorNet Play for Mac OS 9, a PowerPC program built with Retro68's GCC (build.sh in this folder runs this).
cmake_minimum_required(VERSION 3.16)
project(ParlorNetPlay C)

set(CORE ${CMAKE_CURRENT_SOURCE_DIR}/../core)
file(GLOB CORE_SOURCES ${CORE}/*.c)

set(PN_VERSION "0" CACHE STRING "the program's version, from the VERSION file")
# the version goes to the C files and to Rez through a header
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/version.h "#define PN_VERSION \"${PN_VERSION}\"\n")
list(APPEND REZ_INCLUDE_PATH ${CMAKE_CURRENT_BINARY_DIR})

# the core is built with the flags that the tests use; the Toolbox's headers need more of the compiler, so the platform's own files are held to fewer
set_source_files_properties(${CORE_SOURCES} PROPERTIES COMPILE_OPTIONS "-std=c99;-pedantic;-Wall;-Wextra;-Werror;-Wno-unused-parameter")
set(PLATFORM_SOURCES main.c gl.c net.c prefs.c sound.c glyphs.c cursor.c shapes.c platform.c
    keys.c timers.c store.c conn.c charset.c watch.c evlog.c screen.c openurl.c openic.c)
set_source_files_properties(${PLATFORM_SOURCES} PROPERTIES COMPILE_OPTIONS "-std=gnu99;-Wall;-Wextra;-Werror;-Wno-unused-parameter;-Wno-pointer-sign;-Wno-multichar")

add_application(ParlorNetPlay CREATOR "PNPl" ${CORE_SOURCES} ${PLATFORM_SOURCES} Play.r)
target_include_directories(ParlorNetPlay PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(ParlorNetPlay OpenTransportLib OpenTptInternetLib DriverServicesLib m)
