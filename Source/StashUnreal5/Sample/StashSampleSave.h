// Copyright Stash. All Rights Reserved.
// Stash Unreal Engine SDK - Sample app state saved on the device (Stash Native 3.0.0)

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"

#include "StashSampleSave.generated.h"

/** A named App ID and ingress secret pair: the bundled Howling Woods test instance, or one entered on the device. */
USTRUCT()
struct FStashSampleInstance
{
	GENERATED_BODY()

	UPROPERTY()
	FString Id;

	UPROPERTY()
	FString Name;

	UPROPERTY()
	FString AppId;

	/** Base64 ingress secret (Studio > Project Settings > API Secrets); the HMAC key. */
	UPROPERTY()
	FString Secret;

	UPROPERTY()
	FString UserId = TEXT("test_user_id");

	UPROPERTY()
	bool bProduction = false;
};

/** Everything the sample keeps between launches: instances and the shop's inventory. */
UCLASS()
class UStashSampleSave : public USaveGame
{
	GENERATED_BODY()

public:
	static const TCHAR* SlotName() { return TEXT("StashSample"); }

	UPROPERTY()
	TArray<FStashSampleInstance> Instances;

	UPROPERTY()
	FString SelectedInstanceId;

	UPROPERTY()
	int32 Gems = 0;

	UPROPERTY()
	int32 Boosters = 0;

	UPROPERTY()
	bool bBattlePass = false;

	UPROPERTY()
	int32 LegendarySets = 0;

	UPROPERTY()
	TArray<FString> OwnedSkins;

	/** Set once the Howling Woods test instance has been added, so a later edit or delete sticks. */
	UPROPERTY()
	bool bSeededTestInstance = false;
};
