#include "header.h"

// Global pointers to keep track of state
static Menu* current_menu = NULL;

void Menu_Init(Menu* mainMenu) {
    if (mainMenu != NULL) {
        current_menu = mainMenu;
    }
}

Menu* Menu_GetCurrentMenu(void) {
    return current_menu;
}

uint8_t Menu_GetCursorPosition(void) {
    if (current_menu == NULL) return 0;
    return current_menu->cursor_position;
}

// 1. DOWN BUTTON: Cycle forward, wrap around to 0 via Modulo
void Menu_ProcessDown(void) {
    if (current_menu == NULL || current_menu->item_count == 0) return;

    current_menu->cursor_position = (current_menu->cursor_position + 1) % current_menu->item_count;
}

// 2. ENTER BUTTON: Context-aware actions
void Menu_ProcessEnter(void) {
    if (current_menu == NULL || current_menu->item_count == 0) return;

    MenuItem* selected = &current_menu->items[current_menu->cursor_position];

    switch (selected->type) {
        case ITEM_SUBMENU:
            if (selected->target_submenu != NULL) {
                // Link the child's parent back to this menu before diving in
                selected->target_submenu->parent = current_menu; 
                current_menu = selected->target_submenu;
                // Leave cursor_position as it was last remembered for this submenu
            }
            break;

        case ITEM_COMMAND:
            if (selected->action != NULL) {
                selected->action();
            }
            break;

        case ITEM_TOGGLE:
            if (selected->toggle_variable != NULL) {
                // Invert the state
                *selected->toggle_variable = !(*selected->toggle_variable);
                
                // Fire the matching conditional function
                if (*selected->toggle_variable) {
                    if (selected->callback_on != NULL) selected->callback_on();
                } else {
                    if (selected->callback_off != NULL) selected->callback_off();
                }
            }
            break;
    }
}

// 3. BACK BUTTON: Retreat up a level
void Menu_ProcessBack(void) {
    if (current_menu == NULL || current_menu->parent == NULL) return;
    
    // Jump to the parent menu layout
    current_menu = current_menu->parent;
}

// Smart string formatter for display routines
void Menu_GetItemText(const MenuItem* item, char* out_buffer, size_t max_len) {
    if (item == NULL || out_buffer == NULL) return;

    if (item->type == ITEM_TOGGLE && item->toggle_variable != NULL) {
        // Append dynamic status status based on the boolean pointer state
        snprintf(out_buffer, max_len, "%s: %s", item->text, (*item->toggle_variable) ? "ON" : "OFF");
    } else {
        // Standard static menus
        snprintf(out_buffer, max_len, "%s", item->text);
    }
}