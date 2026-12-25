#include "header.h"

#define MAXLOGLINES 10
#define MAXLOGLENGTH 32
static char logbuf[MAXLOGLINES][MAXLOGLENGTH];

// Safe pixel processing featuring hardware boundaries instead of hardcoded numbers
void GF_DrawPixel(SH1107_Handle_t *dev, int16_t x, int16_t y, bool color)
{
    if (x < 0 || x >= dev->width || y < 0 || y >= dev->height) {
        return; // Safe boundary clipping
    }
    SH1107_DrawPixel(dev, (uint8_t)x, (uint8_t)y, color);
}

void GF_DrawChar(SH1107_Handle_t *dev, int16_t x, int16_t y, uint8_t c, bool color, bool bgcolor, uint8_t size)
{
    if ((x + (5 * size) >= dev->width) || (y + (8 * size) >= dev->height))
        return;
        
    if ((c < ' ') || ((int)c > 128))
        c = '?';

    for (int i = 0; i < 5; i++)
    {
        uint8_t line = FontBasic[(c - LCD_ASCII_OFFSET) * 5 + i];
        for (int j = 0; j < 7; j++, line >>= 1)
        {
            if (line & 0x01)
            {
                if (size == 1)
                    GF_DrawPixel(dev, x + i, y + j, color);
                else
                    GF_DrawFillRect(dev, x + (i * size), y + (j * size), size, size, color);
            }
            else if (bgcolor != color)
            {
                if (size == 1)
                    GF_DrawPixel(dev, x + i, y + j, bgcolor);
                else
                    GF_DrawFillRect(dev, x + (i * size), y + (j * size), size, size, bgcolor);
            }
        }
    }
}

void GF_DrawText(SH1107_Handle_t *dev, int16_t x, int16_t y, const char *text, bool color, bool bgcolor, uint8_t size)
{
    int16_t cursor_x = x;
    int16_t cursor_y = y;
    uint16_t textsize = strlen(text);

    for (uint16_t i = 0; i < textsize; i++)
    {
        if ((cursor_x + (size * 5)) > dev->width)
        {
            cursor_x = 0;
            cursor_y = cursor_y + (size * 7) + 3;
            if (cursor_y >= dev->height)
                cursor_y = dev->height - 1;
                
            if (text[i] == LCD_ASCII_OFFSET) {
                continue;
            }
        }
        GF_DrawChar(dev, cursor_x, cursor_y, text[i], color, bgcolor, size);
        cursor_x = cursor_x + (size * 6);
        if (cursor_x >= dev->width) {
            cursor_x = dev->width - 1;
        }
    }
}

void GF_DrawArc(SH1107_Handle_t *dev, int16_t xcenter, int16_t ycenter, int radius, float startangle, float stopangle, bool color, uint8_t linewidth)
{
    for (float i = startangle; i < stopangle; i += 1.0f)
    {
        float rad = i * (M_PI / 180.0f);
        float cos_val = cosf(rad);
        float sin_val = sinf(rad);
        
        for (int j = 0; j < linewidth; j++)
        {
            int16_t xpix = xcenter + (int16_t)(((float)radius + j) * cos_val);
            int16_t ypix = ycenter + (int16_t)(((float)radius + j) * sin_val);
            GF_DrawPixel(dev, xpix, ypix, color);
        }
    }
}

void GF_DrawFillRect(SH1107_Handle_t *dev, int16_t x, int16_t y, int16_t width, int16_t height, bool color)
{
    for (int16_t i = x; i < x + width; i++)
    {
        for (int16_t j = y; j < y + height; j++)
        {
            GF_DrawPixel(dev, i, j, color);
        }
    }
}

void GF_DrawRect(SH1107_Handle_t *dev, int16_t x, int16_t y, int16_t width, int16_t height, bool color)
{
    for (int16_t i = x; i < x + width; i++)
    {
        GF_DrawPixel(dev, i, y, color);
        GF_DrawPixel(dev, i, y + height - 1, color);
    }
    for (int16_t i = y; i < y + height; i++)
    {
        GF_DrawPixel(dev, x, i, color);
        GF_DrawPixel(dev, x + width - 1, i, color);
    }
}

void GF_DrawGauge(SH1107_Handle_t *dev, int16_t xcenter, int16_t ycenter, int radius, float startangle, float endangle, float valueangle, bool color, bool bgcolor, uint8_t linewidth)
{
    if (valueangle > endangle)   valueangle = endangle;
    if (valueangle < startangle) valueangle = startangle;
    
    GF_DrawArc(dev, xcenter, ycenter, radius, startangle, valueangle, color, linewidth);
    GF_DrawArc(dev, xcenter, ycenter, radius, valueangle, endangle, bgcolor, linewidth);
}

