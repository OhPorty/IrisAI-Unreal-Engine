#include "IrisAISubsystem.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "IrisAILog.h"
#include "IrisAISettings.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace IrisAISubsystemPrivate
{
	const TCHAR* const NotAllowed = TEXT("only the server may use Iris in a multiplayer game; see bAllowClients in the project settings");

	/** None of these places are part of a packaged game. */
	FString FindToken()
	{
		FString Token;
		if (!FParse::Value(FCommandLine::Get(), TEXT("IrisToken="), Token))
		{
			Token = FPlatformMisc::GetEnvironmentVariable(TEXT("IRIS_TOKEN"));
		}
		if (Token.IsEmpty())
		{
			const FString File = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("IrisToken.txt"));
			if (FPaths::FileExists(File))
			{
				FFileHelper::LoadFileToString(Token, *File);
			}
		}
		Token.TrimStartAndEndInline();
		return Token;
	}

	bool IsLocal(const FString& Url)
	{
		return Url.StartsWith(TEXT("ws://127.")) || Url.StartsWith(TEXT("ws://localhost")) || Url.StartsWith(TEXT("ws://[::1]"));
	}

	FIrisAIServer FindServer(const FString& OtherUrl, const FString& OtherToken)
	{
		const UIrisAISettings* Settings = GetDefault<UIrisAISettings>();
		FIrisAIServer Server;
		Server.Url = OtherUrl.IsEmpty() ? Settings->Url : OtherUrl;
		Server.Token = OtherToken.IsEmpty() ? FindToken() : OtherToken;
		Server.ConnectTimeout = Settings->ConnectTimeout;
		if (!Server.Token.IsEmpty() && Server.Url.StartsWith(TEXT("ws://")) && !IsLocal(Server.Url))
		{
			UE_LOG(LogIrisAI, Warning, TEXT("%s is on another machine and isn't encrypted, so the access token can be read on the way. Use wss://"), *Server.Url);
		}
		return Server;
	}

	FString ModelOrDefault(const FString& Model)
	{
		return Model.IsEmpty() ? GetDefault<UIrisAISettings>()->DefaultModel : Model;
	}

	void NextTick(TFunction<void()> Call)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Call = MoveTemp(Call)](float)
		{
			Call();
			return false;
		}));
	}

	/** Calls Function only if Owner still exists. */
	template <typename Argument>
	TFunction<void(const Argument&)> Guarded(const UObject* Owner, TFunction<void(const Argument&)> Function)
	{
		if (!Function)
		{
			return nullptr;
		}
		return [Weak = TWeakObjectPtr<const UObject>(Owner), Function = MoveTemp(Function)](const Argument& Value)
		{
			if (Weak.IsValid())
			{
				Function(Value);
			}
		};
	}
}

UIrisAISubsystem* UIrisAISubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine != nullptr ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	const UGameInstance* Game = World != nullptr ? World->GetGameInstance() : nullptr;
	return Game != nullptr ? Game->GetSubsystem<UIrisAISubsystem>() : nullptr;
}

FIrisAIClient& UIrisAISubsystem::Client()
{
	if (!Connection.IsValid())
	{
		Connection = MakeShared<FIrisAIClient>(IrisAISubsystemPrivate::FindServer(OtherUrl, OtherToken));
		Connection->OnConnectionChanged = [Weak = TWeakObjectPtr<UIrisAISubsystem>(this)](bool bNowConnected)
		{
			if (UIrisAISubsystem* This = Weak.Get())
			{
				This->OnConnectionChanged.Broadcast(bNowConnected);
			}
		};
	}
	return *Connection;
}

void UIrisAISubsystem::Deinitialize()
{
	// The game is ending. Nobody is called any more, as their world may be gone already.
	Connection.Reset();
	Super::Deinitialize();
}

bool UIrisAISubsystem::IsAllowed() const
{
	const UGameInstance* Game = GetGameInstance();
	const UWorld* World = Game != nullptr ? Game->GetWorld() : nullptr;
	return World == nullptr || World->GetNetMode() != NM_Client || GetDefault<UIrisAISettings>()->bAllowClients;
}

bool UIrisAISubsystem::IsConnected() const
{
	return Connection.IsValid() && Connection->IsConnected();
}

void UIrisAISubsystem::SetServer(const FString& Url, const FString& Token)
{
	OtherUrl = Url;
	OtherToken = Token;
	if (Connection.IsValid())
	{
		Connection->SetServer(IrisAISubsystemPrivate::FindServer(OtherUrl, OtherToken));
	}
}

int64 UIrisAISubsystem::Ask(const UObject* Owner, const FIrisAIRequest& Request, FOnDone OnDone, FOnText OnText)
{
	using namespace IrisAISubsystemPrivate;
	FOnDone Done = Guarded<FIrisAIResult>(Owner, MoveTemp(OnDone));
	if (!IsAllowed())
	{
		NextTick([Done = MoveTemp(Done)]()
		{
			if (Done)
			{
				Done(FIrisAIResult::Failure(TEXT("not_allowed"), NotAllowed));
			}
		});
		return 0;
	}
	FIrisAIRequest Full = Request;
	Full.Model = ModelOrDefault(Request.Model);
	return Client().Ask(Full, Guarded<FString>(Owner, MoveTemp(OnText)), MoveTemp(Done));
}

void UIrisAISubsystem::Cancel(int64 Id)
{
	if (Connection.IsValid())
	{
		Connection->Cancel(Id);
	}
}

void UIrisAISubsystem::OpenModel(const UObject* Owner, const FString& Model, FOnModel OnReady)
{
	using namespace IrisAISubsystemPrivate;
	FOnModel Ready = Guarded<FString>(Owner, MoveTemp(OnReady));
	if (IsAllowed())
	{
		Client().OpenModel(ModelOrDefault(Model), MoveTemp(Ready));
	}
	else if (Ready)
	{
		NextTick([Ready = MoveTemp(Ready)]() { Ready(NotAllowed); });
	}
}

void UIrisAISubsystem::CloseModel(const FString& Model)
{
	if (Connection.IsValid())
	{
		Connection->CloseModel(IrisAISubsystemPrivate::ModelOrDefault(Model));
	}
}

void UIrisAISubsystem::Bake(const UObject* Owner, const FString& Name, const FIrisAIRequest& Request, FOnModel OnDone)
{
	using namespace IrisAISubsystemPrivate;
	FOnModel Done = Guarded<FString>(Owner, MoveTemp(OnDone));
	if (IsAllowed())
	{
		Client().Bake(ModelOrDefault(Request.Model), Name, Request, MoveTemp(Done));
	}
	else if (Done)
	{
		NextTick([Done = MoveTemp(Done)]() { Done(NotAllowed); });
	}
}
