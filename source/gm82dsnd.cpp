//---------------------------------------------------------------------------//
/*

    Game Maker 8.2 DirectSound
    ==========================
    v0.1.0
    3 Sep 2026
  
  
  A modern audio engine for Game Maker 8.2.
  
  Written by renex. Requires Core and Buffer.
  
  Includes contributions from:
  
  - DFelipehDEV

*/
//---------------------------------------------------------------------------//
#pragma region header


#include <cstdio>
#include <cstdint>
#include <cmath>
#include <windows.h>
#include <dsound.h>
#include <initguid.h>
#include <Mmdeviceapi.h>

#include "../include/stb_vorbis.c"
//bruh
#undef L
#undef R
#undef C

#define MINIMP3_IMPLEMENTATION
#include "../include/minimp3.h"

#define MINIMP3_NO_STDIO
#include "../include/minimp3_ex.h"

#define LIBXMP_STATIC
#include "../include/xmp.h"

#pragma comment(lib,"dsound.lib")
#pragma comment(lib,"Dxguid.lib")
#pragma comment(lib,"Winmm.lib")
#pragma comment(lib,"../include/libxmp-lite-static.lib")

#define GMREAL extern "C" __declspec(dllexport) double __cdecl
#define GMSTR extern "C" __declspec(dllexport) char* __cdecl

#define EXPAND(x) x
#define GET_MACRO(_1, _2, NAME, ...) NAME

#define REPEAT2(x,n) for (int (x) = 0; (x) < (n); ++(x))
#define REPEAT1(n) for (int _ = 0; _ < (n); ++_)
#define REPEAT(...) EXPAND(GET_MACRO(__VA_ARGS__, REPEAT2, REPEAT1)(__VA_ARGS__))

#define runner_function(type, name, addr, ...)\
    type (*name)(__VA_ARGS__) = (type(*)(__VA_ARGS__))addr;

#pragma endregion
//---------------------------------------------------------------------------//
#pragma region helpers


bool int_vibe_check(const wchar_t* file, int line, HRESULT hr) {
    if (SUCCEEDED(hr)) return false;
    wchar_t buf[1024];
    _snwprintf_s(
        buf, 1024,
        L"DirectSound error in file %s at line %i:\nHRESULT = 0x%08X",
        file, line, hr
    );
    MessageBoxW(0, buf, L"Warning", 0);
    exit(1);
    return true;
}

#define WIDE2(x) L##x
#define WIDE1(x) WIDE2(x)
#define vibe_check(a) int_vibe_check(WIDE1(__FILE__),__LINE__,a)

void debug_message(const wchar_t* msg) {
    MessageBoxW(0, msg, L"Debug message", 0);
}

void debug_message(const wchar_t* msg, int value) {
    wchar_t buf[1024];
    _snwprintf_s(buf, 1024, msg, value);
    MessageBoxW(0, buf, L"Debug message", 0);
}

inline float lerp(float a, float b, float f) {
    return (a * (1.0f - f)) + (b * f);
}

inline double sqr(double x) {
    return x * x;
}

double floorpo2(double val) {
    int i=1;
    do {i*=2;} while (i<val);
    return i/2.0;
}


#pragma endregion
//---------------------------------------------------------------------------//
#pragma region types and globals


//constants
    #define THREAD_MS               15
    #define RESOURCE_COUNT          100000
    #define INSTANCE_COUNT          100
    #define NUM_KINDS               8
    #define MAX_PITCH               1000.0
    #define ITD_OFFSET              0.00066
    #define NUM_FILTERS             4
    #define NUM_FILTER_SLOTS        4
    #define MIXER_BUFFER_LENGTH     50.0


//directsound
    LPDIRECTSOUND Device;
    LPDIRECTSOUNDBUFFER PrimaryBuffer;
    LPDIRECTSOUNDBUFFER SecondaryBuffer;
    DSBUFFERDESC BufferDescriptor;
    WAVEFORMATEX FormatDescriptor;
    

//wave format
    #pragma pack(push, 1)
    struct RiffWaveFmt {
        char RIFF[4];
        uint32_t size;
        char WaveFmt[8];
        uint32_t FormatLength;
        uint16_t Format;
        uint16_t Channels;
        uint32_t SampleRate;
        uint32_t BytesPerSec;
        uint16_t BlockAlign;
        uint16_t BitsPerSample;
    };
    #pragma pack(pop)


//runner hacking
    struct TMemoryStream {
        uint32_t vfp;
        uint8_t* memory;
        uint32_t size;
        uint32_t position;
        uint32_t capacity;
    };

    struct GMSound {
        uint32_t vfp;
        uint32_t kind;
        char* extension;
        char* origname;
        TMemoryStream* memstream;
        uint32_t preload;
        uint32_t effects;
        double volume;
        double pan;
        uint32_t index;
        wchar_t* fname;
    };

    GMSound*** gm_sound_mem = (GMSound***)0x6840c0;
    uint32_t* gm_sound_count = (uint32_t*)0x6840c8;
    
    runner_function(void,YY_sound_free,0x00514154,int);


//error handling
    #define ERROR_GENERIC       (-1)
    #define ERROR_NON_EXIST     (-2)
    #define ERROR_FAIL_LOAD     (-3)
    #define ERROR_NO_SPACE      (-4)
    

//objects
    struct Filter {
        double lowpass_l = 0.0;
        double lowpass_r = 0.0;
        double lowpass_a = 50.0;
        double lowpass_b_rcp = 1.0 / 51.0;
        
        double highpass_l = 0.0;
        double highpass_r = 0.0;
        double highpass_a = 1.0;
        
        double echo_feedback = 0.5;
        int echo_length = 5000;
        double* echo_buffer;
        int echo_allocated_length = 0;
        int echo_pos = 0;
    };
    
    struct SoundResource {
        float* buffer;
        int index;
        int inst_count;
        int frequency;
        int kind;
        int posmul;
        int loop_a;
        int loop_b;
        int loop_c;
        int length;
        float volume;
        float pan;
        float pitch;
        bool exists = false;
        bool preload;
        bool loaded;
        bool persistent;
        int filter[NUM_FILTER_SLOTS];
        Filter filter_settings[NUM_FILTER_SLOTS];
    };

    struct SoundInstance {
        SoundResource* sound;
        LPDIRECTSOUNDBUFFER buffer;
        int write_cursor;
        double play_cursor;
        int index;
        int age;
        int loop_a;
        int loop_b;
        int loop_c;
        int loop_count;
        float volume;
        float pan;
        float pan_itd;
        float pitch;
        float fade_from;
        float fade_to;
        float dying_ms;
        float sample_left;
        float sample_right;
        int fade_length;
        int fade_count;
        bool exists = false;
        bool playing;
        bool looping;
        bool fading;
        bool persistent;
        bool scheduled;
        bool dying;
        bool busy;
        bool stop_being_busy;
        int filter[NUM_FILTER_SLOTS];
        Filter filter_settings[NUM_FILTER_SLOTS];
        Filter filter_kind_settings[NUM_FILTER_SLOTS];
    };


//Libxmp
    xmp_context XMP_CONTEXT;


//mixer
    int16_t* TertiaryBuffer;
    int BUFFERLENGTH;
    int BUFFERSAFE;
    bool MIXER_ACTIVE;
    double MIXER_TIMER;


//filters
    #define FILTER_PASS         (0)
    #define FILTER_LOWPASS      (1)
    #define FILTER_HIGHPASS     (2)
    #define FILTER_ECHO         (3)


