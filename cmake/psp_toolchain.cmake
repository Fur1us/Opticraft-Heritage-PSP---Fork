# Resolve PSPDEV before loading the PSPSDK-provided cross toolchain.
if(DEFINED PSPDEV AND NOT PSPDEV STREQUAL "")
    set(_PSPDEV_ROOT "${PSPDEV}")
elseif(DEFINED ENV{PSPDEV} AND NOT "$ENV{PSPDEV}" STREQUAL "")
    set(_PSPDEV_ROOT "$ENV{PSPDEV}")
else()
    set(_PSPDEV_ROOT "/usr/local/pspdev")
endif()

set(PSPDEV "${_PSPDEV_ROOT}" CACHE PATH "PSPSDK installation root" FORCE)
set(ENV{PSPDEV} "${PSPDEV}")

set(_PSPDEV_TOOLCHAIN "${PSPDEV}/psp/share/pspdev.cmake")
if(NOT EXISTS "${_PSPDEV_TOOLCHAIN}")
    message(FATAL_ERROR
        "PSPSDK CMake toolchain not found: ${_PSPDEV_TOOLCHAIN}\n"
        "Set PSPDEV to the PSPSDK installation root (default: /usr/local/pspdev).")
endif()
foreach(_program psp-gcc psp-g++ psp-strip psp-fixup-imports mksfoex pack-pbp)
    if(NOT EXISTS "${PSPDEV}/bin/${_program}")
        message(FATAL_ERROR "PSPSDK build/packaging tool not found: ${PSPDEV}/bin/${_program}")
    endif()
endforeach()
unset(_program)

include("${_PSPDEV_TOOLCHAIN}")
