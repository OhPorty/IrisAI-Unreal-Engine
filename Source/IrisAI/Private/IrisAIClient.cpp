#include "IrisAIClient.h"

#include "Dom/JsonObject.h"
#include "HAL/PlatformTime.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "IrisAILog.h"
#include "IWebSocket.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "WebSocketsModule.h"

namespace
{
	/** The server refuses longer messages. */
	constexpr int32 MaxMessageBytes = 2 * 1024 * 1024;
	constexpr float FirstRetry = 0.5f;
	constexpr float LongestRetry = 10.f;

	FString ToText(const TSharedRef<FJsonObject>& Object)
	{
		FString Text;
		const auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text);
		FJsonSerializer::Serialize(Object, Writer);
		return Text;
	}

	TSharedPtr<FJsonObject> FromText(const FString& Text)
	{
		TSharedPtr<FJsonObject> Object;
		const auto Reader = TJsonReaderFactory<TCHAR>::Create(Text);
		return FJsonSerializer::Deserialize(Reader, Object) ? Object : nullptr;
	}

	TSharedPtr<FJsonValue> Message(const FString& Role, const FString& Content)
	{
		const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("role"), Role);
		Object->SetStringField(TEXT("content"), Content);
		return MakeShared<FJsonValueObject>(Object);
	}

	TArray<TSharedPtr<FJsonValue>> Strings(const TArray<FString>& Texts)
	{
		TArray<TSharedPtr<FJsonValue>> Values;
		for (const FString& Text : Texts)
		{
			Values.Add(MakeShared<FJsonValueString>(Text));
		}
		return Values;
	}

	FString StringOr(const FJsonObject& Object, const TCHAR* Field, const FString& Default = FString())
	{
		FString Value;
		return Object.TryGetStringField(Field, Value) ? Value : Default;
	}

	double NumberOr(const FJsonObject& Object, const TCHAR* Field)
	{
		double Value = 0.0;
		Object.TryGetNumberField(Field, Value);
		return Value;
	}

	void TidyUrl(FString& Url)
	{
		Url.TrimStartAndEndInline();
		while (Url.EndsWith(TEXT("/")))
		{
			Url.LeftChopInline(1);
		}
	}

	/** Reads {"error": {"code": ..., "message": ...}}. */
	FIrisAIResult ErrorIn(const FJsonObject& Object, const FString& Default)
	{
		const TSharedPtr<FJsonObject>* Error = nullptr;
		if (Object.TryGetObjectField(TEXT("error"), Error) && Error != nullptr && Error->IsValid())
		{
			return FIrisAIResult::Failure(StringOr(**Error, TEXT("code"), TEXT("internal")), StringOr(**Error, TEXT("message"), Default));
		}
		return FIrisAIResult::Failure(TEXT("internal"), Default);
	}
}

FIrisAIClient::FIrisAIClient(const FIrisAIServer& InServer)
	: Server(InServer)
{
	TidyUrl(Server.Url);
}

FIrisAIClient::~FIrisAIClient()
{
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);
	if (Socket.IsValid())
	{
		Socket->Close();
	}
}

void FIrisAIClient::Connect()
{
	bWanted = true;
	if (!Ticker.IsValid())
	{
		Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateSP(this, &FIrisAIClient::Tick));
	}
	if (Socket.IsValid() || FPlatformTime::Seconds() < NextAttempt)
	{
		return; // connected, on the way, or waiting to try again
	}
	TMap<FString, FString> Headers;
	if (!Server.Token.IsEmpty())
	{
		Headers.Add(TEXT("Authorization"), TEXT("Bearer ") + Server.Token);
	}
	Socket = FWebSocketsModule::Get().CreateWebSocket(Server.Url + TEXT("/v1/ws"), TArray<FString>(), Headers);
	const uint32 Attempt = ++CurrentAttempt;
	const TWeakPtr<FIrisAIClient> Weak = AsShared();
	Socket->OnConnected().AddLambda([Weak, Attempt]()
	{
		if (const TSharedPtr<FIrisAIClient> This = Weak.Pin())
		{
			This->OnOpened(Attempt);
			KeepUntilNextTick(This);
		}
	});
	Socket->OnConnectionError().AddLambda([Weak, Attempt](const FString& Error)
	{
		if (const TSharedPtr<FIrisAIClient> This = Weak.Pin())
		{
			This->OnLost(Attempt, Error);
			KeepUntilNextTick(This);
		}
	});
	Socket->OnClosed().AddLambda([Weak, Attempt](int32 Code, const FString& Reason, bool bClean)
	{
		if (const TSharedPtr<FIrisAIClient> This = Weak.Pin())
		{
			This->OnLost(Attempt, Reason.IsEmpty() ? FString::Printf(TEXT("the server closed the connection (%d)"), Code) : Reason);
			KeepUntilNextTick(This);
		}
	});
	Socket->OnMessage().AddLambda([Weak, Attempt](const FString& Text)
	{
		if (const TSharedPtr<FIrisAIClient> This = Weak.Pin())
		{
			This->OnMessage(Attempt, Text);
			KeepUntilNextTick(This);
		}
	});
	Socket->Connect();
}

