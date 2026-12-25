#include "IrisAIExample.h"

#include "Engine/Engine.h"
#include "IrisAILog.h"
#include "IrisAISubsystem.h"

AIrisAIExample::AIrisAIExample()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AIrisAIExample::BeginPlay()
{
	Super::BeginPlay();
	const UIrisAISubsystem* Iris = UIrisAISubsystem::Get(this);
	if (Iris != nullptr && Iris->IsAllowed())
	{
		AskText();
	}
}

FIrisAIRequest AIrisAIExample::MakeRequest(const FString& Input) const
{
	FIrisAIRequest Request;
	Request.Model = Model;
	Request.Instructions = TEXT("You write events for the world of a video game. Be brief and concrete.");
	Request.Input = FString::Printf(TEXT("%s\n\n%s"), *Situation, *Input);
	return Request;
}

void AIrisAIExample::AskText()
{
	UIrisAISubsystem::Get(this)->Ask(this, MakeRequest(TEXT("Describe the scene in two sentences.")),
		[this](const FIrisAIResult& Result)
		{
			if (Result.End == EIrisAIEnd::Failed)
			{
				Show(FString::Printf(TEXT("Failed (%s): %s"), *Result.ErrorCode, *Result.Error));
				return;
			}
			Show(FString::Printf(TEXT("Text, after %.0f ms, first word after %.0f ms: %s"), Result.TotalMs, Result.FirstTokenMs, *Result.Text));
			AskChoice();
		});
}

void AIrisAIExample::AskChoice()
{
	FIrisAIRequest Request = MakeRequest(TEXT("Which music fits this?"));
	Request.Choices = { TEXT("cheerful"), TEXT("tense"), TEXT("mournful") };
	Request.Temperature = 0.f;
	UIrisAISubsystem::Get(this)->Ask(this, Request, [this](const FIrisAIResult& Result)
	{
		Show(FString::Printf(TEXT("Choice: %s%s"), *Result.Text, *Result.Error));
		AskStruct();
	});
}

void AIrisAIExample::AskStruct()
{
	FIrisAIRequest Request = MakeRequest(TEXT("Something unexpected happens next. Invent the event."));
	FIrisAIFieldRule Minutes;
	Minutes.bRange = true;
	Minutes.Min = 5;
	Minutes.Max = 60;
	Request.FieldRules.Add(TEXT("DurationMinutes"), Minutes);
	UIrisAISubsystem::Get(this)->AskFor<FIrisAIExampleEvent>(this, Request, [this](const FIrisAIExampleEvent* Event, const FIrisAIResult& Result)
	{
		if (Event == nullptr)
		{
			Show(FString::Printf(TEXT("Failed (%s): %s"), *Result.ErrorCode, *Result.Error));
			return;
		}
		Show(FString::Printf(TEXT("Struct: %s, %s, %d minutes. %s"), *Event->Title, *UEnum::GetValueAsString(Event->Weather), Event->DurationMinutes, *Event->Announcement));
	});
}

void AIrisAIExample::Show(const FString& Line) const
{
	UE_LOG(LogIrisAI, Log, TEXT("%s"), *Line);
	if (GEngine != nullptr)
	{
		GEngine->AddOnScreenDebugMessage(INDEX_NONE, 60.f, FColor::Cyan, Line);
	}
}