void GF_DrawBarGraphVU(SH1107_Handle_t *dev, int16_t x, int16_t y, int16_t height, int16_t width, int16_t value, bool color, bool bgcolor, bool framecolor)
{
    if (value > height) value = height;
    if (value < 0)      value = 0;

    GF_DrawFillRect(dev, x, y - height, width, height - value, bgcolor);
    GF_DrawFillRect(dev, x, y - value, width, value, color);
    GF_DrawRect(dev, x - 1, y - height, width + 2, height + 1, framecolor);
}

void GF_DrawHLine(SH1107_Handle_t *dev, int16_t x, int16_t y, uint8_t length, bool color)
{
    for (int i = 0; i < length; i++) {
        GF_DrawPixel(dev, x + i, y, color);
    }
}

void GF_DrawVLine(SH1107_Handle_t *dev, int16_t x, int16_t y, uint8_t length, bool color)
{
    for (int i = 0; i < length; i++) {
        GF_DrawPixel(dev, x, y + i, color);
    }
}

void GF_DrawBitmap16x16(SH1107_Handle_t *dev, int16_t x, int16_t y, const uint16_t bitmap[], bool color, bool bgcolor)
{
    for (int i = 0; i < 16; i++)
    {
        for (int j = 0; j < 16; j++)
        {
            bool currcolor = (((bitmap[i] >> j) & 1) == 0) ? bgcolor : color;
            GF_DrawPixel(dev, x + (15 - j), y + i, currcolor);
        }
    }
}

void GF_LogNewLine(const char *text)
{
    for (int i = MAXLOGLINES - 1; i > 0; i--)
    {
        memcpy(logbuf[i], logbuf[i - 1], MAXLOGLENGTH);
    }
    strncpy(logbuf[0], text, MAXLOGLENGTH - 1);
    logbuf[0][MAXLOGLENGTH - 1] = '\0'; // Hard string termination guard
}

void GF_DrawLog(SH1107_Handle_t *dev)
{
    for (int i = 0; i < MAXLOGLINES; i++)
    {
        // 1-bit adjustments match clear/drawn contrasts instead of explicit green/black colors
        GF_DrawText(dev, 1, 68 - (10 * i), logbuf[i], OLED_COLOR_WHITE, OLED_COLOR_BLACK, 1);
    }
}

void GF_LogAndDraw(SH1107_Handle_t *dev, const char *text)
{
    GF_DrawFillRect(dev, 0, 0, dev->width, 80, OLED_COLOR_BLACK);
    GF_LogNewLine(text);
    GF_DrawLog(dev);
    SH1107_Update(dev); // Updates the actual physical I2C display panel
}

void GF_DrawHBargraph(SH1107_Handle_t *dev, int16_t x, int16_t y, int16_t width, int16_t height, int16_t maxvalue, int16_t value, bool bgcolor, bool framecolor, bool barcolor)
{
    if (maxvalue == 0) maxvalue = 1;
    int16_t calculated_val = (int16_t)(((float)width / (float)maxvalue) * (float)value);
    
    GF_DrawFillRect(dev, x, y, width, height, bgcolor);
    GF_DrawFillRect(dev, x, y, calculated_val, height, barcolor);
    GF_DrawRect(dev, x, y, width, height, framecolor);
}

// Greyscale optimizations are removed—SH1107 hardware is distinctly monochrome digital (On/Off)

// --- Assets Copy ---
const uint16_t locked_bitmap[16] = {
    0b0000001111000000, 0b0000011001100000, 0b0000110000110000, 0b0001100000011000,
    0b0001100000011000, 0b0001100000011000, 0b0011111111111100, 0b0011111001111100,
    0b0011110000111100, 0b0011110000111100, 0b0011111001111100, 0b0011111001111100,
    0b0011111001111100, 0b0011111111111100, 0b0011111111111100, 0b0000000000000000
};
const uint16_t unlocked_bitmap[16] = {
    0b0000001111000000, 0b0000011001100000, 0b0000110000110000, 0b0000000000011000,
    0b0000000000011000, 0b0000000000011000, 0b0011111111111100, 0b0011111001111100,
    0b0011110000111100, 0b0011110000111100, 0b0011111001111100, 0b0011111001111100,
    0b0011111001111100, 0b0011111111111100, 0b0011111111111100, 0b0000000000000000
};
const uint16_t trigger_bitmap[16] = {
    0b0000000100000000, 0b0000100110000000, 0b0000110011000000, 0b0010011001100000,
    0b0011001100000000, 0b0001100000110000, 0b0000110011111100, 0b0000000011111110,
    0b0000000011111110, 0b0000110011111100, 0b0001100000110000, 0b0011001100000000,
    0b0010011001100000, 0b0000110011000000, 0b0000100110000000, 0b0000000100000000
};
const uint16_t blank_bitmap[16] = {0};