void FIrisAIClient::Stop()
{
	bWanted = false;
	const bool bWas = bConnected;
	Release();
	Models.Empty();
	TArray<int64> Ids;
	Running.GetKeys(Ids);
	for (const int64 Id : Ids)
	{
		Finish(Id, FIrisAIResult::Failure(TEXT("disconnected"), TEXT("the connection to Iris was closed")));
	}
	if (bWas && OnConnectionChanged)
	{
		OnConnectionChanged(false);
	}
}

/** Within a socket's own event, nothing may destroy that socket, not even a callback that dropped the last reference to its client. */
void FIrisAIClient::KeepUntilNextTick(const TSharedPtr<FIrisAIClient>& Client)
{
	if (Client.IsUnique())
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Client](float) { return false; }));
	}
}

void FIrisAIClient::SetServer(const FIrisAIServer& NewServer)
{
	Drop(TEXT("another server was chosen"));
	Server = NewServer;
	TidyUrl(Server.Url);
	LastError.Empty();
	RetryDelay = 0.f;
	NextAttempt = 0.0;
	const double Now = FPlatformTime::Seconds();
	for (TPair<int64, TSharedPtr<FRunning>>& Entry : Running)
	{
		Entry.Value->Since = Now;
	}
	if (Running.Num() > 0 || Models.Num() > 0)
	{
		Connect();
	}
}

/** Lets go of the socket without destroying it yet. */
void FIrisAIClient::Release()
{
	bConnected = false;
	++CurrentAttempt;
	if (Socket.IsValid())
	{
		Socket->Close();
		Retired.Add(Socket);
		Socket.Reset();
	}
}

void FIrisAIClient::OnOpened(uint32 Attempt)
{
	if (Attempt != CurrentAttempt)
	{
		return;
	}
	bConnected = true;
	RetryDelay = 0.f;
	LastError.Empty();
	UE_LOG(LogIrisAI, Log, TEXT("Connected to %s"), *Server.Url);
	for (const TPair<FString, FOpen>& Open : Models)
	{
		SendOpen(Open.Key);
	}
	for (const TPair<int64, TSharedPtr<FRunning>>& Entry : Running)
	{
		if (!Entry.Value->bSent)
		{
			Entry.Value->bSent = true;
			Socket->Send(Entry.Value->Message);
		}
	}
	if (OnConnectionChanged)
	{
		OnConnectionChanged(true);
	}
}

void FIrisAIClient::OnLost(uint32 Attempt, const FString& Why)
{
	if (Attempt != CurrentAttempt)
	{
		return;
	}
	UE_LOG(LogIrisAI, Warning, TEXT("%s %s: %s"), bConnected ? TEXT("Lost the connection to") : TEXT("Can't connect to"), *Server.Url, *Why);
	LastError = Why;
	RetryDelay = FMath::Clamp(RetryDelay * 2.f, FirstRetry, LongestRetry);
	NextAttempt = FPlatformTime::Seconds() + RetryDelay;
	Drop(Why);
}

