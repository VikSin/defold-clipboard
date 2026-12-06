#include <dmsdk/sdk.h>
#include "clipboard_private.h"

#if defined(DM_PLATFORM_ANDROID)

#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

static JNIEnv* Attach()
{
	JNIEnv* env;
	JavaVM* vm = dmGraphics::GetNativeAndroidJavaVM();
	vm->AttachCurrentThread(&env, NULL);
	return env;
}

static bool Detach(JNIEnv* env)
{
	bool exception = (bool) env->ExceptionCheck();
	env->ExceptionClear();
	JavaVM* vm = dmGraphics::GetNativeAndroidJavaVM();
	vm->DetachCurrentThread();
	return !exception;
}

namespace {
	struct AttachScope {
		JNIEnv* m_Env;
		AttachScope() : m_Env(Attach()) {
		}
		~AttachScope() {
			Detach(m_Env);
		}
	};
}

static jclass GetClass(JNIEnv* env, const char* classname)
{
	jclass activity_class = env->FindClass("android/app/NativeActivity");
	jmethodID get_class_loader = env->GetMethodID(activity_class,"getClassLoader", "()Ljava/lang/ClassLoader;");
	jobject cls = env->CallObjectMethod(dmGraphics::GetNativeAndroidActivity(), get_class_loader);
	jclass class_loader = env->FindClass("java/lang/ClassLoader");
	jmethodID find_class = env->GetMethodID(class_loader, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");

	jstring str_class_name = env->NewStringUTF(classname);
	jclass outcls = (jclass)env->CallObjectMethod(cls, find_class, str_class_name);
	env->DeleteLocalRef(str_class_name);
	return outcls;
}

static jclass GetClipboardClass(JNIEnv* env)
{
	return GetClass(env, "com.britzl.defold.clipboard.ClipboardExtension");
}

void clipboard_to_clipboard(const char* text) {
	// prepare JNI
	AttachScope attachscope;
	JNIEnv* env = attachscope.m_Env;
	jclass cls = GetClipboardClass(env);

	// call method
	jmethodID to_clipboard = env->GetStaticMethodID(cls, "ToClipboard", "(Landroid/app/Activity;Ljava/lang/String;)V");
	jstring value = env->NewStringUTF(text ? text : "");
	env->CallStaticVoidMethod(cls, to_clipboard, dmGraphics::GetNativeAndroidActivity(), value);
	env->DeleteLocalRef(value);
}

const char* clipboard_from_clipboard() {
	// prepare JNI
	AttachScope attachscope;
	JNIEnv* env = attachscope.m_Env;
	jclass cls = GetClipboardClass(env);

	// call method
	jmethodID from_clipboard = env->GetStaticMethodID(cls, "FromClipboard", "(Landroid/app/Activity;)Ljava/lang/String;");
	jstring s = (jstring)env->CallStaticObjectMethod(cls, from_clipboard, dmGraphics::GetNativeAndroidActivity());

	static std::string cached;
	if (!s) {
		cached.clear();
		return cached.c_str();
	}

	const char* str = env->GetStringUTFChars(s, 0);
	if (str) {
		cached.assign(str);
		env->ReleaseStringUTFChars(s, str);
	} else {
		cached.clear();
	}
	env->DeleteLocalRef(s);
	return cached.c_str();
}

bool clipboard_has_image() {
	AttachScope attachscope;
	JNIEnv* env = attachscope.m_Env;
	jclass cls = GetClipboardClass(env);

	jmethodID has_image = env->GetStaticMethodID(cls, "HasImage", "(Landroid/app/Activity;)Z");
	jboolean result = env->CallStaticBooleanMethod(cls, has_image, dmGraphics::GetNativeAndroidActivity());
	return result == JNI_TRUE;
}

bool clipboard_from_clipboard_image(unsigned char** out_rgba, int* out_width, int* out_height) {
	if (!out_rgba || !out_width || !out_height) {
		return false;
	}
	*out_rgba = 0;
	*out_width = 0;
	*out_height = 0;

	AttachScope attachscope;
	JNIEnv* env = attachscope.m_Env;
	jclass cls = GetClipboardClass(env);

	jmethodID from_image = env->GetStaticMethodID(cls, "FromClipboardImage", "(Landroid/app/Activity;)[B");
	jbyteArray array = (jbyteArray)env->CallStaticObjectMethod(cls, from_image, dmGraphics::GetNativeAndroidActivity());
	if (!array) {
		return false;
	}

	const jsize length = env->GetArrayLength(array);
	if (length < 8) {
		env->DeleteLocalRef(array);
		return false;
	}

	jbyte* bytes = env->GetByteArrayElements(array, 0);
	if (!bytes) {
		env->DeleteLocalRef(array);
		return false;
	}

	const unsigned char* data = (const unsigned char*)bytes;
	const uint32_t width = ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) | ((uint32_t)data[2] << 8) | (uint32_t)data[3];
	const uint32_t height = ((uint32_t)data[4] << 24) | ((uint32_t)data[5] << 16) | ((uint32_t)data[6] << 8) | (uint32_t)data[7];

	bool success = false;
	if (width > 0 && height > 0 && width <= INT_MAX && height <= INT_MAX) {
		const unsigned long long pixel_count = (unsigned long long)width * (unsigned long long)height;
		if (pixel_count <= (unsigned long long)((INT_MAX - 8) / 4) &&
			(jsize)(8 + pixel_count * 4) == length) {
			const size_t size = (size_t)pixel_count * 4;
			unsigned char* rgba = (unsigned char*)malloc(size);
			if (rgba) {
				memcpy(rgba, data + 8, size);
				*out_rgba = rgba;
				*out_width = (int)width;
				*out_height = (int)height;
				success = true;
			}
		}
	}

	env->ReleaseByteArrayElements(array, bytes, JNI_ABORT);
	env->DeleteLocalRef(array);
	return success;
}

void clipboard_to_clipboard_image(const unsigned char* rgba, int width, int height) {
	if (!rgba || width <= 0 || height <= 0) {
		return;
	}

	const unsigned long long pixel_count = (unsigned long long)width * (unsigned long long)height;
	if (pixel_count > (unsigned long long)(INT_MAX / 4)) {
		dmLogWarning("clipboard: image is too large to copy");
		return;
	}
	const jsize size = (jsize)(pixel_count * 4);

	AttachScope attachscope;
	JNIEnv* env = attachscope.m_Env;
	jclass cls = GetClipboardClass(env);

	jmethodID to_image = env->GetStaticMethodID(cls, "ToClipboardImage", "(Landroid/app/Activity;[BII)V");
	jbyteArray bytes = env->NewByteArray(size);
	if (!bytes) {
		return;
	}
	env->SetByteArrayRegion(bytes, 0, size, (const jbyte*)rgba);
	env->CallStaticVoidMethod(cls, to_image, dmGraphics::GetNativeAndroidActivity(), bytes, width, height);
	env->DeleteLocalRef(bytes);
}

#endif