//global variables
    SoundResource sound_resources[RESOURCE_COUNT];
    SoundInstance sound_instances[NUM_KINDS][INSTANCE_COUNT];
    
    double VOLUME = 0.7;
    
    int LAST_INST_ID = RESOURCE_COUNT;
    int LAST_SND_ID;
    int BGM_INST_ID = -4;
    int MM_INST_ID = -4;
    int BUILTIN_COUNT = 0;
    int SYSTEM_SAMPLE_RATE = 48000;
    
    float KIND_VOLUME[NUM_KINDS];
    float KIND_PAN[NUM_KINDS];
    float KIND_PITCH[NUM_KINDS];
    float KIND_PRECISION[NUM_KINDS];
    int KIND_FILTER[NUM_KINDS][NUM_FILTER_SLOTS];
    Filter KIND_FILTER_SETTINGS[NUM_KINDS][NUM_FILTER_SLOTS];
    
    bool SET_LIN_VOLUME = true;
    bool SET_SCHEDULER = true;
    bool SET_REUSE_SNDIDS = true;
    bool SET_PERSISTENCE = true;
    bool SET_MASTERING = true;
    bool SET_LAYERING = false;
    bool SET_MEASURE_MIXER = false;
    bool SET_PHASE_PAN = true;


#pragma endregion
//---------------------------------------------------------------------------//
#pragma region function prototypes


//internals
    void dsound_hook();
    void dsound_init();
    void dsound_thread_update();
    void dsound_frame_update(int);
    int dsound_get_free_resource();
    int dsound_get_free_instance();
    int dsound_sound_from_instance(int);
    bool dsound_instance_from_iid(int, int*, int*, SoundInstance**);
    LONG dsound_volume_formula(double);
    LONG dsound_pan_formula(double);
    void dsound_mixer_thread(SoundInstance*);

//adding sounds
    void dsound_load_builtin(int);
    int dsound_add_file(char*, int);
    int dsound_add_mem(uint8_t*, int, int);
    int dsound_add_mem_index(int, uint8_t*, int, int, double, double);

//instance control
    int dsound_play(int, bool, double, double, double);
    bool dsound_exists(int);
    void dsound_stop(int);
    void dsound_inst_start(SoundInstance*);
    void dsound_inst_pause(SoundInstance*);
    void dsound_inst_stop(int);
    void dsound_inst_free(SoundInstance*);
    void dsound_sound_stop(int);
    void dsound_stop_nonp();
    void dsound_kind_stop(int);
    void dsound_stop_all();

//setters getters
    void dsound_set_volume(double);
    void dsound_set_pause(int, bool);
    void dsound_setpause_all(bool);
    void dsound_setpause_kind(int, bool);
    int dsound_get_position(SoundInstance*);
    void dsound_set_position(SoundInstance*, int);

//filters
    void filter_initialize(Filter*);
    void filter_finalize(Filter*);
    void dsound_filter_clear(int);


#pragma endregion
//---------------------------------------------------------------------------//
#pragma region system boilerplate


bool WINAPI DllMain(HINSTANCE, DWORD fdwReason, LPVOID) {
    //hooks runner and disables preload for all sound resources
    
    if (fdwReason == DLL_PROCESS_ATTACH) dsound_hook();
    
    return true;
}

void CALLBACK timer_callback(UINT, UINT, DWORD, DWORD, DWORD) {
    //called in the multimedia timer thread
    
    dsound_thread_update();
}

DSBUFFERDESC* describe_buffer(DWORD flags, WAVEFORMATEX* format, DWORD size) {
    //fills and returns a directsound buffer descriptor structure
    
    memset(&BufferDescriptor,0,sizeof(BufferDescriptor));
    BufferDescriptor.dwFlags = flags;
    BufferDescriptor.dwBufferBytes = size;
    BufferDescriptor.lpwfxFormat = format;
    BufferDescriptor.dwReserved = 0;
    BufferDescriptor.dwSize = sizeof(DSBUFFERDESC);
    return &BufferDescriptor;
}

WAVEFORMATEX* describe_format(int samplerate, int channels, int bits) {
    //fills and returns a directsound format descriptor structure
    
    memset(&FormatDescriptor,0,sizeof(FormatDescriptor));
    FormatDescriptor.wFormatTag = WAVE_FORMAT_PCM;
    FormatDescriptor.nChannels = (WORD)channels;
    FormatDescriptor.nSamplesPerSec = (DWORD)samplerate;
    FormatDescriptor.wBitsPerSample = (WORD)bits;
    FormatDescriptor.nBlockAlign =
        (FormatDescriptor.wBitsPerSample / 8) * FormatDescriptor.nChannels;
    FormatDescriptor.nAvgBytesPerSec =
        FormatDescriptor.nSamplesPerSec * FormatDescriptor.nBlockAlign;
    FormatDescriptor.cbSize = 0;
    return &FormatDescriptor;
}

int system_get_primary_samplerate() {
    //returns the sample rate of the default audio device,
    //or a reasonable default if not possible
    
    IMMDevice * pDevice = nullptr;
    IMMDeviceEnumerator * pEnumerator = nullptr;
    IPropertyStore* store = nullptr;
    PWAVEFORMATEX deviceFormatProperties;
    PROPVARIANT prop;

    CoInitialize(nullptr);

    CoCreateInstance(
        __uuidof(MMDeviceEnumerator), nullptr,
        CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator), (LPVOID *)&pEnumerator
    );

    pEnumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &pDevice);

    if (FAILED(pDevice->OpenPropertyStore(STGM_READ, &store))) {
        return 48000;
    }

    if (FAILED(store->GetValue(PKEY_AudioEngine_DeviceFormat, &prop))) {
        return 48000;
    }

    deviceFormatProperties = (PWAVEFORMATEX)prop.blob.pBlobData;

    return deviceFormatProperties->nSamplesPerSec;
}

#pragma endregion
//---------------------------------------------------------------------------//
#pragma region Game Maker interface


GMREAL __dsound_init() {
    dsound_init();
    return 0;
}

GMREAL __dsound_update(double frame_ms) {
    dsound_frame_update((int)frame_ms);
    return 0;
}

GMREAL __dsound_add_file(char* fname, double kind) {
    return (double)dsound_add_file(fname, (int)kind);
}

GMREAL __dsound_add_mem(double buffer, double length, double kind) {
    return (double)dsound_add_mem((uint8_t*)(int)buffer, (int)length, (int) kind);
}

GMREAL __dsound_play(double index, double loop, double vol, double pan, double pitch) {
    return (double)dsound_play((int)index, (loop>0.5), vol, pan, pitch);
}

GMREAL __dsound_stop(double index) {
    dsound_stop((int)index);
    return 0;
}

GMREAL __dsound_glob_vol(double vol) {
    dsound_set_volume(vol);
    return 0;
}

GMREAL __dsound_exists(double index) {
    return dsound_exists((int)index)?1:0;
}

GMREAL __dsound_setter(double index, double op, double value) {
    if (index < 0) return 0;
    
    if (index >= RESOURCE_COUNT) {
        int kind, iid;
        SoundInstance* inst;
        if (dsound_instance_from_iid((int)index, &kind, &iid, &inst)) {
            switch ((int)op) {
                case 0: inst->volume = min(1.0,max(0.0,value)); break;
                case 1: inst->pan    = min(2.0,max(-2.0,value)); break;
                case 2: inst->pitch  = min(MAX_PITCH,max(-MAX_PITCH,value)); break;
                case 5: inst->loop_a = (int)value; break;
                case 6: inst->loop_b = ((int)value)-1; break;
                case 9: inst->loop_c = (int)value; break;
                case 11: dsound_set_position(inst,(int)value); break;
            }
        }
        
        return 0;
    }
    
    if (!sound_resources[(int)index].exists) return 0;
    
    int id = (int)index;
    switch ((int)op) {
        case 0: sound_resources[id].volume = min(1.0,max(0.0,value)); break;
        case 1: sound_resources[id].pan    = min(2.0,max(-2.0,value)); break;
        case 2: sound_resources[id].pitch  = min(MAX_PITCH,max(-MAX_PITCH,value)); break;
        case 4: sound_resources[id].kind   = (int)value; break;
        case 5: sound_resources[id].loop_a = (int)value; break;
        case 6: sound_resources[id].loop_b = ((int)value)-1; break;
        case 9: sound_resources[id].loop_c = (int)value; break;
    }
    
    return 0;
}

