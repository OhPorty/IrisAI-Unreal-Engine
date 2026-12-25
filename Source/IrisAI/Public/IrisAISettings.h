#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "IrisAISettings.generated.h"

/** Project Settings > Plugins > Iris AI. These end up in the packaged game, so there is deliberately no field for the access token. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Iris AI"))
class IRISAI_API UIrisAISettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Where the Iris server is. ws:// is fine on the same machine; use wss:// otherwise. */
	UPROPERTY(Config, EditAnywhere, Category = "Server")
	FString Url = TEXT("ws://127.0.0.1:7878");

	/** Used by requests that name no model. */
	UPROPERTY(Config, EditAnywhere, Category = "Server")
	FString DefaultModel;

	/** Requests fail if there is no connection after this many seconds. */
	UPROPERTY(Config, EditAnywhere, Category = "Server", meta = (ClampMin = "1"))
	float ConnectTimeout = 10.f;

	/**
	 * Lets players' machines that joined a multiplayer game talk to Iris themselves. Off, only the dedicated server, the
	 * host, or a single-player game does, and it decides what players may ask for and see.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Security")
	bool bAllowClients = false;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