/** Ends the connection, and with it what was running on the server. What wasn't sent yet keeps waiting. */
void FIrisAIClient::Drop(const FString& Why)
{
	const bool bWas = bConnected;
	Release();
	if (!bWas)
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	for (TPair<FString, FOpen>& Open : Models)
	{
		Open.Value.bReady = false;
		Open.Value.Since = Now;
	}
	TArray<int64> Ids;
	for (const TPair<int64, TSharedPtr<FRunning>>& Entry : Running)
	{
		if (Entry.Value->bSent)
		{
			Ids.Add(Entry.Key);
		}
	}
	for (const int64 Id : Ids)
	{
		Finish(Id, FIrisAIResult::Failure(TEXT("disconnected"), TEXT("the connection to Iris was lost: ") + Why));
	}
	if (OnConnectionChanged)
	{
		OnConnectionChanged(false);
	}
}

bool FIrisAIClient::Tick(float DeltaTime)
{
	const TSharedRef<FIrisAIClient> KeepAlive = AsShared(); // a callback may drop the last reference
	Retired.Empty();
	const TArray<TFunction<void()>> Now = MoveTemp(Calls);
	Calls.Empty();
	for (const TFunction<void()>& Call : Now)
	{
		Call();
	}
	if (bConnected)
	{
		return true;
	}
	// Give up on what has waited for a connection for too long.
	const double Oldest = FPlatformTime::Seconds() - Server.ConnectTimeout;
	const FString Error = FString::Printf(TEXT("can't reach Iris at %s%s%s"), *Server.Url, LastError.IsEmpty() ? TEXT("") : TEXT(": "), *LastError);
	TArray<int64> Late;
	for (const TPair<int64, TSharedPtr<FRunning>>& Entry : Running)
	{
		if (!Entry.Value->bSent && Entry.Value->Since < Oldest)
		{
			Late.Add(Entry.Key);
		}
	}
	for (const int64 Id : Late)
	{
		Finish(Id, FIrisAIResult::Failure(TEXT("unreachable"), Error));
	}
	TArray<FString> Unopened;
	for (const TPair<FString, FOpen>& Open : Models)
	{
		if (Open.Value.Waiting.Num() > 0 && Open.Value.Since < Oldest)
		{
			Unopened.Add(Open.Key);
		}
	}
	for (const FString& Model : Unopened)
	{
		ModelReady(Model, Error);
	}
	if (bWanted && !Socket.IsValid() && (Running.Num() > 0 || Models.Num() > 0))
	{
		Connect();
	}
	return true;
}

void FIrisAIClient::OnMessage(uint32 Attempt, const FString& Text)
{
	if (Attempt != CurrentAttempt)
	{
		return;
	}
	const TSharedPtr<FJsonObject> Object = FromText(Text);
	if (!Object.IsValid())
	{
		UE_LOG(LogIrisAI, Warning, TEXT("The server sent something that isn't JSON"));
		return;
	}
	const FString Type = StringOr(*Object, TEXT("type"));
	if (Type == TEXT("model"))
	{
		const FString Model = StringOr(*Object, TEXT("model"));
		const FString Error = StringOr(*Object, TEXT("error"));
		const bool bReady = StringOr(*Object, TEXT("state")) == TEXT("ready");
		if (FOpen* Open = Models.Find(Model))
		{
			Open->bReady = bReady;
		}
		if (bReady || !Error.IsEmpty())
		{
			ModelReady(Model, bReady ? FString() : Error);
		}
		return;
	}
	const FString IdText = StringOr(*Object, TEXT("id"));
	const int64 Id = FCString::Atoi64(*IdText);
	const TSharedPtr<FRunning> Entry = Running.FindRef(Id); // shared, as the callback may end the request
	if (Type == TEXT("text"))
	{
		if (Entry.IsValid())
		{
			const FString New = StringOr(*Object, TEXT("text"));
			Entry->Text += New;
			if (Entry->OnText)
			{
				Entry->OnText(New);
			}
		}
	}
	else if (Type == TEXT("done"))
	{
		FIrisAIResult Result;
		const FString Reason = StringOr(*Object, TEXT("reason"));
		Result.End = Reason == TEXT("length") ? EIrisAIEnd::CutOff
			: Reason == TEXT("cancelled")     ? EIrisAIEnd::Cancelled
			: Reason == TEXT("deadline")      ? EIrisAIEnd::Deadline
											  : EIrisAIEnd::Finished;
		Result.PromptTokens = static_cast<int32>(NumberOr(*Object, TEXT("prompt_tokens")));
		Result.CachedTokens = static_cast<int32>(NumberOr(*Object, TEXT("cached_tokens")));
		Result.OutputTokens = static_cast<int32>(NumberOr(*Object, TEXT("output_tokens")));
		Result.FirstTokenMs = static_cast<float>(NumberOr(*Object, TEXT("first_token_ms")));
		Result.TotalMs = static_cast<float>(NumberOr(*Object, TEXT("total_ms")));
		Finish(Id, MoveTemp(Result));
	}
	else if (Type == TEXT("error"))
	{
		FIrisAIResult Result = ErrorIn(*Object, TEXT("the server reported an error"));
		if (Entry.IsValid())
		{
			Finish(Id, MoveTemp(Result));
		}
		else if (IdText.IsEmpty())
		{
			// Not about a request, so about a model that couldn't be opened, or a mistake in this plugin.
			UE_LOG(LogIrisAI, Warning, TEXT("Iris: %s"), *Result.Error);
			TArray<FString> Named;
			for (const TPair<FString, FOpen>& Open : Models)
			{
				if (Open.Value.Waiting.Num() > 0 && Result.Error.Contains(Open.Key))
				{
					Named.Add(Open.Key);
				}
			}
			for (const FString& Model : Named)
			{
				ModelReady(Model, Result.Error);
			}
		}
	}
}

