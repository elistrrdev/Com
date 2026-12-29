#pragma once

namespace icons {

struct Canvas {
    ID2D1RenderTarget* rt = nullptr;
    ID2D1Factory* d2d = nullptr;
};

void draw_minus(const Canvas& c, ID2D1Brush* b, float cx, float cy);
void draw_close(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r);
void draw_chevron_down(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r);
void draw_user(const Canvas& c, ID2D1Brush* b, float cx, float cy);
void draw_gear(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r);
void draw_cube(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r);
void draw_check(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r);
void draw_refresh(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r);
void draw_edit(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r);
void draw_play(const Canvas& c, ID2D1Brush* b, float cx, float cy, float r);
void draw_folder(const Canvas& c, ID2D1Brush* b, float x, float y, float w, float h);
void draw_ms_logo(const Canvas& c, float x, float y, float size);
void draw_copy(const Canvas& c, ID2D1Brush* b, float x, float y);

HICON create_from_png(int resource_id, uint32_t size);

}