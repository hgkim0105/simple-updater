#include <jni.h>

#include "updater/updater.h"

extern "C" JNIEXPORT jlong JNICALL
Java_com_simpleupdater_Updater_nativeCreate(JNIEnv* env, jobject, jstring base, jstring patch,
                                            jstring cdn, jstring pubkey, jstring platform) {
  auto chars = [&](jstring s) { return s ? env->GetStringUTFChars(s, nullptr) : nullptr; };
  auto rel = [&](jstring s, const char* p) {
    if (s && p) env->ReleaseStringUTFChars(s, p);
  };
  const char* b = chars(base);
  const char* p = chars(patch);
  const char* c = chars(cdn);
  const char* k = chars(pubkey);
  const char* pl = chars(platform);
  UpdaterConfig cfg{};
  cfg.base_dir = b;
  cfg.patch_dir = p;
  cfg.cdn_base = c;
  cfg.public_key_hex = k;
  cfg.platform = pl;
  auto* u = updater_create(&cfg);
  rel(base, b);
  rel(patch, p);
  rel(cdn, c);
  rel(pubkey, k);
  rel(platform, pl);
  return reinterpret_cast<jlong>(u);
}

extern "C" JNIEXPORT jint JNICALL Java_com_simpleupdater_Updater_nativeRun(JNIEnv*, jobject,
                                                                           jlong handle) {
  return updater_run(reinterpret_cast<Updater*>(handle), nullptr, nullptr);
}

extern "C" JNIEXPORT void JNICALL Java_com_simpleupdater_Updater_nativeDestroy(JNIEnv*, jobject,
                                                                               jlong handle) {
  updater_destroy(reinterpret_cast<Updater*>(handle));
}
