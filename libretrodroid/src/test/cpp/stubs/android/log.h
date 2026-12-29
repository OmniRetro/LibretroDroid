#pragma once

enum { ANDROID_LOG_INFO, ANDROID_LOG_WARN, ANDROID_LOG_ERROR, ANDROID_LOG_FATAL };

#define __android_log_print(...) ((void) 0)
