cmake_minimum_required(VERSION 2.8)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your VitaSDK installation")
  endif()
endif()

project(StardustNova)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME  "STARDUST NOVA")
set(VITA_TITLEID   "SGDN00001")
set(VITA_VERSION   "01.00")

add_executable(StardustNova main.c)

target_link_libraries(StardustNova
    SceDisplay_stub
    SceCtrl_stub
    SceSysmodule_stub
    SceGxm_stub
    m
)

vita_create_self(eboot.bin StardustNova)

vita_create_vpk(StardustNova.vpk ${VITA_TITLEID} eboot.bin
    VERSION  ${VITA_VERSION}
    NAME     ${VITA_APP_NAME}
    FILE     sce_sys/icon0.png                          sce_sys/icon0.png
    FILE     sce_sys/livearea/contents/bg.png           sce_sys/livearea/contents/bg.png
    FILE     sce_sys/livearea/contents/startup.png      sce_sys/livearea/contents/startup.png
    FILE     sce_sys/livearea/contents/template.xml     sce_sys/livearea/contents/template.xml
)
