// Native macOS sound effects and music for DOOM (Core Audio).
// Music uses the General MIDI synthesizer built into macOS.
#include <AudioToolbox/AudioToolbox.h>
#include <os/lock.h>
#include <stdio.h>
#include <string.h>
#include "mac_host.h"

#define VOICES	32
#define RATE	44100.0

typedef struct
{
    const unsigned char* data;
    int		length;
    double	pos, step;
    float	left, right;
    int		handle;
} voice_t;

static voice_t		voices[VOICES];
static int		nexthandle = 1;
static os_unfair_lock	lock = OS_UNFAIR_LOCK_INIT;

static AUGraph		graph;
static AUNode		synthnode;
static AudioUnit	synth, mixer;
static MusicSequence	sequence;
static MusicPlayer	player;
static MusicTimeStamp	songlength;
static int		songloops;
static float		songvolume = 1;

static OSStatus
render (void* ref, AudioUnitRenderActionFlags* flags, const AudioTimeStamp* ts,
	UInt32 bus, UInt32 frames, AudioBufferList* out)
{
    float* l = out->mBuffers[0].mData;
    float* r = out->mBuffers[1].mData;

    (void)ref; (void)flags; (void)ts; (void)bus;
    memset (l, 0, frames*sizeof(float));
    memset (r, 0, frames*sizeof(float));

    os_unfair_lock_lock (&lock);
    for (int i=0 ; i<VOICES ; i++)
    {
	voice_t* v = &voices[i];
	if (!v->data)
	    continue;
	for (UInt32 n=0 ; n<frames ; n++)
	{
	    int p = (int)v->pos;
	    if (p >= v->length)
	    {
		v->data = NULL;
		break;
	    }
	    float a = v->data[p] - 128.0f;
	    float b = p+1 < v->length ? v->data[p+1] - 128.0f : 0;
	    float s = (a + (b-a)*(float)(v->pos-p)) / 128.0f;
	    l[n] += s * v->left;
	    r[n] += s * v->right;
	    v->pos += v->step;
	}
    }
    os_unfair_lock_unlock (&lock);
    return noErr;
}

int Mac_AudioInit (void)
{
    AudioComponentDescription d = { 0 };
    AUNode	mixnode, outnode;
    UInt32	buses = 2;
    AURenderCallbackStruct cb = { render, NULL };
    AudioStreamBasicDescription f = { 0 };

    if (NewAUGraph (&graph))
	return 0;

    d.componentManufacturer = kAudioUnitManufacturer_Apple;
    d.componentType = kAudioUnitType_MusicDevice;
    d.componentSubType = kAudioUnitSubType_DLSSynth;
    if (AUGraphAddNode (graph, &d, &synthnode)) goto fail;
    d.componentType = kAudioUnitType_Mixer;
    d.componentSubType = kAudioUnitSubType_MultiChannelMixer;
    if (AUGraphAddNode (graph, &d, &mixnode)) goto fail;
    d.componentType = kAudioUnitType_Output;
    d.componentSubType = kAudioUnitSubType_DefaultOutput;
    if (AUGraphAddNode (graph, &d, &outnode)) goto fail;

    if (AUGraphOpen (graph)
	|| AUGraphNodeInfo (graph, synthnode, NULL, &synth)
	|| AUGraphNodeInfo (graph, mixnode, NULL, &mixer))
	goto fail;

    AudioUnitSetProperty (mixer, kAudioUnitProperty_ElementCount,
			  kAudioUnitScope_Input, 0, &buses, sizeof(buses));
    f.mSampleRate = RATE;
    f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = kAudioFormatFlagsNativeFloatPacked
	| kAudioFormatFlagIsNonInterleaved;
    f.mBytesPerPacket = f.mBytesPerFrame = 4;
    f.mFramesPerPacket = 1;
    f.mChannelsPerFrame = 2;
    f.mBitsPerChannel = 32;
    if (AudioUnitSetProperty (mixer, kAudioUnitProperty_StreamFormat,
			      kAudioUnitScope_Input, 1, &f, sizeof(f))
	|| AUGraphConnectNodeInput (graph, synthnode, 0, mixnode, 0)
	|| AUGraphSetNodeInputCallback (graph, mixnode, 1, &cb)
	|| AUGraphConnectNodeInput (graph, mixnode, 0, outnode, 0)
	|| AUGraphInitialize (graph)
	|| AUGraphStart (graph))
	goto fail;

    // The mixer starts with its output and extra inputs at volume 0.
    AudioUnitSetParameter (mixer, kMultiChannelMixerParam_Volume,
			   kAudioUnitScope_Output, 0, 1, 0);
    AudioUnitSetParameter (mixer, kMultiChannelMixerParam_Volume,
			   kAudioUnitScope_Input, 1, 1, 0);
    Mac_SongVolume (songvolume);
    return 1;

  fail:
    DisposeAUGraph (graph);
    graph = NULL;
    return 0;
}

