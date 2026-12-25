// Emacs style mode select   -*- C++ -*- 
// DOOM source code, Copyright (C) 1993-1996 by id Software, Inc.
// Modified for high resolution, true color rendering on macOS.
#ifndef __R_DRAW__
#define __R_DRAW__

enum { COL_TEXTURE, COL_POST, COL_TRANSLATED, COL_FUZZ };

extern lighttable_t*	dc_colormap;
extern int		dc_x;
extern int		dc_yl;
extern int		dc_yh;
extern double		dc_iscale;	// texels per pixel
extern double		dc_texturemid;	// texel at the center row
extern int		dc_height;	// texture height, for COL_TEXTURE
extern byte*		dc_source;
extern byte*		dc_translation;
extern byte*		translationtables;

extern int		ds_y;
extern int		ds_x1;
extern int		ds_x2;
extern lighttable_t*	ds_colormap;
extern byte*		ds_source;

// These only queue work, R_FlushDraw does it on all processor cores.
void	R_DrawColumn (int kind);
void	R_DrawSpan (double x, double y, double xstep, double ystep);
void	R_FlushDraw (void);

void	R_VideoErase (int x1, int y1, int x2, int y2);
void	R_InitBuffer (int width, int height);
void	R_InitTranslationTables (void);
void	R_FillBackScreen (void);
void	R_DrawViewBorder (void);

#endif
