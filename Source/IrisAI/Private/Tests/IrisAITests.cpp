#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Dom/JsonObject.h"
#include "IrisAIClient.h"
#include "IrisAIExample.h"
#include "IrisAISchema.h"

// Tools > Session Frontend > Automation, or the console: Automation RunTests IrisAI. They need no server.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIrisAISchemaTest, "IrisAI.Schema", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FIrisAISchemaTest::RunTest(const FString& Parameters)
{
	FIrisAIFieldRule Minutes;
	Minutes.bRange = true;
	Minutes.Min = 5;
	Minutes.Max = 60;
	TMap<FString, FIrisAIFieldRule> Rules;
	Rules.Add(TEXT("DurationMinutes"), Minutes);
	const FString Schema = FIrisAISchema::ForStruct(FIrisAIExampleEvent::StaticStruct(), Rules);
	TestTrue(TEXT("names are kept"), Schema.Contains(TEXT("\"DurationMinutes\"")));
	TestTrue(TEXT("rules are used"), Schema.Contains(TEXT("\"maximum\":60")));
	TestTrue(TEXT("enums are listed"), Schema.Contains(TEXT("[\"Clear\",\"Rain\",\"Storm\",\"Fog\",\"Snow\"]")));
	TestTrue(TEXT("nothing for no struct"), FIrisAISchema::ForStruct(nullptr, Rules).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIrisAIFillTest, "IrisAI.Fill", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FIrisAIFillTest::RunTest(const FString& Parameters)
{
	FIrisAIResult Result;
	Result.End = EIrisAIEnd::Finished;
	Result.Text = TEXT("{\"Title\":\"Gale\",\"Announcement\":\"Hold on!\",\"Weather\":\"Storm\",\"DurationMinutes\":12}");
	FIrisAIExampleEvent Event;
	TestTrue(TEXT("fills"), FIrisAISchema::Take(Result, FIrisAIExampleEvent::StaticStruct(), &Event));
	TestEqual(TEXT("title"), Event.Title, FString(TEXT("Gale")));
	TestTrue(TEXT("enum"), Event.Weather == EIrisAIExampleWeather::Storm);
	TestEqual(TEXT("number"), Event.DurationMinutes, 12);

	Result.End = EIrisAIEnd::CutOff;
	Result.Text = TEXT("{\"Title\":\"Ga");
	TestFalse(TEXT("cut off"), FIrisAISchema::Take(Result, FIrisAIExampleEvent::StaticStruct(), &Event));
	TestEqual(TEXT("code"), Result.ErrorCode, FString(TEXT("bad_answer")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIrisAIMessageTest, "IrisAI.Message", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FIrisAIMessageTest::RunTest(const FString& Parameters)
{
	FIrisAIRequest Request;
	Request.Instructions = TEXT("Rules.");
	Request.Input = TEXT("Hello");
	Request.Choices = { TEXT("yes"), TEXT("no") };
	const TSharedRef<FJsonObject> Message = FIrisAIClient::MakeMessage(Request, TEXT("7"));
	TestEqual(TEXT("id"), Message->GetStringField(TEXT("id")), FString(TEXT("7")));
	TestEqual(TEXT("messages"), Message->GetArrayField(TEXT("messages")).Num(), 2);
	TestEqual(TEXT("choices"), Message->GetObjectField(TEXT("format"))->GetArrayField(TEXT("choice")).Num(), 2);
	TestFalse(TEXT("no random seed is sent"), Message->HasField(TEXT("seed")));
	return true;
}

#endif