void FIrisAIClient::Finish(int64 Id, FIrisAIResult Result)
{
	TSharedPtr<FRunning> Entry;
	if (Running.RemoveAndCopyValue(Id, Entry) && Entry->OnDone)
	{
		Result.Text = MoveTemp(Entry->Text);
		Entry->OnDone(Result);
	}
}

void FIrisAIClient::ModelReady(const FString& Model, const FString& Error)
{
	if (FOpen* Open = Models.Find(Model))
	{
		const TArray<FOnModel> Waiting = MoveTemp(Open->Waiting);
		Open->Waiting.Empty();
		for (const FOnModel& OnReady : Waiting)
		{
			if (OnReady)
			{
				OnReady(Error);
			}
		}
	}
}

void FIrisAIClient::Send(const TSharedRef<FJsonObject>& Object)
{
	if (bConnected && Socket.IsValid())
	{
		Socket->Send(ToText(Object));
	}
}

void FIrisAIClient::Later(TFunction<void()> Call)
{
	Calls.Add(MoveTemp(Call));
}

int64 FIrisAIClient::Ask(const FIrisAIRequest& Request, FOnText OnText, FOnDone OnDone)
{
	const int64 Id = ++LastId;
	const TSharedPtr<FRunning> Entry = MakeShared<FRunning>();
	Entry->Message = ToText(MakeMessage(Request, LexToString(Id)));
	Entry->OnText = MoveTemp(OnText);
	Entry->OnDone = MoveTemp(OnDone);
	Entry->Since = FPlatformTime::Seconds();
	Running.Add(Id, Entry);
	Connect();
	FString Problem;
	if (Request.Model.IsEmpty())
	{
		Problem = TEXT("no model was named, and the project settings have no default");
	}
	else if (FTCHARToUTF8(*Entry->Message).Length() > MaxMessageBytes)
	{
		Problem = TEXT("the request is longer than 2 MB");
	}
	if (!Problem.IsEmpty())
	{
		Entry->bSent = true; // it never will be
		Later([this, Id, Problem]() { Finish(Id, FIrisAIResult::Failure(TEXT("invalid"), Problem)); });
	}
	else if (bConnected)
	{
		Entry->bSent = true;
		Socket->Send(Entry->Message);
	}
	return Id;
}

