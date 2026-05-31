#include <Hall/Video.h>
#include <map>
#include <cstdlib>
#include <unordered_map>
#include <cstdint>
#include <iostream>
#include <functional>
#include <cassert>
extern "C" 
{
	#include "raylib.h"
}

uint32_t* framebuffer;

Hall::Color* 		IMAGE_START;
short 				IMAGE_X;
short 				IMAGE_Y;
unsigned short 		IMAGE_WIDTH;
short 				IMAGE_SCALE_X;
short 				IMAGE_SCALE_Y;
bool 				IMAGE_FLIP_X;
bool 				IMAGE_FLIP_Y;
Hall::CTType 		COLOR_TABLE_TYPE;
Hall::Color*	 	COLOR_TABLE_OFFSET;
short 				EXCERPT_WIDTH;
short 				EXCERPT_HEIGHT;
short 				SCREEN_X;
short 				SCREEN_Y;
Hall::Color 		DRAW_COLOR;
Hall::Shape 		DRAW_SHAPE;
Hall::ColorSource 	DRAW_COLOR_SOURCE;
bool 				COMMAND_DRAW;
bool 				IS_BUSY;
bool 				VSYNC;
bool 				HSYNC;
bool 				COMMAND_SWAP_BUFFERS;
bool 				VSYNC_BUFFER_SWAP;

unsigned short IMAGE_HEIGHT; //This only matters for making the textureID less likely to fail
::Texture2D screen;
::Camera2D camera;

struct CpyConfig {
	/* Destination configuration */

	int startX; 
	int startY;
	bool flipX;
	bool flipY;
	int scaleX;
	int scaleY;

	/* Source configuration */

	int imgOffX; 
	int imgOffY; 
	int imgRectW; 
	int imgRectH; 
	int imgWidth; 
	int imgHeight;
};

static void CpyToFramebuffer(CpyConfig *cfg, std::function<Hall::Color(int)> cb);

void Hall::SetImage(const Color* image, unsigned short imageWidth, unsigned short imageHeight)
{
	IMAGE_START = (Color*)image;
	IMAGE_WIDTH = imageWidth;
	IMAGE_HEIGHT = imageHeight;
}

void Hall::SetImage(const IndexContainer* image, unsigned short imageWidth, unsigned short imageHeight)
{
	IMAGE_START = (Color*)image;
	IMAGE_WIDTH = imageWidth;
	IMAGE_HEIGHT = imageHeight;
}

void Hall::SetExcerpt(short x, short y)
{
	IMAGE_X = x;
	IMAGE_Y = y;
}

void Hall::SetExcerpt(short x, short y, short width, short height)
{
	IMAGE_X = x;
	IMAGE_Y = y;
	EXCERPT_WIDTH = width;
	EXCERPT_HEIGHT = height;
}

void Hall::SetScale(short x, short y)
{
	IMAGE_SCALE_X = x;
	IMAGE_SCALE_Y = y;
}

void Hall::SetFlip(bool x, bool y)
{
	IMAGE_FLIP_X = x;
	IMAGE_FLIP_Y = y;
}

void Hall::SetColorTable(CTType type)
{
	COLOR_TABLE_TYPE = type;
}

void Hall::SetColorTable(CTType type, const Color* colorTable)
{
	COLOR_TABLE_TYPE = type;
	COLOR_TABLE_OFFSET = (Color*)colorTable;
}

void Hall::SetScreenPosition(short x, short y)
{
	SCREEN_X = x;
	SCREEN_Y = y;
}

void Hall::SetColorSource(ColorSource ColorSource)
{
	DRAW_COLOR_SOURCE = ColorSource;
}

void Hall::SetColor(Color color)
{
	DRAW_COLOR = color;
}

void Hall::SetShape(Shape shape)
{
	DRAW_SHAPE = shape;
}

void Hall::SetRectangle(signed x, signed y, signed width, signed height)
{
	SCREEN_X = x;
	SCREEN_Y = y;
	EXCERPT_WIDTH = width;
	EXCERPT_HEIGHT = height;
}

