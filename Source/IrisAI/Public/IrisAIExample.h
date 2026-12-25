#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IrisAITypes.h"
#include "IrisAIExample.generated.h"

UENUM(BlueprintType)
enum class EIrisAIExampleWeather : uint8
{
	Clear,
	Rain,
	Storm,
	Fog,
	Snow
};

/** What the example lets the model fill in. */
USTRUCT(BlueprintType)
struct IRISAI_API FIrisAIExampleEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	FString Title;

	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	FString Announcement;

	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	EIrisAIExampleWeather Weather = EIrisAIExampleWeather::Clear;

	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	int32 DurationMinutes = 0;
};

/**
 * Drag this into any level and press Play. It asks for a text, a choice and a struct, one after the other, and shows the
 * answers on screen and in the log. Meant to be read and copied from, not to be used in a game.
 */
UCLASS(meta = (DisplayName = "Iris AI Example"))
class IRISAI_API AIrisAIExample : public AActor
{
	GENERATED_BODY()

public:
	AIrisAIExample();

	/** The model's name on the server. Empty uses the default from the project settings. */
	UPROPERTY(EditAnywhere, Category = "Iris AI")
	FString Model;

	/** What is going on in the game. */
	UPROPERTY(EditAnywhere, Category = "Iris AI", meta = (MultiLine = true))
	FString Situation = TEXT("A trade fleet reached the harbour this morning, and the market is full of people.");

	virtual void BeginPlay() override;

private:
	FIrisAIRequest MakeRequest(const FString& Input) const;
	void AskText();
	void AskChoice();
	void AskStruct();
	void Show(const FString& Line) const;
};
