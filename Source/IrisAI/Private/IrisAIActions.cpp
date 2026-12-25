#include "IrisAIActions.h"

#include "IrisAISchema.h"
#include "IrisAISubsystem.h"

namespace IrisAIActionsPrivate
{
	const TCHAR* const NoGame = TEXT("this isn't part of a running game");
}

UIrisAIAskAction* UIrisAIAskAction::AskIris(UObject* WorldContext, const FIrisAIRequest& Request)
{
	UIrisAIAskAction* Action = NewObject<UIrisAIAskAction>();
	Action->Asked = Request;
	Action->Iris = UIrisAISubsystem::Get(WorldContext);
	Action->RegisterWithGameInstance(WorldContext);
	return Action;
}

void UIrisAIAskAction::Activate()
{
	if (!Iris.IsValid())
	{
		OnFailed.Broadcast(FString(), FIrisAIResult::Failure(TEXT("invalid"), IrisAIActionsPrivate::NoGame));
		SetReadyToDestroy();
		return;
	}
	SoFar.End = EIrisAIEnd::Finished;
	Id = Iris->Ask(this, Asked,
		[this](const FIrisAIResult& Result)
		{
			Id = 0;
			if (ShouldBroadcastDelegates())
			{
				(Result.End == EIrisAIEnd::Failed ? OnFailed : OnDone).Broadcast(FString(), Result);
			}
			SetReadyToDestroy();
		},
		[this](const FString& NewText)
		{
			SoFar.Text += NewText;
			if (ShouldBroadcastDelegates())
			{
				OnText.Broadcast(NewText, SoFar);
			}
		});
}

void UIrisAIAskAction::Cancel()
{
	if (Id != 0 && Iris.IsValid())
	{
		Iris->Cancel(Id);
	}
	Super::Cancel();
}

UIrisAIAskStructAction* UIrisAIAskStructAction::AskIrisForStruct(UObject* WorldContext, UScriptStruct* Struct, const FIrisAIRequest& Request)
{
	UIrisAIAskStructAction* Action = NewObject<UIrisAIAskStructAction>();
	Action->Asked = Request;
	Action->AnswerType = Struct;
	Action->Iris = UIrisAISubsystem::Get(WorldContext);
	Action->RegisterWithGameInstance(WorldContext);
	return Action;
}

void UIrisAIAskStructAction::Activate()
{
	const FIrisAIRequest Full = FIrisAISchema::Prepare(Asked, AnswerType);
	if (!Iris.IsValid() || Full.JsonSchema.IsEmpty())
	{
		const TCHAR* Why = !Iris.IsValid() ? IrisAIActionsPrivate::NoGame : TEXT("no struct was given, or it has no field that a model can fill in");
		OnFailed.Broadcast(FInstancedStruct(), FIrisAIResult::Failure(TEXT("invalid"), Why));
		SetReadyToDestroy();
		return;
	}
	Id = Iris->Ask(this, Full, [this](const FIrisAIResult& Raw)
	{
		Id = 0;
		FIrisAIResult Result = Raw;
		FInstancedStruct Answer;
		Answer.InitializeAs(AnswerType);
		const bool bOk = FIrisAISchema::Take(Result, AnswerType, Answer.GetMutableMemory());
		if (ShouldBroadcastDelegates())
		{
			(bOk ? OnDone : OnFailed).Broadcast(Answer, Result);
		}
		SetReadyToDestroy();
	});
}

void UIrisAIAskStructAction::Cancel()
{
	if (Id != 0 && Iris.IsValid())
	{
		Iris->Cancel(Id);
	}
	Super::Cancel();
}

UIrisAIModelAction* UIrisAIModelAction::OpenIrisModel(UObject* WorldContext, const FString& Model)
{
	UIrisAIModelAction* Action = NewObject<UIrisAIModelAction>();
	Action->Asked.Model = Model;
	Action->Iris = UIrisAISubsystem::Get(WorldContext);
	Action->RegisterWithGameInstance(WorldContext);
	return Action;
}

UIrisAIModelAction* UIrisAIModelAction::BakeIrisInstructions(UObject* WorldContext, const FString& Name, UScriptStruct* Struct, const FIrisAIRequest& Request)
{
	UIrisAIModelAction* Action = NewObject<UIrisAIModelAction>();
	Action->Asked = Struct != nullptr ? FIrisAISchema::Prepare(Request, Struct) : Request;
	Action->BakeName = Name;
	Action->bBake = true;
	Action->Iris = UIrisAISubsystem::Get(WorldContext);
	Action->RegisterWithGameInstance(WorldContext);
	return Action;
}

void UIrisAIModelAction::CloseIrisModel(UObject* WorldContext, const FString& Model)
{
	if (UIrisAISubsystem* Subsystem = UIrisAISubsystem::Get(WorldContext))
	{
		Subsystem->CloseModel(Model);
	}
}

void UIrisAIModelAction::Activate()
{
	if (!Iris.IsValid())
	{
		End(IrisAIActionsPrivate::NoGame);
	}
	else if (bBake)
	{
		Iris->Bake(this, BakeName, Asked, [this](const FString& Error) { End(Error); });
	}
	else
	{
		Iris->OpenModel(this, Asked.Model, [this](const FString& Error) { End(Error); });
	}
}

void UIrisAIModelAction::End(const FString& Error)
{
	if (ShouldBroadcastDelegates())
	{
		(Error.IsEmpty() ? OnDone : OnFailed).Broadcast(Error);
	}
	SetReadyToDestroy();
}
