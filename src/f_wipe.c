// Emacs style mode select   -*- C++ -*- 
// DOOM source code, Copyright (C) 1993-1996 by id Software, Inc.
// Modified for high resolution, true color rendering on macOS.
//
// Screen wipe: the old picture melts down in strips two 320x200 pixels wide.
#include <string.h>
#include "i_video.h"
#include "v_video.h"
#include "m_random.h"
#include "doomdef.h"
#include "f_wipe.h"
#include "mac_host.h"

static int	y[MAXSCRW];
static int	strips;

int wipe_StartScreen (int x, int yy, int width, int height)
{
    I_ReadScreen (screens[2]);
    return 0;
}

int wipe_EndScreen (int x, int yy, int width, int height)
{
    I_ReadScreen (screens[3]);
    memcpy (screens[0], screens[2], scrw*scrh*sizeof(pixel_t));
    return 0;
}

#define WIPEPARTS	16

static void wipe_Rows (int part)
{
    const int	cw = v_w/160 > 0 ? v_w/160 : 1;
    int		row, i, x1, n, ofs;

    for (row=scrh*part/WIPEPARTS ; row<scrh*(part+1)/WIPEPARTS ; row++)
	for (i=0 ; i<strips ; i++)
	{
	    x1 = i*cw;
	    n = x1+cw > scrw ? scrw-x1 : cw;
	    ofs = y[i] > 0 ? V_Y (y[i]) : 0;
	    memcpy (screens[0]+row*scrw+x1,
		    row < ofs ? screens[3]+row*scrw+x1
			      : screens[2]+(row-ofs)*scrw+x1,
		    n*sizeof(pixel_t));
	}
}

int
wipe_ScreenWipe
( int	wipeno,
  int	x,
  int	yy,
  int	width,
  int	height,
  int	ticks )
{
    static boolean	go;
    const int		cw = v_w/160 > 0 ? v_w/160 : 1;
    boolean		done = true;
    int			i, r;

    if (!go)
    {
	go = true;
	strips = (scrw+cw-1)/cw;
	y[0] = -(M_Random()%16);
	for (i=1 ; i<strips ; i++)
	{
	    r = (M_Random()%3) - 1;
	    y[i] = y[i-1] + r;
	    if (y[i] > 0) y[i] = 0;
	    else if (y[i] == -16) y[i] = -15;
	}
    }

    while (ticks--)
	for (i=0 ; i<strips ; i++)
	{
	    if (y[i] < 0)
		y[i]++;
	    else if (y[i] < SCREENHEIGHT)
		y[i] += y[i] < 16 ? y[i]+1 : 8;
	    if (y[i] < SCREENHEIGHT)
		done = false;
	    else
		y[i] = SCREENHEIGHT;
	}

    Mac_Parallel (WIPEPARTS, wipe_Rows);

    if (done)
	go = false;
    return done;
}
