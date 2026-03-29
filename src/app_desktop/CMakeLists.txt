if(DOFS_ENABLE_QT_DESKTOP)
  set(_dofs_qt_search_roots "")
  if(DOFS_QT_ROOT)
    list(APPEND _dofs_qt_search_roots "${DOFS_QT_ROOT}")
  endif()

  if(EXISTS "C:/app/Qt")
    if(MSVC)
      file(GLOB _dofs_qt_app_roots LIST_DIRECTORIES true "C:/app/Qt/*/msvc*_64")
    else()
      file(GLOB _dofs_qt_app_roots LIST_DIRECTORIES true "C:/app/Qt/*/mingw_64")
    endif()
    list(APPEND _dofs_qt_search_roots ${_dofs_qt_app_roots})
  endif()

  if(EXISTS "C:/Qt")
    if(MSVC)
      file(GLOB _dofs_qt_default_roots LIST_DIRECTORIES true "C:/Qt/*/msvc*_64")
    else()
      file(GLOB _dofs_qt_default_roots LIST_DIRECTORIES true "C:/Qt/*/mingw_64")
    endif()
    list(APPEND _dofs_qt_search_roots ${_dofs_qt_default_roots})
  endif()

  list(REMOVE_DUPLICATES _dofs_qt_search_roots)

  if(_dofs_qt_search_roots)
    find_package(
      Qt6
      COMPONENTS Widgets Network
      QUIET
      CONFIG
      PATHS ${_dofs_qt_search_roots}
      NO_DEFAULT_PATH
    )
  endif()

  if(NOT Qt6_FOUND)
    find_package(Qt6 COMPONENTS Widgets Network QUIET)
  endif()
endif()

if(DOFS_ENABLE_QT_DESKTOP AND Qt6_FOUND)
  set(CMAKE_AUTOMOC ON)
  set(CMAKE_AUTOUIC ON)
  set(CMAKE_AUTORCC ON)

  add_executable(dofs_app_desktop WIN32
    qt_main.cpp
    qt_main_window.cpp
    qt_waveform_widget.cpp
  )

  target_include_directories(dofs_app_desktop
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}
  )

  target_link_libraries(dofs_app_desktop
    PRIVATE
      dofs_common
      Qt6::Network
      Qt6::Widgets
  )
else()
  if(DOFS_ENABLE_QT_DESKTOP)
    message(WARNING "Qt6 Widgets/Network not found, falling back to shell desktop client.")
  endif()

  add_executable(dofs_app_desktop
    desktop_app.cpp
    main.cpp
  )

  target_include_directories(dofs_app_desktop
    PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}
  )

  target_link_libraries(dofs_app_desktop
    PRIVATE
      dofs_common
  )
endif()
