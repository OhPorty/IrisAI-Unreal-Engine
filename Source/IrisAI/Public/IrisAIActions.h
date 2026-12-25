#pragma once

#include "CoreMinimal.h"
#include "Engine/CancellableAsyncAction.h"
#include "IrisAITypes.h"
#include "StructUtils/InstancedStruct.h"
#include "UObject/WeakObjectPtr.h"
#include "IrisAIActions.generated.h"

class UIrisAISubsystem;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIrisAIAskEvent, const FString&, NewText, const FIrisAIResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FIrisAIStructEvent, const FInstancedStruct&, Answer, const FIrisAIResult&, Result);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIrisAIModelActionEvent, const FString&, Error);

/** Blueprint node: Ask Iris. */
UCLASS(meta = (ExposedAsyncProxy = AsyncAction))
class IRISAI_API UIrisAIAskAction : public UCancellableAsyncAction
{
	GENERATED_BODY()

public:
	/** Asks for text, or for one of the request's Choices. Cancel on the returned object ends it without further events. */
	UFUNCTION(BlueprintCallable, Category = "Iris AI", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContext", DisplayName = "Ask Iris"))
	static UIrisAIAskAction* AskIris(UObject* WorldContext, const FIrisAIRequest& Request);

	/** For each piece of text, as soon as it is written. Result.Text holds everything so far. */
	UPROPERTY(BlueprintAssignable, Category = "Iris AI")
	FIrisAIAskEvent OnText;

	/** Result.Text is the whole answer. Result.End says whether it was cut off. */
	UPROPERTY(BlueprintAssignable, Category = "Iris AI")
	FIrisAIAskEvent OnDone;

	/** Result.Error says why. */
	UPROPERTY(BlueprintAssignable, Category = "Iris AI")
	FIrisAIAskEvent OnFailed;

	virtual void Activate() override;
	virtual void Cancel() override;

private:
	FIrisAIRequest Asked;

	TWeakObjectPtr<UIrisAISubsystem> Iris;
	FIrisAIResult SoFar;
	int64 Id = 0;
};

/** Blueprint node: Ask Iris for Struct. */
UCLASS(meta = (ExposedAsyncProxy = AsyncAction))
class IRISAI_API UIrisAIAskStructAction : public UCancellableAsyncAction
{
	GENERATED_BODY()

public:
	/** Asks for a filled-in struct. Read the answer with Get Instanced Struct Value. Limit fields with the request's FieldRules. */
	UFUNCTION(BlueprintCallable, Category = "Iris AI", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContext", DisplayName = "Ask Iris for Struct"))
	static UIrisAIAskStructAction* AskIrisForStruct(UObject* WorldContext, UScriptStruct* Struct, const FIrisAIRequest& Request);

	UPROPERTY(BlueprintAssignable, Category = "Iris AI")
	FIrisAIStructEvent OnDone;

	/** Result.Error says why. */
	UPROPERTY(BlueprintAssignable, Category = "Iris AI")
	FIrisAIStructEvent OnFailed;

	virtual void Activate() override;
	virtual void Cancel() override;

private:
	FIrisAIRequest Asked;

	UPROPERTY()
	TObjectPtr<UScriptStruct> AnswerType;

	TWeakObjectPtr<UIrisAISubsystem> Iris;
	int64 Id = 0;
};

/** Blueprint nodes: Open Iris Model and Bake Iris Instructions. */
UCLASS(meta = (ExposedAsyncProxy = AsyncAction))
class IRISAI_API UIrisAIModelAction : public UCancellableAsyncAction
{
	GENERATED_BODY()

public:
	/** Loads a model and keeps it loaded until Close Iris Model. The Iris AI Model component does both by itself. */
	UFUNCTION(BlueprintCallable, Category = "Iris AI", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContext", DisplayName = "Open Iris Model"))
	static UIrisAIModelAction* OpenIrisModel(UObject* WorldContext, const FString& Model);

	/**
	 * Lets the server read the request's instructions now and keep the result on its disk, under this name, so that later
	 * requests with the same instructions start faster. Give the struct if you will ask for one, or leave it empty.
	 */
	UFUNCTION(BlueprintCallable, Category = "Iris AI", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContext", DisplayName = "Bake Iris Instructions"))
	static UIrisAIModelAction* BakeIrisInstructions(UObject* WorldContext, const FString& Name, UScriptStruct* Struct, const FIrisAIRequest& Request);

	UFUNCTION(BlueprintCallable, Category = "Iris AI", meta = (WorldContext = "WorldContext", DisplayName = "Close Iris Model"))
	static void CloseIrisModel(UObject* WorldContext, const FString& Model);

	UPROPERTY(BlueprintAssignable, Category = "Iris AI")
	FIrisAIModelActionEvent OnDone;

	UPROPERTY(BlueprintAssignable, Category = "Iris AI")
	FIrisAIModelActionEvent OnFailed;

	virtual void Activate() override;

private:
	void End(const FString& Error);

	FIrisAIRequest Asked;

	TWeakObjectPtr<UIrisAISubsystem> Iris;
	FString BakeName;
	bool bBake = false;
};