GMREAL __dsound_getter(double index, double op) {
    if (index < 0) return 0;
    
    if (index >= RESOURCE_COUNT) {
        int kind, iid;
        SoundInstance* inst;
        if (dsound_instance_from_iid((int)index, &kind, &iid, &inst)) {
            switch ((int)op) {
                case 0: return inst->volume;
                case 1: return inst->pan;
                case 2: return inst->pitch;
                case 3: return (double)inst->sound->preload;
                case 4: return (double)inst->sound->kind;
                case 5: return (double)inst->loop_a;
                case 6: return (double)inst->loop_b;
                case 7: return (double)inst->sound->frequency;
                case 8: return (double)inst->sound->length;
                case 9: return (double)inst->loop_count;
                case 11: return (double)dsound_get_position(inst);
            }
        }
        
        return ERROR_NON_EXIST;
    }
    
    if (!sound_resources[(int)index].exists) return ERROR_NON_EXIST;
    
    int id = (int)index;
    switch ((int)op) {
        case 0: return sound_resources[id].volume;
        case 1: return sound_resources[id].pan;
        case 2: return sound_resources[id].pitch;
        case 3: return (double)sound_resources[id].preload;
        case 4: return (double)sound_resources[id].kind;
        case 5: return (double)sound_resources[id].loop_a;
        case 6: return (double)sound_resources[id].loop_b;
        case 7: return (double)sound_resources[id].frequency;
        case 8: return (double)sound_resources[id].length;
        case 9: return (double)sound_resources[id].loop_c;
    }
    
    return ERROR_GENERIC;
}

GMREAL __dsound_insts(double index) {
    if (index < 0) return 0;
    
    if (index >= RESOURCE_COUNT) {
        int kind, iid;
        SoundInstance* inst;
        if (dsound_instance_from_iid((int)index, &kind, &iid, &inst)) {
            if (inst->dying) return -1;
            if (inst->playing) return 1;            
        }
        return 0;
    }
    
    return (double)sound_resources[(int)index].inst_count;
}

GMREAL __dsound_get_builtin_count() {
    return (double)BUILTIN_COUNT;
}

GMREAL __dsound_stop_nonpersist() {
    dsound_stop_nonp();
    return 0;
}

GMREAL __dsound_stop_all() {
    dsound_stop_all();
    return 0;
}

GMREAL __dsound_setpause(double index, double pause) {
    dsound_set_pause((int)index, pause>0.5);
    return 0;
}

GMREAL __dsound_setpause_all(double pause) {
    dsound_setpause_all(pause>0.5);
    return 0;
}

GMREAL __dsound_setpause_kind(double kind, double pause) {
    dsound_setpause_kind((int)kind, pause>0.5);
    return 0;
}

GMREAL __dsound_getbgid() {
    int kind, index;
    SoundInstance* inst;
    if (dsound_instance_from_iid(BGM_INST_ID, &kind, &index, &inst)) {
        return (double)BGM_INST_ID;
    }
    return -4;
}

GMREAL __dsound_settings(double setting, double value) {
    switch ((int)setting) {
        case 0: SET_LIN_VOLUME = (value>0.5); break;
        case 1: SET_SCHEDULER = (value>0.5); break;
        case 2: SET_REUSE_SNDIDS = (value>0.5); break;
        case 3: SET_PERSISTENCE = (value>0.5); break;
        case 4: SET_MASTERING = (value>0.5); break;
        case 5: SET_LAYERING = (value>0.5); break;
        case 6: SET_PHASE_PAN = (value>0.5);
        case 99: SET_MEASURE_MIXER = (value>0.5); break;
        case 98: return MIXER_TIMER;
    }    
    return 0;
}

GMREAL __dsound_loopsetter(double index, double loopa, double loopb, double loopc) {
    if (index < 0) return 0;
    
    if (index >= RESOURCE_COUNT) {
        int kind, iid;
        SoundInstance* inst;
        if (dsound_instance_from_iid((int)index, &kind, &iid, &inst)) {
            inst->loop_a = (int)loopa;
            inst->loop_b = ((int)loopb)-1;
            inst->loop_c = (int)loopc;
        }
        
        return 0;
    }
    
    if (sound_resources[(int)index].exists) {
        sound_resources[(int)index].loop_a = (int)loopa;
        sound_resources[(int)index].loop_b = ((int)loopb)-1;
        sound_resources[(int)index].loop_c = (int)loopc;
    }
    
    return 0;
}

GMREAL __dsound_kindprec(double dkind, double dprec) {
    int kind = (int)dkind;
    
    switch ((int)dprec) {
        case 0: KIND_PRECISION[kind] = 1.0; break;
        case 1: KIND_PRECISION[kind] = 4.0; break;
        case 2: KIND_PRECISION[kind] = 16.0; break;
        case 3: KIND_PRECISION[kind] = 64.0; break;
    }
    
    return 0;
}

GMREAL __dsound_kind_setter(double dkind, double op, double value) {
    switch ((int)op) {
        case 0: KIND_VOLUME[(int)dkind] = min(1.0,max(0.0,value)); break;
        case 1: KIND_PAN[(int)dkind]    = min(2.0,max(-2.0,value)); break;
        case 2: KIND_PITCH[(int)dkind]  = min(MAX_PITCH,max(-MAX_PITCH,value)); break;
    }
    
    return 0;
}

GMREAL __dsound_kind_getter(double index, double op) {
    switch ((int)op) {
        case 0: return KIND_VOLUME[(int)index];
        case 1: return KIND_PAN[(int)index];
        case 2: return KIND_PITCH[(int)index];
    }
    
    return 0;
}

GMREAL __dsound_kindsetfilter(double dslot, double dkind, double dfilter) {
    int slot = (int)dslot;
    int kind = (int)dkind;
    int filter = (int)dfilter;
    
    if (filter >= 0 && filter < NUM_FILTERS)
        KIND_FILTER[kind][slot] = filter;
    else
        KIND_FILTER[kind][slot] = 0;
    
    //TODO: when the settings change, need to copy the new settings to all kind's instances
    
    return 0;
}

GMREAL __dsound_setfilter(double dslot, double dindex, double dfilter) {
    if (dindex >= RESOURCE_COUNT) {
        int kind, iid;
        SoundInstance* inst;
        if (dsound_instance_from_iid((int)dindex, &kind, &iid, &inst)) {
            inst->filter[(int)dslot] = (int)dfilter;
        }
        
        return 0;
    }
    
    if (sound_resources[(int)dindex].exists) {
        sound_resources[(int)dindex].filter[(int)dslot] = (int)dfilter;
    }
    
    return 0;
}

GMREAL __dsound_clearfilter(double dindex) {
    dsound_filter_clear((int)dindex);
    
    return 0;
}


#pragma endregion
//---------------------------------------------------------------------------//
#pragma region internals


void dsound_hook() {
    //hooks runner and disables 'preload' on all sound resources
    
    BUILTIN_COUNT = *gm_sound_count;
    GMSound* sound;
    
    REPEAT(i, BUILTIN_COUNT) {
        sound=(*gm_sound_mem)[i];
        if (sound != nullptr) {
            sound_resources[i].preload = (sound->preload>0);
            sound->preload = 0;
        }
    }
}

