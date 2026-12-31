# Offline badge. Do not link the recorder, storage, cloud or provisioning UI.
idf_component_register(
    SRCS "badge_main.c" "badge.c" "badge_sound.c" "nil_backlight.c"
         "nil_game.c" "nil_game_art.c" "nil_game_sound.c"
    INCLUDE_DIRS "."
    EMBED_FILES "assets/card_zh.bin" "assets/card_en.bin"
                "assets/wechat_code.bin" "assets/xhs_code.bin"
    REQUIRES bsp esp_timer
)