void Mac_AudioShutdown (void)
{
    if (!graph)
	return;
    Mac_SongStop ();
    AUGraphStop (graph);
    DisposeAUGraph (graph);
    graph = NULL;
}

int
Mac_SfxStart (const unsigned char* data, int length, int rate,
	      float left, float right, float pitch)
{
    int		best = 0, handle;
    double	most = -1;

    os_unfair_lock_lock (&lock);
    for (int i=0 ; i<VOICES ; i++)
    {
	if (!voices[i].data)
	{
	    best = i;
	    break;
	}
	if (voices[i].pos / voices[i].length > most)
	{
	    most = voices[i].pos / voices[i].length;
	    best = i;
	}
    }
    handle = nexthandle++;
    if (nexthandle < 1)
	nexthandle = 1;
    voices[best] = (voice_t){ length > 0 ? data : NULL, length, 0,
			      rate/RATE*pitch, left, right, handle };
    os_unfair_lock_unlock (&lock);
    return handle;
}

static voice_t* find (int handle)
{
    for (int i=0 ; i<VOICES ; i++)
	if (voices[i].data && voices[i].handle == handle)
	    return &voices[i];
    return NULL;
}

void Mac_SfxUpdate (int handle, float left, float right)
{
    os_unfair_lock_lock (&lock);
    voice_t* v = find (handle);
    if (v)
    {
	v->left = left;
	v->right = right;
    }
    os_unfair_lock_unlock (&lock);
}

void Mac_SfxStop (int handle)
{
    os_unfair_lock_lock (&lock);
    voice_t* v = find (handle);
    if (v)
	v->data = NULL;
    os_unfair_lock_unlock (&lock);
}

int Mac_SfxPlaying (int handle)
{
    os_unfair_lock_lock (&lock);
    int playing = find (handle) != NULL;
    os_unfair_lock_unlock (&lock);
    return playing;
}

static void silence (void)
{
    if (!graph)
	return;
    for (UInt32 c=0 ; c<16 ; c++)
    {
	MusicDeviceMIDIEvent (synth, 0xB0|c, 120, 0, 0);	// all sound off
	MusicDeviceMIDIEvent (synth, 0xB0|c, 123, 0, 0);	// all notes off
	MusicDeviceMIDIEvent (synth, 0xB0|c, 121, 0, 0);	// reset controllers
    }
}

int Mac_SongLoad (const void* midi, int length)
{
    UInt32	tracks = 0;
    CFDataRef	data;
    OSStatus	err;

    Mac_SongStop ();
    if (!graph)
	return 0;
    data = CFDataCreate (NULL, midi, length);
    NewMusicSequence (&sequence);
    err = MusicSequenceFileLoadData (sequence, data, kMusicSequenceFile_MIDIType, 0);
    CFRelease (data);
    if (err)
    {
	fprintf (stderr, "Mac_SongLoad: cannot read song (%d)\n", (int)err);
	DisposeMusicSequence (sequence);
	sequence = NULL;
	return 0;
    }
    MusicSequenceSetAUGraph (sequence, graph);
    songlength = 0;
    MusicSequenceGetTrackCount (sequence, &tracks);
    for (UInt32 i=0 ; i<tracks ; i++)
    {
	MusicTrack	track;
	MusicTimeStamp	len = 0;
	UInt32		size = sizeof(len);

	MusicSequenceGetIndTrack (sequence, i, &track);
	MusicTrackSetDestNode (track, synthnode);
	MusicTrackGetProperty (track, kSequenceTrackProperty_TrackLength, &len, &size);
	if (len > songlength)
	    songlength = len;
    }
    NewMusicPlayer (&player);
    MusicPlayerSetSequence (player, sequence);
    MusicPlayerPreroll (player);
    return 1;
}

void Mac_SongPlay (int looping)
{
    songloops = looping;
    if (player)
    {
	MusicPlayerSetTime (player, 0);
	MusicPlayerStart (player);
    }
}

void Mac_SongPause (int paused)
{
    if (!player)
	return;
    if (paused)
    {
	MusicPlayerStop (player);
	silence ();
    }
    else
	MusicPlayerStart (player);
}

void Mac_SongStop (void)
{
    if (player)
    {
	MusicPlayerStop (player);
	DisposeMusicPlayer (player);
	player = NULL;
    }
    if (sequence)
    {
	DisposeMusicSequence (sequence);
	sequence = NULL;
	silence ();
    }
}

void Mac_SongVolume (float volume)
{
    songvolume = volume;
    if (mixer && graph)
	AudioUnitSetParameter (mixer, kMultiChannelMixerParam_Volume,
			       kAudioUnitScope_Input, 0, volume, 0);
}

void Mac_SongTick (void)
{
    MusicTimeStamp	now = 0;
    Boolean		running = 0;

    if (!player || songlength <= 0)
	return;
    MusicPlayerIsPlaying (player, &running);
    if (!running || MusicPlayerGetTime (player, &now) || now < songlength)
	return;
    if (songloops)
    {
	silence ();
	MusicPlayerSetTime (player, 0);
    }
    else
	MusicPlayerStop (player);
}
