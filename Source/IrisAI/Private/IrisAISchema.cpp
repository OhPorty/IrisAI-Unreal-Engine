#include "IrisAISchema.h"

#include "Dom/JsonObject.h"
#include "IrisAILog.h"
#include "JsonObjectConverter.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/Class.h"
#include "UObject/EnumProperty.h"
#include "UObject/TextProperty.h"
#include "UObject/UnrealType.h"

namespace IrisAISchemaPrivate
{
	using FRules = TMap<FString, FIrisAIFieldRule>;

	TSharedPtr<FJsonObject> StructSchema(const UScriptStruct* Struct, const FString& Path, const FRules& Rules, TArray<const UScriptStruct*>& Within);

	void SetType(FJsonObject& Schema, const TCHAR* Type)
	{
		Schema.SetStringField(TEXT("type"), Type);
	}

	void SetRange(FJsonObject& Schema, double Min, double Max)
	{
		Schema.SetNumberField(TEXT("minimum"), Min);
		Schema.SetNumberField(TEXT("maximum"), Max);
	}

	void SetEnum(FJsonObject& Schema, const TArray<FString>& Names)
	{
		TArray<TSharedPtr<FJsonValue>> Values;
		for (const FString& Name : Names)
		{
			Values.Add(MakeShared<FJsonValueString>(Name));
		}
		Schema.SetArrayField(TEXT("enum"), Values);
	}

	TArray<FString> EnumNames(const UEnum* Enum)
	{
		TArray<FString> Names;
		const int32 Num = Enum->NumEnums() - (Enum->ContainsExistingMax() ? 1 : 0);
		for (int32 Index = 0; Index < Num; ++Index)
		{
			Names.Add(Enum->GetAuthoredNameStringByIndex(Index));
		}
		return Names;
	}

	/** Null if a model can't write this kind of property. */
	TSharedPtr<FJsonObject> PropertySchema(const FProperty* Property, const FString& Path, const FIrisAIFieldRule& Rule, const FRules& Rules, TArray<const UScriptStruct*>& Within)
	{
		const TSharedRef<FJsonObject> Schema = MakeShared<FJsonObject>();
		const UEnum* Enum = nullptr;
		if (const FEnumProperty* EnumProperty = CastField<FEnumProperty>(Property))
		{
			Enum = EnumProperty->GetEnum();
		}
		else if (const FByteProperty* Byte = CastField<FByteProperty>(Property))
		{
			Enum = Byte->Enum;
		}

		if (Enum != nullptr)
		{
			SetEnum(*Schema, Rule.Choices.Num() > 0 ? Rule.Choices : EnumNames(Enum));
		}
		else if (CastField<FBoolProperty>(Property) != nullptr)
		{
			SetType(*Schema, TEXT("boolean"));
		}
		else if (const FNumericProperty* Number = CastField<FNumericProperty>(Property))
		{
			if (Number->IsInteger())
			{
				SetType(*Schema, TEXT("integer"));
				// What the type can hold. JSON numbers are exact up to 2^53, so larger types end there.
				const int32 Bits = FMath::Min(Number->GetElementSize() * 8, 54);
				const bool bSigned = Number->CanHoldValue(-1);
				double Max = FMath::Pow(2.0, static_cast<double>(bSigned || Bits == 54 ? Bits - 1 : Bits)) - 1.0;
				double Min = bSigned ? -Max - (Bits == 54 ? 0.0 : 1.0) : 0.0;
				if (Rule.bRange)
				{
					Min = FMath::Max(Min, FMath::CeilToDouble(Rule.Min));
					Max = FMath::Min(Max, FMath::FloorToDouble(Rule.Max));
				}
				SetRange(*Schema, Min, Max);
			}
			else
			{
				SetType(*Schema, TEXT("number"));
				if (Rule.bRange)
				{
					SetRange(*Schema, Rule.Min, Rule.Max);
				}
			}
		}
		else if (CastField<FStrProperty>(Property) != nullptr || CastField<FNameProperty>(Property) != nullptr || CastField<FTextProperty>(Property) != nullptr)
		{
			SetType(*Schema, TEXT("string"));
			if (Rule.Choices.Num() > 0)
			{
				SetEnum(*Schema, Rule.Choices);
			}
			else if (Rule.MaxLength > 0)
			{
				Schema->SetNumberField(TEXT("maxLength"), Rule.MaxLength);
			}
		}
		else if (const FArrayProperty* Array = CastField<FArrayProperty>(Property))
		{
			const TSharedPtr<FJsonObject> Items = PropertySchema(Array->Inner, Path, Rule, Rules, Within);
			if (!Items.IsValid())
			{
				return nullptr;
			}
			SetType(*Schema, TEXT("array"));
			Schema->SetObjectField(TEXT("items"), Items);
			if (Rule.MinItems > 0)
			{
				Schema->SetNumberField(TEXT("minItems"), Rule.MinItems);
			}
			if (Rule.MaxItems > 0)
			{
				Schema->SetNumberField(TEXT("maxItems"), FMath::Max(Rule.MinItems, Rule.MaxItems));
			}
		}
		else if (const FStructProperty* Inner = CastField<FStructProperty>(Property))
		{
			return StructSchema(Inner->Struct, Path + TEXT("."), Rules, Within);
		}
		else
		{
			return nullptr;
		}
		return Schema;
	}