void dsound_init() {
    //initializes all systems
    
    //directsound
        SYSTEM_SAMPLE_RATE = system_get_primary_samplerate();
        
        vibe_check(DirectSoundCreate(nullptr, &Device, nullptr));
        
        //you're supposed to use your application's window here but the
        //desktop window works and i haven't been able to find any problems.
        //using the desktop prevents the extension from having to wait for
        //the runner to create a window, which allows full extension usage
        //without compromises during the earliest GML events.
        vibe_check(Device->SetCooperativeLevel(
            GetDesktopWindow(),
            DSSCL_PRIORITY
        ));
    
        //start primary output buffer
        vibe_check(Device->CreateSoundBuffer(
            describe_buffer(
                DSBCAPS_PRIMARYBUFFER,
                nullptr,
                0
            ),
            &PrimaryBuffer,
            nullptr
        ));
        vibe_check(PrimaryBuffer->Play(0, 0, DSBPLAY_LOOPING));
        
        //create tertiary copy buffer
        BUFFERSAFE = (int)(SYSTEM_SAMPLE_RATE * (MIXER_BUFFER_LENGTH / 1000.0));
        BUFFERLENGTH = SYSTEM_SAMPLE_RATE;
        
        TertiaryBuffer = (int16_t*)malloc(sizeof(int16_t) * BUFFERLENGTH * 2);
    
    
    //set up timer callback for our mixer thread
        timeSetEvent(
            THREAD_MS,
            THREAD_MS,
            timer_callback,
            0,
            TIME_PERIODIC
        );
    
    
    //initialize Libxmp
        XMP_CONTEXT = xmp_create_context();
        xmp_set_player(XMP_CONTEXT, XMP_PLAYER_DEFPAN, 60);
        xmp_set_player(XMP_CONTEXT, XMP_PLAYER_INTERP, XMP_INTERP_SPLINE);
    
    
    //load builtin sounds
        REPEAT(i, BUILTIN_COUNT) if ((*gm_sound_mem)[i] != nullptr) {
            //TODO: handle preload flag
            dsound_load_builtin(i);
        }
        LAST_SND_ID = BUILTIN_COUNT;
        if (LAST_SND_ID == 0) LAST_SND_ID = 1;
    
    
    //initialize defaults
        REPEAT(i, NUM_KINDS) {
            KIND_VOLUME[i] = 1.0;
            KIND_PAN[i] = 0.0;
            KIND_PITCH[i] = 1.0;
            KIND_PRECISION[i] = 1.0;
        }
        //use high precision for music by default
        KIND_PRECISION[1] = 16.0;
}

void dsound_thread_update() {
    //threaded; uses THREAD_MS increments
    
    LARGE_INTEGER startt, endt;
    LARGE_INTEGER freqdiv;
    SoundInstance* inst;
    
    
    if (MIXER_ACTIVE) return;
    MIXER_ACTIVE = true;
    
    
    if (SET_MEASURE_MIXER) {        
        QueryPerformanceFrequency(&freqdiv); 
        QueryPerformanceCounter(&startt);
    }
    
    REPEAT(kind, NUM_KINDS) REPEAT(i, INSTANCE_COUNT) {
        inst = &sound_instances[kind][i];
        if (inst->exists) {
            inst->busy = true;
            
            if (inst->dying) {
                //leeway for filters with trailing data
                float leeway = 0;
                REPEAT(i,NUM_FILTER_SLOTS) {
                    switch (inst->filter[i]) {
                        case FILTER_ECHO: leeway += 100;
                    }
                }
                
                //increase buffer deathtime until it's sure to be done playing
                if (inst->dying_ms > MIXER_BUFFER_LENGTH + leeway) {
                    inst->busy = false;
                    dsound_inst_free(inst);
                    continue;
                }
                inst->dying_ms += THREAD_MS;
            }
            if (inst->fading) {
                //TODO: upkeep instance fading
            }
            
            if (inst->exists) dsound_mixer_thread(inst);
            
            inst->busy = false;
        }
    }
    
    if (SET_MEASURE_MIXER) {
        QueryPerformanceCounter(&endt);
        MIXER_TIMER = (DOUBLE)(((endt.QuadPart - startt.QuadPart) * 1000000) / freqdiv.QuadPart);
    }
    
    MIXER_ACTIVE = false;
}

void dsound_frame_update(int frame_ms) {
    //gml step
    //update instance life and tick the scheduler
    
    SoundInstance* inst;
    
    REPEAT(kind, NUM_KINDS) REPEAT(i, INSTANCE_COUNT) {
        inst = &sound_instances[kind][i];
        if (inst->exists) {
            inst->age++;
            if (SET_SCHEDULER) {
                //update buffer properties
                double volume_final = KIND_VOLUME[inst->sound->kind] * inst->sound->volume * inst->volume * VOLUME;
                double pan_final = max(-2.0,min(2.0,KIND_PAN[inst->sound->kind] + inst->sound->pan + inst->pan))*0.5;
                
                inst->buffer->SetVolume(dsound_volume_formula(volume_final));
                inst->buffer->SetPan(dsound_pan_formula(pan_final));
                
                //if the instance is scheduled, start it
                if (inst->scheduled) {
                    inst->scheduled = false;
                    dsound_inst_start(inst);
                }
            }
        }
    }
}

int dsound_get_free_resource() {
    //returns an available index to create a sound resource
    
    if (!SET_REUSE_SNDIDS) {
        //incrementing ids only; get the next one
        return LAST_SND_ID;
    }
    
    //holes allowed
    REPEAT(i, RESOURCE_COUNT) {
        //we do not use resource zero
        if (i>0 && !sound_resources[i].exists) return i;
    }
    
    return ERROR_NO_SPACE;
}

int dsound_get_free_instance(int kind) {
    //finds and returns a free instance index
    //if one isn't available, the oldest instance is freed and reused
    
    SoundInstance* inst;
    SoundInstance* oldest;
    int oldest_id = 0;
    oldest = &sound_instances[kind][oldest_id];
    REPEAT(i, INSTANCE_COUNT) {
        inst = &sound_instances[kind][i];
        if (!inst->exists) return i;
        
        if (inst->age > oldest->age) {
            oldest = inst;
            oldest_id = i;
        }
    }
    dsound_inst_free(oldest);
    return oldest_id;
}

int dsound_sound_from_instance(int unknown_id) {
    //convenience function that converts unknown ids into a sound resource id
    
    if (unknown_id >= RESOURCE_COUNT) {
        //is instance; verify
        int kind, iid;
        SoundInstance* inst;
        if (dsound_instance_from_iid(unknown_id, &kind, &iid, &inst))
            return inst->sound->index;
        
        return ERROR_NON_EXIST;
    }
    
    //is sound
    if (unknown_id < 0) return ERROR_NON_EXIST;
    if (!sound_resources[unknown_id].exists) return ERROR_NON_EXIST;
    
    return unknown_id;
}

bool dsound_instance_from_iid(int iid, int* get_kind, int* get_index, SoundInstance** get_inst) {
    //finds an instance given its unique instance id
    
    *get_kind = ERROR_NON_EXIST;
    *get_index = ERROR_NON_EXIST;
    
    SoundInstance* inst;
    
    REPEAT(kind, NUM_KINDS) REPEAT(i, INSTANCE_COUNT) {
        inst = &sound_instances[kind][i];
        if (inst->exists && inst->index == iid) {
            *get_kind = kind;
            *get_index = i;
            *get_inst = inst;
            
            return true;
        }
    }
    
    return false;
}

LONG dsound_volume_formula(double vol) {
    //encode logarithmic volume used by directsound
    
    if (!SET_LIN_VOLUME) return (LONG)(-10000.0 * (1.0-vol));
    
    return (LONG)(3333.3 * log10(max(0.001,min(1.0,vol))));
}

LONG dsound_pan_formula(double pan) {
    //encode logarithmic pan used by directsound
    
    if (pan>=0) return (LONG)(-3333.3 * log10(max(0.001,min(1.0,1.0-pan))));
    else return (LONG)(3333.3 * log10(max(0.001,min(1.0,1.0+pan))));
}

#pragma endregion
//---------------------------------------------------------------------------//
#pragma region adding sounds


void dsound_load_builtin(int index) {
    //loads a builtin sound resource
    //note: no checks because the parent function already checks everything
    
    //grab the gm sound struct's memory stream
    GMSound* sound = (*gm_sound_mem)[index];
    TMemoryStream* memstream = sound->memstream;
    
    if (memstream == nullptr) {
        //if there is no memory stream in the sound struct, then that means
        //we are looking at an exported "external codec" sound file...
        
        //or an empty sound resource.
        if (sound->fname == nullptr) {
            return;
        }
        
        //the path to the temp file is stored on this field
        FILE* file = _wfopen(sound->fname, L"rb");
        
        if (file == nullptr) return;
        
        fseek(file, 0, SEEK_END);
        int size = ftell(file);
        fseek(file, 0, SEEK_SET);
        auto buffer = (uint8_t*)malloc(size);
        fread(buffer, size, 1, file);
        fclose(file);
        
        dsound_add_mem_index(
            index,
            buffer, size,
            sound->kind,
            pow(10.0, sound->volume * 3.0 - 1.0) / 100.0,
            sound->pan
        );
        
        free(buffer);
    } else {
        //it's a valid builtin sound type loaded in memory
        //we can just grab it...
        dsound_add_mem_index(
            index,
            sound->memstream->memory, sound->memstream->size,
            sound->kind,
            pow(10.0, sound->volume * 3.0 - 1.0) / 100.0,
            sound->pan
        );
        
        //we should also destroy it to save memory
        //TODO: if preloading is implemented, remove this
        YY_sound_free(index);
    }
}