#define HIST_INPUT_BINS     4096
#define SCREEN_WIDTH        128
#define GRAPH_MAX_HEIGHT    56   // Leaves 8 pixels at the top of a 64px screen
#define BINS_PER_PIXEL      (HIST_INPUT_BINS / SCREEN_WIDTH) // Exactly 32

/**
 * @brief Scales a 4096-bin histogram down to a 128x56 viewable graph array
 * * @param hist_in     Pointer to your uint32_t[4096] raw data buffer
 * @param heights_out Pointer to a uint8_t[128] buffer to receive calculated heights (0 to 56)
 * @param log_mode    true for logarithmic scaling, false for linear scaling
 */
void GF_ScaleHistogram(const uint32_t *hist_in, uint8_t *heights_out, bool log_mode)
{
    if (hist_in == NULL || heights_out == NULL) return;

    uint32_t compressed_bins[SCREEN_WIDTH] = {0};
    uint32_t max_peak = 0;

    // Stage 1: X-Axis Compression (Peak-Hold windowing)
    for (int x = 0; x < SCREEN_WIDTH; x++)
    {
        uint32_t local_max = 0;
        int start_idx = x * BINS_PER_PIXEL;

        for (int b = 0; b < BINS_PER_PIXEL; b++)
        {
            if (hist_in[start_idx + b] > local_max) {
                local_max = hist_in[start_idx + b];
            }
        }
        
        compressed_bins[x] = local_max;

        // Keep track of the absolute highest point in this frame for auto-scaling
        if (local_max > max_peak) {
            max_peak = local_max;
        }
    }

    // Guard Case: Entire histogram is dead empty, zero out output and exit
    if (max_peak == 0) {
        for (int x = 0; x < SCREEN_WIDTH; x++) heights_out[x] = 0;
        return;
    }

    // Precalculate denominators outside the loop to save processor cycles
    float log_max_denominator = log_mode ? logf((float)max_peak + 1.0f) : 1.0f;
    float lin_max_denominator = (float)max_peak;

    // Stage 2: Vertical Y-Axis Scaling
    for (int x = 0; x < SCREEN_WIDTH; x++)
    {
        float val = (float)compressed_bins[x];
        float scaled_ratio = 0.0f;

        if (log_mode) {
            // log(x + 1) safely handles bins where count is 0 without returning -infinity
            scaled_ratio = logf(val + 1.0f) / log_max_denominator;
        } else {
            scaled_ratio = val / lin_max_denominator;
        }

        // Apply scale factor to fit our 56px drawing window bounds
        heights_out[x] = (uint8_t)roundf(scaled_ratio * (float)GRAPH_MAX_HEIGHT);
    }
}


/**
 * @brief Draws a lean, frame-bounded chart of the last 128 CPS values.
 * No text overlays. Height and position are fully configurable.
 * * @param dev         Pointer to the SH1107 display handle
 * @param x           Top-left X coordinate of the chart frame
 * @param y           Top-left Y coordinate of the chart frame (Push down to leave room for header)
 * @param width       Total width of the chart component (Use 130 for 1:1 pixel mapping)
 * @param height      Total height of the chart component (Keep this low to preserve header space)
 * @param data        Pointer to the full array (e.g., last200cps)
 * @param data_size   Total size of the full array (e.g., 200)
 */
void GF_DrawCPSChart(SH1107_Handle_t *dev, int16_t x, int16_t y, int16_t width, int16_t height, const uint16_t *data, uint16_t data_size)
{
    if (width <= 2 || height <= 2 || data_size == 0) return;

    // 1. Isolate the last 128 elements
    uint16_t view_count = (data_size < 128) ? data_size : 128;
    uint16_t start_idx = data_size - view_count;

    // 2. Determine dynamic scaling boundaries for this window
    uint16_t cps_min = 0xFFFF;
    uint16_t cps_max = 0;
    
    for (uint16_t i = start_idx; i < data_size; i++)
    {
        if (data[i] > cps_max) cps_max = data[i];
        if (data[i] < cps_min) cps_min = data[i];
    }

    uint32_t range = cps_max - cps_min;
    if (range == 0) range = 1; // Prevent division by zero

    // 3. Draw the outer bounding box frame
    GF_DrawRect(dev, x, y, width, height, true);

    // Establish inside canvas boundaries
    int16_t canvas_x = x + 1;
    int16_t canvas_y = y + 1;
    int16_t canvas_w = width - 2;
    int16_t canvas_h = height - 2;

    // 4. Draw the histogram bars
    for (int16_t c = 0; c < canvas_w; c++)
    {
        uint16_t relative_idx = (c * (view_count - 1)) / (canvas_w - 1);
        uint16_t absolute_idx = start_idx + relative_idx;

        uint16_t value = data[absolute_idx];
        uint32_t bar_height = ((uint32_t)(value - cps_min) * canvas_h) / range;

        if (bar_height > 0)
        {
            // Invert the layout so bars grow upward from the bottom floor
            int16_t start_y = canvas_y + canvas_h - (int16_t)bar_height;
            GF_DrawVLine(dev, canvas_x + c, start_y, (uint8_t)bar_height, true);
        }
    }
}

