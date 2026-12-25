#include "IrisAIModelComponent.h"

#include "IrisAILog.h"
#include "IrisAISubsystem.h"

void UIrisAIModelComponent::BeginPlay()
{
	Super::BeginPlay();
	UIrisAISubsystem* Iris = UIrisAISubsystem::Get(this);
	if (Iris == nullptr || !Iris->IsAllowed())
	{
		return; // on players' machines this actor is only a copy
	}
	bOpened = true;
	Iris->OpenModel(this, Model, [this](const FString& Error)
	{
		if (!Error.IsEmpty())
		{
			UE_LOG(LogIrisAI, Warning, TEXT("Can't open the model of %s: %s"), *GetPathName(), *Error);
		}
		OnReady.Broadcast(Error);
	});
}

void UIrisAIModelComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bOpened)
	{
		bOpened = false;
		if (UIrisAISubsystem* Iris = UIrisAISubsystem::Get(this))
		{
			Iris->CloseModel(Model);
		}
	}
	Super::EndPlay(Reason);
}