int dsound_add_file(char* fname, int kind) {
    //adds a new sound resource from disk
    
    FILE* file = fopen(fname, "rb");
    if (file == nullptr) return ERROR_NON_EXIST;
    
    fseek(file, 0, SEEK_END);
    int size = ftell(file);
    fseek(file, 0, SEEK_SET);
    auto buffer = (uint8_t*)malloc(size);
    fread(buffer, size, 1, file);
    fclose(file);
    
    int id = dsound_add_mem(buffer, size, kind);
    
    free(buffer);
    
    return id;
}

int dsound_add_mem(uint8_t* buffer, int length, int kind) {
    //adds a new sound resource from a buffer
    
    int id = dsound_get_free_resource();
    
    //there is no space!
    if (id < 0) return id;
    
    //add the sound.
    id = dsound_add_mem_index(id, buffer, length, kind, 1.0, 0.0);
    
    //I am error.
    if (id<0) return id;
    
    //increment id if using incrementing ids
    if (!SET_REUSE_SNDIDS) LAST_SND_ID++;
    
    return id;
}

int dsound_add_mem_index(int id, uint8_t* buffer, int length, int kind, double set_vol, double set_pan) {
    //adds a new sound resource from a buffer, in a specific index slot
    
    LPDIRECTSOUNDBUFFER secbuffer;
    int samplerate, channels, bits, sample_count;
    uint32_t data_length;
    uint8_t* data;
    int16_t* data16;
    float* sample_buffer;
    int mode;
    
    //find file type from magic number
    if (memcmp("RIF",buffer,3) == 0) {
        //read wav
        mode = 0;
        
        auto format = (RiffWaveFmt*)buffer;
        
        //debug_message(L"format tag: %i",format->Format);
        switch (format->Format) {
            case 0x1: goto WAV_CORRECT;
            case 0x55: goto MP3_FALLBACK;
            case 0x674f:
            case 0x6750:
            case 0x6751:
            case 0x676f:
            case 0x6770:
            case 0x6771: goto OGG_FALLBACK;
            
            default: return ERROR_FAIL_LOAD;
        }
        
        WAV_CORRECT:
        
        data = (buffer + 16);
        data_length = format->FormatLength;
        
        //navigate wav blocks until we get to the real data block
            do {
                data += data_length + 8;
                data_length = *(uint32_t*)data;
            } while (
                memcmp("data", data - 4, 4) != 0
             && data - buffer < length - 16
            );
            data += 4;        
        
        
        samplerate = format->SampleRate;
        channels = format->Channels;
        bits = format->BitsPerSample;
        
        sample_count = (data_length / channels) / (bits / 8);
        
        data16 = (int16_t*)data;
        sample_buffer = (float*)malloc(sizeof(float) * (sample_count+1) * 2);
        
        if (bits == 8) {
            if (channels == 1) REPEAT(i, sample_count) {
                //mono 8 bit
                sample_buffer[i*2 + 0] = data[i] / 128.0 - 1;
                sample_buffer[i*2 + 1] = sample_buffer[i*2 + 0];
            } else if (channels == 2) REPEAT(i, sample_count) {
                //stereo 8 bit
                sample_buffer[i*2 + 0] = data[i*2 + 0] / 128.0 - 1;
                sample_buffer[i*2 + 1] = data[i*2 + 1] / 128.0 - 1;
            } else {
                return ERROR_FAIL_LOAD;
            }
        } else 
        if (bits == 16) {
            if (channels == 1) REPEAT(i, sample_count) {
                //mono 16 bit
                sample_buffer[i*2 + 0] = data16[i] / 32768.0;
                sample_buffer[i*2 + 1] = sample_buffer[i*2 + 0];
            } else if (channels == 2) REPEAT(i, sample_count) {
                //stereo 16 bit
                sample_buffer[i*2 + 0] = data16[i*2 + 0] / 32768.0;
                sample_buffer[i*2 + 1] = data16[i*2 + 1] / 32768.0;
            } else {
                return ERROR_FAIL_LOAD;
            }
        } else {
            return ERROR_FAIL_LOAD;
        }
    } else if (memcmp("Ogg",buffer,3)==0) {
        //read ogg
        OGG_FALLBACK:
        
        mode = 1;

        int16_t* ogg_data = nullptr;
        sample_count = stb_vorbis_decode_memory(
            (const uint8_t*)buffer, length,
            &channels, &samplerate, &ogg_data
        );
        
        if (sample_count <= 0) return ERROR_FAIL_LOAD;
        
        bits = 16;
        data_length = sample_count * channels * 2;
        
        data16 = ogg_data;
        sample_buffer = (float*)malloc(sizeof(float) * (sample_count+1) * 2);
        
        if (channels == 1) REPEAT(i, sample_count) {
            //stereo 16 bit
            sample_buffer[i*2 + 0] = data16[i] / 32768.0;
            sample_buffer[i*2 + 1] = sample_buffer[i*2 + 0];
        } else if (channels == 2) REPEAT(i, sample_count) {
            //stereo 16 bit
            sample_buffer[i*2 + 0] = data16[i*2 + 0] / 32768.0;
            sample_buffer[i*2 + 1] = data16[i*2 + 1] / 32768.0;
        }
        
        free(ogg_data);
    } else if (
        memcmp("ID3",buffer,3) == 0
    ||  (buffer[0] == 0xff && buffer[1] == 0xfb) //check for file w/o id3 tag
    ) {
        //read mp3
        MP3_FALLBACK:
        
        mode = 2;
        
        mp3dec_t mp3d;
        mp3dec_file_info_t info;
        if (mp3dec_load_buf(
            &mp3d,
            (const uint8_t*)buffer, length,
            &info,
            nullptr, nullptr
        ) > 0) {
            return ERROR_FAIL_LOAD;
        }
        
        samplerate = info.hz;
        channels = info.channels;
        bits = 16; 
        data_length = info.samples * 2;
        
        sample_count = info.samples / channels;
        
        data16 = (int16_t*)info.buffer;
        sample_buffer = (float*)malloc(sizeof(float) * (sample_count+1) * 2);
        
        if (channels == 1) REPEAT(i, sample_count) {
            //stereo 16 bit
            sample_buffer[i*2 + 0] = data16[i] / 32768.0;
            sample_buffer[i*2 + 1] = sample_buffer[i*2 + 0];
        } else if (channels == 2) REPEAT(i, sample_count) {
            //stereo 16 bit
            sample_buffer[i*2 + 0] = data16[i*2 + 0] / 32768.0;
            sample_buffer[i*2 + 1] = data16[i*2 + 1] / 32768.0;
        }
        
        free(info.buffer);
    } else {
        //unrecognized file type - let's try loading it as a module!
        mode = 3;
        
        struct xmp_frame_info frameinfo;
        
        //first we need to determine how long the module is,
        //so we load it without instruments for quicker rendering
        xmp_set_player(XMP_CONTEXT, XMP_PLAYER_SMPCTL, XMP_SMPCTL_SKIP);
        
        if (xmp_load_module_from_memory(
            XMP_CONTEXT,
            (const void*)buffer, (LONG)length
        ) != 0) {
            //it probably isn't a module...
            return ERROR_FAIL_LOAD;
        }
        
        xmp_start_player(XMP_CONTEXT, SYSTEM_SAMPLE_RATE, 0);
        
        data_length = 0;
        while (xmp_play_frame(XMP_CONTEXT) == 0) {
            xmp_get_frame_info(XMP_CONTEXT, &frameinfo);
            data_length += frameinfo.buffer_size;
            if (frameinfo.loop_count > 0) break;
        }
        
        xmp_end_player(XMP_CONTEXT);
        xmp_release_module(XMP_CONTEXT);
        
        if (data_length == 0) {
            //sorrgy... accedent...
            return ERROR_FAIL_LOAD;
        }
        
        //reload module with instruments enabled, and render it proper
        xmp_set_player(XMP_CONTEXT, XMP_PLAYER_SMPCTL, 0);
        xmp_load_module_from_memory(
            XMP_CONTEXT,
            (const void*)buffer, (LONG)length
        );
        xmp_start_player(XMP_CONTEXT, SYSTEM_SAMPLE_RATE, 0);
        
        //allocate enough space for the final size of the module render
        data = (uint8_t*)malloc(data_length);
        uint8_t* position = data;
        
        while (xmp_play_frame(XMP_CONTEXT) == 0) {
            xmp_get_frame_info(XMP_CONTEXT, &frameinfo);
            if (frameinfo.loop_count > 0) break;
            memcpy(position, frameinfo.buffer, frameinfo.buffer_size);
            position += frameinfo.buffer_size;
        }
        
        xmp_end_player(XMP_CONTEXT);
        xmp_release_module(XMP_CONTEXT);
        
        samplerate = SYSTEM_SAMPLE_RATE;
        channels = 2;
        bits = 16;
        sample_count = data_length / 4;
        
        data16 = (int16_t*)data;
        sample_buffer = (float*)malloc(sizeof(float) * (sample_count+1) * 2);
        REPEAT(i, sample_count) {
            //stereo 16 bit
            sample_buffer[i*2 + 0] = data16[i*2 + 0] / 32768.0;
            sample_buffer[i*2 + 1] = data16[i*2 + 1] / 32768.0;
        }
        
        free(data);
    }
    
    /** /
        debug_message(L"sample rate %i",samplerate);
        debug_message(L"channels %i",channels);
        debug_message(L"bits %i",bits);
        debug_message(L"data length %i",data_length);
    /**/
    
    //create the sound resource
    SoundResource* sound = &sound_resources[id];
    sound->index = id;
    sound->buffer = sample_buffer;
    sound->kind = kind;
    sound->posmul = channels * (bits / 8);
    sound->length = data_length / sound->posmul;
    sound->loop_a = 0;
    sound->loop_b = sound->length-1;
    sound->loop_c = 0;
    sound->exists = true;
    sound->loaded = true;
    sound->persistent = false;
    sound->frequency = samplerate;
    sound->volume = set_vol;
    sound->pan = set_pan;
    sound->pitch = 1.0;
    sound->inst_count = 0;
    
    return id;
}