void Hall::Draw()
{
	CpyConfig cfg = {
		.startX = SCREEN_X,
		.startY = SCREEN_Y,
		.flipX = IMAGE_FLIP_X,
		.flipY = IMAGE_FLIP_Y,
		.scaleX = IMAGE_SCALE_X,
		.scaleY = IMAGE_SCALE_Y,
		.imgOffX = IMAGE_X,
		.imgOffY = IMAGE_Y,
		.imgRectW = EXCERPT_WIDTH,
		.imgRectH = EXCERPT_HEIGHT,
		.imgWidth = IMAGE_WIDTH,
		.imgHeight = IMAGE_HEIGHT,
	};

	if (DRAW_COLOR_SOURCE == COLOR) {
		cfg.imgWidth = SCREEN_WIDTH;
		cfg.imgHeight = SCREEN_HEIGHT;
		Color draw_color;
		switch (COLOR_TABLE_TYPE) {
		case NONE:   draw_color = DRAW_COLOR; break;
		case BIT_1:  draw_color = COLOR_TABLE_OFFSET[DRAW_COLOR & 0x0001]; break;
		case BIT_2:  draw_color = COLOR_TABLE_OFFSET[DRAW_COLOR & 0x0003]; break;
		case BIT_4:  draw_color = COLOR_TABLE_OFFSET[DRAW_COLOR & 0x000F]; break;
		case BIT_8:  draw_color = COLOR_TABLE_OFFSET[DRAW_COLOR & 0x00FF]; break;
		case BIT_16: draw_color = COLOR_TABLE_OFFSET[DRAW_COLOR & 0xFFFF]; break;
		default: assert(false);
		}
		CpyToFramebuffer(&cfg, [=](int idx) { return draw_color; });
		return;
	}

	assert(DRAW_COLOR_SOURCE == MEMORY);
	uint8_t* p = (uint8_t*)IMAGE_START;
	switch (COLOR_TABLE_TYPE) {
	case NONE:
		CpyToFramebuffer(&cfg, [](int idx) { return IMAGE_START[idx]; });
		break;
	case BIT_1:
		CpyToFramebuffer(&cfg, [](int idx) {
			int table_index = idx / 16;
			int local_index = idx % 16;
			return COLOR_TABLE_OFFSET[(IMAGE_START[table_index] >> local_index) & 0x0001];
			});
		break;
	case BIT_2:
		CpyToFramebuffer(&cfg, [](int idx) {
			int table_index = idx / 8;
			int local_index = idx % 8;
			return COLOR_TABLE_OFFSET[(IMAGE_START[table_index] >> (local_index * 2)) & 0x0003];
			});
		break;
	case BIT_4:
		CpyToFramebuffer(&cfg, [](int idx) {
			int table_index = idx / 4;
			int local_index = idx % 4;
			return COLOR_TABLE_OFFSET[(IMAGE_START[table_index] >> (local_index * 4)) & 0x000F];
		});
		break;
	case BIT_8:
		CpyToFramebuffer(&cfg, [=](int idx) { return COLOR_TABLE_OFFSET[p[idx]]; });
		break;
	case BIT_16:
		CpyToFramebuffer(&cfg, [](int idx) { return COLOR_TABLE_OFFSET[IMAGE_START[idx] & 0xFFFF]; });
		break;
	default: assert(false);
	}
}

static void CpyToFramebuffer(CpyConfig* cfg, std::function<Hall::Color(int)> cb) {
	assert(cfg->imgOffX >= 0);
	assert(cfg->imgOffY >= 0);
	assert(cfg->imgWidth > 0);
	assert(cfg->imgHeight > 0);
	assert(cfg->imgRectW > 0);
	assert(cfg->imgRectH > 0);

	assert(cfg->imgOffX + cfg->imgRectW <= cfg->imgWidth);
	assert(cfg->imgOffY + cfg->imgRectH <= cfg->imgHeight);

	int dstW = cfg->scaleX >= 0 ? (cfg->imgRectW * cfg->scaleX) : (cfg->imgRectW / (-cfg->scaleX));
	int dstH = cfg->scaleY >= 0 ? (cfg->imgRectH * cfg->scaleY) : (cfg->imgRectH / (-cfg->scaleY));
	for (int local_dst_x = 0; local_dst_x < dstW; local_dst_x++)
	{
		for (int local_dst_y = 0; local_dst_y < dstH; local_dst_y++)
		{
			int src_x = cfg->imgOffX + (cfg->scaleX > 0 ? (local_dst_x / cfg->scaleX) : (local_dst_x * (-cfg->scaleX)));
			int src_y = cfg->imgOffY + (cfg->scaleY > 0 ? (local_dst_y / cfg->scaleY) : (local_dst_y * (-cfg->scaleY)));
			src_x = std::min(src_x, cfg->imgWidth - 1);
			src_y = std::min(src_y, cfg->imgHeight - 1);

			uint16_t c = cb(src_y * cfg->imgWidth + src_x);
			unsigned char red = ((c >> 11) & 0b11111) << 3;
			unsigned char green = ((c >> 6) & 0b11111) << 3;
			unsigned char blue = ((c >> 1) & 0b11111) << 3;
			unsigned char alpha = (c & 0b1) * 255;
			uint32_t fin = red | (green << 8) | (blue << 16) | (alpha << 24);

			int dst_x = cfg->startX + (cfg->flipX ? ((cfg->imgRectW - 1) - local_dst_x) : local_dst_x);
			int dst_y = cfg->startY + (cfg->flipY ? ((cfg->imgRectH - 1) - local_dst_y) : local_dst_y);
			dst_x = std::max(0, std::min(dst_x, Hall::SCREEN_WIDTH-1));
			dst_y = std::max(0, std::min(dst_y, Hall::SCREEN_HEIGHT-1));
			assert(dst_x < Hall::SCREEN_WIDTH);
			assert(dst_y < Hall::SCREEN_HEIGHT);
			framebuffer[dst_y * Hall::SCREEN_WIDTH + dst_x] = fin;
		}
	}
}

