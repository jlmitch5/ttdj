// macOS bench recorder. UA input only. Default pair 1/2, XZ alignment 1/3.
#include <AudioUnit/AudioUnit.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void check(OSStatus status, const char *operation)
{
    if (status) {
        fprintf(stderr, "%s failed (%d)\n", operation, (int)status);
        exit(1);
    }
}
#define CHECK(expr) check((expr), #expr)

static int name_of(AudioObjectID id, UInt32 scope, UInt32 element, char *text, int length)
{
    AudioObjectPropertyAddress key = {
        element ? kAudioObjectPropertyElementName : kAudioObjectPropertyName, scope, element
    };
    CFStringRef name = NULL;
    UInt32 bytes = sizeof name;
    if (AudioObjectGetPropertyData(id, &key, 0, NULL, &bytes, &name) || !name) return 0;
    int ok = CFStringGetCString(name, text, length, kCFStringEncodingUTF8);
    CFRelease(name);
    return ok;
}

static AudioDeviceID apollo(const SInt32 map[2])
{
    AudioObjectPropertyAddress key = {kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, 0};
    AudioDeviceID devices[128], match = kAudioObjectUnknown;
    UInt32 bytes = sizeof devices;
    CHECK(AudioObjectGetPropertyData(kAudioObjectSystemObject, &key, 0, NULL, &bytes, devices));
    for (unsigned i = 0; i < bytes / sizeof devices[0]; ++i) {
        char name[256];
        if (name_of(devices[i], key.mScope, 0, name, sizeof name) &&
            !strcmp(name, "Universal Audio Thunderbolt")) {
            if (match != kAudioObjectUnknown) check(-1, "ambiguous UA device");
            match = devices[i];
        }
    }
    if (match == kAudioObjectUnknown) check(-1, "UA Thunderbolt unavailable");
    Float64 rate;
    bytes = sizeof rate;
    key.mSelector = kAudioDevicePropertyNominalSampleRate;
    CHECK(AudioObjectGetPropertyData(match, &key, 0, NULL, &bytes, &rate));
    printf("Universal Audio Thunderbolt, %.0f Hz\n", rate);
    if (rate != 44100) check(-1, "expected 44100 Hz");
    for (unsigned channel = 0; channel < 2; ++channel) {
        unsigned i = map[channel] + 1;
        char label[128];
        int ok = name_of(match, kAudioDevicePropertyScopeInput, i, label, sizeof label);
        printf("Input %u: %s\n", i, ok ? label : "(unlabelled)");
    }
    return match;
}

enum { RATE = 44100, SLICE = 8192 };
static AudioUnit unit;
static float scratch[SLICE * 2], *samples;
static UInt32 target;
static atomic_uint count;
static atomic_int error;
static double next_sample;

static OSStatus capture(void *context, AudioUnitRenderActionFlags *flags,
                        const AudioTimeStamp *time, UInt32 bus, UInt32 n, AudioBufferList *unused)
{
    (void)context; (void)bus; (void)unused;
    UInt32 offset = atomic_load(&count);
    if (offset >= target || atomic_load(&error)) return noErr;
    if (n > SLICE || !(time->mFlags & kAudioTimeStampSampleTimeValid) ||
        (offset && time->mSampleTime != next_sample)) {
        atomic_store(&error, -1);
        return noErr;
    }
    AudioBufferList list = { .mNumberBuffers = 1, .mBuffers = {{2, n * 8, scratch}} };
    OSStatus status = AudioUnitRender(unit, flags, time, 1, n, &list);
    if (status || list.mBuffers[0].mDataByteSize != n * 8) {
        atomic_store(&error, status ? status : -2);
        return noErr;
    }
    next_sample = time->mSampleTime + n;
    if (n > target - offset) n = target - offset;
    memcpy(samples + 2 * offset, scratch, n * 8);
    atomic_store(&count, offset + n);
    return noErr;
}

int main(int argc, char **argv)
{
    if (argc != 2 && argc != 4) return 2;
    SInt32 map[] = {0, 1};
    if (argc == 2) {
        if (!strcmp(argv[1], "--probe-1-3")) map[1] = 2;
        else if (strcmp(argv[1], "--probe")) return 2;
        apollo(map);
        return 0;
    }
    if (!strcmp(argv[1], "--capture-1-3")) map[1] = 2;
    else if (strcmp(argv[1], "--capture")) return 2;
    int seconds = atoi(argv[2]);
    if (seconds < 1 || seconds > 70) return 2;
    AudioDeviceID device = apollo(map);
    target = RATE * seconds;
    samples = calloc(target, 8);
    if (!samples) return 1;
    umask(077);
    FILE *file = fopen(argv[3], "wbx");
    if (!file) { perror(argv[3]); return 1; }
    AudioComponentDescription desc = {kAudioUnitType_Output, kAudioUnitSubType_HALOutput,
                                      kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponent component = AudioComponentFindNext(NULL, &desc);
    if (!component) return 1;
    CHECK(AudioComponentInstanceNew(component, &unit));
    UInt32 on = 1, off = 0;
    CHECK(AudioUnitSetProperty(unit, kAudioOutputUnitProperty_EnableIO, kAudioUnitScope_Input, 1, &on, sizeof on));
    CHECK(AudioUnitSetProperty(unit, kAudioOutputUnitProperty_EnableIO, kAudioUnitScope_Output, 0, &off, sizeof off));
    CHECK(AudioUnitSetProperty(unit, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0, &device, sizeof device));
    AudioStreamBasicDescription format = {
        RATE, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked, 8, 1, 8, 2, 32, 0
    };
    CHECK(AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 1, &format, sizeof format));
    CHECK(AudioUnitSetProperty(unit, kAudioOutputUnitProperty_ChannelMap, kAudioUnitScope_Output, 1, map, sizeof map));
    AURenderCallbackStruct callback = {capture, NULL};
    CHECK(AudioUnitSetProperty(unit, kAudioOutputUnitProperty_SetInputCallback, kAudioUnitScope_Global, 0, &callback, sizeof callback));
    CHECK(AudioUnitInitialize(unit));
    CHECK(AudioOutputUnitStart(unit));
    for (int i = 0; i < 500 && !atomic_load(&count) && !atomic_load(&error); ++i) usleep(10000);
    if (atomic_load(&count) && !atomic_load(&error)) {
        puts("CAPTURE READY");
        fflush(stdout);
        for (int i = 0; i < (seconds+2)*100 && atomic_load(&count) < target && !atomic_load(&error); ++i)
            usleep(10000);
    }
    CHECK(AudioOutputUnitStop(unit));
    CHECK(AudioUnitUninitialize(unit));
    CHECK(AudioComponentInstanceDispose(unit));
    check(atomic_load(&error), "input discontinuity or render");
    if (atomic_load(&count) != target) check(-1, "incomplete recording");
    if (fwrite(samples, 8, target, file) != target || fclose(file)) return 1;
    printf("Saved %u continuous stereo frames\n", target);
    free(samples);
    return 0;
}