void FIrisAIClient::Cancel(int64 Id)
{
	const TSharedPtr<FRunning> Entry = Running.FindRef(Id);
	if (!Entry.IsValid())
	{
		return;
	}
	if (Entry->bSent)
	{
		const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("type"), TEXT("cancel"));
		Object->SetStringField(TEXT("id"), LexToString(Id));
		Send(Object);
		return;
	}
	Entry->bSent = true; // so that it isn't sent in the meantime
	Later([this, Id]()
	{
		FIrisAIResult Result;
		Result.End = EIrisAIEnd::Cancelled;
		Finish(Id, MoveTemp(Result));
	});
}

void FIrisAIClient::OpenModel(const FString& Model, FOnModel OnReady)
{
	if (Model.IsEmpty())
	{
		Later([OnReady = MoveTemp(OnReady)]()
		{
			if (OnReady)
			{
				OnReady(TEXT("no model was named, and the project settings have no default"));
			}
		});
		Connect();
		return;
	}
	FOpen& Open = Models.FindOrAdd(Model);
	const bool bJoin = Open.Waiting.Num() > 0; // it is being loaded already
	const bool bAgain = Open.Count > 0;
	++Open.Count;
	if (Open.bReady)
	{
		Later([OnReady = MoveTemp(OnReady)]()
		{
			if (OnReady)
			{
				OnReady(FString());
			}
		});
		return;
	}
	Open.Since = FPlatformTime::Seconds();
	Open.Waiting.Add(MoveTemp(OnReady));
	Connect();
	if (bJoin)
	{
		return;
	}
	if (bAgain)
	{
		// It couldn't be loaded, or was unloaded since. The server only tries again if it is closed first.
		SendClose(Model);
	}
	SendOpen(Model);
}

void FIrisAIClient::SendOpen(const FString& Model)
{
	const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
	Object->SetStringField(TEXT("type"), TEXT("open"));
	Object->SetStringField(TEXT("model"), Model);
	Send(Object);
}

void FIrisAIClient::SendClose(const FString& Model)
{
	const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
	Object->SetStringField(TEXT("type"), TEXT("close"));
	Object->SetStringField(TEXT("model"), Model);
	Send(Object);
}

void FIrisAIClient::CloseModel(const FString& Model)
{
	FOpen* Open = Models.Find(Model);
	if (Open == nullptr || --Open->Count > 0)
	{
		return;
	}
	for (FOnModel& OnReady : Open->Waiting)
	{
		Later([OnReady = MoveTemp(OnReady)]()
		{
			if (OnReady)
			{
				OnReady(TEXT("the model was closed"));
			}
		});
	}
	Models.Remove(Model);
	SendClose(Model);
}

void FIrisAIClient::Bake(const FString& Model, const FString& Name, const FIrisAIRequest& Request, FOnModel OnDone)
{
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("name"), Name);
	TArray<TSharedPtr<FJsonValue>> Messages;
	Messages.Add(Message(TEXT("system"), FullInstructions(Request)));
	Body->SetArrayField(TEXT("messages"), Messages);
	if (Request.Loops > 0)
	{
		Body->SetNumberField(TEXT("loops"), Request.Loops);
	}
	// ws:// becomes http://, wss:// becomes https://.
	const FString Base = Server.Url.StartsWith(TEXT("ws")) ? TEXT("http") + Server.Url.RightChop(2) : Server.Url;
	const FHttpRequestRef Http = FHttpModule::Get().CreateRequest();
	Http->SetURL(Base + TEXT("/v1/models/") + Model + TEXT("/prefixes"));
	Http->SetVerb(TEXT("POST"));
	Http->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
	if (!Server.Token.IsEmpty())
	{
		Http->SetHeader(TEXT("Authorization"), TEXT("Bearer ") + Server.Token);
	}
	Http->SetContentAsString(ToText(Body));
	Http->SetTimeout(300.f); // it may have to load the model first
	Http->OnProcessRequestComplete().BindLambda([OnDone = MoveTemp(OnDone)](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
	{
		FString Error;
		if (!bOk || !Response.IsValid())
		{
			Error = TEXT("can't reach Iris");
		}
		else if (Response->GetResponseCode() < 200 || Response->GetResponseCode() > 299)
		{
			const TSharedPtr<FJsonObject> Object = FromText(Response->GetContentAsString());
			const FString Default = FString::Printf(TEXT("the server answered with status %d"), Response->GetResponseCode());
			Error = Object.IsValid() ? ErrorIn(*Object, Default).Error : Default;
		}
		if (OnDone)
		{
			OnDone(Error);
		}
	});
	Http->ProcessRequest();
}

