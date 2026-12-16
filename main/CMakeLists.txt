idf_component_register(
    SRCS "main.c"
         "nil_audio.c"
         "nil_avatar.c"
         "nil_avatar_clip.c"
         "nil_nav.c"
         "nil_store.c"
         "nil_ui.c"
         "fonts/nil_font_14.c"
         "fonts/nil_font_18.c"
    INCLUDE_DIRS "."
    EMBED_FILES "assets/nil_avatar_clips.bin"
    REQUIRES bsp esp_timer fatfs vfs wear_levelling
)
