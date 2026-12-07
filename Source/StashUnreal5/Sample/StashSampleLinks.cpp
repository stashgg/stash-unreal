// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample link generator (Stash Native 3.1.0)

#include "StashSampleLinks.h"

#include "Dom/JsonObject.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Misc/Base64.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include "StashSampleSave.h"

namespace
{
	const TCHAR* ApiBaseTest = TEXT("https://test-api.stash.gg");
	const TCHAR* ApiBaseProd = TEXT("https://api.stash.gg");
	const TCHAR* QuickPayPath = TEXT("/sdk/server/checkout_links/generate_quick_pay_url");
	const TCHAR* AuthenticatedUrlPath = TEXT("/sdk/server/generate_url");

	// SHA-256 (FIPS 180-4). The engine has no portable SHA-256 or HMAC in Core, and the sample needs both on
	// Android, iOS and the editor without extra third-party modules.
	struct FSha256
	{
		uint32 State[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
		uint8 Block[64] = {};
		uint64 Length = 0;
		int32 Used = 0;

		static uint32 Rotr(uint32 X, uint32 N) { return (X >> N) | (X << (32 - N)); }

		void Compress()
		{
			static const uint32 K[64] = {
				0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
				0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
				0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
				0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
				0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
				0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
				0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
				0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
			uint32 W[64];
			for (int32 I = 0; I < 16; ++I)
			{
				W[I] = (uint32(Block[I * 4]) << 24) | (uint32(Block[I * 4 + 1]) << 16) | (uint32(Block[I * 4 + 2]) << 8) | uint32(Block[I * 4 + 3]);
			}
			for (int32 I = 16; I < 64; ++I)
			{
				const uint32 S0 = Rotr(W[I - 15], 7) ^ Rotr(W[I - 15], 18) ^ (W[I - 15] >> 3);
				const uint32 S1 = Rotr(W[I - 2], 17) ^ Rotr(W[I - 2], 19) ^ (W[I - 2] >> 10);
				W[I] = W[I - 16] + S0 + W[I - 7] + S1;
			}
			uint32 A = State[0], B = State[1], C = State[2], D = State[3], E = State[4], F = State[5], G = State[6], H = State[7];
			for (int32 I = 0; I < 64; ++I)
			{
				const uint32 T1 = H + (Rotr(E, 6) ^ Rotr(E, 11) ^ Rotr(E, 25)) + ((E & F) ^ (~E & G)) + K[I] + W[I];
				const uint32 T2 = (Rotr(A, 2) ^ Rotr(A, 13) ^ Rotr(A, 22)) + ((A & B) ^ (A & C) ^ (B & C));
				H = G; G = F; F = E; E = D + T1; D = C; C = B; B = A; A = T1 + T2;
			}
			State[0] += A; State[1] += B; State[2] += C; State[3] += D; State[4] += E; State[5] += F; State[6] += G; State[7] += H;
		}

		void Update(const uint8* Data, int64 Size)
		{
			for (int64 I = 0; I < Size; ++I)
			{
				Block[Used++] = Data[I];
				if (Used == 64)
				{
					Compress();
					Used = 0;
				}
			}
			Length += uint64(Size) * 8;
		}

		void Final(uint8 Out[32])
		{
			const uint64 Bits = Length;
			const uint8 Pad = 0x80;
			Update(&Pad, 1);
			const uint8 Zero = 0;
			while (Used != 56)
			{
				Update(&Zero, 1);
			}
			uint8 LengthBytes[8];
			for (int32 I = 0; I < 8; ++I)
			{
				LengthBytes[I] = uint8(Bits >> (56 - 8 * I));
			}
			Update(LengthBytes, 8);
			for (int32 I = 0; I < 8; ++I)
			{
				Out[I * 4] = uint8(State[I] >> 24);
				Out[I * 4 + 1] = uint8(State[I] >> 16);
				Out[I * 4 + 2] = uint8(State[I] >> 8);
				Out[I * 4 + 3] = uint8(State[I]);
			}
		}
	};

	TArray<uint8> HmacSha256(const TArray<uint8>& Key, const TArray<uint8>& Message)
	{
		uint8 KeyBlock[64] = {};
		if (Key.Num() > 64)
		{
			FSha256 KeyHash;
			KeyHash.Update(Key.GetData(), Key.Num());
			KeyHash.Final(KeyBlock);
		}
		else
		{
			FMemory::Memcpy(KeyBlock, Key.GetData(), Key.Num());
		}
		uint8 Inner[64], Outer[64];
		for (int32 I = 0; I < 64; ++I)
		{
			Inner[I] = KeyBlock[I] ^ 0x36;
			Outer[I] = KeyBlock[I] ^ 0x5c;
		}
		uint8 InnerDigest[32];
		FSha256 InnerHash;
		InnerHash.Update(Inner, 64);
		InnerHash.Update(Message.GetData(), Message.Num());
		InnerHash.Final(InnerDigest);

		TArray<uint8> Result;
		Result.SetNumUninitialized(32);
		FSha256 OuterHash;
		OuterHash.Update(Outer, 64);
		OuterHash.Update(InnerDigest, 32);
		OuterHash.Final(Result.GetData());
		return Result;
	}

	TArray<uint8> Utf8(const FString& Text)
	{
		const FTCHARToUTF8 Converted(*Text);
		return TArray<uint8>(reinterpret_cast<const uint8*>(Converted.Get()), Converted.Length());
	}

	FString Serialize(const TSharedRef<FJsonObject>& Object)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Object, Writer);
		return Out;
	}

