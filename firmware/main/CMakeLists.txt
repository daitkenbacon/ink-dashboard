idf_component_register(SRCS "main.c" "vpn_gate.c" "feeds.c" "feeds_model.c" "jimmy_model.c" "jimmy_render.c" "jimmy_fonts.c" "display/DEV_Config.c" "display/EPD_5in83_V2.c" "display/GUI_Paint.c" "display/font24.c" "display/font16.c" "display/font20.c"
 EMBED_FILES "openclaw.zip"
 EMBED_TXTFILES "dashboard.html"
 INCLUDE_DIRS "." "display"
 REQUIRES esp_http_client mbedtls microlink esp_wifi esp_event esp_netif nvs_flash esp_http_server json driver esp_timer esp_partition)
