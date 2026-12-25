#pragma once

#include "CoreMinimal.h"
#include "IrisAITypes.generated.h"

/** One earlier message of a conversation. */
USTRUCT(BlueprintType)
struct IRISAI_API FIrisAIMessage
{
	GENERATED_BODY()

	/** "user" or "assistant". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI")
	FString Role = TEXT("user");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", meta = (MultiLine = true))
	FString Content;
};

/** Limits and hints for one field of a struct that the model fills in. */
USTRUCT(BlueprintType)
struct IRISAI_API FIrisAIFieldRule
{
	GENERATED_BODY()

	/** Tells the model what belongs here, if the name doesn't say enough. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI")
	FString Description;

	/** Only these values, for texts and names. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI")
	TArray<FString> Choices;

	/** Longest text, in characters. 0 is no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", meta = (ClampMin = "0"))
	int32 MaxLength = 200;

	/** Most entries of an array. 0 is no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", meta = (ClampMin = "0"))
	int32 MaxItems = 8;

	/** Fewest entries of an array. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", meta = (ClampMin = "0"))
	int32 MinItems = 0;

	/** Use Min and Max, for numbers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI")
	bool bRange = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", meta = (EditCondition = "bRange"))
	double Min = 0.0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", meta = (EditCondition = "bRange"))
	double Max = 100.0;
};

/** What to ask. Only Input is required, if the project settings name a default model. */
USTRUCT(BlueprintType)
struct IRISAI_API FIrisAIRequest
{
	GENERATED_BODY()

	/** The model's name on the server. Empty uses the default from the project settings. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI")
	FString Model;

	/** What stays the same for every request of this kind: rules, lore, a catalogue. Keep it unchanged to the letter, and bake it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", meta = (MultiLine = true))
	FString Instructions;

	/** This request: the situation, what the player typed or chose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", meta = (MultiLine = true))
	FString Input;

	/** Earlier messages, between Instructions and Input. Only for conversations. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI")
	TArray<FIrisAIMessage> History;

	/** If not empty, the answer is exactly one of these. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI|Format")
	TArray<FString> Choices;

	/** If not empty, the answer is JSON that follows this JSON Schema. Filled in by itself when asking for a struct. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI|Format", meta = (MultiLine = true))
	FString JsonSchema;

	/** When asking for a struct: rules by field name, such as "Price", or "Reward.Price" for a field of a struct (or array of structs) inside it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI|Format")
	TMap<FString, FIrisAIFieldRule> FieldRules;

	/** If not empty, the answer matches this regular expression. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI|Format")
	FString Regex;

	/** Adds the choices or the schema to the instructions. Models don't see the format otherwise, and answer less sensibly. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI|Format")
	bool bDescribeFormat = true;

	/** Longest answer, in tokens of about four letters. JSON that is cut off here can't be used, so allow plenty. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", meta = (ClampMin = "1"))
	int32 MaxTokens = 256;

	/** 0 always gives the likeliest answer. Higher is more varied. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", meta = (ClampMin = "0", ClampMax = "2"))
	float Temperature = 0.7f;

	/** The answer ends before any of these texts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", AdvancedDisplay)
	TArray<FString> Stop;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", AdvancedDisplay, meta = (ClampMin = "0", ClampMax = "1"))
	float TopP = 0.95f;

	/** Choose only among this many of the likeliest tokens. 0 is no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", AdvancedDisplay, meta = (ClampMin = "0"))
	int32 TopK = 0;

	/** Above 1, repeats less. 1 is off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", AdvancedDisplay, meta = (ClampMin = "0.5", ClampMax = "2"))
	float RepetitionPenalty = 1.f;

	/** The same seed gives the same answer, almost always. Below 0 is random. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", AdvancedDisplay)
	int32 Seed = -1;

	/** Higher goes first when the server is busy. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", AdvancedDisplay)
	int32 Priority = 0;

	/** Stop after this many milliseconds and keep what was written. 0 is no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", AdvancedDisplay, meta = (ClampMin = "0"))
	int32 DeadlineMs = 0;

	/** For looped models: fewer loops are faster and less accurate. 0 uses the model's maximum. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", AdvancedDisplay, meta = (ClampMin = "0"))
	int32 Loops = 0;

	/** Let models that can do so think before they answer. Slower, and the thinking is part of the text. Not for formats. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Iris AI", AdvancedDisplay)
	bool bThink = false;
};

UENUM(BlueprintType)
enum class EIrisAIEnd : uint8
{
	/** The model finished. */
	Finished,
	/** MaxTokens or the model's context was reached. The text is cut off. */
	CutOff,
	/** You cancelled it. */
	Cancelled,
	/** DeadlineMs ran out. The text is cut off. */
	Deadline,
	/** Something went wrong; see Error. */
	Failed
};

/** How a request ended. */
USTRUCT(BlueprintType)
struct IRISAI_API FIrisAIResult
{
	GENERATED_BODY()

	/** Everything that was written, even if it ended early. */
	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	FString Text;

	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	EIrisAIEnd End = EIrisAIEnd::Failed;

	/** For people to read. Empty unless it failed. */
	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	FString Error;

	/** For code: invalid, too_long, not_found, busy, unloaded, internal, disconnected, unreachable, not_allowed or bad_answer. */
	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	FString ErrorCode;

	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	int32 PromptTokens = 0;

	/** Of the prompt, how many didn't have to be read again. If this stays 0, bake your instructions. */
	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	int32 CachedTokens = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	int32 OutputTokens = 0;

	/** Measured by the server, without the network. */
	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	float FirstTokenMs = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Iris AI")
	float TotalMs = 0.f;

	static FIrisAIResult Failure(const FString& Code, const FString& Message)
	{
		FIrisAIResult Result;
		Result.ErrorCode = Code;
		Result.Error = Message;
		return Result;
	}
};
