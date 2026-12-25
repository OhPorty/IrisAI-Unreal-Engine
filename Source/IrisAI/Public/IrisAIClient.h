#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "IrisAITypes.h"

class FJsonObject;
class IWebSocket;

/** Where the server is, and how to get in. */
struct IRISAI_API FIrisAIServer
{
	/** ws:// or wss://, without a path. Use wss:// if it is on another machine. */
	FString Url = TEXT("ws://127.0.0.1:7878");
	FString Token;
	/** Requests fail if there is no connection after this many seconds. */
	float ConnectTimeout = 10.f;
};

/**
 * Talks to one Iris server over one WebSocket. Knows nothing of worlds, actors or Blueprints, so it can be used from any
 * C++ code on the game thread. All callbacks come on the game thread, and never before the call that caused them returns.
 *
 * It connects when first needed. If the connection breaks, running requests fail, and models that were open are opened
 * again as soon as it is back.
 */
class IRISAI_API FIrisAIClient : public TSharedFromThis<FIrisAIClient>
{
public:
	using FOnText = TFunction<void(const FString& NewText)>;
	using FOnDone = TFunction<void(const FIrisAIResult& Result)>;
	/** Error is empty if the model is ready. */
	using FOnModel = TFunction<void(const FString& Error)>;

	explicit FIrisAIClient(const FIrisAIServer& InServer);
	~FIrisAIClient();

	/** Connects now instead of with the first request. */
	void Connect();

	/** Ends everything. Requests that are still running fail with "disconnected". Can be used again afterwards. */
	void Stop();

	bool IsConnected() const { return bConnected; }

	/** Returns a number for Cancel. OnDone is called exactly once, unless the client is destroyed first. */
	int64 Ask(const FIrisAIRequest& Request, FOnText OnText, FOnDone OnDone);

	/** OnDone still follows, with what was written so far. */
	void Cancel(int64 Id);

	/** Changes the server. What was running fails with "disconnected"; what still waits, and open models, move to the new one. */
	void SetServer(const FIrisAIServer& NewServer);

	/** Loads a model and keeps it loaded until CloseModel was called as often. OnReady is called once, when it is ready or can't be. */
	void OpenModel(const FString& Model, FOnModel OnReady);
	void CloseModel(const FString& Model);

	/** Lets the server read these instructions now and keep the result on its disk, so that requests starting with them are faster. */
	void Bake(const FString& Model, const FString& Name, const FIrisAIRequest& Request, FOnModel OnDone);

	/** Called with true when the connection is made and with false when it is lost. */
	TFunction<void(bool bNowConnected)> OnConnectionChanged;

	/** The "generate" message for a request. */
	static TSharedRef<FJsonObject> MakeMessage(const FIrisAIRequest& Request, const FString& Id);

	/** Instructions as they are sent, with the format described if the request says so. */
	static FString FullInstructions(const FIrisAIRequest& Request);

private:
	struct FRunning
	{
		FString Message;
		FString Text;
		FOnText OnText;
		FOnDone OnDone;
		bool bSent = false;
		double Since = 0.0;
	};
	struct FOpen
	{
		int32 Count = 0;
		TArray<FOnModel> Waiting;
		double Since = 0.0;
		bool bReady = false;
	};

	void OnOpened(uint32 Attempt);
	void OnLost(uint32 Attempt, const FString& Why);
	void OnMessage(uint32 Attempt, const FString& Text);
	bool Tick(float DeltaTime);
	void Release();
	void Drop(const FString& Why);
	void SendOpen(const FString& Model);
	void SendClose(const FString& Model);
	static void KeepUntilNextTick(const TSharedPtr<FIrisAIClient>& Client);
	void Send(const TSharedRef<FJsonObject>& Message);
	void Finish(int64 Id, FIrisAIResult Result);
	void ModelReady(const FString& Model, const FString& Error);
	void Later(TFunction<void()> Call);

	FIrisAIServer Server;
	TSharedPtr<IWebSocket> Socket;
	/** Sockets can't be destroyed from within their own events, so they wait here for the next tick. */
	TArray<TSharedPtr<IWebSocket>> Retired;
	TMap<int64, TSharedPtr<FRunning>> Running;
	TMap<FString, FOpen> Models;
	TArray<TFunction<void()>> Calls;
	FTSTicker::FDelegateHandle Ticker;
	FString LastError;
	double NextAttempt = 0.0;
	float RetryDelay = 0.f;
	int64 LastId = 0;
	/** Events of sockets from earlier attempts are ignored. */
	uint32 CurrentAttempt = 0;
	bool bWanted = false;
	bool bConnected = false;
};
