// Ce que Java appelle (NativeEngine.java). La poignée est un `Phone` : tout vient du fil du moteur, sauf les pédales, la clé, l'avancement et
// l'arrêt du banc, de n'importe lequel. Aucune exception ne remonte à Java : un réglage refusé rend faux.
#include "aaudio_output.hpp"
#include "bench.hpp"

#include <jni.h>

#include <algorithm>
#include <new>
#include <string>

namespace {

using namespace voices;

struct Phone {
    Engine engine;
    AAudioOutput output{engine};
    BenchControl bench;
};

Phone& phoneOf(jlong handle) { return *reinterpret_cast<Phone*>(handle); }

std::string textOf(JNIEnv* env, jstring text) {
    const char* chars = text != nullptr ? env->GetStringUTFChars(text, nullptr) : nullptr;
    if (chars == nullptr) return {};
    std::string out = chars;
    env->ReleaseStringUTFChars(text, chars);
    return out;
}

/** La place de chaque chiffre dans le tableau de `load` : les mêmes constantes dans NativeEngine.java. */
enum LoadIndex {
    kRpm,
    kRedline,
    kSpeed,
    kGear,
    kFlags,
    kShare,
    kMix,
    kMissed,
    kLead,
    kNice,
    kLimiter,
    kSampleRate_,
    kBurst,
    kBuffer,
    kHoles,
    kLowLatency,
    kCars,
    kPerCar, /* puis, par voiture : sa part d'un cœur, son pire bloc (ms), son cœur */
};
constexpr int kCarFields = 3;

}  // namespace

#define PHONE_JNI(type, name) extern "C" JNIEXPORT type JNICALL Java_io_github_wasabules_revforge_voices_NativeEngine_##name

PHONE_JNI(jlong, create)(JNIEnv*, jclass) { return reinterpret_cast<jlong>(new (std::nothrow) Phone()); }

PHONE_JNI(void, destroy)(JNIEnv*, jclass, jlong handle) { delete reinterpret_cast<Phone*>(handle); }

PHONE_JNI(jboolean, configure)
(JNIEnv* env, jclass, jlong handle, jstring preset, jint cars, jint myDetail, jint othersDetail, jboolean threads) {
    const int mine = presetIndex(textOf(env, preset));
    if (mine < 0) return JNI_FALSE;
    Setup setup;
    setup.cars = grid(mine, myDetail, othersDetail);
    setup.count = cars;
    setup.threads = threads == JNI_TRUE;
    return phoneOf(handle).engine.configure(setup) ? JNI_TRUE : JNI_FALSE;
}

PHONE_JNI(jboolean, play)(JNIEnv*, jclass, jlong handle) {
    Phone& phone = phoneOf(handle);
    phone.engine.play();
    return phone.output.open() ? JNI_TRUE : JNI_FALSE;
}

PHONE_JNI(void, pause)(JNIEnv*, jclass, jlong handle) {
    Phone& phone = phoneOf(handle);
    phone.output.close();
    phone.engine.pause();
}

PHONE_JNI(void, pedals)(JNIEnv*, jclass, jlong handle, jfloat throttle, jfloat brake) {
    Controls& controls = phoneOf(handle).engine.controls();
    controls.throttle.store(throttle);
    controls.brake.store(brake);
}

PHONE_JNI(void, key)(JNIEnv*, jclass, jlong handle, jboolean on) {
    Controls& controls = phoneOf(handle).engine.controls();
    controls.ignition.store(on == JNI_TRUE);
    if (on == JNI_TRUE) controls.cranks.fetch_add(1);
}

PHONE_JNI(void, load)(JNIEnv* env, jclass, jlong handle, jdoubleArray out) {
    Phone& phone = phoneOf(handle);
    phone.output.tick();
    const Load load = phone.engine.load();
    const Dials dials = phone.engine.dials();
    const AAudioOutput::Info info = phone.output.info();
    double values[kPerCar + kCarFields * kMaxVoices] = {};
    values[kRpm] = static_cast<double>(dials.rpm);
    values[kRedline] = static_cast<double>(dials.redline);
    values[kSpeed] = static_cast<double>(dials.speedKmh);
    values[kGear] = dials.gear;
    values[kFlags] = dials.flags;
    values[kShare] = load.share;
    values[kMix] = load.mixShare;
    values[kMissed] = load.missed;
    values[kLead] = load.leadFrames;
    values[kNice] = load.nice;
    values[kLimiter] = static_cast<double>(load.limiterGain);
    values[kSampleRate_] = info.sampleRate;
    values[kBurst] = info.burst;
    values[kBuffer] = info.buffer;
    values[kHoles] = info.holes;
    values[kLowLatency] = info.lowLatency ? 1.0 : 0.0;
    values[kCars] = load.count;
    for (int i = 0; i < load.count; ++i) {
        const Load::Car& car = load.cars[static_cast<std::size_t>(i)];
        values[kPerCar + kCarFields * i] = car.share;
        values[kPerCar + kCarFields * i + 1] = car.worstMs;
        values[kPerCar + kCarFields * i + 2] = car.core;
    }
    env->SetDoubleArrayRegion(out, 0, std::min<jsize>(env->GetArrayLength(out), static_cast<jsize>(std::size(values))), values);
}

PHONE_JNI(jstring, bench)(JNIEnv* env, jclass, jlong handle, jstring device, jboolean french) {
    BenchControl& control = phoneOf(handle).bench;
    const BenchResult result = runBench(control);
    if (!result.complete) return nullptr;
    return env->NewStringUTF(report(result, textOf(env, device), french == JNI_TRUE).c_str());
}

/** Avant de demander un banc : l'avancement repart de zéro, et un arrêt demandé ensuite compte, même s'il n'a pas commencé. */
PHONE_JNI(void, benchReset)(JNIEnv*, jclass, jlong handle) {
    phoneOf(handle).bench.progress.store(0.0f);
    phoneOf(handle).bench.cancel.store(false);
}

PHONE_JNI(void, benchCancel)(JNIEnv*, jclass, jlong handle) { phoneOf(handle).bench.cancel.store(true); }

PHONE_JNI(jfloat, benchProgress)(JNIEnv*, jclass, jlong handle) { return phoneOf(handle).bench.progress.load(); }
