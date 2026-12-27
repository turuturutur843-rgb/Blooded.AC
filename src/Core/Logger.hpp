#pragma once

#include <android/log.h>
#include <string>

namespace BloodedVR::Logger {
    enum class Level { Info, Error };

    inline std::string& CheckpointValue() {
        static std::string value;
        return value;
    }

    inline void SetCheckpoint(const char* checkpoint) {
        CheckpointValue() = checkpoint ? checkpoint : "";
        __android_log_print(ANDROID_LOG_DEBUG, "Blooded.AC", "checkpoint: %s", CheckpointValue().c_str());
    }

    inline void Write(Level level, const char* source, const std::string& message) {
        const int priority = level == Level::Error ? ANDROID_LOG_ERROR : ANDROID_LOG_INFO;
        __android_log_print(priority, "Blooded.AC", "%s: %s", source ? source : "Core", message.c_str());
    }
}
