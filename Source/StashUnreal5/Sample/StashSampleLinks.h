// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample link generator (Stash Native 3.1.0)

#pragma once

#include "CoreMinimal.h"

struct FStashSampleInstance;

/** The item a quick pay checkout link sells. */
struct FStashQuickPayItem
{
	FString Id = TEXT("test_item_id");
	FString Name = TEXT("Test Item");
	FString Description = TEXT("A description of the test item");
	FString PricePerItem = TEXT("0.99");
	FString ImageUrl = TEXT("https://storage.googleapis.com/stash_assets/stash_logo_128.png");
};

/**
 * Requests checkout and webshop URLs from the Stash API, signed with the instance's ingress secret
 * (x-stash-hmac-signature: v1;{appId};{unixMs};{base64 HMAC-SHA256 over "{unixMs}.{body}"}).
 *
 * Sample only: in a real game the backend creates these links, and the ingress secret never ships in a client.
 * See https://docs.stash.gg/guides/get-started/stash-api-keys/overview
 */
namespace StashSampleLinks
{
	using FOnUrl = TFunction<void(const FString& Url)>;
	using FOnError = TFunction<void(const FString& Error)>;

	/** Quick pay checkout link. See https://docs.stash.gg/api/server-quickpay/GenerateQuickPayUrl */
	void RequestCheckoutUrl(const FStashSampleInstance& Instance, const FStashQuickPayItem& Item, const FString& Platform,
		FOnUrl OnUrl, FOnError OnError);

	/** Pre-authenticated webshop link. Target: DEFAULT, HOME, LOYALTY, ROOT or STORE. See https://docs.stash.gg/api/server-urls/GenerateAuthenticatedUrl */
	void RequestWebshopUrl(const FStashSampleInstance& Instance, const FString& Target, FOnUrl OnUrl, FOnError OnError);

	/** Purchase platform reported in quick pay requests: IOS, ANDROID, or the desktop platform name. */
	FString CurrentPlatform();

	/** The signature header value; exposed for tests. */
	bool Sign(const FString& AppId, const FString& SecretBase64, const FString& Body, int64 UnixMs, FString& OutHeader, FString& OutError);
}
