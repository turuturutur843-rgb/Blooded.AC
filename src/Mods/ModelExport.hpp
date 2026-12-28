#pragma once

#include <jni.h>

#include <string>

namespace BloodedVR::ModelExport {
    void UseJava(JavaVM* vm, JNIEnv* env);
    bool Supported();
    void Start();
    void Tick();
}
