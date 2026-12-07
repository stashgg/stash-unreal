// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Editor preview: linking code from simulated QR content (Stash Native 3.1.0)

#pragma once

#include "CoreMinimal.h"
#include "Containers/StringConv.h"

/**
 * Reads the linking code from a webshop QR code the way the native scanner does (StashLinkingCode on
 * Android, StashNativeLinkingCode on iOS), so the preview's simulated scan fires On Qr Code Scanned
 * only for linking codes. The shop shows the URL of its linking page, for example
 * https://hub.example.com/verify-custom-login?redirect=game%3A%2F%2Flogin%3Fcode%3Dabc%3D, and the
 * page opens the game's deep link game://login?code=abc=. Either form yields abc=. Query values are
 * percent-decoded without turning '+' into a space: codes are base64 text.
 */
namespace StashPreviewLinkingCode
{
	namespace Detail
	{
		inline bool IsAsciiLetter(TCHAR C)
		{
			return (C >= TEXT('a') && C <= TEXT('z')) || (C >= TEXT('A') && C <= TEXT('Z'));
		}

		/** Lowercased scheme of an absolute URL (RFC 3986), or empty when the text has none. */
		inline FString Scheme(const FString& Url)
		{
			int32 Colon = INDEX_NONE;
			if (!Url.FindChar(TEXT(':'), Colon) || Colon <= 0 || !IsAsciiLetter(Url[0]))
			{
				return FString();
			}
			for (int32 Index = 1; Index < Colon; ++Index)
			{
				const TCHAR C = Url[Index];
				if (!IsAsciiLetter(C) && !(C >= TEXT('0') && C <= TEXT('9')) && C != TEXT('+') && C != TEXT('-') && C != TEXT('.'))
				{
					return FString();
				}
			}
			return Url.Left(Colon).ToLower();
		}

		inline FString WithoutFragment(const FString& Url)
		{
			int32 Hash = INDEX_NONE;
			return Url.FindChar(TEXT('#'), Hash) ? Url.Left(Hash) : Url;
		}

		inline FString WithoutQuery(const FString& Url)
		{
			const FString Rest = WithoutFragment(Url);
			int32 Query = INDEX_NONE;
			return Rest.FindChar(TEXT('?'), Query) ? Rest.Left(Query) : Rest;
		}

		inline int32 HexValue(TCHAR C)
		{
			if (C >= TEXT('0') && C <= TEXT('9')) return C - TEXT('0');
			if (C >= TEXT('a') && C <= TEXT('f')) return C - TEXT('a') + 10;
			if (C >= TEXT('A') && C <= TEXT('F')) return C - TEXT('A') + 10;
			return -1;
		}

		/** Strict UTF-8 check: no overlong forms, surrogates or code points above U+10FFFF, like Java's REPORT decoder. */
		inline bool IsValidUtf8(const TArray<uint8>& Bytes)
		{
			int32 Index = 0;
			while (Index < Bytes.Num())
			{
				const uint8 Lead = Bytes[Index];
				int32 Length = 0;
				uint32 CodePoint = 0;
				uint32 Minimum = 0;
				if (Lead < 0x80) { ++Index; continue; }
				else if ((Lead & 0xE0) == 0xC0) { Length = 2; CodePoint = Lead & 0x1F; Minimum = 0x80; }
				else if ((Lead & 0xF0) == 0xE0) { Length = 3; CodePoint = Lead & 0x0F; Minimum = 0x800; }
				else if ((Lead & 0xF8) == 0xF0) { Length = 4; CodePoint = Lead & 0x07; Minimum = 0x10000; }
				else { return false; }
				if (Index + Length > Bytes.Num())
				{
					return false;
				}
				for (int32 Offset = 1; Offset < Length; ++Offset)
				{
					const uint8 Next = Bytes[Index + Offset];
					if ((Next & 0xC0) != 0x80)
					{
						return false;
					}
					CodePoint = (CodePoint << 6) | (Next & 0x3F);
				}
				if (CodePoint < Minimum || CodePoint > 0x10FFFF || (CodePoint >= 0xD800 && CodePoint <= 0xDFFF))
				{
					return false;
				}
				Index += Length;
			}
			return true;
		}

