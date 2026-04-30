#include <stdio.h>
#include <string.h>
#include "pd_globals.h"
#include "ui_common.h"

static LCDFont* font = NULL;
static LCDFont* font_title = NULL;
static LCDFont* font_subtitle = NULL;
static LCDFont* font_list = NULL;
static LCDFont* font_small = NULL;

void ui_init(void)
{
	const char* err = NULL;
	font = pd->graphics->loadFont("/System/Fonts/Asheville-Sans-14-Bold.pft", &err);
	if (!font) {
		pd->system->error("Couldn't load font: %s", err ? err : "unknown error");
	}

	err = NULL;
	font_title = pd->graphics->loadFont("/System/Fonts/Roobert-11-Bold.pft", &err);
	if (!font_title) {
		pd->system->logToConsole("Couldn't load title font: %s", err ? err : "unknown error");
		font_title = font;
	}

	err = NULL;
	font_subtitle = pd->graphics->loadFont("/System/Fonts/Roobert-11-Medium.pft", &err);
	if (!font_subtitle) {
		pd->system->logToConsole("Couldn't load subtitle font: %s", err ? err : "unknown error");
		font_subtitle = font;
	}

	err = NULL;
	font_list = pd->graphics->loadFont("/System/Fonts/Roobert-11-Medium.pft", &err);
	if (!font_list) {
		pd->system->logToConsole("Couldn't load list font: %s", err ? err : "unknown error");
		font_list = font;
	}

	err = NULL;
	font_small = pd->graphics->loadFont("/System/Fonts/Roobert-10-Bold.pft", &err);
	if (!font_small) {
		pd->system->logToConsole("Couldn't load small font: %s", err ? err : "unknown error");
		font_small = font_subtitle;
	}

	pd->graphics->setFont(font);
}

void ui_draw_header(const char* title)
{
	pd->graphics->clear(kColorWhite);
	pd->graphics->setFont(font);
	pd->graphics->drawText(title, strlen(title), kUTF8Encoding, 12, 8);
	pd->graphics->drawLine(0, 32, SCREEN_W, 32, 1, kColorBlack);
}

void ui_format_time(float seconds, char* buf, int buf_size)
{
	int s = (int)seconds;
	if (s < 0) s = 0;
	int min = s / 60;
	int sec = s % 60;
	snprintf(buf, (size_t)buf_size, "%d:%02d", min, sec);
}

LCDFont* ui_get_font(void)
{
	return font;
}

LCDFont* ui_get_title_font(void)
{
	return font_title;
}

LCDFont* ui_get_subtitle_font(void)
{
	return font_subtitle;
}

LCDFont* ui_get_list_font(void)
{
	return font_list;
}

LCDFont* ui_get_small_font(void)
{
	return font_small;
}
