#pragma once

#include "CoreMinimal.h"
#include "IrisAIClient.h"
#include "IrisAISchema.h"
#include "IrisAITypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Templates/SharedPointer.h"
#include "UObject/WeakObjectPtr.h"
#include "IrisAISubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FIrisAIConnectionEvent, bool, bConnected);

/**
 * The game's connection to Iris: one for each running game, so one for a dedicated server or a single player. It connects
 * by itself when first needed.
 *
 * C++ calls take an Owner. If it no longer exists when the answer comes, nothing is called, so capturing it is safe.
 * Callbacks come on the game thread, never before the call returns.
 */
UCLASS()
class IRISAI_API UIrisAISubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	using FOnText = FIrisAIClient::FOnText;
	using FOnDone = FIrisAIClient::FOnDone;
	using FOnModel = FIrisAIClient::FOnModel;

	/** Null if WorldContext isn't part of a running game. */
	static UIrisAISubsystem* Get(const UObject* WorldContext);

	/** Asks for text. OnText is optional and gets each new piece. Returns a number for Cancel. */
	int64 Ask(const UObject* Owner, const FIrisAIRequest& Request, FOnDone OnDone, FOnText OnText = nullptr);

	/** Asks for a filled-in USTRUCT. Answer is null unless all went well. */
	template <typename T>
	int64 AskFor(const UObject* Owner, const FIrisAIRequest& Request, TFunction<void(const T* Answer, const FIrisAIResult& Result)> OnDone)
	{
		return Ask(Owner, FIrisAISchema::Prepare(Request, T::StaticStruct()), [OnDone = MoveTemp(OnDone)](const FIrisAIResult& Raw)
		{
			FIrisAIResult Result = Raw;
			T Answer;
			const bool bOk = FIrisAISchema::Take(Result, T::StaticStruct(), &Answer);
			OnDone(bOk ? &Answer : nullptr, Result);
		});
	}

	/** The request still ends, with End = Cancelled and what was written so far. */
	void Cancel(int64 Id);

	/** Loads a model and keeps it loaded until CloseModel was called as often. Error is empty if it is ready. An empty name is the default model. */
	void OpenModel(const UObject* Owner, const FString& Model, FOnModel OnReady = nullptr);
	void CloseModel(const FString& Model);

	/**
	 * Lets the server read the request's instructions now and keep the result on its disk, under this name. Requests with the
	 * same instructions start faster from then on. For structs, pass FIrisAISchema::Prepare(Request, Struct).
	 */
	void Bake(const UObject* Owner, const FString& Name, const FIrisAIRequest& Request, FOnModel OnDone = nullptr);

	/** Uses another server than the project settings say. An empty token is looked up as usual. */
	UFUNCTION(BlueprintCallable, Category = "Iris AI")
	void SetServer(const FString& Url, const FString& Token);

	UFUNCTION(BlueprintPure, Category = "Iris AI")
	bool IsConnected() const;

	/** False on machines that joined someone else's game, unless the project settings allow it. */
	UFUNCTION(BlueprintPure, Category = "Iris AI")
	bool IsAllowed() const;

	UPROPERTY(BlueprintAssignable, Category = "Iris AI")
	FIrisAIConnectionEvent OnConnectionChanged;

	virtual void Deinitialize() override;

private:
	FIrisAIClient& Client();

	TSharedPtr<FIrisAIClient> Connection;
	FString OtherUrl;
	FString OtherToken;
};