		/** Decodes %XX escapes as UTF-8. False for a malformed escape or invalid UTF-8. */
		inline bool PercentDecode(const FString& Value, FString& OutDecoded)
		{
			int32 Percent = INDEX_NONE;
			if (!Value.FindChar(TEXT('%'), Percent))
			{
				OutDecoded = Value;
				return true;
			}
			TArray<uint8> Bytes;
			int32 RunStart = 0;
			const auto AppendRun = [&Bytes, &Value](int32 Start, int32 End)
			{
				if (End > Start)
				{
					const FTCHARToUTF8 Utf8(*Value.Mid(Start, End - Start));
					Bytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length());
				}
			};
			for (int32 Index = 0; Index < Value.Len(); ++Index)
			{
				if (Value[Index] != TEXT('%'))
				{
					continue;
				}
				AppendRun(RunStart, Index);
				if (Index + 2 >= Value.Len())
				{
					return false;
				}
				const int32 High = HexValue(Value[Index + 1]);
				const int32 Low = HexValue(Value[Index + 2]);
				if (High < 0 || Low < 0)
				{
					return false;
				}
				Bytes.Add(static_cast<uint8>(High * 16 + Low));
				Index += 2;
				RunStart = Index + 1;
			}
			AppendRun(RunStart, Value.Len());
			if (!IsValidUtf8(Bytes))
			{
				return false;
			}
			const auto Text = StringCast<TCHAR>(reinterpret_cast<const UTF8CHAR*>(Bytes.GetData()), Bytes.Num());
			OutDecoded = FString(Text.Length(), Text.Get());
			return true;
		}

		/** The first decoded value of Name in the URL's query. False if absent or malformed. */
		inline bool QueryValue(const FString& Url, const TCHAR* Name, FString& OutValue)
		{
			const FString Rest = WithoutFragment(Url);
			int32 Start = INDEX_NONE;
			if (!Rest.FindChar(TEXT('?'), Start))
			{
				return false;
			}
			TArray<FString> Pairs;
			Rest.Mid(Start + 1).ParseIntoArray(Pairs, TEXT("&"), /*InCullEmpty*/ false);
			for (const FString& Pair : Pairs)
			{
				int32 Equals = INDEX_NONE;
				const bool bHasValue = Pair.FindChar(TEXT('='), Equals);
				FString Key;
				if (!PercentDecode(bHasValue ? Pair.Left(Equals) : Pair, Key) || !Key.Equals(Name, ESearchCase::CaseSensitive))
				{
					continue;
				}
				if (!bHasValue)
				{
					OutValue.Reset();
					return true;
				}
				return PercentDecode(Pair.Mid(Equals + 1), OutValue);
			}
			return false;
		}

		/**
		 * Native rejects codes with whitespace, control or format characters (Java's Character
		 * categories). The editor checks the ranges that occur in practice.
		 */
		inline bool IsCode(const FString& Code)
		{
			if (Code.IsEmpty())
			{
				return false;
			}
			for (const TCHAR C : Code)
			{
				const uint32 U = static_cast<uint32>(C);
				if (U <= 0x20 || (U >= 0x7F && U <= 0xA0) || U == 0xAD || (U >= 0x0600 && U <= 0x0605) || U == 0x061C
					|| U == 0x06DD || U == 0x070F || U == 0x1680 || U == 0x180E || (U >= 0x2000 && U <= 0x200F)
					|| (U >= 0x2028 && U <= 0x202F) || (U >= 0x205F && U <= 0x206F) || U == 0x3000 || U == 0xFEFF
					|| (U >= 0xFFF9 && U <= 0xFFFB))
				{
					return false;
				}
			}
			return true;
		}

		inline bool CodeFromDeepLink(const FString& Link, FString& OutCode)
		{
			FString Code;
			if (!QueryValue(Link, TEXT("code"), Code) || !IsCode(Code))
			{
				return false;
			}
			OutCode = MoveTemp(Code);
			return true;
		}
	}

	/** True with the linking code when Content is a webshop linking QR code (linking page URL or deep link). */
	inline bool FromContent(const FString& Content, FString& OutCode)
	{
		const FString Text = Content.TrimStartAndEnd();
		const FString UrlScheme = Detail::Scheme(Text);
		if (UrlScheme.IsEmpty())
		{
			return false;
		}
		if (UrlScheme != TEXT("http") && UrlScheme != TEXT("https"))
		{
			// The game's deep link itself, as the linking page would open it.
			return Detail::CodeFromDeepLink(Text, OutCode);
		}
		if (Text.Mid(UrlScheme.Len() + 1, 2) != TEXT("//"))
		{
			return false;
		}
		const FString Path = Detail::WithoutQuery(Text.Mid(UrlScheme.Len() + 3));
		int32 Slash = INDEX_NONE;
		if (!Path.FindLastChar(TEXT('/'), Slash) || !Path.Mid(Slash + 1).Equals(TEXT("verify-custom-login"), ESearchCase::IgnoreCase))
		{
			return false;
		}
		FString Redirect;
		if (!Detail::QueryValue(Text, TEXT("redirect"), Redirect) || Detail::Scheme(Redirect).IsEmpty())
		{
			return false;
		}
		return Detail::CodeFromDeepLink(Redirect, OutCode);
	}
}
