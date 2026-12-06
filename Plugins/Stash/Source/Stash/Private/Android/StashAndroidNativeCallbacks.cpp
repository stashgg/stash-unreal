// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Android JNI callbacks from StashHelper.java (Stash Native 3.0.0)
//
// Each function matches a private static native method in StashHelper.java. They run on the Android
// main thread; UStashBlueprint::Handle* copies the payload and queues the event for the game thread.

#include "StashBlueprint.h"

#if PLATFORM_ANDROID
#include <jni.h>

namespace
{
	/**
	 * Copies a Java string as UTF-16. GetStringUTFChars would return modified UTF-8, which encodes
	 * characters outside the BMP (emoji) as surrogate pairs that a UTF-8 decoder can reject.
	 */
	FString FromJava(JNIEnv* Env, jstring Value)
	{
		FString Result;
		if (Env && Value)
		{
			const jsize Length = Env->GetStringLength(Value);
			if (const jchar* Chars = Env->GetStringChars(Value, nullptr))
			{
				Result = FString(Length, reinterpret_cast<const UTF16CHAR*>(Chars));
				Env->ReleaseStringChars(Value, Chars);
			}
		}
		return Result;
	}

	/** Maps StashNative.ScannerError names to the Blueprint enum. */
	EStashScannerError ScannerErrorFromName(const FString& Name)
	{
		if (Name == TEXT("CAMERA_PERMISSION_DENIED")) return EStashScannerError::CameraPermissionDenied;
		if (Name == TEXT("CAMERA_UNAVAILABLE")) return EStashScannerError::CameraUnavailable;
		if (Name == TEXT("CAMERA_CONFIGURATION_FAILED")) return EStashScannerError::CameraConfigurationFailed;
		if (Name == TEXT("CAMERA_PERMISSION_NOT_DECLARED")) return EStashScannerError::CameraPermissionNotDeclared;
		if (Name == TEXT("SCANNER_UNAVAILABLE")) return EStashScannerError::ScannerUnavailable;
		return EStashScannerError::Unknown;
	}
}

extern "C"
{
	JNIEXPORT void JNICALL Java_com_Plugins_Stash_StashHelper_nativeOnPaymentSuccess(JNIEnv* Env, jclass, jstring Order)
	{
		UStashBlueprint::HandlePaymentSuccess(FromJava(Env, Order));
	}

	JNIEXPORT void JNICALL Java_com_Plugins_Stash_StashHelper_nativeOnPaymentFailure(JNIEnv*, jclass)
	{
		UStashBlueprint::HandlePaymentFailure();
	}

	JNIEXPORT void JNICALL Java_com_Plugins_Stash_StashHelper_nativeOnCardDismissed(JNIEnv*, jclass)
	{
		UStashBlueprint::HandleCardDismissed();
	}

	JNIEXPORT void JNICALL Java_com_Plugins_Stash_StashHelper_nativeOnPageLoaded(JNIEnv*, jclass, jlong LoadTimeMs)
	{
		UStashBlueprint::HandlePageLoaded(static_cast<float>(LoadTimeMs));
	}

	JNIEXPORT void JNICALL Java_com_Plugins_Stash_StashHelper_nativeOnNetworkError(JNIEnv*, jclass)
	{
		UStashBlueprint::HandleNetworkError();
	}

	JNIEXPORT void JNICALL Java_com_Plugins_Stash_StashHelper_nativeOnExternalPayment(JNIEnv* Env, jclass, jstring Url)
	{
		UStashBlueprint::HandleExternalPayment(FromJava(Env, Url));
	}

	JNIEXPORT void JNICALL Java_com_Plugins_Stash_StashHelper_nativeOnBrowserDismissed(JNIEnv*, jclass)
	{
		UStashBlueprint::HandleBrowserDismissed();
	}

	JNIEXPORT void JNICALL Java_com_Plugins_Stash_StashHelper_nativeOnQrCodeScanned(JNIEnv* Env, jclass, jstring Content)
	{
		UStashBlueprint::HandleQrCodeScanned(FromJava(Env, Content));
	}

	JNIEXPORT void JNICALL Java_com_Plugins_Stash_StashHelper_nativeOnScannerDismissed(JNIEnv*, jclass)
	{
		UStashBlueprint::HandleScannerDismissed();
	}

	JNIEXPORT void JNICALL Java_com_Plugins_Stash_StashHelper_nativeOnScannerError(JNIEnv* Env, jclass, jstring Error)
	{
		const FString Name = FromJava(Env, Error);
		UStashBlueprint::HandleScannerError(ScannerErrorFromName(Name), Name);
	}
}
#endif
