# CLove's build of the vendored Lua (the sources are Lua's src/, unmodified).
# lua.c and luac.c are the standalone interpreter and compiler, each with its
# own main(); they are left out of the library rather than patched.
FILE(GLOB SOURCES *.c)
LIST(REMOVE_ITEM SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/lua.c
  ${CMAKE_CURRENT_SOURCE_DIR}/luac.c)
LIST(SORT SOURCES)

ADD_LIBRARY(lua STATIC ${SOURCES})
TARGET_INCLUDE_DIRECTORIES(lua PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# POSIX for mkstemp(), popen() and the like. Not LUA_USE_LINUX/MACOSX: those
# also enable dlopen(), and a game loading native C modules is not something
# CLove has offered (the 5.1 build had neither).
IF(UNIX)
  TARGET_COMPILE_DEFINITIONS(lua PRIVATE LUA_USE_POSIX)
ENDIF()
IF(UNIX AND NOT APPLE)
  TARGET_LINK_LIBRARIES(lua PUBLIC m)
ENDIF()
