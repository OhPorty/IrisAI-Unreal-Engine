#pragma once

#include "CoreMinimal.h"
#include "IrisAITypes.h"

class UScriptStruct;

/** Turns structs into JSON Schemas for the model, and its answers into structs. Works with C++ and Blueprint structs. */
struct IRISAI_API FIrisAISchema
{
	/**
	 * Numbers, bools, strings, names, texts, enums, structs, and arrays of them. Other fields are left out, with a message
	 * in the log, and keep their default values. Empty if nothing is left.
	 */
	static FString ForStruct(const UScriptStruct* Struct, const TMap<FString, FIrisAIFieldRule>& Rules);

	/** Memory must hold an initialized Struct. Returns false and says why if the text doesn't fit. */
	static bool Fill(const FString& Json, const UScriptStruct* Struct, void* Memory, FString& OutError);

	/** The request with its schema filled in, unless it has one. Bake what this returns, so that it matches the later requests. */
	static FIrisAIRequest Prepare(const FIrisAIRequest& Request, const UScriptStruct* Struct);

	/** Fills Memory if the request went well. If that isn't possible, the result becomes a failure that says why. */
	static bool Take(FIrisAIResult& Result, const UScriptStruct* Struct, void* Memory);
};
