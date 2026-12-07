// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview callback URLs from CEF, host-as-path and path forms (Stash Native 3.1.0)

#pragma once

#include "CoreMinimal.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "StashPreviewJsBridge.h"

namespace StashPreviewCallbackUrl
{
	inline FString BuildPreviewCallbackUrl(const FString& Path, const FString& Query = FString())
	{
		FString Url = FString(StashPreviewJsBridge::SchemePrefix) + TEXT("/") + Path;
		if (!Query.IsEmpty())
		{
			Url += TEXT("?") + Query;
		}
		return Url;
	}

	/** Passive callbacks arrive via console.log only, never navigation; the webview must not be reloaded for them. */
	inline bool IsPassiveCallbackPath(const FString& Path)
	{
		return Path == TEXT("keyboardShow") || Path == TEXT("keyboardHide");
	}

	/** URL-decoded value of Key in a query string, or empty. */
	inline FString GetQueryParam(const FString& Query, const TCHAR* Key)
	{
		TArray<FString> Pairs;
		Query.ParseIntoArray(Pairs, TEXT("&"));
		const FString Prefix = FString(Key) + TEXT("=");
		for (const FString& Pair : Pairs)
		{
			if (Pair.StartsWith(Prefix, ESearchCase::CaseSensitive))
			{
				return FGenericPlatformHttp::UrlDecode(Pair.Mid(Prefix.Len()));
			}
		}
		return FString();
	}

	inline bool ParsePreviewCallbackUrl(const FString& Url, FString& OutPath, FString& OutQuery)
	{
		if (!Url.StartsWith(StashPreviewJsBridge::SchemePrefix))
		{
			return false;
		}

		FString Remainder = Url.Mid(FCString::Strlen(StashPreviewJsBridge::SchemePrefix));
		Remainder.TrimStartAndEndInline();
		if (Remainder.IsEmpty())
		{
			return false;
		}

		FString PathPart;
		FString QueryPart;
		if (!Remainder.Split(TEXT("?"), &PathPart, &QueryPart))
		{
			PathPart = Remainder;
			QueryPart.Reset();
		}

		while (PathPart.StartsWith(TEXT("/")))
		{
			PathPart.RemoveAt(0);
		}
		while (PathPart.EndsWith(TEXT("/")))
		{
			PathPart.LeftChopInline(1);
		}

		if (PathPart.IsEmpty())
		{
			return false;
		}

		OutPath = PathPart;
		OutQuery = QueryPart;
		return true;
	}
}
