// DOOM sound interface for macOS. Replaces the OSS /dev/dsp driver and the
// external sound server. The Core Audio side lives in mac_audio.c.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "doomdef.h"
#include "doomstat.h"
#include "z_zone.h"
#include "w_wad.h"
#include "m_argv.h"
#include "i_system.h"
#include "i_sound.h"
#include "mac_host.h"

static struct { unsigned char* data; int length; int rate; } sfx[NUMSFX];
static boolean	soundok, musicok;

int I_GetSfxLumpNum (sfxinfo_t* info)
{
    char	name[16];
    int		lump;

    snprintf (name, sizeof(name), "ds%s", info->name);
    lump = W_CheckNumForName (name);
    // Not every game mode ships every sound.
    return lump >= 0 ? lump : W_GetNumForName ("dspistol");
}

static void loadsfx (int id)
{
    int		lump = I_GetSfxLumpNum (&S_sfx[id]);
    int		size = W_LumpLength (lump);
    byte*	raw;
    int		count;

    if (size < 8)
	return;
    // Header: format 3, sample rate, sample count; then 8-bit samples.
    raw = malloc (size);
    W_ReadLump (lump, raw);
    count = raw[4] | raw[5]<<8 | raw[6]<<16 | raw[7]<<24;
    if (raw[0] == 3 && raw[1] == 0)
    {
	if (count < 0 || count > size-8)
	    count = size-8;
	sfx[id].data = raw+8;
	sfx[id].length = count;
	sfx[id].rate = raw[2] | raw[3]<<8;
	// The format pads both ends with 16 junk bytes.
	if (count > 48)
	{
	    sfx[id].data += 16;
	    sfx[id].length -= 32;
	}
    }
    S_sfx[id].data = raw;
}

void I_InitSound (void)
{
    int		i;

    for (i=1 ; i<NUMSFX ; i++)
	if (!S_sfx[i].link)
	    loadsfx (i);
    for (i=1 ; i<NUMSFX ; i++)
	if (S_sfx[i].link)
	{
	    int from = S_sfx[i].link - S_sfx;
	    sfx[i] = sfx[from];
	    S_sfx[i].data = S_sfx[from].data;
	}

    if (M_CheckParm ("-nosound"))
	return;
    if (!Mac_AudioInit ())
    {
	fprintf (stderr, "I_InitSound: no audio device, playing silent\n");
	return;
    }
    soundok = !M_CheckParm ("-nosfx");
    musicok = !M_CheckParm ("-nomusic");
    fprintf (stderr, "I_InitSound: Core Audio ready\n");
}

void I_ShutdownSound (void)
{
    Mac_AudioShutdown ();
    soundok = musicok = false;
}

void I_SetChannels (void)	{ }
void I_SubmitSound (void)	{ }
void I_UpdateSound (void)	{ Mac_SongTick (); }

// vol 0..15, sep 0..255 (128 is the centre)
static void volumes (int vol, int sep, float* left, float* right)
{
    float	v = vol / 15.0f * 0.6f;
    float	s = (sep+1) / 256.0f;

    if (v < 0) v = 0;
    if (v > 0.6f) v = 0.6f;
    *left = v * (1 - s*s);
    *right = v * (1 - (1-s)*(1-s));
}

int
I_StartSound
( int		id,
  int		vol,
  int		sep,
  int		pitch,
  int		priority )
{
    float	left, right;

    (void)priority;
    if (!soundok || !sfx[id].data)
	return 0;
    volumes (vol, sep, &left, &right);
    return Mac_SfxStart (sfx[id].data, sfx[id].length, sfx[id].rate,
			 left, right, powf (2, (pitch-128)/64.0f));
}

void I_StopSound (int handle)		{ Mac_SfxStop (handle); }
int I_SoundIsPlaying (int handle)	{ return Mac_SfxPlaying (handle); }

void
I_UpdateSoundParams
( int		handle,
  int		vol,
  int		sep,
  int		pitch )
{
    float	left, right;

    (void)pitch;
    volumes (vol, sep, &left, &right);
    Mac_SfxUpdate (handle, left, right);
}


//
// MUSIC
// The WAD stores songs as MIDI, or as MUS, DOOM's own compact form.
//
static byte*	midi;
static int	midilen, midicap;

static void put (int b)
{
    if (midilen == midicap)
    {
	midicap = midicap ? midicap*2 : 65536;
	midi = realloc (midi, midicap);
	if (!midi)
	    I_Error ("No memory for music");
    }
    midi[midilen++] = b;
}