#ifdef DESKTOP
void Hall::RaylibSetTargetFramerate(int targetfps)
{
	::SetTargetFPS(targetfps);
}
#endif


void Hall::Draw(const unsigned short* data, unsigned short xOffset, unsigned short yOffset, unsigned short screenX, unsigned short screenY, unsigned short width, unsigned short height, unsigned short dataWidth)
{
	SetColorSource(Hall::MEMORY);
	SetScale(1, 1);
	SetFlip(false, false);
	IMAGE_START = (Color*)data;
	IMAGE_X = xOffset;
	IMAGE_Y = yOffset;
	IMAGE_SCALE_X = 1;
	IMAGE_SCALE_Y = 1;
	IMAGE_WIDTH = dataWidth;
	IMAGE_HEIGHT = 480;
	EXCERPT_WIDTH = width;
	EXCERPT_HEIGHT = height;
	SCREEN_X = screenX;
	SCREEN_Y = screenY;
	Draw();
}


void Hall::Clear(unsigned short color)
{
	SetRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
	SetColor(color);
	SetColorSource(Hall::COLOR);
	SetColorTable(Hall::NONE);
	SetScale(1, 1);
	SetShape(Hall::RECTANGLE);
	Draw();
}

void Hall::SetData(const unsigned short* data)
{
	IMAGE_START = (Color*)data;
}

void Hall::SetXOffset(unsigned short xOffset)
{
	IMAGE_X = xOffset;
}

void Hall::SetYOffset(unsigned short yOffset)
{
	IMAGE_Y = yOffset;
}

void Hall::SetImageWidth(unsigned short imageWidth)
{
	IMAGE_WIDTH = imageWidth;
}

void Hall::SetWidth(unsigned short width)
{
	EXCERPT_WIDTH = width;
}

void Hall::SetHeight(unsigned short height)
{
	EXCERPT_HEIGHT = height;
}


void Hall::SetScreenX(unsigned short x)
{
	SCREEN_X = x;
}


void Hall::SetScreenY(unsigned short y)
{
	SCREEN_Y = y;
}

void Hall::SetClearColor(unsigned short color)
{
	DRAW_COLOR = color;
}

void Hall::SetCommandDraw()
{
	COMMAND_DRAW = true;
}

void Hall::SetCommandClear()
{
	Draw();
}

void _UpdateAudio(float frameTime);

void Hall::SetCommandSwapBuffers()
{
	::UpdateTexture(screen, framebuffer);
	::BeginDrawing();
	::DrawTexturePro(screen, { 0, 0, (float)screen.width, (float)screen.height}, { 0, 0, (float)::GetScreenWidth(), (float)::GetScreenHeight()}, {0, 0}, 0, ::Color{255, 255, 255, 255});
	::EndDrawing();

	_UpdateAudio(GetFrameTime());
}

bool Hall::GetIsGPUBusy()
{
	return false;
}

bool Hall::GetVSync()
{
	//This is a bit stupid, but the swap buffer command is already ensuring that the game loop
	//waits for vsync. Just returning true here will of course not work, of VSync is needed for
	//something else than assuring timing
	static bool temp = false;
	temp = !temp;
	return temp;
}

bool Hall::GetHSync()
{
	//We can't do that here :(
	return true;
}