#pragma endregion
//---------------------------------------------------------------------------//
#pragma region instance control

inline void internal_instance_wait(SoundInstance* inst) {
    if (inst->busy) {
        inst->stop_being_busy = true;
        while (inst->busy) {
            Sleep(1);
        }
        inst->stop_being_busy = false;
    }
}

int dsound_play(int index, bool loop, double vol, double pan, double pitch) {
    //TODO: this function is hideous
    
    SoundResource* sound = &sound_resources[index];
    if (!sound->exists) return ERROR_NON_EXIST;
    
    int kind = sound->kind;
    
    if (kind == 1) {
        if (!SET_LAYERING) dsound_kind_stop(1);
        BGM_INST_ID = LAST_INST_ID;
    }
    if (kind == 3) {
        if (!SET_LAYERING) dsound_kind_stop(3);
        MM_INST_ID = LAST_INST_ID;
    }
    
    LPDIRECTSOUNDBUFFER secbuffer;
    
    vibe_check(Device->CreateSoundBuffer(
        describe_buffer(
            DSBCAPS_GLOBALFOCUS | DSBCAPS_GETCURRENTPOSITION2 | DSBCAPS_CTRLPAN | DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLFREQUENCY,
            describe_format(sound->frequency, 2, 16),
            BUFFERLENGTH * 2 * 2
        ),
        &secbuffer,
        nullptr
    ));
    
    double volume_final = KIND_VOLUME[sound->kind] * sound->volume * min(1.0,max(0.0,vol)) * VOLUME;
    double pan_final = max(-2.0,min(2.0,KIND_PAN[sound->kind] + sound->pan + pan))*0.5;
    double pitch_final = sound->pitch * pitch;
    
    secbuffer->SetVolume(dsound_volume_formula(volume_final));
    secbuffer->SetPan(dsound_pan_formula(pan_final));
    
    SoundInstance* inst = &sound_instances[kind][dsound_get_free_instance(kind)];
    inst->sound = sound;
    inst->buffer = secbuffer;
    inst->write_cursor = -1;
    inst->play_cursor = 0;
    inst->index = LAST_INST_ID;
    inst->volume = volume_final;
    inst->pan = pan_final;
    inst->pitch = pitch_final;
    inst->fade_from = volume_final;
    inst->fade_to = volume_final;
    inst->loop_a = sound->loop_a;
    inst->loop_b = sound->loop_b;
    inst->loop_c = sound->loop_c;
    inst->loop_count = 0;
    inst->fade_length = 1;
    inst->fade_count = 1;
    inst->age = 0;
    inst->exists = true;
    inst->playing = false;
    inst->busy = false;
    inst->dying = false;
    inst->stop_being_busy = false;
    inst->dying_ms = 0;
    inst->sample_left = 0;
    inst->sample_right = 0;
    inst->pan_itd = 0;
    inst->looping = loop;
    inst->persistent = sound->persistent;
    
    REPEAT(i, NUM_FILTER_SLOTS) {
        inst->filter[i] = sound->filter[i];
    }
    
    memcpy(&inst->filter_settings, &sound->filter_settings, sizeof(Filter) * NUM_FILTER_SLOTS);
    memcpy(&inst->filter_kind_settings, &KIND_FILTER_SETTINGS[inst->sound->kind], sizeof(Filter) * NUM_FILTER_SLOTS);
    
    
    sound->inst_count++;
    
    LAST_INST_ID++;
    
    if (SET_SCHEDULER) {
        //schedule play
        inst->scheduled = true;
    } else {
        //scheduler disabled. play immediately
        dsound_inst_start(inst);
    }
    
    return inst->index;
}

//TODO: the following functions need comments

bool dsound_exists(int index) {
    if (index < 0) return false;
    if (index >= RESOURCE_COUNT) {
        int kind, iid;
        SoundInstance* inst;
        if (dsound_instance_from_iid(index, &kind, &iid, &inst)) {
            return inst->exists;
        }
        return false;
    }
    return sound_resources[index].exists;
}

void dsound_stop(int index) {
    if (index < 0) return;
    if (index >= RESOURCE_COUNT) dsound_inst_stop(index);
    else dsound_sound_stop(index);
}

void dsound_inst_start(SoundInstance* inst) {
    if (!inst->playing) {
        internal_instance_wait(inst);
        if (SUCCEEDED(inst->buffer->Play(0, 0, DSBPLAY_LOOPING)))
            inst->playing = true;
    }
}

void dsound_inst_pause(SoundInstance* inst) {
    internal_instance_wait(inst);
    vibe_check(inst->buffer->Stop());
    inst->playing = false;
}

void dsound_inst_stop(int iid) {
    //stops an instance given its instance id
    
    int kind, index;
    SoundInstance* inst;
    
    if (dsound_instance_from_iid(iid, &kind, &index, &inst)) {
        dsound_inst_free(inst);
    }
}

void dsound_inst_free(SoundInstance* inst) {
    //frees an instance by reference
    
    if (inst->exists) {
        internal_instance_wait(inst);
        inst->exists = false;
        inst->sound->inst_count--;
        inst->buffer->Stop();
        //TODO: do we need to release the buffers?
        inst->buffer->Release();
        REPEAT(i, NUM_FILTER_SLOTS) {
            filter_finalize(&inst->filter_settings[i]);
            filter_finalize(&inst->filter_kind_settings[i]);
        }
        inst->dying = false;
        inst->dying_ms = 0;
    }
}