FString FIrisAIClient::FullInstructions(const FIrisAIRequest& Request)
{
	FString Text = Request.Instructions;
	if (!Request.bDescribeFormat)
	{
		return Text;
	}
	const TCHAR* Gap = Text.IsEmpty() ? TEXT("") : TEXT("\n\n");
	if (!Request.JsonSchema.IsEmpty())
	{
		Text += FString::Printf(TEXT("%sAnswer with JSON that follows this schema:\n%s"), Gap, *Request.JsonSchema);
	}
	else if (Request.Choices.Num() > 0)
	{
		Text += FString::Printf(TEXT("%sAnswer with exactly one of these: %s"), Gap, *FString::Join(Request.Choices, TEXT(", ")));
	}
	return Text;
}

TSharedRef<FJsonObject> FIrisAIClient::MakeMessage(const FIrisAIRequest& Request, const FString& Id)
{
	const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
	Object->SetStringField(TEXT("type"), TEXT("generate"));
	Object->SetStringField(TEXT("id"), Id);
	Object->SetStringField(TEXT("model"), Request.Model);

	TArray<TSharedPtr<FJsonValue>> Messages;
	const FString Instructions = FullInstructions(Request);
	if (!Instructions.IsEmpty())
	{
		Messages.Add(Message(TEXT("system"), Instructions));
	}
	for (const FIrisAIMessage& Earlier : Request.History)
	{
		Messages.Add(Message(Earlier.Role, Earlier.Content));
	}
	Messages.Add(Message(TEXT("user"), Request.Input));
	Object->SetArrayField(TEXT("messages"), Messages);

	const TSharedRef<FJsonObject> Format = MakeShared<FJsonObject>();
	bool bFormat = true;
	if (!Request.JsonSchema.IsEmpty())
	{
		if (const TSharedPtr<FJsonObject> Schema = FromText(Request.JsonSchema))
		{
			Format->SetObjectField(TEXT("json_schema"), Schema);
		}
		else
		{
			Format->SetStringField(TEXT("json_schema"), Request.JsonSchema); // the server says what is wrong with it
		}
	}
	else if (Request.Choices.Num() > 0)
	{
		Format->SetArrayField(TEXT("choice"), Strings(Request.Choices));
	}
	else if (!Request.Regex.IsEmpty())
	{
		Format->SetStringField(TEXT("regex"), Request.Regex);
	}
	else
	{
		bFormat = false;
	}
	if (bFormat)
	{
		Object->SetObjectField(TEXT("format"), Format);
	}

	Object->SetNumberField(TEXT("max_tokens"), FMath::Max(1, Request.MaxTokens));
	Object->SetNumberField(TEXT("temperature"), Request.Temperature);
	Object->SetNumberField(TEXT("top_p"), Request.TopP);
	Object->SetNumberField(TEXT("top_k"), FMath::Max(0, Request.TopK));
	Object->SetNumberField(TEXT("repetition_penalty"), Request.RepetitionPenalty);
	Object->SetNumberField(TEXT("priority"), Request.Priority);
	if (Request.Stop.Num() > 0)
	{
		Object->SetArrayField(TEXT("stop"), Strings(Request.Stop));
	}
	if (Request.Seed >= 0)
	{
		Object->SetNumberField(TEXT("seed"), Request.Seed);
	}
	if (Request.DeadlineMs > 0)
	{
		Object->SetNumberField(TEXT("deadline_ms"), Request.DeadlineMs);
	}
	if (Request.Loops > 0)
	{
		Object->SetNumberField(TEXT("loops"), Request.Loops);
	}
	const TSharedRef<FJsonObject> Template = MakeShared<FJsonObject>();
	Template->SetBoolField(TEXT("enable_thinking"), Request.bThink && !bFormat);
	Object->SetObjectField(TEXT("template"), Template);
	return Object;
}
