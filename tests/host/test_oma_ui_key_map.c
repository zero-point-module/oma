#include <stdio.h>

#include "oma_ui_key_map.h"

#define CHECK(condition, name) \
    do { \
        if (!(condition)) { \
            fprintf(stderr, "FAIL %s line=%d\n", name, __LINE__); \
            return 1; \
        } \
    } while (0)

int main(void)
{
    static const oma_ui_key_t expected[OMA_BUTTON_COUNT] = {
        OMA_UI_KEY_UP,
        OMA_UI_KEY_LEFT,
        OMA_UI_KEY_RIGHT,
        OMA_UI_KEY_DOWN,
        OMA_UI_KEY_SELECT,
        OMA_UI_KEY_CANCEL,
    };
    size_t index;

    for (index = 0U; index < OMA_BUTTON_COUNT; ++index) {
        oma_ui_key_t key = OMA_UI_KEY_CANCEL;
        CHECK(oma_ui_key_from_button((oma_button_t)index, &key), "valid mapping");
        CHECK(key == expected[index], "exact physical to logical map");
    }
    CHECK(!oma_ui_key_from_button((oma_button_t)OMA_BUTTON_COUNT, NULL),
          "reject invalid button and null output");
    puts("PASS oma UI key map");
    return 0;
}
