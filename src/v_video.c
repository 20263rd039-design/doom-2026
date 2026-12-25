// Emacs style mode select   -*- C++ -*- 
// DOOM source code, Copyright (C) 1993-1996 by id Software, Inc.
// Modified for high resolution, true color rendering on macOS.
//
// All 2D drawing keeps the original 320x200 coordinates. They are scaled to
// a centered 4:3 area of the real screen, which is SCRW x SCRH true color
// pixels and may be wider.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "i_system.h"
#include "r_local.h"
#include "doomdef.h"
#include "doomdata.h"
#include "m_bbox.h"
#include "m_swap.h"
#include "w_wad.h"
#include "z_zone.h"
#include "v_video.h"

pixel_t*	screens[5];
pixel_t		pal32[256];
int		scrw, scrh;
int		v_x0, v_w;		// centered 4:3 area
int		dirtybox[4];

// Now where did these came from?
byte gammatable[5][256] =
{
    {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,
     17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,
     33,34,35,36,37,38,39,40,41,42,43,44,45,46,47,48,
     49,50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,
     65,66,67,68,69,70,71,72,73,74,75,76,77,78,79,80,
     81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,
     97,98,99,100,101,102,103,104,105,106,107,108,109,110,111,112,
     113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,128,
     128,129,130,131,132,133,134,135,136,137,138,139,140,141,142,143,
     144,145,146,147,148,149,150,151,152,153,154,155,156,157,158,159,
     160,161,162,163,164,165,166,167,168,169,170,171,172,173,174,175,
     176,177,178,179,180,181,182,183,184,185,186,187,188,189,190,191,
     192,193,194,195,196,197,198,199,200,201,202,203,204,205,206,207,
     208,209,210,211,212,213,214,215,216,217,218,219,220,221,222,223,
     224,225,226,227,228,229,230,231,232,233,234,235,236,237,238,239,
     240,241,242,243,244,245,246,247,248,249,250,251,252,253,254,255},

    {2,4,5,7,8,10,11,12,14,15,16,18,19,20,21,23,24,25,26,27,29,30,31,
     32,33,34,36,37,38,39,40,41,42,44,45,46,47,48,49,50,51,52,54,55,
     56,57,58,59,60,61,62,63,64,65,66,67,69,70,71,72,73,74,75,76,77,
     78,79,80,81,82,83,84,85,86,87,88,89,90,91,92,93,94,95,96,97,98,
     99,100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,
     115,116,117,118,119,120,121,122,123,124,125,126,127,128,129,129,
     130,131,132,133,134,135,136,137,138,139,140,141,142,143,144,145,
     146,147,148,148,149,150,151,152,153,154,155,156,157,158,159,160,
     161,162,163,163,164,165,166,167,168,169,170,171,172,173,174,175,
     175,176,177,178,179,180,181,182,183,184,185,186,186,187,188,189,
     190,191,192,193,194,195,196,196,197,198,199,200,201,202,203,204,
     205,205,206,207,208,209,210,211,212,213,214,214,215,216,217,218,
     219,220,221,222,222,223,224,225,226,227,228,229,230,230,231,232,
     233,234,235,236,237,237,238,239,240,241,242,243,244,245,245,246,
     247,248,249,250,251,252,252,253,254,255},

    {4,7,9,11,13,15,17,19,21,22,24,26,27,29,30,32,33,35,36,38,39,40,42,
     43,45,46,47,48,50,51,52,54,55,56,57,59,60,61,62,63,65,66,67,68,69,
     70,72,73,74,75,76,77,78,79,80,82,83,84,85,86,87,88,89,90,91,92,93,
     94,95,96,97,98,100,101,102,103,104,105,106,107,108,109,110,111,112,
     113,114,114,115,116,117,118,119,120,121,122,123,124,125,126,127,128,
     129,130,131,132,133,133,134,135,136,137,138,139,140,141,142,143,144,
     144,145,146,147,148,149,150,151,152,153,153,154,155,156,157,158,159,
     160,160,161,162,163,164,165,166,166,167,168,169,170,171,172,172,173,
     174,175,176,177,178,178,179,180,181,182,183,183,184,185,186,187,188,
     188,189,190,191,192,193,193,194,195,196,197,197,198,199,200,201,201,
     202,203,204,205,206,206,207,208,209,210,210,211,212,213,213,214,215,
     216,217,217,218,219,220,221,221,222,223,224,224,225,226,227,228,228,
     229,230,231,231,232,233,234,235,235,236,237,238,238,239,240,241,241,
     242,243,244,244,245,246,247,247,248,249,250,251,251,252,253,254,254,
     255},

    {8,12,16,19,22,24,27,29,31,34,36,38,40,41,43,45,47,49,50,52,53,55,
     57,58,60,61,63,64,65,67,68,70,71,72,74,75,76,77,79,80,81,82,84,85,
     86,87,88,90,91,92,93,94,95,96,98,99,100,101,102,103,104,105,106,107,
     108,109,110,111,112,113,114,115,116,117,118,119,120,121,122,123,124,
     125,126,127,128,129,130,131,132,133,134,135,135,136,137,138,139,140,
     141,142,143,143,144,145,146,147,148,149,150,150,151,152,153,154,155,
     155,156,157,158,159,160,160,161,162,163,164,165,165,166,167,168,169,
     169,170,171,172,173,173,174,175,176,176,177,178,179,180,180,181,182,
     183,183,184,185,186,186,187,188,189,189,190,191,192,192,193,194,195,
     195,196,197,197,198,199,200,200,201,202,202,203,204,205,205,206,207,
     207,208,209,210,210,211,212,212,213,214,214,215,216,216,217,218,219,
     219,220,221,221,222,223,223,224,225,225,226,227,227,228,229,229,230,
     231,231,232,233,233,234,235,235,236,237,237,238,238,239,240,240,241,
     242,242,243,244,244,245,246,246,247,247,248,249,249,250,251,251,252,
     253,253,254,254,255},

    {16,23,28,32,36,39,42,45,48,50,53,55,57,60,62,64,66,68,69,71,73,75,76,
     78,80,81,83,84,86,87,89,90,92,93,94,96,97,98,100,101,102,103,105,106,
     107,108,109,110,112,113,114,115,116,117,118,119,120,121,122,123,124,
     125,126,128,128,129,130,131,132,133,134,135,136,137,138,139,140,141,
     142,143,143,144,145,146,147,148,149,150,150,151,152,153,154,155,155,
     156,157,158,159,159,160,161,162,163,163,164,165,166,166,167,168,169,
     169,170,171,172,172,173,174,175,175,176,177,177,178,179,180,180,181,
     182,182,183,184,184,185,186,187,187,188,189,189,190,191,191,192,193,
     193,194,195,195,196,196,197,198,198,199,200,200,201,202,202,203,203,
     204,205,205,206,207,207,208,208,209,210,210,211,211,212,213,213,214,
     214,215,216,216,217,217,218,219,219,220,220,221,221,222,223,223,224,
     224,225,225,226,227,227,228,228,229,229,230,230,231,232,232,233,233,
     234,234,235,235,236,236,237,237,238,239,239,240,240,241,241,242,242,
     243,243,244,244,245,245,246,246,247,247,248,248,249,249,250,250,251,
     251,252,252,253,254,254,255,255}
};



