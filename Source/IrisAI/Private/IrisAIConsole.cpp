#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "IrisAILog.h"
#include "IrisAISubsystem.h"

#if !UE_BUILD_SHIPPING

static FAutoConsoleCommandWithWorldAndArgs GIrisAIAskCommand(
	TEXT("IrisAI.Ask"),
	TEXT("Asks the default model and writes the answer to the log. Example: IrisAI.Ask Name three kinds of cheese."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Words, UWorld* World)
	{
		UIrisAISubsystem* Iris = UIrisAISubsystem::Get(World);
		if (Iris == nullptr || Words.Num() == 0)
		{
			UE_LOG(LogIrisAI, Warning, TEXT("Usage, while the game is running: IrisAI.Ask <question>"));
			return;
		}
		FIrisAIRequest Request;
		Request.Input = FString::Join(Words, TEXT(" "));
		Iris->Ask(Iris, Request, [](const FIrisAIResult& Result)
		{
			if (Result.End == EIrisAIEnd::Failed)
			{
				UE_LOG(LogIrisAI, Error, TEXT("%s: %s"), *Result.ErrorCode, *Result.Error);
				return;
			}
			UE_LOG(LogIrisAI, Display, TEXT("%s"), *Result.Text);
			UE_LOG(LogIrisAI, Display, TEXT("%d tokens in %.0f ms, first after %.0f ms"), Result.OutputTokens, Result.TotalMs, Result.FirstTokenMs);
		});
	}));

#endif