void dsound_sound_stop(int index) {
    //stops all instances of a sound
    
    SoundResource* sound = &sound_resources[index];
    
    if (sound->exists) {
        SoundInstance* inst;
        
        int kind = sound->kind;
        
        REPEAT(i, INSTANCE_COUNT) {
            inst = &sound_instances[kind][i];
            if (inst->exists && inst->sound == sound) {
                dsound_inst_free(inst);
            }
        }
    }
}

void dsound_stop_nonp() {
    //stops all instances that are not persistent - called in room end
    
    if (SET_PERSISTENCE) {
        SoundInstance* inst;
        
        REPEAT(i, INSTANCE_COUNT) REPEAT(kind, 4) {
            inst = &sound_instances[kind][i];
            if (inst->exists && !inst->persistent) {
                dsound_inst_free(inst);
            }
        }
    }
}

void dsound_kind_stop(int kind) {
    //stops all instances of a kind
    
    REPEAT(i, INSTANCE_COUNT) {
        dsound_inst_free(&sound_instances[kind][i]);
    }
}

void dsound_stop_all() {
    //stops all sounds
    
    REPEAT(i, INSTANCE_COUNT) REPEAT(kind, NUM_KINDS) {
        dsound_inst_free(&sound_instances[kind][i]);
    }
}

void dsound_filter_clear(int index) {
    //removes all filters from an instance or sound
    
    if (index < 0) return;
    if (index >= RESOURCE_COUNT) {
        int kind, iid;
        SoundInstance* inst;
        if (dsound_instance_from_iid(index, &kind, &iid, &inst)) {
            REPEAT(i, NUM_FILTER_SLOTS) {
                inst->filter[i] = 0;
            }
        }
        return;
    }
    
    REPEAT(i, NUM_FILTER_SLOTS) {
        sound_resources[index].filter[i] = 0;
    }
}

#pragma endregion
//---------------------------------------------------------------------------//
#pragma region setters getters


void dsound_set_volume(double vol) {
    VOLUME = min(1.0,max(0.0,vol));
}

void dsound_set_pause(int index, bool paused) {
    int kind, iid;
    SoundInstance* inst;
    
    if (dsound_instance_from_iid(index, &kind, &iid, &inst)) {
        //pause instance
        if (paused) {
            if (inst->playing) {
                dsound_inst_pause(inst);
            }
        } else {
            if (!inst->playing)
                dsound_inst_start(inst);
        }
    } else {
        //pause all of sound
        SoundResource* sound = &sound_resources[index];
        if (sound->exists) {
            kind = sound->kind;
            REPEAT(i, INSTANCE_COUNT) {
                inst = &sound_instances[kind][i];
                if (inst->exists && inst->sound == sound) {
                    if (paused) {
                        if (inst->playing) dsound_inst_pause(inst);
                    } else {
                        if (!inst->playing) dsound_inst_start(inst);
                    }
                }
            }
        }
    }
}

void dsound_setpause_all(bool paused) {
    REPEAT(kind, NUM_KINDS) {
        dsound_setpause_kind(kind, paused);
    }
}

void dsound_setpause_kind(int kind, bool paused) {
    //changes the paused state of all sounds of a kind.
    
    SoundInstance* inst;
    
    REPEAT(i, INSTANCE_COUNT) {
        inst = &sound_instances[kind][i];
        if (inst->exists) {
            if (paused) {
                if (inst->playing) {
                    dsound_inst_pause(inst);
                }
            } else {
                if (!inst->playing)
                    dsound_inst_start(inst);
            }
        }
    }
}

int dsound_get_position(SoundInstance* inst) {
    //returns buffer position in samples
    
    return (int)inst->play_cursor;
}

void dsound_set_position(SoundInstance* inst, int position) {
    //sets buffer position in samples
    
    inst->play_cursor = (int)max(0,min((DWORD)position, inst->sound->length-1));
}

#pragma endregion
//---------------------------------------------------------------------------//
#pragma region filters


inline double saturate(double value) {
    return max(-1.0,min(1.0,value));
}

//filter prototype
typedef void (*FilterFunc)(Filter *, double *, double *);


//passthrough filter
void filter_pass(Filter* settings, double* signal_l, double* signal_r) {}


//blur-based lowpass
void filter_lowpass(Filter* settings, double* signal_l, double* signal_r) {
    settings->lowpass_l = (*signal_l + settings->lowpass_l * settings->lowpass_a) * settings->lowpass_b_rcp;
    settings->lowpass_r = (*signal_r + settings->lowpass_r * settings->lowpass_a) * settings->lowpass_b_rcp;
    
    *signal_l = settings->lowpass_l;
    *signal_r = settings->lowpass_r;
}


//derivation-based highpass
void filter_highpass(Filter* settings, double* signal_l, double* signal_r) {
    double old_l = *signal_l;
    double old_r = *signal_r;
    
    *signal_l = lerp(old_l, (settings->highpass_l - old_l), settings->highpass_a);
    *signal_r = lerp(old_r, (settings->highpass_r - old_r), settings->highpass_a);
    
    settings->highpass_l = old_l;
    settings->highpass_r = old_r;
}


//simple onetap delay echo
//TODO: echo needs buffer resize support
void filter_echo(Filter* settings, double* signal_l, double* signal_r) {
    settings->echo_pos = (settings->echo_pos+1)%settings->echo_length;
    
    int echo_prev = (settings->echo_pos+1)%settings->echo_length;
    *signal_l = saturate(*signal_l + settings->echo_buffer[echo_prev*2 + 0]);
    *signal_r = saturate(*signal_r + settings->echo_buffer[echo_prev*2 + 1]);
    
    settings->echo_buffer[settings->echo_pos*2 + 0] = *signal_l * settings->echo_feedback;
    settings->echo_buffer[settings->echo_pos*2 + 1] = *signal_r * settings->echo_feedback;
}


FilterFunc FILTER_LIST[NUM_FILTERS] = {
    &filter_pass,
    &filter_lowpass,
    &filter_highpass,
    &filter_echo,
};


void filter_initialize(Filter* filter) {
    if (filter->echo_length != filter->echo_allocated_length) {
        filter_finalize(filter);
        
        if (filter->echo_length > 0) {
            filter->echo_buffer
                = (double*)malloc(sizeof(double) * filter->echo_length * 2);
        }
        
        filter->echo_allocated_length = filter->echo_length;
    }
}

void filter_finalize(Filter* filter) {
    if (filter->echo_allocated_length > 0) {
        free(filter->echo_buffer);
        filter->echo_allocated_length = 0;
    }
}


//---------------------------------------------------------------------------//
#pragma region mixer

float test;

GMREAL gettime() {return test;}


inline double fmodwrap(double a, double b) {
    return fmod(fmod(a, b) + b, b);
}

//looper prototype
typedef void (*LooperFunc)(double*, bool*);

bool LOOPER_DO;
double LOOPER_A;
double LOOPER_B;
double LOOPER_LENGTH;
double LOOPER_BUFLENGTH;
SoundInstance* LOOPER_INST;

inline void looper_forward(double* pc, bool* mixing) {
    if (*pc >= LOOPER_B) {
        if (LOOPER_DO) {
            *pc = fmod(*pc - LOOPER_A, LOOPER_LENGTH) + LOOPER_A;
            LOOPER_INST->loop_count += 1;
        } else if (*pc >= LOOPER_BUFLENGTH) {
            *mixing = false;
            *pc = LOOPER_BUFLENGTH;
        }
    }
}

inline void looper_backward(double* pc, bool* mixing) {
    if (*pc < LOOPER_A) {
        if (LOOPER_DO) {
            *pc = fmodwrap(*pc - LOOPER_A, LOOPER_LENGTH) + LOOPER_A;
            LOOPER_INST->loop_count += 1;
        } else if (*pc < 0) {
            *mixing = false;
            *pc = 0;
        }
    }
}