	TSharedPtr<FJsonObject> StructSchema(const UScriptStruct* Struct, const FString& Path, const FRules& Rules, TArray<const UScriptStruct*>& Within)
	{
		if (Struct == nullptr || Within.Contains(Struct))
		{
			return nullptr; // a struct that holds itself would never end
		}
		Within.Add(Struct);
		const TSharedRef<FJsonObject> Fields = MakeShared<FJsonObject>();
		TArray<TSharedPtr<FJsonValue>> Required;
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			const FProperty* Property = *It;
			const FString Name = Struct->GetAuthoredNameForField(Property);
			if (Property->HasAnyPropertyFlags(CPF_Deprecated | CPF_Transient))
			{
				continue;
			}
			const FIrisAIFieldRule* Found = Rules.Find(Path + Name);
			const FIrisAIFieldRule Rule = Found != nullptr ? *Found : FIrisAIFieldRule();
			const TSharedPtr<FJsonObject> Field = Property->ArrayDim == 1 ? PropertySchema(Property, Path + Name, Rule, Rules, Within) : nullptr;
			if (!Field.IsValid())
			{
				UE_LOG(LogIrisAI, Warning, TEXT("%s.%s: a model can't fill in this kind of field, so it keeps its default value"), *Struct->GetName(), *Name);
				continue;
			}
			if (!Rule.Description.IsEmpty())
			{
				Field->SetStringField(TEXT("description"), Rule.Description);
			}
			Fields->SetObjectField(Name, Field);
			Required.Add(MakeShared<FJsonValueString>(Name));
		}
		Within.Pop();
		if (Required.Num() == 0)
		{
			return nullptr;
		}
		const TSharedRef<FJsonObject> Schema = MakeShared<FJsonObject>();
		SetType(*Schema, TEXT("object"));
		Schema->SetObjectField(TEXT("properties"), Fields);
		Schema->SetArrayField(TEXT("required"), Required);
		Schema->SetBoolField(TEXT("additionalProperties"), false);
		return Schema;
	}
}

FString FIrisAISchema::ForStruct(const UScriptStruct* Struct, const TMap<FString, FIrisAIFieldRule>& Rules)
{
	TArray<const UScriptStruct*> Within;
	const TSharedPtr<FJsonObject> Schema = IrisAISchemaPrivate::StructSchema(Struct, FString(), Rules, Within);
	FString Json;
	if (Schema.IsValid())
	{
		const auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json);
		FJsonSerializer::Serialize(Schema.ToSharedRef(), Writer);
	}
	return Json;
}

bool FIrisAISchema::Fill(const FString& Json, const UScriptStruct* Struct, void* Memory, FString& OutError)
{
	TSharedPtr<FJsonObject> Object;
	const auto Reader = TJsonReaderFactory<TCHAR>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
	{
		OutError = TEXT("the answer isn't complete JSON");
		return false;
	}
	FText Reason;
	if (!FJsonObjectConverter::JsonObjectToUStruct(Object.ToSharedRef(), Struct, Memory, 0, 0, false, &Reason))
	{
		OutError = FString::Printf(TEXT("the answer doesn't fit %s: %s"), *Struct->GetName(), *Reason.ToString());
		return false;
	}
	return true;
}

FIrisAIRequest FIrisAISchema::Prepare(const FIrisAIRequest& Request, const UScriptStruct* Struct)
{
	FIrisAIRequest Full = Request;
	if (Full.JsonSchema.IsEmpty())
	{
		Full.JsonSchema = ForStruct(Struct, Request.FieldRules);
	}
	return Full;
}

bool FIrisAISchema::Take(FIrisAIResult& Result, const UScriptStruct* Struct, void* Memory)
{
	if (Result.End == EIrisAIEnd::Failed || Result.End == EIrisAIEnd::Cancelled)
	{
		return false;
	}
	FString Error;
	if (Fill(Result.Text, Struct, Memory, Error))
	{
		return true;
	}
	if (Result.End == EIrisAIEnd::CutOff)
	{
		Error += TEXT(". It was cut off: raise MaxTokens, or shorten texts and arrays with FieldRules");
	}
	else if (Result.End == EIrisAIEnd::Deadline)
	{
		Error += TEXT(". DeadlineMs ran out before it was finished");
	}
	Result.End = EIrisAIEnd::Failed;
	Result.ErrorCode = TEXT("bad_answer");
	Result.Error = Error;
	return false;
}