	/** POSTs a signed JSON body and hands the response's "url" to OnUrl, on the game thread. */
	void PostSigned(const FStashSampleInstance& Instance, const TCHAR* Path, const FString& Body,
		StashSampleLinks::FOnUrl OnUrl, StashSampleLinks::FOnError OnError)
	{
		FString Header, Error;
		const int64 UnixMs = (FDateTime::UtcNow() - FDateTime(1970, 1, 1)).GetTicks() / ETimespan::TicksPerMillisecond;
		if (!StashSampleLinks::Sign(Instance.AppId, Instance.Secret, Body, UnixMs, Header, Error))
		{
			OnError(Error);
			return;
		}
		const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
		Request->SetURL(FString(Instance.bProduction ? ApiBaseProd : ApiBaseTest) + Path);
		Request->SetVerb(TEXT("POST"));
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetHeader(TEXT("x-stash-hmac-signature"), Header);
		// The exact bytes that were signed.
		Request->SetContent(Utf8(Body));
		Request->OnProcessRequestComplete().BindLambda(
			[OnUrl = MoveTemp(OnUrl), OnError = MoveTemp(OnError)](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
			{
				if (!bConnected || !Response.IsValid())
				{
					OnError(TEXT("No response from the Stash API"));
					return;
				}
				const FString Text = Response->GetContentAsString();
				if (Response->GetResponseCode() < 200 || Response->GetResponseCode() >= 300)
				{
					OnError(FString::Printf(TEXT("%d: %s"), Response->GetResponseCode(), *Text));
					return;
				}
				TSharedPtr<FJsonObject> Json;
				FString Url;
				if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) && Json.IsValid() && Json->TryGetStringField(TEXT("url"), Url) && !Url.IsEmpty())
				{
					OnUrl(Url);
				}
				else
				{
					OnError(FString::Printf(TEXT("Response has no url: %s"), *Text));
				}
			});
		Request->ProcessRequest();
	}
}

bool StashSampleLinks::Sign(const FString& AppId, const FString& SecretBase64, const FString& Body, int64 UnixMs, FString& OutHeader, FString& OutError)
{
	if (AppId.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("Set the App ID (Studio > Project Settings > App details) on the instance");
		return false;
	}
	TArray<uint8> Key;
	if (SecretBase64.TrimStartAndEnd().IsEmpty() || !FBase64::Decode(SecretBase64.TrimStartAndEnd(), Key) || Key.Num() == 0)
	{
		OutError = TEXT("The ingress secret must be the base64 value from Studio > Project Settings > API Secrets");
		return false;
	}
	const FString Stamp = FString::Printf(TEXT("%lld"), UnixMs);
	const TArray<uint8> Mac = HmacSha256(Key, Utf8(Stamp + TEXT(".") + Body));
	OutHeader = FString::Printf(TEXT("v1;%s;%s;%s"), *AppId.TrimStartAndEnd(), *Stamp, *FBase64::Encode(Mac));
	return true;
}

FString StashSampleLinks::CurrentPlatform()
{
#if PLATFORM_IOS
	return TEXT("IOS");
#elif PLATFORM_ANDROID
	return TEXT("ANDROID");
#else
	return FString(FPlatformProperties::IniPlatformName()).ToUpper();
#endif
}

void StashSampleLinks::RequestCheckoutUrl(const FStashSampleInstance& Instance, const FStashQuickPayItem& Item, const FString& Platform,
	FOnUrl OnUrl, FOnError OnError)
{
	const TSharedRef<FJsonObject> ItemJson = MakeShared<FJsonObject>();
	ItemJson->SetStringField(TEXT("id"), Item.Id);
	ItemJson->SetStringField(TEXT("pricePerItem"), Item.PricePerItem);
	ItemJson->SetNumberField(TEXT("quantity"), 1);
	ItemJson->SetStringField(TEXT("imageUrl"), Item.ImageUrl);
	ItemJson->SetStringField(TEXT("name"), Item.Name);
	ItemJson->SetStringField(TEXT("description"), Item.Description);

	const TSharedRef<FJsonObject> User = MakeShared<FJsonObject>();
	User->SetStringField(TEXT("id"), Instance.UserId.IsEmpty() ? TEXT("test_user_id") : Instance.UserId);
	User->SetStringField(TEXT("validatedEmail"), TEXT("test@domain.com"));
	User->SetStringField(TEXT("platform"), Platform);

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("regionCode"), TEXT("USA"));
	Body->SetStringField(TEXT("currency"), TEXT("USD"));
	Body->SetObjectField(TEXT("item"), ItemJson);
	Body->SetObjectField(TEXT("user"), User);
	PostSigned(Instance, QuickPayPath, Serialize(Body), MoveTemp(OnUrl), MoveTemp(OnError));
}

void StashSampleLinks::RequestWebshopUrl(const FStashSampleInstance& Instance, const FString& Target, FOnUrl OnUrl, FOnError OnError)
{
	const TSharedRef<FJsonObject> User = MakeShared<FJsonObject>();
	User->SetStringField(TEXT("id"), Instance.UserId.IsEmpty() ? TEXT("test_user_id") : Instance.UserId);
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetObjectField(TEXT("user"), User);
	Body->SetStringField(TEXT("target"), Target);
	PostSigned(Instance, AuthenticatedUrlPath, Serialize(Body), MoveTemp(OnUrl), MoveTemp(OnError));
}