inline float approach(float a, float b, float inc) {
    if (a < b) return min(a + inc, b);
    return max(a - inc, b);
}


void dsound_mixer_thread(SoundInstance* inst) {
    //mixes one active instance into its dsound buffer
    
    
    //restores a lost buffer
        DWORD status;
        inst->buffer->GetStatus(&status);
        if (status == DSERR_BUFFERLOST) {
            inst->buffer->Restore();
        }
    
    
    //get tape position, calculate size to write
        DWORD play_head_bytes, write_head_bytes;
        
        if (FAILED(
            inst->buffer->GetCurrentPosition(&play_head_bytes, &write_head_bytes))
        ) { 
            return;
        }
        
        int play_head = play_head_bytes / 4;
        int write_head;
        
        if (inst->write_cursor == -1) {
            //first write; initialize
            write_head = write_head_bytes / 4;
            inst->write_cursor = write_head;
        } else {
            //resume from the last write head position
            write_head = inst->write_cursor;
        }
        
        if (write_head < play_head) {
            //wrapped around the circular buffer
            write_head += BUFFERLENGTH;
        }
        
        //make sure we don't write too much data
        int samples = min(BUFFERSAFE, play_head + BUFFERSAFE - write_head);
    
        //make sure we also aren't running too fast
        if (samples <= 0) {
            return;
        }
    
    
    if (inst->stop_being_busy) return;
    
    
// START MIXER --------------------------------------------------------------//


    //mixer
    double mix_left;
    double mix_right;
    double mix_normal;
    double pc;
    double pan_final;
    double pitch_final;
    float itd;
    float pitd;
    bool mixer_enabled;
    
    //buffer
    float* data;
    int length;
    
    //looper
    int count;
    double stride;
    double loop_length;
    LooperFunc looper_function;
    
    
    //initialize mixer
        data = inst->sound->buffer;
        length = inst->sound->length;
        pc = inst->play_cursor;

        if (SET_MASTERING) pitch_final = KIND_PITCH[inst->sound->kind] * inst->sound->pitch * inst->pitch;
        else               pitch_final = inst->pitch;
        
        count = max(1, (int)floor(pitch_final / floorpo2(pitch_final / KIND_PRECISION[inst->sound->kind])));
        stride = pitch_final / count;

        mix_normal = (1.0 - sqr(pitch_final / MAX_PITCH)) / count;
        
        pan_final = max(-1.0,min(1.0,KIND_PAN[inst->sound->kind] + inst->sound->pan + inst->pan));
        
        if (SET_PHASE_PAN) itd = pan_final * inst->sound->frequency * ITD_OFFSET;
        else itd = 0;
        
        pitd = inst->pan_itd;
        
        mixer_enabled = (inst->pitch < MAX_PITCH && inst->pitch > -MAX_PITCH && inst->pitch != 0.0 && pc < length-1 && pc >= 0);
    
    
    if (inst->stop_being_busy) return;
    
    
    //initialize filters
        FilterFunc filter_kind[NUM_FILTER_SLOTS];
        Filter* filter_kind_settings[NUM_FILTER_SLOTS];
        
        FilterFunc filter_instance[NUM_FILTER_SLOTS];
        Filter* filter_inst_settings[NUM_FILTER_SLOTS];
        
        REPEAT(i, NUM_FILTER_SLOTS) {
            filter_kind[i] = FILTER_LIST[KIND_FILTER[inst->sound->kind][i]];
            filter_kind_settings[i] = &inst->filter_kind_settings[i];
            filter_initialize(filter_kind_settings[i]);
            
            filter_instance[i] = FILTER_LIST[inst->filter[i]];
            filter_inst_settings[i] = &inst->filter_settings[i];
            filter_initialize(filter_inst_settings[i]);
        }
        
    
    //initialize looper
        //write sentinel sample
        if (inst->looping) {
            data[length] = data[0];
            data[length+1] = data[1];
        } else {
            data[length] = 0;
            data[length+1] = 0;
        }
        
        if (stride >= 0) looper_function = &looper_forward;
        else             looper_function = &looper_backward;
        
        LOOPER_INST = inst;
        LOOPER_A = inst->loop_a;
        LOOPER_B = inst->loop_b;
        LOOPER_LENGTH = inst->loop_b - inst->loop_a;
        LOOPER_BUFLENGTH = length - 1;
        LOOPER_DO = (
            inst->looping && (
                inst->loop_count < inst->loop_c ||
                inst->loop_c == 0
            )
        );
    
    
    if (inst->stop_being_busy) return;


// MIXER CORE ---------------------------------------------------------------//
  
    REPEAT(sample,samples) {
        mix_left = 0;
        mix_right = 0;
        
        if (mixer_enabled) {
            int addr,addr_r;
            float frac;
            
            pitd = approach(pitd, itd, 0.025f);
            
            addr = (
                (int)pc
            ) * 2;
            addr_r = (
                (int)(
                    fmodwrap(pc + pitd - LOOPER_A, LOOPER_LENGTH)
                +   LOOPER_A
                )
            ) * 2;
            
            float old_left = data[addr + 0];
            float old_right = data[addr_r + 1];
            
            float new_left, new_right;
            
            REPEAT(count) {
                new_left = data[addr + 2];
                new_right = data[addr_r + 3];
                
                frac = (float)fmod(pc, 1);
                mix_left += lerp(old_left, new_left, frac);
                mix_right += lerp(old_right, new_right, frac);
                
                old_left = new_left;
                old_right = new_right;
                
                pc += stride;
                
                looper_function(&pc, &mixer_enabled);
                
                addr = (
                    (int)pc
                ) * 2;
                addr_r = (
                    (int)(
                        fmodwrap(pc + pitd - LOOPER_A, LOOPER_LENGTH)
                    +   LOOPER_A
                    )
                ) * 2;
            }
            
            mix_left *= mix_normal;
            mix_right *= mix_normal; 
        }
        
        REPEAT(i, NUM_FILTERS) {
            filter_kind[i](filter_kind_settings[i], &mix_left, &mix_right);
        }
        REPEAT(i, NUM_FILTERS) {
            filter_instance[i](filter_inst_settings[i], &mix_left, &mix_right);
        }
        
        //inst->sample_left  = lerp(mix_left, inst->sample_left, SET_POP_FILTER);
        //inst->sample_right = lerp(mix_right, inst->sample_right, SET_POP_FILTER);
        
        TertiaryBuffer[sample*2 + 0] = (int16_t)(32767 * mix_left);
        TertiaryBuffer[sample*2 + 1] = (int16_t)(32767 * mix_right);
    }
    
    
// END CORE -----------------------------------------------------------------//
    
    
    inst->play_cursor = pc;
    inst->pan_itd = pitd;
    
    test=pitd;
    
    if (pc >= LOOPER_BUFLENGTH || pc < 0) {
        //done writing buffer data; kill instance
        inst->dying = true;
    }
    
    
// END MIXER ----------------------------------------------------------------//
    
    
    if (inst->stop_being_busy) return;
    
    
    //acquire secondary buffer
        void* lock_chunk1;
        DWORD lock_size1;
        void* lock_chunk2;
        DWORD lock_size2;
        
        if (FAILED(inst->buffer->Lock(
            inst->write_cursor*4, //in bytes
            samples*4, //in bytes
            &lock_chunk1, &lock_size1,
            &lock_chunk2, &lock_size2,
            0
        ))) return;
        
        inst->write_cursor = (inst->write_cursor + samples) % BUFFERLENGTH;
    
    
    //copy data to both chunks of secondary buffer
        memcpy(lock_chunk1, TertiaryBuffer, lock_size1);
        //note to future renex: pointer addition is sized!
        //thanks floogle
        if (lock_chunk2 != nullptr) 
            memcpy(lock_chunk2, (char*)TertiaryBuffer + lock_size1, lock_size2);
    
    
    //relinquish secondary buffer
        inst->buffer->Unlock(
            lock_chunk1, lock_size1,
            lock_chunk2, lock_size2
        );
}


//---------------------------------------------------------------------------//