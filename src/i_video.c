// DOOM video and input interface for macOS. Replaces the X11 driver.
// The Cocoa side lives in mac_video.m.
#include <stdlib.h>
#include <string.h>

#include "doomstat.h"
#include "i_system.h"
#include "i_video.h"
#include "v_video.h"
#include "m_argv.h"
#include "w_wad.h"
#include "z_zone.h"
#include "d_main.h"
#include "d_event.h"
#include "mac_host.h"
#include "hd.h"
#include "voz.h"

static float		tintmul[3] = { 1, 1, 1 };
static float		tintadd[3];
static boolean		initialized;

void I_InitGraphics (void)
{
    if (initialized)
	return;
    initialized = true;
    Mac_VideoInit (M_CheckParm ("-fullscreen"));
}

void I_ShutdownGraphics (void)
{
    if (!initialized)
	return;
    initialized = false;
    Mac_VideoShutdown ();
}

void I_StartFrame (void)	{ }
void I_UpdateNoBlit (void)	{ }

void I_StartTic (void)
{
    macevent_t	in;
    event_t	ev;

    if (!initialized)
	return;

    // Only hold the pointer while actually playing.
    Mac_CaptureMouse (gamestate == GS_LEVEL && !menuactive && !paused
		      && !demoplayback);

    while (Mac_NextEvent (&in))
    {
	memset (&ev, 0, sizeof(ev));
	switch (in.type)
	{
	  case MAC_KEYDOWN:
	  case MAC_KEYUP:
	    ev.type = in.type == MAC_KEYDOWN ? ev_keydown : ev_keyup;
	    ev.data1 = in.key;
	    if (in.type == MAC_KEYDOWN && !menuactive)
		Comp_Key (in.key);
	    D_PostEvent (&ev);
	    break;
	  case MAC_MOUSE:
	    ev.type = ev_mouse;
	    ev.data1 = in.buttons;
	    ev.data2 = in.dx * 4;
	    ev.data3 = 0;		// vertical movement would walk
	    D_PostEvent (&ev);
	    if (hd_on && gamestate == GS_LEVEL)
		HD_Look (in.dy);
	    break;
	  case MAC_QUIT:
	    I_Quit ();
	    break;
	}
    }
}

int I_HasHD (void) { return Mac_HasHD (); }

void I_FinishUpdate (void)
{
    Mac_Present (screens[0], scrw, scrh, tintmul, tintadd, gammatable[usegamma]);
}

void I_ReadScreen (pixel_t* scr)
{
    memcpy (scr, screens[0], scrw*scrh*sizeof(pixel_t));
}

// -res <height>, or render_height in the settings, or what the display has.
void I_SetResolution (void)
{
    extern int	render_height;
    int		p = M_CheckParm ("-res");
    int		w, h, want = render_height;

    Mac_ScreenSize (&w, &h);
    if (p && p < myargc-1)
	want = atoi (myargv[p+1]);
    if (hd_on)
	want = 800;		// menus and map only
    if (want >= 200)
    {
	if (want > MAXSCRH)
	    want = MAXSCRH;
	w = (int)((double)w*want/h);
	h = want;
    }
    if (w > MAXSCRW)
    {
	h = (int)((double)h*MAXSCRW/w);
	w = MAXSCRW;
    }
    // Between 4:3 and ultrawide.
    if (w < h*4/3)
	h = w*3/4;
    if (w > h*12/5)
	w = h*12/5;
    V_SetResolution (w & ~1, h & ~1);
}

// The palettes for damage, pickups and the radiation suit are all the first
// one blended with a color. Find that blend; it is applied when the picture
// goes to the display.
void I_SetPalette (byte* palette)
{
    byte*	base = W_CacheLumpName ("PLAYPAL", PU_CACHE);
    int		c, i;
    double	x, y, sx, sy, sxx, sxy, d;

    for (c=0 ; c<3 ; c++)
    {
	sx = sy = sxx = sxy = 0;
	for (i=0 ; i<256 ; i++)
	{
	    x = base[i*3+c]/255.0;
	    y = palette[i*3+c]/255.0;
	    sx += x; sy += y; sxx += x*x; sxy += x*y;
	}
	d = 256*sxx - sx*sx;
	tintmul[c] = d > 0 ? (256*sxy - sx*sy)/d : 1;
	tintadd[c] = (sy - tintmul[c]*sx)/256;
    }
}