int	usegamma;

int V_X (int x) { return v_x0 + (int)floor (x*(double)v_w/SCREENWIDTH + 1e-6); }
int V_Y (int y) { return (int)floor (y*(double)scrh/SCREENHEIGHT + 1e-6); }

static int clampi (int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void V_MarkRect (int x, int y, int width, int height) { }

void V_SetResolution (int w, int h)
{
    scrw = clampi (w, 320, MAXSCRW);
    scrh = clampi (h, 200, MAXSCRH);
    v_w = scrh*4/3;
    if (v_w > scrw)
	v_w = scrw;
    v_x0 = (scrw-v_w)/2;
}

void V_InitPalette (void)
{
    byte*	p = W_CacheLumpName ("PLAYPAL", PU_CACHE);
    int		i;

    for (i=0 ; i<256 ; i++, p+=3)
	pal32[i] = 0xff000000u | p[0]<<16 | p[1]<<8 | p[2];
}

// Source and destination must be the same place on different screens.
void
V_CopyRect
( int		srcx,
  int		srcy,
  int		srcscrn,
  int		width,
  int		height,
  int		destx,
  int		desty,
  int		destscrn )
{
    int		x1 = clampi (V_X (srcx), 0, scrw);
    int		x2 = clampi (V_X (srcx+width), 0, scrw);
    int		y1 = clampi (V_Y (srcy), 0, scrh);
    int		y2 = clampi (V_Y (srcy+height), 0, scrh);

    if (srcx != destx || srcy != desty)
	I_Error ("V_CopyRect: moving copy");
    for ( ; y1<y2 ; y1++)
	memcpy (screens[destscrn]+y1*scrw+x1, screens[srcscrn]+y1*scrw+x1,
		(x2-x1)*sizeof(pixel_t));
}

static void V_FillBlack (int scrn, int x1, int x2)
{
    int		x, y;

    for (y=0 ; y<scrh ; y++)
	for (x=x1 ; x<x2 ; x++)
	    screens[scrn][y*scrw+x] = 0xff000000u;
}

// Black bars beside full screen 4:3 pictures.
void V_ClearSides (int scrn)
{
    V_FillBlack (scrn, 0, v_x0);
    V_FillBlack (scrn, v_x0+v_w, scrw);
}

static void
V_DrawPost
( pixel_t*	dst,
  int		x1,
  int		x2,
  double	oy,
  column_t*	column )
{
    const double	sy = (double)scrh/SCREENHEIGHT;
    int			i, x, y, y2;
    pixel_t		c;
    pixel_t*		row;

    while (column->topdelta != 0xff)
    {
	byte*	source = (byte *)column + 3;

	y = (int)floor ((oy+column->topdelta)*sy + 1e-6);
	for (i=0 ; i<column->length ; i++, y=y2)
	{
	    y2 = (int)floor ((oy+column->topdelta+i+1)*sy + 1e-6);
	    c = pal32[source[i]];
	    if (y < 0)
		y = 0;
	    for ( ; y<y2 && y<scrh ; y++)
	    {
		row = dst + y*scrw;
		for (x=x1 ; x<x2 ; x++)
		    row[x] = c;
	    }
	}
	column = (column_t *)((byte *)column + column->length + 4);
    }
}

// Position in 320x200 units, not necessarily whole ones.
static void
V_DrawPatchAt
( double	ox,
  double	oy,
  int		scrn,
  patch_t*	patch,
  boolean	flip )
{
    const double	sx = (double)v_w/SCREENWIDTH;
    int			w = SHORT(patch->width);
    int			col, x1, x2;

    oy -= SHORT(patch->topoffset);
    ox -= SHORT(patch->leftoffset);
    if (w >= SCREENWIDTH && SHORT(patch->height) >= SCREENHEIGHT)
	V_ClearSides (scrn);

    x1 = v_x0 + (int)floor (ox*sx + 1e-6);
    for (col=0 ; col<w ; col++, x1=x2)
    {
	x2 = v_x0 + (int)floor ((ox+col+1)*sx + 1e-6);
	V_DrawPost (screens[scrn], clampi (x1,0,scrw), clampi (x2,0,scrw), oy,
		    (column_t *)((byte *)patch
				 + LONG(patch->columnofs[flip ? w-1-col : col])));
    }
}

void V_DrawPatch (int x, int y, int scrn, patch_t* patch)
{
    V_DrawPatchAt (x, y, scrn, patch, false);
}

void V_DrawPatchFlipped (int x, int y, int scrn, patch_t* patch)
{
    V_DrawPatchAt (x, y, scrn, patch, true);
}

void V_DrawPatchDirect (int x, int y, int scrn, patch_t* patch)
{
    V_DrawPatchAt (x, y, scrn, patch, false);
}

// Origin in real pixels.
void V_DrawPatchPixel (int px, int py, int scrn, patch_t* patch)
{
    V_DrawPatchAt ((px-v_x0)*(double)SCREENWIDTH/v_w,
		   py*(double)SCREENHEIGHT/scrh, scrn, patch, false);
}

// One column of a patch at 320x200 position x.
void V_DrawPatchCol (int x, patch_t* patch, int col)
{
    V_DrawPost (screens[0], clampi (V_X (x),0,scrw), clampi (V_X (x+1),0,scrw), 0,
		(column_t *)((byte *)patch + LONG(patch->columnofs[col])));
}

// Tile a 64x64 flat over a rectangle given in real pixels.
void V_FillFlat (int scrn, byte* flat, int x1, int y1, int x2, int y2)
{
    static byte	u[MAXSCRW];
    int		x, y;
    byte*	src;
    pixel_t*	dst;

    for (x=x1 ; x<x2 ; x++)
	u[x] = (int)floor ((x-v_x0)*(double)SCREENWIDTH/v_w) & 63;
    for (y=y1 ; y<y2 ; y++)
    {
	src = flat + ((y*SCREENHEIGHT/scrh)&63)*64;
	dst = screens[scrn] + y*scrw;
	for (x=x1 ; x<x2 ; x++)
	    dst[x] = pal32[src[u[x]]];
    }
}

void V_Init (void)
{
    int		i;

    for (i=0 ; i<5 ; i++)
    {
	screens[i] = calloc (scrw*scrh, sizeof(pixel_t));
	if (!screens[i])
	    I_Error ("V_Init: out of memory");
    }
}
