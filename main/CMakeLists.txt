idf_component_register(
    SRCS "app_main.c" "gatt_svc.c"
    INCLUDE_DIRS "."
    REQUIRES bt nvs_flash driver esp_timer
)
