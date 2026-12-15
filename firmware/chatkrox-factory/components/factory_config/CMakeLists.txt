idf_component_register(
    SRCS "migration.cpp" "factory_config.cpp"
    INCLUDE_DIRS "include"
    REQUIRES nvs_flash esp_wifi
)
