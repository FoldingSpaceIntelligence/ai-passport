idf_component_register(
    SRCS "main.c"
         "nil_audio.c"
         "nil_avatar.c"
         "nil_avatar_clip.c"
         "nil_backlight.c"
         "nil_blufi_security.c"
         "nil_cloud.c"
         "nil_inbox.c"
         "nil_json.c"
         "nil_meta.c"
         "nil_nav.c"
         "nil_net.c"
         "nil_reader.c"
         "nil_store.c"
         "nil_text.c"
         "nil_todo.c"
         "nil_ui.c"
         "nil_member_catalog.c"
         "fonts/nil_font_12.c"
         "fonts/nil_font_14.c"
         "fonts/nil_font_16.c"
         "fonts/nil_font_24.c"
         "fonts/nil_font_36.c"
    INCLUDE_DIRS "."
    EMBED_FILES "assets/nil_avatar_clips.bin"
    REQUIRES bsp bt esp_event esp_http_client esp_netif esp_pm esp_timer esp_wifi fatfs mbedtls
             nvs_flash vfs wear_levelling
)

if(NIL_PURGE_EXISTING_AUDIO)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE NIL_PURGE_EXISTING_AUDIO=1)
endif()
