// Emacs style mode select   -*- C++ -*- 
// DOOM source code, Copyright (C) 1993-1996 by id Software, Inc.
// Modified for high resolution, true color rendering on macOS.
#ifndef __V_VIDEO__
#define __V_VIDEO__

#include "doomtype.h"
#include "doomdef.h"
#include "r_data.h"

#define CENTERY			(SCREENHEIGHT/2)

// 0 is the visible screen, 1 the back screen, 2 and 3 serve the wipes,
// 4 holds the status bar background.
extern	pixel_t*	screens[5];
extern	pixel_t		pal32[256];
extern	int		scrw, scrh;	// real size in pixels
extern	int		v_x0, v_w;	// 4:3 area used by 2D drawing
extern  int		dirtybox[4];
extern	byte		gammatable[5][256];
extern	int		usegamma;

int  V_X (int x);			// 320x200 position to real pixels
int  V_Y (int y);
void V_SetResolution (int w, int h);
void V_InitPalette (void);
void V_Init (void);
void V_CopyRect (int srcx, int srcy, int srcscrn, int width, int height,
		 int destx, int desty, int destscrn);
void V_DrawPatch (int x, int y, int scrn, patch_t* patch);
void V_DrawPatchFlipped (int x, int y, int scrn, patch_t* patch);
void V_DrawPatchDirect (int x, int y, int scrn, patch_t* patch);
void V_DrawPatchPixel (int px, int py, int scrn, patch_t* patch);
void V_DrawPatchCol (int x, patch_t* patch, int col);
void V_FillFlat (int scrn, byte* flat, int x1, int y1, int x2, int y2);
void V_ClearSides (int scrn);
void V_MarkRect (int x, int y, int width, int height);

#endif
