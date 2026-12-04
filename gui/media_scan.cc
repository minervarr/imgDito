#include "media_scan.hh"

#if defined(__ANDROID__)
#include <android_native_app_glue.h>
#include "jni_util.hh"  // vk_canvas platform/android: env_for, check_exc

void scanMedia(void* nativeApp, const std::vector<std::string>& paths) {
    auto* app = static_cast<android_app*>(nativeApp);
    if (!app || paths.empty()) return;
    using namespace vce::platform::jni;
    JNIEnv* env = env_for(app);
    if (!env) return;
    jclass cls = env->FindClass("android/media/MediaScannerConnection");
    if (check_exc(env, "FindClass MediaScannerConnection") || !cls) return;
    jmethodID scan = env->GetStaticMethodID(cls, "scanFile",
        "(Landroid/content/Context;[Ljava/lang/String;[Ljava/lang/String;"
        "Landroid/media/MediaScannerConnection$OnScanCompletedListener;)V");
    if (!check_exc(env, "GetStaticMethodID scanFile") && scan) {
        jclass str = env->FindClass("java/lang/String");
        jobjectArray arr = env->NewObjectArray(jsize(paths.size()), str, nullptr);
        for (size_t i = 0; i < paths.size(); ++i) {
            jstring s = env->NewStringUTF(paths[i].c_str());
            env->SetObjectArrayElement(arr, jsize(i), s);
            env->DeleteLocalRef(s);
        }
        env->CallStaticVoidMethod(cls, scan, app->activity->clazz, arr, static_cast<jobjectArray>(nullptr),
                                  static_cast<jobject>(nullptr));
        check_exc(env, "scanFile");
        env->DeleteLocalRef(arr);
        env->DeleteLocalRef(str);
    }
    env->DeleteLocalRef(cls);
}
#else
void scanMedia(void*, const std::vector<std::string>&) {}
#endif
