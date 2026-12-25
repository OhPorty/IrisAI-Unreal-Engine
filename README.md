# Iris AI for Unreal Engine

Lets an Unreal game use an [Iris](https://github.com/OhPorty/Iris-Engine) server for any dynamic system: events, quests,
item descriptions, dialogue, difficulty, moderation, whatever needs text or a decision. Ask for **text**, for **one of several
choices**, or for a **struct that the model fills in**, from Blueprint or C++.

It is called IrisAI because Unreal has its own "Iris", a replication system. The two have nothing to do with each other.

> **Status: written for Unreal Engine 5.9, but not compiled in Unreal yet.** The code was checked against stand-ins for
> Unreal's classes, and its connection was tested against a real Iris server.

## Install

1. Copy this folder to `YourProject/Plugins/IrisAI`. The project needs to be a C++ project; an empty C++ class is enough.
2. Right-click the `.uproject`, choose *Generate Visual Studio project files*, then build and open the project.
3. Under *Project Settings > Plugins > Iris AI*, set the server's `Url` and a `Default Model`, by its name on the server.
4. Start Iris, drag the **Iris AI Example** actor into any level, and press Play. The answers appear on screen and in the
   log (`LogIrisAI`). Or type `IrisAI.Ask Name three kinds of cheese.` into the console.

## Blueprint

| Node | Does |
|---|---|
| **Ask Iris** | Text, or one of the request's `Choices`. `On Text` fires for each new piece |
| **Ask Iris for Struct** | A filled-in struct. Read it with *Get Instanced Struct Value* |
| **Open / Close Iris Model** | Keeps a model loaded |
| **Bake Iris Instructions** | Prepares instructions so that requests start faster |

The **Iris AI Model** component keeps a model loaded for as long as its actor exists. Put it on the game mode, for example.

## C++

Add `"IrisAI"` to your module's dependencies.

```cpp
#include "IrisAISubsystem.h"

USTRUCT()
struct FMarketEvent
{
	GENERATED_BODY()
	UPROPERTY() FString Headline;
	UPROPERTY() int32 PriceChangePercent = 0;
};

FIrisAIRequest Request;
Request.Instructions = TEXT("You write events for the markets of a trading game. ...");
Request.Input = TEXT("The harvest failed in the north.");

FIrisAIFieldRule Percent;
Percent.bRange = true;
Percent.Min = -50;
Percent.Max = 50;
Request.FieldRules.Add(TEXT("PriceChangePercent"), Percent);

UIrisAISubsystem::Get(this)->AskFor<FMarketEvent>(this, Request, [this](const FMarketEvent* Event, const FIrisAIResult& Result)
{
	if (Event != nullptr) { Apply(*Event); }
	else { UE_LOG(LogTemp, Warning, TEXT("%s"), *Result.Error); }
});
```

`Ask` works the same way for text and choices. The first argument is the owner: if it is gone when the answer comes, nothing
is called. Callbacks come on the game thread. `FIrisAIClient` is the connection by itself, without worlds or Blueprints.

## Structs

Numbers, bools, strings, names, texts, enums, structs and arrays of these are filled in. Other fields, such as
object references, keep their defaults, and the log says so. The model sees field names, so **name them clearly**, or add a `Description`.
`FieldRules` set limits by field name (`Price`, or `Reward.Price` inside another struct). Without a rule, a text has at most
200 characters and an array at most 8 entries.

A struct always has the right shape, but **not always sensible content**. Check names and amounts before you use them.
If it is cut off at `MaxTokens`, the request fails with `bad_answer`; raise `MaxTokens`.

## Single-player and multiplayer

- **Single-player:** the game talks to an Iris server on the same machine, or on yours.
- **Dedicated server or host:** only the server talks to Iris. Do the asking there and replicate the results. Machines of
  players who joined get `not_allowed`, unless you turn on `Allow Clients`.

### The access token

Iris needs a token (at least 16 characters) once it listens beyond its own machine. The project settings have no field for it on purpose, because
**they are packed into the game, where anyone can read them**. The plugin looks for it in this order:

1. `Set Server`, called while the game runs
2. `-IrisToken=...` on the command line
3. the environment variable `IRIS_TOKEN` (best for dedicated servers)
4. the file `Saved/IrisToken.txt` in the project (handy in the editor; it isn't packaged)

If Iris is on another machine, use a `wss://` address (Iris behind a TLS proxy). The plugin warns if a token would travel unencrypted.

## Faster answers

- Keep the model open with the component. Otherwise the first request waits for it to load.
- Put everything that stays the same into `Instructions`, unchanged to the letter, and what changes into `Input`.
- **Bake** the instructions once, for example when the server starts. The result stays on the Iris server's disk. For structs, give the bake the
  same struct and `FieldRules`; in C++, pass `FIrisAISchema::Prepare(Request, FMyStruct::StaticStruct())`.
  `CachedTokens` in the result shows whether it worked.

## When something fails

Every request ends exactly once. `ErrorCode` is one of:

| Code | Meaning |
|---|---|
| `unreachable` | No connection within `Connect Timeout`; also with a wrong token |
| `disconnected` | The connection broke while the request was running. Ask again |
| `busy` | Too many requests are waiting |
| `invalid`, `too_long`, `not_found` | The request, its length, or the model's name is wrong |
| `not_allowed` | Asked on a player's machine |
| `bad_answer` | The answer doesn't fit the struct, usually because it was cut off |
| `unloaded`, `internal` | See the server's log |

The connection comes back by itself, and open models are opened again. Always have something to fall back on: a game should go on without an answer.

## Tests

*Tools > Session Frontend > Automation > IrisAI*, or `Automation RunTests IrisAI` in the console. They need no server.

## License

MIT or Apache 2.0, at your option.
