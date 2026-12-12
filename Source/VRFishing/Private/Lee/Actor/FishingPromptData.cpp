// Copyright 2026 JEC ProjectVR TeamRehab. All Rights Reserved.

#include "Lee/Actor/FishingPromptData.h"

#include "UObject/UObjectGlobals.h"

namespace
{
	/** @brief データアセットの既定値と書式が不正な場合の代替文を共通化する。 */
	FText DefaultResultFormat()
	{
		return NSLOCTEXT("VRFishingMeasurement", "Result.Format", "{Low}% → {High}%\nはば {Range}pp");
	}
}

FHandRangePromptTexts::FHandRangePromptTexts()
	: WaitingSignalText(NSLOCTEXT("VRFishingMeasurement", "WaitingSignal", "じゅんび ちゅう"))
	, MoveDownText(NSLOCTEXT("VRFishingMeasurement", "MoveDown", "おろしてね"))
	, MoveUpText(NSLOCTEXT("VRFishingMeasurement", "MoveUp", "あげてね"))
	, HoldStillText(NSLOCTEXT("VRFishingMeasurement", "HoldStill", "そのまま まってね"))
	, ComfortableLowText(NSLOCTEXT("VRFishingMeasurement", "ComfortableLow", "らくな とこまで"))
	, ComfortableHighText(NSLOCTEXT("VRFishingMeasurement", "ComfortableHigh", "らくな とこまで"))
	, LiftBeforeLowerText(NSLOCTEXT("VRFishingMeasurement", "LiftBeforeLower", "あげて から おろしてね"))
	, RetestText(NSLOCTEXT("VRFishingMeasurement", "Retest", "AかRで さいど"))
	, WaitAtTopText(NSLOCTEXT("VRFishingMeasurement", "WaitAtTop", "うえへ  A/R"))
	, WaitAtBottomText(NSLOCTEXT("VRFishingMeasurement", "WaitAtBottom", "したへ  A/R"))
	, ResultFormat(DefaultResultFormat())
{
}

FText FHandRangePromptTexts::FormatResult(float InLowPercentPoints, float InHighPercentPoints, float InRangePercentPoints) const
{
	const FTextFormat Format(ResultFormat);
	TArray<FString> ArgumentNames;
	Format.GetFormatArgumentNames(ArgumentNames);
	TArray<FString> ValidationErrors;
	const bool bUseAssetFormat = ArgumentNames.Contains(TEXT("Low"))
		&& ArgumentNames.Contains(TEXT("High"))
		&& ArgumentNames.Contains(TEXT("Range"))
		&& !ArgumentNames.ContainsByPredicate([](const FString& Name)
		{
			return Name != TEXT("Low") && Name != TEXT("High") && Name != TEXT("Range");
		})
		&& Format.ValidatePattern(nullptr, ValidationErrors);

	FNumberFormattingOptions NumberOptions = FNumberFormattingOptions::DefaultNoGrouping();
	NumberOptions.SetRoundingMode(ERoundingMode::HalfToEven)
		.SetMinimumFractionalDigits(0)
		.SetMaximumFractionalDigits(0);
	FFormatNamedArguments Arguments;
	Arguments.Add(TEXT("Low"), FText::AsNumber(InLowPercentPoints, &NumberOptions));
	Arguments.Add(TEXT("High"), FText::AsNumber(InHighPercentPoints, &NumberOptions));
	Arguments.Add(TEXT("Range"), FText::AsNumber(InRangePercentPoints, &NumberOptions));
	return FText::Format(bUseAssetFormat ? Format : FTextFormat(DefaultResultFormat()), Arguments);
}

const UFishingPromptData* UFishingPromptData::GetDefaultPrompts()
{
	static TWeakObjectPtr<UFishingPromptData> CachedPrompts;
	UFishingPromptData* Prompts = CachedPrompts.Get();
	if (!Prompts)
	{
		Prompts = LoadObject<UFishingPromptData>(nullptr, DefaultAssetPath, nullptr, LOAD_Quiet | LOAD_NoWarn);
		CachedPrompts = Prompts;
	}
	return Prompts;
}
