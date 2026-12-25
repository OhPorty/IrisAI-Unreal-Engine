#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "IrisAIModelComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIrisAIModelEvent, const FString&, Error);

/**
 * Keeps a model loaded for as long as its actor is in the game, so that the first request doesn't have to wait for it. Put
 * it on the game mode, or on whatever needs the model. Several may name the same model; it is loaded once.
 */
UCLASS(ClassGroup = "Iris AI", meta = (BlueprintSpawnableComponent, DisplayName = "Iris AI Model"))
class IRISAI_API UIrisAIModelComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** The model's name on the server. Empty uses the default from the project settings. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Iris AI")
	FString Model;

	/** The model is ready, or can't be loaded if Error isn't empty. */
	UPROPERTY(BlueprintAssignable, Category = "Iris AI")
	FIrisAIModelEvent OnReady;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	bool bOpened = false;
};