// --- 8x8 BLE Icon Asset ---
// Perfectly mimics the runic "B" geometry of the Bluetooth logo
const uint8_t ble_icon_bitmap[8] = {
    0b00010000, // ...#....
    0b00011000, // ...##...
    0b01010100, // .#.#.#..
    0b00110000, // ..##....
    0b00110000, // ..##....
    0b01010100, // .#.#.#..
    0b00011000, // ...##...
    0b00010000  // ...#....
};

// --- 8x8 Bitmap Rendering Function ---
void GF_DrawBitmap8x8(SH1107_Handle_t *dev, int16_t x, int16_t y, const uint8_t bitmap[], bool color, bool bgcolor)
{
    for (int i = 0; i < 8; i++)
    {
        for (int j = 0; j < 8; j++)
        {
            // Bit-shift logic matched to your 16x16 function
            bool currcolor = (((bitmap[i] >> j) & 1) == 0) ? bgcolor : color;
            GF_DrawPixel(dev, x + (7 - j), y + i, currcolor);
        }
    }
}

// Safely toggles (XORs) a pixel's state in the display buffer
void GF_DrawPixelInvert(SH1107_Handle_t *dev, int16_t x, int16_t y)
{
    if (!dev || !dev->buffer || x < 0 || x >= dev->width || y < 0 || y >= dev->height) {
        return; // Safe boundary clipping
    }
    
    uint8_t phys_x, phys_y;

    // Inherit the exact physical hardware mapping from your core library
    if (dev->rotation == SH1107_ROT_90)
    {
        phys_x = (uint8_t)y;
        phys_y = (uint8_t)((dev->width - 1) - x);
    }
    else
    {
        phys_x = (uint8_t)x;
        phys_y = (uint8_t)y;
    }

    // Map to your driver's exact 128-byte stride addressing
    uint16_t index = phys_x + (phys_y / 8) * 128;

    if (index >= dev->bufferSize) {
        return;
    }

    // XOR operation flips the pixel (Black becomes White, White becomes Black)
    dev->buffer[index] ^= (1 << (phys_y % 8));
}

void GF_DrawCharInvert(SH1107_Handle_t *dev, int16_t x, int16_t y, uint8_t c, uint8_t size)
{
    if ((x + (5 * size) >= dev->width) || (y + (8 * size) >= dev->height))
        return;
        
    if ((c < ' ') || ((int)c > 128))
        c = '?';

    for (int i = 0; i < 5; i++)
    {
        uint8_t line = FontBasic[(c - LCD_ASCII_OFFSET) * 5 + i];
        for (int j = 0; j < 7; j++, line >>= 1)
        {
            if (line & 0x01) // Only invert where the font pixel is solid
            {
                if (size == 1)
                {
                    GF_DrawPixelInvert(dev, x + i, y + j);
                }
                else
                {
                    // Scale the inverted block for larger text sizes
                    for (int16_t dx = 0; dx < size; dx++) {
                        for (int16_t dy = 0; dy < size; dy++) {
                            GF_DrawPixelInvert(dev, x + (i * size) + dx, y + (j * size) + dy);
                        }
                    }
                }
            }
        }
    }
}

void GF_DrawTextInvert(SH1107_Handle_t *dev, int16_t x, int16_t y, const char *text, uint8_t size)
{
    int16_t cursor_x = x;
    int16_t cursor_y = y;
    uint16_t textsize = strlen(text);

    for (uint16_t i = 0; i < textsize; i++)
    {
        // Wrap logic matching your original DrawText function
        if ((cursor_x + (size * 5)) > dev->width)
        {
            cursor_x = 0;
            cursor_y = cursor_y + (size * 7) + 3;
            if (cursor_y >= dev->height)
                cursor_y = dev->height - 1;
                
            if (text[i] == LCD_ASCII_OFFSET) {
                continue;
            }
        }
        
        GF_DrawCharInvert(dev, cursor_x, cursor_y, text[i], size);
        
        cursor_x = cursor_x + (size * 6);
        if (cursor_x >= dev->width) {
            cursor_x = dev->width - 1;
        }
    }
}