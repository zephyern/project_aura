cmake_minimum_required(VERSION 3.20)
project(aura_lvgl9_ui_check LANGUAGES C CXX)
get_filename_component(AURA_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_LIST_DIR}/lv_conf.h" CACHE PATH "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG OFF CACHE BOOL "" FORCE)
# The firmware render check does not need optional desktop dependencies.
set(LV_FETCH_DEPENDENCIES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
add_subdirectory("${AURA_ROOT}/managed_components/lvgl__lvgl" lvgl)
file(GLOB fonts "${AURA_ROOT}/src/ui/ui_font_*.c")
file(GLOB images "${AURA_ROOT}/src/ui/ui_image_*.c")
add_executable(aura_ui_check ui_check.cpp ${fonts} ${images}
    "${AURA_ROOT}/src/ui/screens.c" "${AURA_ROOT}/src/ui/styles.c"
    "${AURA_ROOT}/src/ui/images.c"
    "${AURA_ROOT}/src/ui/ChartPlot.cpp" "${AURA_ROOT}/src/ui/ChartBand.cpp"
    "${AURA_ROOT}/src/ui/VersionLabelLayout.cpp"
    "${AURA_ROOT}/src/ui/ChartFullScreen.cpp" "${AURA_ROOT}/src/ui/ChartFullScreenView.cpp"
    "${AURA_ROOT}/src/ui/ChartHeaderTitle.cpp" "${AURA_ROOT}/src/ui/ChartHeaderView.cpp"
    "${AURA_ROOT}/src/ui/ChartValueAxis.cpp" "${AURA_ROOT}/src/ui/MultiChartAxis.cpp"
    "${AURA_ROOT}/src/ui/LongChartSeries.cpp" "${AURA_ROOT}/src/modules/HistoryAggregate.cpp"
    "${AURA_ROOT}/src/ui/RangeRow.cpp" "${AURA_ROOT}/src/ui/RangeRowView.cpp")
# LongChartSeries.h reaches modules/QuarterHourRow.h (<Arduino.h>), the app
# config (include/) and core/PsramAlloc.h: built as the native tests build
# them (platformio.ini native_test: UNIT_TEST; host/Arduino.h is test/mocks' Arduino.h).
target_include_directories(aura_ui_check PRIVATE "${AURA_ROOT}/src" "${AURA_ROOT}/include" "${CMAKE_CURRENT_LIST_DIR}/host")
target_compile_definitions(aura_ui_check PRIVATE UNIT_TEST)
target_link_libraries(aura_ui_check PRIVATE lvgl::lvgl)
target_compile_features(aura_ui_check PRIVATE cxx_std_17)
# A tap and a hold on a sensor chart reach different handlers (src/ui/ChartGestures.h).
# LVGL's default font in lv_conf is the firmware's 14 px font.
add_executable(aura_chart_gesture_check chart_gesture_check.cpp "${AURA_ROOT}/src/ui/ui_font_jet_reg_14.c")
target_include_directories(aura_chart_gesture_check PRIVATE "${AURA_ROOT}/src")
target_link_libraries(aura_chart_gesture_check PRIVATE lvgl::lvgl)
target_compile_features(aura_chart_gesture_check PRIVATE cxx_std_17)
