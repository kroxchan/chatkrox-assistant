set(PROJ_SRC ${CMAKE_CURRENT_LIST_DIR})

file(GLOB_RECURSE PROJ_SRCS_C ${PROJ_SRC}/*.c)
file(GLOB_RECURSE PROJ_SRCS_CPP ${PROJ_SRC}/*.cpp)

idf_component_register(
    SRCS  ${PROJ_SRCS_C} ${PROJ_SRCS_CPP}
    INCLUDE_DIRS ${PROJ_SRC}
    REQUIRES brookesia_core waveshare__esp32_s3_touch_amoled_2_16 driver esp_wifi lwip bsp_extra factory_config
             system_status storage_service chat_history esp_system esp_hw_support heap esp_timer
    PRIV_REQUIRES espressif__esp_lvgl_adapter xiaozhi-fonts
)

idf_component_get_property(wlan_font_dir 78__xiaozhi-fonts COMPONENT_DIR)
set(wlan_font_binary "${wlan_font_dir}/cbin/font_puhui_common_20_4.bin")
set(wlan_font_asm "${CMAKE_CURRENT_BINARY_DIR}/wlan_font.S")
configure_file("ui/wlan_font.S.in" "${wlan_font_asm}" @ONLY)
set_source_files_properties("${wlan_font_asm}" PROPERTIES OBJECT_DEPENDS "${wlan_font_binary}")
target_sources(${COMPONENT_LIB} PRIVATE "${wlan_font_asm}")

set_source_files_properties(
    ${PROJ_SRCS_CPP}
    PROPERTIES
        COMPILE_FLAGS "-Wno-missing-field-initializers"
)
