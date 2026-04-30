#include "pd_globals.h"

PlaydateAPI* pd = NULL;

void pd_globals_init(PlaydateAPI* playdate)
{
	pd = playdate;
}