static void putdelta (unsigned t)
{
    int		shift = 28;

    while (shift && !(t >> shift))
	shift -= 7;
    for ( ; shift ; shift -= 7)
	put (((t >> shift) & 127) | 128);
    put (t & 127);
}

static boolean mus2midi (byte* mus, int len)
{
    static const byte	head[] = "MThd\0\0\0\6\0\0\0\1\0\106MTrk\0\0\0\0"
				 "\0\377\121\3\7\241\40";	// 140 ticks/s
    static const byte	control[] = { 0,0,1,7,10,11,91,93,64,67,120,123,126,127,121 };
    byte		volume[16];
    byte*		p;
    byte*		end;
    unsigned		delta = 0;
    int			i, size;

    if (len < 16)
	return false;
    p = mus + (mus[6] | mus[7]<<8);
    end = mus + len;
    memset (volume, 100, sizeof(volume));
    midilen = 0;
    for (i=0 ; i<(int)sizeof(head)-1 ; i++)
	put (head[i]);

    while (p < end)
    {
	int	ev = *p++;
	int	type = (ev >> 4) & 7;
	int	ch = ev & 15;
	int	a, b;

	ch = ch == 15 ? 9 : ch >= 9 ? ch+1 : ch;	// percussion
	if (type == 6)
	    break;
	if (type != 5 && p >= end)
	    break;
	switch (type)
	{
	  case 0:
	    a = *p++ & 127;
	    putdelta (delta); delta = 0;
	    put (0x80|ch); put (a); put (0);
	    break;
	  case 1:
	    a = *p++;
	    if ((a & 128) && p < end)
		volume[ch] = *p++ & 127;
	    putdelta (delta); delta = 0;
	    put (0x90|ch); put (a & 127); put (volume[ch]);
	    break;
	  case 2:
	    a = *p++ * 64;
	    putdelta (delta); delta = 0;
	    put (0xe0|ch); put (a & 127); put ((a >> 7) & 127);
	    break;
	  case 3:
	    a = *p++ & 127;
	    if (a >= 10 && a <= 14)
	    {
		putdelta (delta); delta = 0;
		put (0xb0|ch); put (control[a]); put (0);
	    }
	    break;
	  case 4:
	    a = *p++ & 127;
	    if (p >= end)
		break;
	    b = *p++ & 127;
	    if (a == 0)
	    {
		putdelta (delta); delta = 0;
		put (0xc0|ch); put (b);
	    }
	    else if (a < 10)
	    {
		putdelta (delta); delta = 0;
		put (0xb0|ch); put (control[a]); put (b);
	    }
	    break;
	}
	if (ev & 128)
	{
	    unsigned t = 0;
	    while (p < end)
	    {
		t = t<<7 | (*p & 127);
		if (!(*p++ & 128))
		    break;
	    }
	    delta += t;
	}
    }
    putdelta (delta); put (0xff); put (0x2f); put (0);
    size = midilen - 22;
    midi[18] = size>>24; midi[19] = size>>16; midi[20] = size>>8; midi[21] = size;
    return true;
}

int I_RegisterSong (void* data)
{
    // S_ChangeMusic passes only the data, so take the length from the zone.
    int		len = Z_BlockSize (data);

    if (!musicok || len < 4)
	return 0;
    if (!memcmp (data, "MThd", 4))
	return Mac_SongLoad (data, len);
    if (!memcmp (data, "MUS\x1a", 4) && mus2midi (data, len))
	return Mac_SongLoad (midi, midilen);
    fprintf (stderr, "I_RegisterSong: unknown music format\n");
    return 0;
}

void I_InitMusic (void)			{ }
void I_ShutdownMusic (void)		{ Mac_SongStop (); }
void I_PlaySong (int handle, int looping) { if (handle) Mac_SongPlay (looping); }
void I_PauseSong (int handle)		{ if (handle) Mac_SongPause (1); }
void I_ResumeSong (int handle)		{ if (handle) Mac_SongPause (0); }
void I_StopSong (int handle)		{ if (handle) Mac_SongStop (); }
void I_UnRegisterSong (int handle)	{ (void)handle; }

void I_SetMusicVolume (int volume)
{
    float	v = volume / 15.0f;

    Mac_SongVolume (v > 1 ? 1 : v);
}
